#ifndef TOY_SYNTHETIC_VOICE_H_
#define TOY_SYNTHETIC_VOICE_H_

// Synthetic speech for the desktop tools (screenshots, voice report test).

#include <cmath>
#include <cstdint>
#include <vector>

// --- Synthetic voices for the spectrogram picture ---
// Harmonics of a gliding pitch shaped by two vowel formants, syllable
// envelopes, and noise bursts for consonants. Fed through the firmware's
// SpectrumAnalyzer exactly as the codec would feed it.
struct Syllable {
    float t0, t1;        // seconds
    float f0a, f0b;      // pitch glide, Hz
    float f1, f2;        // vowel formants, Hz
    float gain;
};
struct Hiss {
    float t0, t1;
    float lo, hi;        // noise band, Hz
    float gain;
};

inline float Formants(float f, float f1, float f2) {
    float a = 1.0f / (1.0f + ((f - f1) / 160.0f) * ((f - f1) / 160.0f));
    float b = 0.6f / (1.0f + ((f - f2) / 220.0f) * ((f - f2) / 220.0f));
    return a + b + 0.01f;
}

inline std::vector<int16_t> Synthesize(float seconds, const std::vector<Syllable>& syl,
                                const std::vector<Hiss>& hiss, int rate) {
    std::vector<int16_t> out(static_cast<size_t>(seconds * rate));
    const float pi = 3.14159265f;
    uint32_t lcg = 12345;
    float phase = 0.0f;
    float bp1 = 0, bp2 = 0;  // crude band-pass state for hiss
    for (size_t i = 0; i < out.size(); i++) {
        float t = static_cast<float>(i) / rate;
        float v = 0.0f;
        for (const auto& s : syl) {
            if (t < s.t0 || t > s.t1) continue;
            float k = (t - s.t0) / (s.t1 - s.t0);
            float env = sinf(pi * k);
            float f0 = s.f0a + (s.f0b - s.f0a) * k;
            phase += 2.0f * pi * f0 / rate;
            for (int h = 1; h * f0 < 7000.0f; h++) {
                v += s.gain * env * Formants(h * f0, s.f1, s.f2) * sinf(h * phase) / powf(static_cast<float>(h), 1.3f);  // ~-8 dB/octave like speech
            }
        }
        for (const auto& h : hiss) {
            if (t < h.t0 || t > h.t1) continue;
            lcg = lcg * 1664525u + 1013904223u;
            float n = static_cast<float>(static_cast<int32_t>(lcg)) / 2147483648.0f;
            // one-pole high-pass then low-pass to keep roughly lo..hi
            float a_hi = 1.0f - expf(-2.0f * pi * h.hi / rate);
            float a_lo = 1.0f - expf(-2.0f * pi * h.lo / rate);
            bp1 += (n - bp1) * a_hi;
            bp2 += (bp1 - bp2) * a_lo;
            float k = (t - h.t0) / (h.t1 - h.t0);
            v += h.gain * sinf(pi * k) * (bp1 - bp2);
        }
        float x = v * 5000.0f;
        out[i] = static_cast<int16_t>(x > 32767 ? 32767 : (x < -32768 ? -32768 : x));
    }
    return out;
}

#endif  // TOY_SYNTHETIC_VOICE_H_
