#include "execution_identity.h"

#include "content_hash.h"

#include <cstddef>
#include <span>
#include <string_view>

namespace ayther::minos {
namespace {

void hash_text(ContentHasher &hasher, const std::string_view text) noexcept {
    const std::size_t size = text.size();
    hasher.update(std::as_bytes(std::span{&size, 1}));
    if (!text.empty()) {
        hasher.update(std::as_bytes(std::span{text.data(), text.size()}));
    }
}

std::string hexadecimal(std::span<const std::uint8_t> bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2U);
    for (const std::uint8_t b : bytes) {
        out.push_back(digits[b >> 4U]);
        out.push_back(digits[b & 0x0fU]);
    }
    return out;
}

} // namespace

std::string execution_identity_digest(const ExecutionIdentity &id) {
    ContentHasher hasher;
    hash_text(hasher, id.core.provider);
    hash_text(hasher, id.core.family);
    hash_text(hasher, id.core.declared_version);
    hash_text(hasher, id.core.binary_digest);
    hash_text(hasher, id.core.config_digest);
    hash_text(hasher, id.core.backend_id.value_or(std::string{}));
    hash_text(hasher, id.runtime_digest);
    hash_text(hasher, id.runtime_version);
    const auto finished = hasher.finish();
    return "exec-sha256-" + hexadecimal(finished.sha256);
}

} // namespace ayther::minos
