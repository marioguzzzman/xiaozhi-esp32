// Desktop check of the voice report: feeds synthetic voices with known pitch,
// pace and pauses through voice_report.h, in the same block sizes the codec
// uses, and prints the report the assistant would read. `make report-test`.

#include <cstdio>

#include "../../voice_report.h"
#include "synthetic_voice.h"

int main() {
    const int rate = 24000;
    voice::VoiceRecorder mic(rate), speaker(rate);
    uint32_t now = 100000;
    auto feed = [&](voice::VoiceRecorder& rec, const std::vector<int16_t>& audio, int block) {
        for (size_t i = 0; i + block <= audio.size(); i += block) {
            rec.Process(audio.data() + i, block, now);
            now += block * 1000 / rate;
        }
    };
    auto silence = [&](int ms) { now += ms; };

    // User: four syllables, pitch rising 125 -> 190 Hz, "s" hiss, a 0.4 s pause.
    std::vector<Syllable> you = {{0.10f, 0.32f, 125, 135, 550, 1800, 1.0f},
                                 {0.36f, 0.58f, 135, 145, 300, 2300, 0.9f},
                                 {1.00f, 1.25f, 150, 170, 700, 1200, 1.0f},
                                 {1.30f, 1.60f, 170, 190, 450, 2000, 0.8f}};
    std::vector<Hiss> you_hiss = {{0.62f, 0.72f, 4000, 7000, 0.9f}};
    feed(mic, Synthesize(1.8f, you, you_hiss, rate), 480);  // 20 ms mic blocks

    silence(900);

    // Assistant: six syllables, higher voice falling 230 -> 170 Hz, quicker.
    std::vector<Syllable> bot;
    for (int k = 0; k < 6; k++) {
        float t0 = 0.05f + k * 0.2f;
        float f = 230.0f - k * 10.0f;
        bot.push_back({t0, t0 + 0.16f, f, f - 8, 600, 1100, 1.0f});
    }
    feed(speaker, Synthesize(1.4f, bot, {}, rate), 1440);  // 60 ms Opus frames

    silence(2000);
    std::string report = voice::VoiceReport({{&mic, "user"}, {&speaker, "assistant"}}, now);
    printf("%s\n\n(%zu characters)\n", report.c_str(), report.size());
    return 0;
}
