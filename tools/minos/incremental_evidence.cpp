#include "incremental_evidence.h"

#include "exclusive_evidence_directory.h"
#include "fact_fragment_store.h"
#include "fact_trace_summary.h"
#include "long_path.h"
#include "pcm_block_store.h"

#include <deque>
#include <fstream>
#include <future>
#include <limits>
#include <string>
#include <utility>

namespace ayther::minos {
namespace {

bool same_stream(const AudioChunk &left, const AudioChunk &right) noexcept {
    return left.run_id == right.run_id && left.capture_point == right.capture_point &&
           left.format.pcm == right.format.pcm &&
           left.format.sample_rate == right.format.sample_rate &&
           left.format.channels == right.format.channels &&
           left.range.timeline_id == right.range.timeline_id &&
           left.range.sample_rate == right.range.sample_rate;
}

} // namespace

struct IncrementalEvidenceWriter::Impl {
    struct FactArtifact {
        std::filesystem::path path;
        std::uint64_t sequence{};
        std::uint32_t record_count{};
        ContentIdentity document_identity;
    };

    struct PcmArtifact {
        std::filesystem::path path;
        std::uint64_t sequence{};
        ContentIdentity document_identity;
    };

    struct PendingFactArtifact {
        std::uint64_t sequence{};
        std::uint32_t record_count{};
        std::future<FactFragmentStoreResult> publication;
    };

    Impl(ExclusiveEvidenceDirectory value, std::string_view run_id)
        : directory(std::move(value)), run_id(run_id), trace(std::string{run_id}) {}

    ExclusiveEvidenceDirectory directory;
    std::string run_id;
    ReplayFactTraceAccumulator trace;
    std::optional<AudioChunk> previous_pcm;
    std::vector<FactArtifact> fact_artifacts;
    std::deque<PendingFactArtifact> pending_fact_artifacts;
    std::vector<PcmArtifact> pcm_artifacts;
    // DI-14: the interval kept for each segment, in order.
    std::vector<PcmSegmentInterval> pcm_segments;
    ReplayTraceSummary final_trace;
    std::uint64_t fact_fragment_sequence{1U};
    std::uint64_t pcm_sequence{1U};
    std::uint64_t facts{};
    std::uint64_t pcm_blocks{};
    std::uint64_t pcm_bytes{};
    std::vector<FrameDigestRecord> frame_digests;
    bool valid{true};
    bool finished{};

