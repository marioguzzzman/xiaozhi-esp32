#ifndef _TOY_AI_CORE_VOICE_REPORT_H_
#define _TOY_AI_CORE_VOICE_REPORT_H_

// Voice report: a rolling memory of how the recent conversation sounded, for
// the assistant to read through a device tool. Plain C++ (no ESP-IDF), so the
// desktop test in tools/screenshots runs the same code on synthetic voices.
//
// Each stream (your microphone, the assistant's speech) is cut into 100 ms
// frames. Frames with sound are kept (160 per stream, about 16 s of sound);
// silence is not stored, so pauses show up as gaps in time. Per frame:
//   loudness   RMS in dBFS
//   tone       share of the low / mid / high bands (same crossovers as the waves)
//   pitch      autocorrelation on audio decimated to ~6 kHz, 70-400 Hz, 0 if unvoiced
//   syllables  onsets of a fast loudness envelope over a slow one (10 ms steps)
// Report() groups frames into turns and writes a short text summary.
//
// Cost: about 1% CPU per stream and ~2.8 KB of RAM per stream.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace voice {

class VoiceRecorder {
public:
    struct Frame {
        uint16_t t;       // frame time in 100 ms ticks (wraps; see last_ms_)
        uint16_t pitch;   // Hz, 0 = unvoiced
        int8_t db;        // dBFS
        uint8_t low;      // % of weighted band energy
        uint8_t mid;      // %
        uint8_t onsets;   // syllable onsets in this frame
    };

    static constexpr int kFrames = 160;
    static constexpr int kFrameMs = 100;
    static constexpr int kSilenceDb = -50;

    explicit VoiceRecorder(int sample_rate)
        : rate_(sample_rate),
          decim_(std::max(1, sample_rate / 6000)),
          frame_len_(sample_rate * kFrameMs / 1000),
          sub_len_(sample_rate / 100),
          a_low_(Coefficient(400.0f, sample_rate)),
          a_high_(Coefficient(2000.0f, sample_rate)) {}

    // Audio task. now_ms: a millisecond clock (wrapping is fine).
    void Process(const int16_t* x, int count, uint32_t now_ms) {
        for (int i = 0; i < count; i++) {
            int32_t s = x[i];
            // Bands, same split as BandMeter.
            int32_t v = s << 4;
            lp_low_1_ += Step(v, lp_low_1_, a_low_);
            lp_low_2_ += Step(lp_low_1_, lp_low_2_, a_low_);
            lp_high_1_ += Step(v, lp_high_1_, a_high_);
            lp_high_2_ += Step(lp_high_1_, lp_high_2_, a_high_);
            int32_t low = lp_low_2_, mid = lp_high_2_ - lp_low_2_, high = v - lp_high_2_;
            e_low_ += static_cast<int64_t>(low) * low;
            e_mid_ += static_cast<int64_t>(mid) * mid;
            e_high_ += static_cast<int64_t>(high) * high;
            e_all_ += static_cast<int64_t>(s) * s;
            e_sub_ += static_cast<int64_t>(s) * s;

            // Decimate by plain averaging (enough low-pass for 70-400 Hz).
            dec_acc_ += s;
            if (++dec_n_ == decim_) {
                ring_[ring_pos_++ & kRingMask] = static_cast<int16_t>(dec_acc_ / decim_);
                dec_acc_ = 0;
                dec_n_ = 0;
            }

            if (++sub_n_ == sub_len_) {
                Onset();
            }
            if (++frame_n_ == frame_len_) {
                CommitFrame(now_ms);
            }
        }
    }

    // Any task. Appends this stream's turns, each tagged with `who`.
    struct Turn {
        const char* who;
        uint32_t end_age_ms;
        std::vector<Frame> frames;
    };
    void Turns(const char* who, uint32_t now_ms, std::vector<Turn>& out) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (count_ == 0) {
            return;
        }
        uint32_t since_last = now_ms - last_ms_;
        uint16_t last_t = frames_[(head_ + kFrames - 1) % kFrames].t;
        Turn turn{who, 0, {}};
        uint16_t prev_t = 0;
        for (int i = 0; i < count_; i++) {
            const Frame& f = frames_[(head_ + kFrames - count_ + i) % kFrames];
            if (!turn.frames.empty() && static_cast<uint16_t>(f.t - prev_t) > kTurnGapTicks) {
                turn.end_age_ms = since_last + static_cast<uint16_t>(last_t - prev_t) * kFrameMs;
                out.push_back(std::move(turn));
                turn = Turn{who, 0, {}};
            }
            turn.frames.push_back(f);
            prev_t = f.t;
        }
        turn.end_age_ms = since_last;
        out.push_back(std::move(turn));
    }

    static constexpr int kTurnGapTicks = 15;  // 1.5 s of silence ends a turn

