#ifndef _TOY_AI_CORE_VOICE_ANALYSIS_H_
#define _TOY_AI_CORE_VOICE_ANALYSIS_H_

// Voice analysis for the screen animations, in fixed point because the
// ESP32-C3 has no FPU. Plain C++ with no ESP-IDF dependencies, so the desktop
// screenshot tool runs exactly the same code on synthetic voices.
//
//   BandMeter:        loudness of three bands (low / mid / high), every block
//   SpectrumAnalyzer: 24-row log-frequency spectrum, every block (spectrogram mode)

#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>

namespace voice {

enum Band { kLow = 0, kMid = 1, kHigh = 2, kBands = 3 };
constexpr int kSpectrumRows = 24;

// Published by the audio tasks, read by the LVGL task.
struct Levels {
    std::atomic<float> band[kBands] = {};
    std::atomic<uint32_t> blocks{0};                // bumps every block, so readers can tell fresh data
    std::atomic<uint8_t> spectrum[kSpectrumRows] = {};  // 0..255, max since the reader last took it
};

// Three bands split by integer one-pole crossovers (two per crossover, 12 dB/oct):
//   low  (below ~400 Hz):  the voice's fundamental, its pitch and body
//   mid  (~400-2000 Hz):   vowels and formants
//   high (above ~2000 Hz): consonants and breath (s, t, f, sh)
// Each band is 0.0 (silence, -60 dB or less) to 1.0. About 1% of the CPU for
// both the microphone and the speaker stream.
class BandMeter {
public:
    explicit BandMeter(int sample_rate)
        : a_low_(Coefficient(400.0f, sample_rate)), a_high_(Coefficient(2000.0f, sample_rate)) {}

    void Process(const int16_t* samples, int count, Levels& out) {
        if (samples == nullptr || count <= 0) {
            return;
        }
        int64_t e_low = 0, e_mid = 0, e_high = 0;
        for (int i = 0; i < count; i++) {
            int32_t x = static_cast<int32_t>(samples[i]) << 4;  // headroom for the filters
            lp_low_1_ += Step(x, lp_low_1_, a_low_);
            lp_low_2_ += Step(lp_low_1_, lp_low_2_, a_low_);
            lp_high_1_ += Step(x, lp_high_1_, a_high_);
            lp_high_2_ += Step(lp_high_1_, lp_high_2_, a_high_);
            int32_t low = lp_low_2_;
            int32_t mid = lp_high_2_ - lp_low_2_;
            int32_t high = x - lp_high_2_;
            e_low += static_cast<int64_t>(low) * low;
            e_mid += static_cast<int64_t>(mid) * mid;
            e_high += static_cast<int64_t>(high) * high;
        }
        // Voice energy falls with frequency; lift mid and high so all three
        // bands move in a similar range for normal speech.
        out.band[kLow].store(ToLevel(e_low, count, 0.0f), std::memory_order_relaxed);
        out.band[kMid].store(ToLevel(e_mid, count, 6.0f), std::memory_order_relaxed);
        out.band[kHigh].store(ToLevel(e_high, count, 14.0f), std::memory_order_relaxed);
        out.blocks.fetch_add(1, std::memory_order_relaxed);
    }

private:
    int32_t a_low_, a_high_;  // Q15 one-pole coefficients
    int32_t lp_low_1_ = 0, lp_low_2_ = 0, lp_high_1_ = 0, lp_high_2_ = 0;

    static int32_t Coefficient(float cutoff_hz, int sample_rate) {
        float a = 1.0f - expf(-2.0f * 3.14159265f * cutoff_hz / sample_rate);
        return static_cast<int32_t>(a * 32768.0f);
    }

    static int32_t Step(int32_t in, int32_t state, int32_t a) {
        return static_cast<int32_t>((static_cast<int64_t>(in - state) * a) >> 15);
    }

    static float ToLevel(int64_t energy, int count, float gain_db) {
        float rms = sqrtf(static_cast<float>(energy) / count) / 16.0f;  // undo the << 4
        if (rms < 1.0f) {
            return 0.0f;
        }
        float db = 20.0f * log10f(rms / 32768.0f) + gain_db;
        float level = (db + 60.0f) / 60.0f;
        return level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
    }
};

// 256-point fixed-point FFT (Hann window), folded into 24 log-spaced rows from
// 200 Hz to 7.5 kHz. Each row is the loudest bin in its range, on a 50 dB scale
// tilted upward with frequency so consonants are visible next to vowels.
// Long blocks are analysed in up to 4 windows. The 2 KB work buffer is only
// allocated the first time it runs, so it costs nothing in waves mode.
class SpectrumAnalyzer {
public:
    static constexpr int kN = 256;
    static constexpr int kLog2N = 8;

    explicit SpectrumAnalyzer(int sample_rate) : sample_rate_(sample_rate) {}

