#ifndef _TOY_AI_CORE_AUDIO_LEVEL_H_
#define _TOY_AI_CORE_AUDIO_LEVEL_H_

#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#include "codecs/es8311_audio_codec.h"

// Loudness of the microphone and the speaker voice in three frequency bands,
// measured per audio block and read by the screen animation:
//   low  (below ~400 Hz):  the voice's fundamental, its pitch and body
//   mid  (~400-2000 Hz):   vowels and formants
//   high (above ~2000 Hz): consonants and breath (s, t, f, sh)
// Each band is 0.0 (silence, -60 dB or less) to 1.0. The ESP32-C3 has no FPU,
// so the filters are integer one-pole crossovers (2 per crossover, 12 dB/oct):
// about 1% of the CPU for both streams.
namespace audio_level {

enum Band { kLow = 0, kMid = 1, kHigh = 2, kBands = 3 };

struct Levels {
    std::atomic<float> band[kBands] = {};
    std::atomic<uint32_t> blocks{0};  // bumps every block, so readers can tell fresh data
};

inline Levels mic;
inline Levels speaker;

class BandMeter {
public:
    explicit BandMeter(int sample_rate) {
        a_low_ = Coefficient(400.0f, sample_rate);
        a_high_ = Coefficient(2000.0f, sample_rate);
    }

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

}  // namespace audio_level

// ES8311 codec that also measures what goes through it, so the screen can follow
// the microphone while listening and the voice while speaking.
class LevelMeterEs8311AudioCodec : public Es8311AudioCodec {
public:
    LevelMeterEs8311AudioCodec(void* i2c_master_handle, i2c_port_t i2c_port, int input_sample_rate,
                               int output_sample_rate, gpio_num_t mclk, gpio_num_t bclk,
                               gpio_num_t ws, gpio_num_t dout, gpio_num_t din, gpio_num_t pa_pin,
                               uint8_t es8311_addr)
        : Es8311AudioCodec(i2c_master_handle, i2c_port, input_sample_rate, output_sample_rate, mclk,
                           bclk, ws, dout, din, pa_pin, es8311_addr),
          mic_meter_(input_sample_rate),
          speaker_meter_(output_sample_rate) {}

    bool InputData(std::vector<int16_t>& data) override {
        bool ok = Es8311AudioCodec::InputData(data);
        if (ok) {
            mic_meter_.Process(data.data(), data.size(), audio_level::mic);
        }
        return ok;
    }

    void OutputData(std::vector<int16_t>& data) override {
        speaker_meter_.Process(data.data(), data.size(), audio_level::speaker);
        Es8311AudioCodec::OutputData(data);
    }

private:
    audio_level::BandMeter mic_meter_;
    audio_level::BandMeter speaker_meter_;
};

#endif  // _TOY_AI_CORE_AUDIO_LEVEL_H_