private:
    static constexpr int kRingSize = 512;
    static constexpr int kRingMask = kRingSize - 1;

    const int rate_, decim_, frame_len_, sub_len_;
    const int32_t a_low_, a_high_;
    int32_t lp_low_1_ = 0, lp_low_2_ = 0, lp_high_1_ = 0, lp_high_2_ = 0;
    int64_t e_low_ = 0, e_mid_ = 0, e_high_ = 0, e_all_ = 0, e_sub_ = 0;
    int32_t dec_acc_ = 0;
    int dec_n_ = 0, sub_n_ = 0, frame_n_ = 0;
    int16_t ring_[kRingSize] = {};
    uint32_t ring_pos_ = 0;
    float fast_db_ = -90.0f, slow_db_ = -90.0f;
    bool armed_ = true;
    uint8_t onsets_ = 0;
    static constexpr int kMaxLag = 120;  // 50 Hz at 6 kHz
    float r_[kMaxLag + 1] = {};

    mutable std::mutex mutex_;
    Frame frames_[kFrames] = {};
    int head_ = 0, count_ = 0;
    uint32_t last_ms_ = 0;
    uint16_t last_t_ = 0;

    static int32_t Coefficient(float hz, int rate) {
        return static_cast<int32_t>((1.0f - expf(-2.0f * 3.14159265f * hz / rate)) * 32768.0f);
    }
    static int32_t Step(int32_t in, int32_t state, int32_t a) {
        return static_cast<int32_t>((static_cast<int64_t>(in - state) * a) >> 15);
    }
    static float Db(int64_t energy, int n) {
        float rms = sqrtf(static_cast<float>(energy) / n);
        return rms < 1.0f ? -90.0f : 20.0f * log10f(rms / 32768.0f);
    }

    // 10 ms step: a syllable starts when the fast envelope jumps above the slow one.
    void Onset() {
        fast_db_ = Db(e_sub_, sub_len_);
        e_sub_ = 0;
        sub_n_ = 0;
        float rise = fast_db_ - slow_db_;
        if (armed_ && rise > 6.0f && fast_db_ > kSilenceDb + 5) {
            if (onsets_ < 255) onsets_++;
            armed_ = false;
        } else if (!armed_ && rise < 1.0f) {
            armed_ = true;
        }
        slow_db_ += (fast_db_ - slow_db_) * 0.12f;
    }

    // Autocorrelation pitch over the last 256 decimated samples.
    uint16_t Pitch() {
        const int fs = rate_ / decim_;
        const int n = 256;
        const int min_lag = fs / 400, max_lag = fs / 70;
        if (ring_pos_ < static_cast<uint32_t>(n + max_lag)) {
            return 0;
        }
        const uint32_t start = ring_pos_ - n - max_lag;
        auto at = [&](uint32_t i) { return static_cast<int32_t>(ring_[(start + i) & kRingMask]); };
        int64_t mean = 0;
        for (int i = 0; i < n + max_lag; i++) mean += at(i);
        const int32_t dc = static_cast<int32_t>(mean / (n + max_lag));
        int64_t e0 = 0;
        for (int i = 0; i < n; i++) {
            int32_t a = at(i) - dc;
            e0 += static_cast<int64_t>(a) * a;
        }
        if (e0 == 0) return 0;
        float* r = r_;  // a member: the audio output task has a 2 KB stack
        std::fill(r_, r_ + kMaxLag + 1, 0.0f);
        float best = 0.0f;
        for (int lag = min_lag; lag <= max_lag && lag <= kMaxLag; lag++) {
            int64_t c = 0, el = 0;
            for (int i = 0; i < n; i++) {
                int32_t a = at(i) - dc, b = at(i + lag) - dc;
                c += static_cast<int64_t>(a) * b;
                el += static_cast<int64_t>(b) * b;
            }
            r[lag] = el > 0 ? static_cast<float>(c) / sqrtf(static_cast<float>(e0) * static_cast<float>(el)) : 0.0f;
            best = std::max(best, r[lag]);
        }
        if (best < 0.55f) return 0;  // unvoiced or noisy
        // First peak close to the best one, to avoid picking an octave too low.
        for (int lag = min_lag + 1; lag < max_lag && lag < kMaxLag; lag++) {
            if (r[lag] >= 0.85f * best && r[lag] >= r[lag - 1] && r[lag] >= r[lag + 1]) {
                float d = r[lag - 1] - 2.0f * r[lag] + r[lag + 1];
                float shift = d < 0.0f ? 0.5f * (r[lag - 1] - r[lag + 1]) / d : 0.0f;
                return static_cast<uint16_t>(fs / (lag + shift) + 0.5f);
            }
        }
        return 0;
    }

    void CommitFrame(uint32_t now_ms) {
        float db = Db(e_all_, frame_len_);
        // Same lift as the waves (0 / +6 / +14 dB), so normal speech spreads
        // over all three bands.
        double l = static_cast<double>(e_low_), m = e_mid_ * 3.98, h = e_high_ * 25.1;
        double total = l + m + h;
        Frame f{};
        f.db = static_cast<int8_t>(std::max(-90.0f, db));
        f.low = total > 0 ? static_cast<uint8_t>(100.0 * l / total + 0.5) : 0;
        f.mid = total > 0 ? static_cast<uint8_t>(100.0 * m / total + 0.5) : 0;
        f.onsets = onsets_;
        bool sound = db > kSilenceDb;
        f.pitch = sound ? Pitch() : 0;
        e_low_ = e_mid_ = e_high_ = e_all_ = 0;
        frame_n_ = 0;
        onsets_ = 0;
        if (!sound) {
            return;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        // Frame time in 100 ms ticks; after a long quiet spell start over so the
        // 16-bit ticks never wrap inside the history.
        if (count_ > 0 && now_ms - last_ms_ > 10u * 60u * 1000u) {
            count_ = 0;
        }
        uint32_t ticks = count_ == 0 ? 0 : (now_ms - last_ms_ + kFrameMs / 2) / kFrameMs;
        last_t_ = static_cast<uint16_t>(last_t_ + (ticks == 0 && count_ > 0 ? 1 : ticks));
        last_ms_ = now_ms;
        f.t = last_t_;
        frames_[head_] = f;
        head_ = (head_ + 1) % kFrames;
        count_ = std::min(count_ + 1, kFrames);
    }
};

