#include "audio_equalizer.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

using ayther::runtime::AudioEqualizer;

namespace {

constexpr double kPi = 3.14159265358979323846;

void check(bool condition, const char *message) {
    if (!condition) {
        std::fprintf(stderr, "audio_equalizer_tests failed: %s\n", message);
        std::abort();
    }
}

std::vector<std::int16_t> make_sine_stereo(double freq_hz, std::size_t frames, double amplitude) {
    std::vector<std::int16_t> pcm(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        const double s = std::sin(2.0 * kPi * freq_hz * static_cast<double>(i) / 48000.0);
        const auto v = static_cast<std::int16_t>(std::llround(s * amplitude));
        pcm[i * 2] = v;
        pcm[i * 2 + 1] = v;
    }
    return pcm;
}

double rms(const std::vector<std::int16_t> &pcm, std::size_t skip_frames) {
    double sum = 0.0;
    const std::size_t total = pcm.size() / 2;
    for (std::size_t i = skip_frames; i < total; ++i) {
        const double l = static_cast<double>(pcm[i * 2]);
        sum += l * l;
    }
    return std::sqrt(sum / static_cast<double>(total - skip_frames));
}

void test_bypass_is_bit_identical() {
    AudioEqualizer eq;
    check(!eq.active(), "bypass should be inactive");
    const auto original = make_sine_stereo(1000.0, 2048, 8000.0);
    auto processed = original;
    eq.process_s16_stereo(processed);
    check(processed == original, "bypass must be bit-identical");
}

void test_low_boost_and_high_cut() {
    AudioEqualizer eq;
    eq.configure({+9.0, 0.0, -9.0});
    check(eq.active(), "configured equalizer should be active");

    auto low = make_sine_stereo(60.0, 4800, 4000.0);
    const double low_before = rms(low, 1200);
    eq.process_s16_stereo(low);
    const double low_after = rms(low, 1200);
    check(low_after > low_before * 1.5, "low boost should amplify 60 Hz");

    eq.reset();
    auto high = make_sine_stereo(10000.0, 4800, 8000.0);
    const double high_before = rms(high, 1200);
    eq.process_s16_stereo(high);
    const double high_after = rms(high, 1200);
    check(high_after < high_before * 0.6, "high cut should attenuate 10 kHz");
}

} // namespace

int main() {
    test_bypass_is_bit_identical();
    test_low_boost_and_high_cut();
    std::printf("audio_equalizer_tests: 2/2 passed\n");
    return 0;
}