    void Process(const int16_t* samples, int count, Levels& out) {
        if (samples == nullptr || count <= 0) {
            return;
        }
        if (!work_) {
            work_.reset(new (std::nothrow) Work());
            if (!work_) {
                return;
            }
            Setup();
        }
        int windows = count >= kN ? count / kN : 1;
        if (windows > 4) {
            windows = 4;
        }
        int stride = windows > 1 ? (count - kN) / (windows - 1) : 0;
        uint8_t rows[kSpectrumRows] = {};
        for (int w = 0; w < windows; w++) {
            int start = count >= kN ? w * stride : 0;
            AnalyseWindow(samples + start, count >= kN ? kN : count, rows);
        }
        for (int r = 0; r < kSpectrumRows; r++) {
            if (rows[r] > out.spectrum[r].load(std::memory_order_relaxed)) {
                out.spectrum[r].store(rows[r], std::memory_order_relaxed);
            }
        }
    }

private:
    struct Work {
        int32_t re[kN];
        int32_t im[kN];
        int16_t cos_q15[kN / 2];
        int16_t sin_q15[kN / 2];
        int16_t hann_q15[kN];
        uint8_t row_lo[kSpectrumRows];
        uint8_t row_hi[kSpectrumRows];
        uint8_t row_tilt_db[kSpectrumRows];
    };

    int sample_rate_;
    std::unique_ptr<Work> work_;

    void Setup() {
        Work& w = *work_;
        const float pi = 3.14159265f;
        for (int i = 0; i < kN / 2; i++) {
            w.cos_q15[i] = static_cast<int16_t>(32767.0f * cosf(2.0f * pi * i / kN));
            w.sin_q15[i] = static_cast<int16_t>(32767.0f * sinf(2.0f * pi * i / kN));
        }
        for (int i = 0; i < kN; i++) {
            w.hann_q15[i] = static_cast<int16_t>(32767.0f * 0.5f * (1.0f - cosf(2.0f * pi * i / (kN - 1))));
        }
        const float f_lo = 200.0f, f_hi = 7500.0f;
        const float bin_hz = static_cast<float>(sample_rate_) / kN;
        for (int r = 0; r < kSpectrumRows; r++) {
            float e0 = f_lo * powf(f_hi / f_lo, static_cast<float>(r) / kSpectrumRows);
            float e1 = f_lo * powf(f_hi / f_lo, static_cast<float>(r + 1) / kSpectrumRows);
            int lo = static_cast<int>(e0 / bin_hz + 0.5f);
            int hi = static_cast<int>(e1 / bin_hz + 0.5f);
            if (lo < 1) lo = 1;
            if (hi <= lo) hi = lo + 1;
            if (hi > kN / 2) hi = kN / 2;
            w.row_lo[r] = static_cast<uint8_t>(lo);
            w.row_hi[r] = static_cast<uint8_t>(hi);
            w.row_tilt_db[r] = static_cast<uint8_t>(r * 12 / (kSpectrumRows - 1));  // 0..12 dB
        }
    }

    void AnalyseWindow(const int16_t* x, int n, uint8_t* rows) {
        Work& w = *work_;
        for (int i = 0; i < kN; i++) {
            int32_t s = i < n ? x[i] : 0;
            w.re[i] = (s * w.hann_q15[i]) >> 15;
            w.im[i] = 0;
        }
        Fft(w);
        for (int r = 0; r < kSpectrumRows; r++) {
            int64_t best = 0;
            for (int b = w.row_lo[r]; b < w.row_hi[r]; b++) {
                int64_t p = static_cast<int64_t>(w.re[b]) * w.re[b] + static_cast<int64_t>(w.im[b]) * w.im[b];
                best = p > best ? p : best;
            }
            // The FFT halves every stage (/256); a full-scale sine with the
            // Hann window peaks near 32768/4 here.
            float mag = sqrtf(static_cast<float>(best));
            if (mag < 1.0f) {
                continue;
            }
            float db = 20.0f * log10f(mag / 8192.0f) + w.row_tilt_db[r];
            int v = static_cast<int>((db + 50.0f) * 255.0f / 50.0f);
            v = v < 0 ? 0 : (v > 255 ? 255 : v);
            if (v > rows[r]) {
                rows[r] = static_cast<uint8_t>(v);
            }
        }
    }

    // In-place radix-2 FFT, scaled by 1/2 per stage so int32 never overflows.
    static void Fft(Work& w) {
        for (int i = 1, j = 0; i < kN; i++) {
            int bit = kN >> 1;
            for (; j & bit; bit >>= 1) {
                j ^= bit;
            }
            j ^= bit;
            if (i < j) {
                int32_t t = w.re[i];
                w.re[i] = w.re[j];
                w.re[j] = t;
                t = w.im[i];
                w.im[i] = w.im[j];
                w.im[j] = t;
            }
        }
        for (int len = 2, step = kN / 2; len <= kN; len <<= 1, step >>= 1) {
            int half = len >> 1;
            for (int i = 0; i < kN; i += len) {
                for (int k = 0; k < half; k++) {
                    int32_t c = w.cos_q15[k * step];
                    int32_t s = -w.sin_q15[k * step];
                    int a = i + k, b = a + half;
                    int32_t tr = static_cast<int32_t>((static_cast<int64_t>(w.re[b]) * c - static_cast<int64_t>(w.im[b]) * s) >> 15);
                    int32_t ti = static_cast<int32_t>((static_cast<int64_t>(w.re[b]) * s + static_cast<int64_t>(w.im[b]) * c) >> 15);
                    int32_t ur = w.re[a], ui = w.im[a];
                    w.re[a] = (ur + tr) >> 1;
                    w.im[a] = (ui + ti) >> 1;
                    w.re[b] = (ur - tr) >> 1;
                    w.im[b] = (ui - ti) >> 1;
                }
            }
        }
    }
};

}  // namespace voice

#endif  // _TOY_AI_CORE_VOICE_ANALYSIS_H_
