#ifndef _TOY_AI_CORE_AUDIO_LEVEL_H_
#define _TOY_AI_CORE_AUDIO_LEVEL_H_

#include <atomic>
#include <vector>

#include "codecs/es8311_audio_codec.h"
#include "voice_analysis.h"

// What the microphone hears and what the speaker plays, measured block by
// block for the screen (see voice_analysis.h for the analysis itself).
namespace audio_level {
inline voice::Levels mic;
inline voice::Levels speaker;
// Set by the display while the spectrogram is shown; the FFT only runs then.
inline std::atomic<bool> spectrum_enabled{false};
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
          mic_bands_(input_sample_rate),
          speaker_bands_(output_sample_rate),
          mic_spectrum_(input_sample_rate),
          speaker_spectrum_(output_sample_rate) {}

    bool InputData(std::vector<int16_t>& data) override {
        bool ok = Es8311AudioCodec::InputData(data);
        if (ok) {
            Measure(data, mic_bands_, mic_spectrum_, audio_level::mic);
        }
        return ok;
    }

    void OutputData(std::vector<int16_t>& data) override {
        Measure(data, speaker_bands_, speaker_spectrum_, audio_level::speaker);
        Es8311AudioCodec::OutputData(data);
    }

private:
    voice::BandMeter mic_bands_;
    voice::BandMeter speaker_bands_;
    voice::SpectrumAnalyzer mic_spectrum_;
    voice::SpectrumAnalyzer speaker_spectrum_;

    static void Measure(const std::vector<int16_t>& data, voice::BandMeter& bands,
                        voice::SpectrumAnalyzer& spectrum, voice::Levels& out) {
        if (audio_level::spectrum_enabled.load(std::memory_order_relaxed)) {
            spectrum.Process(data.data(), data.size(), out);
        }
        bands.Process(data.data(), data.size(), out);  // also bumps out.blocks
    }
};

#endif  // _TOY_AI_CORE_AUDIO_LEVEL_H_