// Writes the report the assistant reads. `streams` are (recorder, label) pairs.
inline std::string VoiceReport(const std::vector<std::pair<const VoiceRecorder*, const char*>>& streams,
                               uint32_t now_ms, int max_turns = 6) {
    std::vector<VoiceRecorder::Turn> turns;
    for (const auto& s : streams) {
        s.first->Turns(s.second, now_ms, turns);
    }
    // Drop blips shorter than 0.3 s of sound.
    turns.erase(std::remove_if(turns.begin(), turns.end(),
                               [](const VoiceRecorder::Turn& t) { return t.frames.size() < 3; }),
                turns.end());
    std::sort(turns.begin(), turns.end(),
              [](const VoiceRecorder::Turn& a, const VoiceRecorder::Turn& b) {
                  return a.end_age_ms > b.end_age_ms;  // oldest first
              });
    if (static_cast<int>(turns.size()) > max_turns) {
        turns.erase(turns.begin(), turns.end() - max_turns);
    }

    std::string out;
    char line[256];
    if (turns.empty()) {
        return "Voice report: no speech recorded yet.";
    }
    out += "Voice report from the device's raw audio, oldest turn first ('assistant' = you). "
           "The last user turn is usually the current question.\n";

    for (size_t n = 0; n < turns.size(); n++) {
        const auto& t = turns[n];
        const auto& fr = t.frames;
        float sound_s = fr.size() * VoiceRecorder::kFrameMs / 1000.0f;
        float span_s = (static_cast<uint16_t>(fr.back().t - fr.front().t) + 1) * VoiceRecorder::kFrameMs / 1000.0f;
        float start_ago = t.end_age_ms / 1000.0f + span_s;

        // Loudness.
        std::vector<int> dbs;
        for (const auto& f : fr) dbs.push_back(f.db);
        std::sort(dbs.begin(), dbs.end());
        int db_med = dbs[dbs.size() / 2];
        int db_spread = dbs[dbs.size() * 9 / 10] - dbs[dbs.size() / 10];

        // Pitch.
        std::vector<int> pitches;
        for (const auto& f : fr) if (f.pitch) pitches.push_back(f.pitch);
        int voiced_pct = static_cast<int>(100 * pitches.size() / fr.size());

        // Tone and pace.
        float low = 0, mid = 0;
        int onsets = 0;
        for (const auto& f : fr) {
            low += f.low;
            mid += f.mid;
            onsets += f.onsets;
        }
        low /= fr.size();
        mid /= fr.size();
        float high = std::max(0.0f, 100.0f - low - mid);
        float rate = onsets / span_s;

        // Pauses inside the turn.
        int pauses = 0;
        float longest = 0;
        for (size_t i = 1; i < fr.size(); i++) {
            int gap = static_cast<uint16_t>(fr[i].t - fr[i - 1].t) - 1;
            if (gap >= 3) {
                pauses++;
                longest = std::max(longest, gap * VoiceRecorder::kFrameMs / 1000.0f);
            }
        }

        snprintf(line, sizeof(line), "\nTurn %d - %s, started %.0f s ago, %.1f s long (%.1f s of sound)\n",
                 static_cast<int>(n + 1), t.who, start_ago, span_s, sound_s);
        out += line;
        snprintf(line, sizeof(line), "  loudness: median %d dBFS, variation %d dB (%s)\n", db_med, db_spread,
                 db_spread < 6 ? "steady" : (db_spread < 14 ? "some dynamics" : "very dynamic"));
        out += line;
        if (pitches.size() >= 3) {
            std::vector<int> sorted = pitches;
            std::sort(sorted.begin(), sorted.end());
            int med = sorted[sorted.size() / 2];
            int p10 = sorted[sorted.size() / 10], p90 = sorted[sorted.size() * 9 / 10];
            float range_st = 12.0f * log2f(static_cast<float>(p90) / std::max(1, p10));
            size_t third = std::max<size_t>(1, pitches.size() / 3);
            std::vector<int> a(pitches.begin(), pitches.begin() + third);
            std::vector<int> b(pitches.end() - third, pitches.end());
            std::sort(a.begin(), a.end());
            std::sort(b.begin(), b.end());
            float trend = 12.0f * log2f(static_cast<float>(b[b.size() / 2]) / a[a.size() / 2]);
            const char* shape = trend > 1.5f ? "rising" : (trend < -1.5f ? "falling" : "level");
            const char* spread = range_st < 3 ? "monotone" : (range_st < 7 ? "normal melody" : "very expressive");
            snprintf(line, sizeof(line),
                     "  pitch: median %d Hz, range %d-%d Hz (%.1f semitones, %s), overall %s (%+.1f st), voiced %d%%\n",
                     med, p10, p90, range_st, spread, shape, trend, voiced_pct);
        } else {
            snprintf(line, sizeof(line), "  pitch: mostly unvoiced (whisper, hiss or noise), voiced %d%%\n", voiced_pct);
        }
        out += line;
        snprintf(line, sizeof(line), "  tone: low %.0f%% / mid %.0f%% / high %.0f%% (%s)\n", low, mid, high,
                 low > 50 ? "warm, dark" : (high > 35 ? "bright, airy or hissy" : "balanced"));
        out += line;
        snprintf(line, sizeof(line), "  pace: %.1f syllables/s (%s), %d pauses inside the turn%s",
                 rate, rate < 3 ? "slow" : (rate < 5.5f ? "moderate" : "fast"), pauses,
                 pauses ? "" : "\n");
        out += line;
        if (pauses) {
            snprintf(line, sizeof(line), ", longest %.1f s\n", longest);
            out += line;
        }
    }
    out += "\nGuide: speaking pitch is ~85-180 Hz for low voices, ~165-255 Hz for high ones. "
           "Labels are rough thresholds; loudness depends on mic distance.";
    return out;
}

}  // namespace voice

#endif  // _TOY_AI_CORE_VOICE_REPORT_H_
