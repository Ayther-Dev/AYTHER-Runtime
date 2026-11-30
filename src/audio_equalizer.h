#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace ayther::runtime {

struct AudioEqualizerConfig {
    double low_db{0.0};
    double mid_db{0.0};
    double high_db{0.0};
};

// Post-emulation 3-band biquad equalizer (120 Hz low shelf, 1 kHz peaking,
// 6 kHz high shelf) for interleaved S16 stereo 48 kHz output (spec 008,
// TP-701.4, RF-8.4). Operates strictly on the output device stream without
// altering emulated chip state or observed AUDIO_WRITES.
class AudioEqualizer final {
  public:
    static constexpr double kSampleRate = 48000.0;
    static constexpr double kMinGainDb = -12.0;
    static constexpr double kMaxGainDb = 12.0;

    AudioEqualizer() noexcept { configure({}); }

    void configure(const AudioEqualizerConfig &cfg) noexcept {
        config_.low_db = std::clamp(cfg.low_db, kMinGainDb, kMaxGainDb);
        config_.mid_db = std::clamp(cfg.mid_db, kMinGainDb, kMaxGainDb);
        config_.high_db = std::clamp(cfg.high_db, kMinGainDb, kMaxGainDb);
        active_ = std::abs(config_.low_db) > 1e-4 || std::abs(config_.mid_db) > 1e-4 ||
                  std::abs(config_.high_db) > 1e-4;
        bands_[0] = make_low_shelf(120.0, 0.70710678, config_.low_db);
        bands_[1] = make_peaking(1000.0, 1.0, config_.mid_db);
        bands_[2] = make_high_shelf(6000.0, 0.70710678, config_.high_db);
    }

    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] const AudioEqualizerConfig &config() const noexcept { return config_; }

    void reset() noexcept {
        for (auto &b : bands_)
            b.state = {};
    }

    void process_s16_stereo(std::span<std::int16_t> interleaved) noexcept {
        if (!active_)
            return;
        const std::size_t frames = interleaved.size() / 2;
        for (std::size_t i = 0; i < frames; ++i) {
            double l = static_cast<double>(interleaved[i * 2]);
            double r = static_cast<double>(interleaved[i * 2 + 1]);
            for (auto &b : bands_) {
                l = b.step(l, 0);
                r = b.step(r, 1);
            }
            interleaved[i * 2] = static_cast<std::int16_t>(
                std::clamp<long long>(std::llround(l), -32768, 32767));
            interleaved[i * 2 + 1] = static_cast<std::int16_t>(
                std::clamp<long long>(std::llround(r), -32768, 32767));
        }
    }

  private:
    struct Biquad {
        double b0{1.0}, b1{0.0}, b2{0.0}, a1{0.0}, a2{0.0};
        std::array<std::array<double, 2>, 2> state{}; // [channel][z1,z2]

        double step(double x, unsigned ch) noexcept {
            auto &z = state[ch];
            const double y = b0 * x + z[0];
            z[0] = b1 * x - a1 * y + z[1];
            z[1] = b2 * x - a2 * y;
            return y;
        }
    };

    static constexpr double kPi = 3.14159265358979323846;

    static Biquad make_low_shelf(double freq, double q, double gain_db) noexcept {
        if (std::abs(gain_db) <= 1e-4)
            return {};
        const double a = std::pow(10.0, gain_db / 40.0);
        const double w0 = 2.0 * kPi * freq / kSampleRate;
        const double cos_w0 = std::cos(w0);
        const double sin_w0 = std::sin(w0);
        const double alpha = sin_w0 / (2.0 * q);
        const double two_sqrt_a_alpha = 2.0 * std::sqrt(a) * alpha;
        const double a0 = (a + 1.0) + (a - 1.0) * cos_w0 + two_sqrt_a_alpha;
        Biquad b;
        b.b0 = (a * ((a + 1.0) - (a - 1.0) * cos_w0 + two_sqrt_a_alpha)) / a0;
        b.b1 = (2.0 * a * ((a - 1.0) - (a + 1.0) * cos_w0)) / a0;
        b.b2 = (a * ((a + 1.0) - (a - 1.0) * cos_w0 - two_sqrt_a_alpha)) / a0;
        b.a1 = (-2.0 * ((a - 1.0) + (a + 1.0) * cos_w0)) / a0;
        b.a2 = ((a + 1.0) + (a - 1.0) * cos_w0 - two_sqrt_a_alpha) / a0;
        return b;
    }

    static Biquad make_high_shelf(double freq, double q, double gain_db) noexcept {
        if (std::abs(gain_db) <= 1e-4)
            return {};
        const double a = std::pow(10.0, gain_db / 40.0);
        const double w0 = 2.0 * kPi * freq / kSampleRate;
        const double cos_w0 = std::cos(w0);
        const double sin_w0 = std::sin(w0);
        const double alpha = sin_w0 / (2.0 * q);
        const double two_sqrt_a_alpha = 2.0 * std::sqrt(a) * alpha;
        const double a0 = (a + 1.0) - (a - 1.0) * cos_w0 + two_sqrt_a_alpha;
        Biquad b;
        b.b0 = (a * ((a + 1.0) + (a - 1.0) * cos_w0 + two_sqrt_a_alpha)) / a0;
        b.b1 = (-2.0 * a * ((a - 1.0) + (a + 1.0) * cos_w0)) / a0;
        b.b2 = (a * ((a + 1.0) + (a - 1.0) * cos_w0 - two_sqrt_a_alpha)) / a0;
        b.a1 = (2.0 * ((a - 1.0) - (a + 1.0) * cos_w0)) / a0;
        b.a2 = ((a + 1.0) - (a - 1.0) * cos_w0 - two_sqrt_a_alpha) / a0;
        return b;
    }

    static Biquad make_peaking(double freq, double q, double gain_db) noexcept {
        if (std::abs(gain_db) <= 1e-4)
            return {};
        const double a = std::pow(10.0, gain_db / 40.0);
        const double w0 = 2.0 * kPi * freq / kSampleRate;
        const double cos_w0 = std::cos(w0);
        const double sin_w0 = std::sin(w0);
        const double alpha = sin_w0 / (2.0 * q);
        const double a0 = 1.0 + alpha / a;
        Biquad b;
        b.b0 = (1.0 + alpha * a) / a0;
        b.b1 = (-2.0 * cos_w0) / a0;
        b.b2 = (1.0 - alpha * a) / a0;
        b.a1 = (-2.0 * cos_w0) / a0;
        b.a2 = (1.0 - alpha / a) / a0;
        return b;
    }

    AudioEqualizerConfig config_{};
    bool active_{false};
    std::array<Biquad, 3> bands_{};
};

} // namespace ayther::runtime
