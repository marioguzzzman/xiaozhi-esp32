#ifndef _TOY_AI_CORE_AUDIO_LEVEL_H_
#define _TOY_AI_CORE_AUDIO_LEVEL_H_

#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#include "codecs/es8311_audio_codec.h"

// Loudness of the last audio block, 0.0 (silence, -60 dBFS or less) to 1.0 (full scale).
// Written by the audio tasks, read by the LVGL task: single floats, no locking needed.
namespace audio_level {
inline std::atomic<float> mic{0.0f};
inline std::atomic<float> speaker{0.0f};

inline float BlockLevel(const int16_t* samples, int count) {
    if (samples == nullptr || count <= 0) {
        return 0.0f;
    }
    // Every 4th sample is plenty for a meter and keeps the audio path cheap.
    int64_t sum = 0;
    int n = 0;
    for (int i = 0; i < count; i += 4) {
        int32_t s = samples[i];
        sum += s * s;
        n++;
    }
    float rms = sqrtf(static_cast<float>(sum) / n);
    if (rms < 1.0f) {
        return 0.0f;
    }
    float db = 20.0f * log10f(rms / 32768.0f);  // -90 .. 0
    float level = (db + 60.0f) / 60.0f;
    return level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
}
}  // namespace audio_level

// ES8311 codec that also measures what goes through it, so the screen can follow
// the microphone while listening and the voice while speaking.
class LevelMeterEs8311AudioCodec : public Es8311AudioCodec {
public:
    using Es8311AudioCodec::Es8311AudioCodec;

    bool InputData(std::vector<int16_t>& data) override {
        bool ok = Es8311AudioCodec::InputData(data);
        if (ok) {
            audio_level::mic.store(audio_level::BlockLevel(data.data(), data.size()),
                                   std::memory_order_relaxed);
        }
        return ok;
    }

    void OutputData(std::vector<int16_t>& data) override {
        audio_level::speaker.store(audio_level::BlockLevel(data.data(), data.size()),
                                   std::memory_order_relaxed);
        Es8311AudioCodec::OutputData(data);
    }
};

#endif  // _TOY_AI_CORE_AUDIO_LEVEL_H_