    [[nodiscard]] std::optional<IntegratedEvidenceError> resolve_oldest_fact() noexcept {
        if (pending_fact_artifacts.empty())
            return std::nullopt;
        try {
            auto pending = std::move(pending_fact_artifacts.front());
            pending_fact_artifacts.pop_front();
            const auto stored = pending.publication.get();
            const auto *fragment = std::get_if<StoredFactFragment>(&stored);
            if (fragment == nullptr || fragment->sequence != pending.sequence ||
                fragment->record_count != pending.record_count) {
                valid = false;
                return IntegratedEvidenceError::fact_publication_failed;
            }
            fact_artifacts.push_back({fragment->path, fragment->sequence, fragment->record_count,
                                      fragment->document_identity});
            return std::nullopt;
        } catch (...) {
            valid = false;
            return IntegratedEvidenceError::fact_publication_failed;
        }
    }
};

constexpr std::size_t max_pending_fact_publications = 16U;

IncrementalEvidenceWriter::IncrementalEvidenceWriter(std::unique_ptr<Impl> impl) noexcept
    : impl_(std::move(impl)) {}
IncrementalEvidenceWriter::~IncrementalEvidenceWriter() = default;
IncrementalEvidenceWriter::IncrementalEvidenceWriter(IncrementalEvidenceWriter &&) noexcept =
    default;
IncrementalEvidenceWriter &
IncrementalEvidenceWriter::operator=(IncrementalEvidenceWriter &&) noexcept = default;

std::optional<IntegratedEvidenceError>
IncrementalEvidenceWriter::append_facts(const std::span<const Fact> facts) noexcept {
    if (!impl_ || !impl_->valid || impl_->finished || facts.empty())
        return IntegratedEvidenceError::invalid_input;
    try {
        if (impl_->pending_fact_artifacts.size() >= max_pending_fact_publications) {
            if (const auto error = impl_->resolve_oldest_fact())
                return error;
        }
        std::vector<Fact> batch{facts.begin(), facts.end()};
        for (const auto &fact : batch) {
            if (!impl_->trace.consume(fact)) {
                impl_->valid = false;
                return IntegratedEvidenceError::fact_integrity_failed;
            }
        }
        if (facts.size() > (std::numeric_limits<std::uint64_t>::max)() - impl_->facts) {
            impl_->valid = false;
            return IntegratedEvidenceError::invalid_input;
        }
        impl_->facts += facts.size();
        const auto sequence = impl_->fact_fragment_sequence;
        const auto record_count = static_cast<std::uint32_t>(batch.size());
        if (impl_->fact_artifacts.empty() && impl_->pending_fact_artifacts.empty()) {
            const auto stored = write_fact_fragment(impl_->directory, sequence, batch);
            const auto *fragment = std::get_if<StoredFactFragment>(&stored);
            if (fragment == nullptr) {
                impl_->valid = false;
                return IntegratedEvidenceError::fact_publication_failed;
            }
            impl_->fact_artifacts.push_back({fragment->path, fragment->sequence,
                                             fragment->record_count, fragment->document_identity});
        } else {
            auto *const directory = &impl_->directory;
            auto publication =
                std::async(std::launch::async,
                           [directory, sequence, batch = std::move(batch)]() mutable noexcept {
                               return write_fact_fragment(*directory, sequence, batch);
                           });
            impl_->pending_fact_artifacts.push_back(
                {sequence, record_count, std::move(publication)});
        }
        ++impl_->fact_fragment_sequence;
        return std::nullopt;
    } catch (...) {
        impl_->valid = false;
        return IntegratedEvidenceError::fact_publication_failed;
    }
}

std::optional<IntegratedEvidenceError>
IncrementalEvidenceWriter::append_pcm(const AudioChunk &chunk) noexcept {
    if (!impl_ || !impl_->valid || impl_->finished)
        return IntegratedEvidenceError::invalid_input;
    try {
        auto confirmed = chunk;
        confirmed.durability = Durability::confirmed;
        confirmed.checkpoint_id = {
            Availability::known, "audio-qa-pcm-" + std::to_string(impl_->pcm_sequence), {}};
        // DI-14: contiguous within a segment; a later segment may start anywhere on the line.
        // Whether the traversal needed one single interval is decided at `finish`.
        const bool continuity_failed =
            impl_->previous_pcm &&
            (!same_stream(*impl_->previous_pcm, confirmed) ||
             impl_->previous_pcm->producer_sequence >= confirmed.producer_sequence || [&] {
                 const auto join =
                     join_pcm(*impl_->previous_pcm, confirmed, PcmContinuity::per_segment);
                 return join != PcmJoin::continues && join != PcmJoin::starts_segment;
             }());
        const auto stored = write_pcm_block(impl_->directory, impl_->pcm_sequence, confirmed);
        const auto *block = std::get_if<StoredPcmBlock>(&stored);
        if (block == nullptr) {
            impl_->valid = false;
            return IntegratedEvidenceError::pcm_publication_failed;
        }
        if (confirmed.bytes.size() >
            (std::numeric_limits<std::uint64_t>::max)() - impl_->pcm_bytes) {
            impl_->valid = false;
            return IntegratedEvidenceError::invalid_input;
        }
        impl_->pcm_bytes += confirmed.bytes.size();
        ++impl_->pcm_blocks;
        impl_->pcm_artifacts.push_back({block->path, block->sequence, block->document_identity});
        if (!continuity_failed) {
            auto &segments = impl_->pcm_segments;
            if (segments.empty() || segments.back().segment != confirmed.segment)
                segments.push_back({confirmed.segment, confirmed.range, 0U});
            segments.back().samples.end = confirmed.range.end;
            ++segments.back().blocks;
        }
        ++impl_->pcm_sequence;
        impl_->previous_pcm = std::move(confirmed);
        if (continuity_failed) {
            impl_->valid = false;
            return IntegratedEvidenceError::pcm_continuity_failed;
        }
        return std::nullopt;
    } catch (...) {
        impl_->valid = false;
        return IntegratedEvidenceError::pcm_publication_failed;
    }
}

std::vector<PcmSegmentInterval> IncrementalEvidenceWriter::pcm_segments() const {
    return impl_ ? impl_->pcm_segments : std::vector<PcmSegmentInterval>{};
}

IntegratedEvidenceResult
IncrementalEvidenceWriter::finish(const ReplayTraceSummary &transport_trace,
                                  const bool require_hd_relationships,
                                  const PcmContinuity continuity) noexcept {
    if (!impl_ || !impl_->valid || impl_->finished || impl_->facts == 0U ||
        impl_->pcm_blocks == 0U || impl_->facts != transport_trace.observed_fact_count)
        return IntegratedEvidenceError::invalid_input;
    while (!impl_->pending_fact_artifacts.empty()) {
        if (const auto error = impl_->resolve_oldest_fact())
            return *error;
    }
    impl_->finished = true;
    ReplayFactTraceAccumulator reopened_trace{impl_->run_id};
    std::uint64_t reopened_facts{};
    for (const auto &artifact : impl_->fact_artifacts) {
        const auto reopened = read_fact_fragment(artifact.path);
        const auto *verified = std::get_if<StoredFactFragment>(&reopened);
        if (verified == nullptr || verified->sequence != artifact.sequence ||
            verified->record_count != artifact.record_count ||
            verified->document_identity != artifact.document_identity)
            return IntegratedEvidenceError::fact_reopen_failed;
        for (const auto &fact : verified->facts)
            if (!reopened_trace.consume(fact))
                return IntegratedEvidenceError::fact_integrity_failed;
        reopened_facts += verified->facts.size();
    }
    if (reopened_facts != impl_->facts)
        return IntegratedEvidenceError::fact_reopen_failed;

    // DI-14: the reopened blocks are audited again, per segment for an inspection and as one
    // single interval for a linear traversal.
    std::optional<AudioChunk> previous_pcm;
    std::uint64_t reopened_pcm_bytes{};
    bool single_interval_broken{};
    for (const auto &artifact : impl_->pcm_artifacts) {
        const auto reopened = read_pcm_block(artifact.path);
        const auto *verified = std::get_if<StoredPcmBlock>(&reopened);
        if (verified == nullptr || verified->sequence != artifact.sequence ||
            verified->document_identity != artifact.document_identity ||
            verified->chunk.durability != Durability::confirmed)
            return IntegratedEvidenceError::pcm_reopen_failed;
        if (previous_pcm) {
            if (!same_stream(*previous_pcm, verified->chunk) ||
                previous_pcm->producer_sequence >= verified->chunk.producer_sequence)
                return IntegratedEvidenceError::pcm_reopen_failed;
            const auto join = join_pcm(*previous_pcm, verified->chunk, PcmContinuity::per_segment);
            if (join != PcmJoin::continues && join != PcmJoin::starts_segment)
                return IntegratedEvidenceError::pcm_reopen_failed;
            const auto single = join_pcm(*previous_pcm, verified->chunk, PcmContinuity::single);
            single_interval_broken = single_interval_broken || (single != PcmJoin::continues &&
                                                                single != PcmJoin::starts_segment);
        }
        reopened_pcm_bytes += verified->chunk.bytes.size();
        previous_pcm = verified->chunk;
    }
    if (continuity == PcmContinuity::single && single_interval_broken)
        return IntegratedEvidenceError::pcm_continuity_failed;
    if (impl_->pcm_artifacts.size() != impl_->pcm_blocks || reopened_pcm_bytes != impl_->pcm_bytes)
        return IntegratedEvidenceError::pcm_reopen_failed;

    // Spec 012 (RF-5.8, RNF-3): persist `minos.digests 1.0` (`frame-digests.bin`) for every run.
    {
        const auto digests_path = long_path(frame_digests_stream_path(impl_->directory.path()));
        std::ofstream out(digests_path, std::ios::binary | std::ios::trunc);
        if (!out)
            return IntegratedEvidenceError::fact_publication_failed;
        static constexpr std::array<std::uint8_t, 8> magic{'M', 'N', 'D', 'S', 'G', '1', '0', '\0'};
        out.write(reinterpret_cast<const char *>(magic.data()), magic.size());
        auto write_u32 = [&out](std::uint32_t v) {
            const std::array<char, 4> b{
                static_cast<char>(v & 0xffU),
                static_cast<char>((v >> 8U) & 0xffU),
                static_cast<char>((v >> 16U) & 0xffU),
                static_cast<char>((v >> 24U) & 0xffU),
            };
            out.write(b.data(), 4);
        };
        write_u32(1U);
        write_u32(static_cast<std::uint32_t>(frame_digest_record_bytes));
        for (const auto &rec : impl_->frame_digests) {
            std::array<char, frame_digest_record_bytes> buf{};
            buf[0] = static_cast<char>(rec.frame & 0xffU);
            buf[1] = static_cast<char>((rec.frame >> 8U) & 0xffU);
            buf[2] = static_cast<char>((rec.frame >> 16U) & 0xffU);
            buf[3] = static_cast<char>((rec.frame >> 24U) & 0xffU);
            buf[4] = static_cast<char>(rec.inputs_mask & 0xffU);
            buf[5] = static_cast<char>((rec.inputs_mask >> 8U) & 0xffU);
            buf[6] = static_cast<char>(rec.presence);
            for (std::size_t i = 0; i < 32U; ++i) {
                buf[7U + i] = static_cast<char>(rec.video_sha256[i]);
                buf[39U + i] = static_cast<char>(rec.ram_sha256[i]);
            }
            out.write(buf.data(), static_cast<std::streamsize>(buf.size()));
        }
        if (!out.good())
            return IntegratedEvidenceError::fact_publication_failed;
    }

    // DI-15 (D-11): the reopened fragments carry the exclusions each silent recovery declared;
    // a declared gap is not a loss, an undeclared one is, for every traversal.
    impl_->final_trace = reopened_trace.summarize(transport_trace.loss_free);
    if (require_hd_relationships && transport_trace.loss_free &&
        !impl_->final_trace.causally_connected)
        return IntegratedEvidenceError::relationship_reopen_failed;
    return IntegratedEvidenceSummary{impl_->directory.path(),
                                     impl_->facts,
                                     impl_->pcm_blocks,
                                     impl_->pcm_bytes,
                                     impl_->final_trace.loss_free,
                                     impl_->final_trace.causally_connected};
}

std::optional<IntegratedEvidenceError>
IncrementalEvidenceWriter::append_frame_digest(const FrameDigestRecord &record) noexcept {
    if (!impl_ || !impl_->valid || impl_->finished)
        return IntegratedEvidenceError::invalid_input;
    try {
        impl_->frame_digests.push_back(record);
        return std::nullopt;
    } catch (...) {
        impl_->valid = false;
        return IntegratedEvidenceError::fact_publication_failed;
    }
}

ReplayTraceSummary IncrementalEvidenceWriter::trace() const noexcept {
    return impl_ ? impl_->final_trace : ReplayTraceSummary{};
}

std::optional<TimelineCompiledRecord> IncrementalEvidenceWriter::timeline() const {
    return impl_ ? impl_->trace.timeline() : std::nullopt;
}

IncrementalEvidenceOpenResult open_incremental_evidence(const std::filesystem::path &output_root,
                                                        const std::string_view run_id) noexcept {
    try {
        auto reserved = create_exclusive_evidence_directory(output_root / "runs", run_id);
        auto *directory = std::get_if<ExclusiveEvidenceDirectory>(&reserved);
        if (directory == nullptr)
            return IntegratedEvidenceError::directory_unavailable;
        return IncrementalEvidenceWriter{
            std::make_unique<IncrementalEvidenceWriter::Impl>(std::move(*directory), run_id)};
    } catch (...) {
        return IntegratedEvidenceError::directory_unavailable;
    }
}

} // namespace ayther::minos
