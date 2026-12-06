// Renders the listening, speaking and idle screens of the Toy-AI-Core 1.54
// board to PNG on a desktop computer. It runs the same LVGL version and the
// same wave_renderer.cc as the firmware, with the firmware's fonts and a
// copy of its screen layout (status text on top, subtitle at the bottom).
//
// Build and run: see the Makefile next to this file.

#include <lvgl.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../voice_analysis.h"
#include "../../wave_renderer.h"
#include "material_symbols.h"

LV_FONT_DECLARE(font_noto_sans_basic_16_4);
LV_FONT_DECLARE(font_material_symbols_16_4);

namespace {

constexpr int kW = 240;
constexpr int kH = 240;
constexpr int kScale = 2;  // PNGs are written at 2x, pixel for pixel

uint16_t g_frame[kW * kH];
uint16_t g_draw_buf[kW * kH];
wave::State g_state;

void Flush(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
    const uint16_t* src = reinterpret_cast<const uint16_t*>(px_map);
    int w = lv_area_get_width(area);
    for (int y = area->y1; y <= area->y2; y++) {
        memcpy(&g_frame[y * kW + area->x1], src, w * sizeof(uint16_t));
        src += w;
    }
    lv_display_flush_ready(disp);
}

void DrawWave(lv_event_t* e) {
    lv_obj_t* obj = static_cast<lv_obj_t*>(lv_event_get_target(e));
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    wave::Draw(lv_event_get_layer(e), area, g_state);
}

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

float Formants(float f, float f1, float f2) {
    float a = 1.0f / (1.0f + ((f - f1) / 160.0f) * ((f - f1) / 160.0f));
    float b = 0.6f / (1.0f + ((f - f2) / 220.0f) * ((f - f2) / 220.0f));
    return a + b + 0.01f;
}

std::vector<int16_t> Synthesize(float seconds, const std::vector<Syllable>& syl,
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

void FillSpectrogram(wave::Spectrogram& spec) {
    const int rate = 24000;
    const int column = rate * 80 / 1000;  // the firmware adds a column every 80 ms
    // You (mic): "tell me a story", rising pitch, a hissy "s" and "t".
    std::vector<Syllable> you = {{0.10f, 0.45f, 125, 140, 550, 1800, 1.0f},
                                 {0.50f, 0.80f, 140, 150, 300, 2300, 0.9f},
                                 {1.05f, 1.45f, 135, 175, 700, 1200, 1.0f},
                                 {1.55f, 1.95f, 170, 190, 450, 2000, 0.8f}};
    std::vector<Hiss> you_hiss = {{0.92f, 1.04f, 4000, 7000, 0.9f}, {1.46f, 1.54f, 2500, 6000, 0.6f}};
    // The machine (speaker): "once upon a time", higher and falling pitch, "sh".
    std::vector<Syllable> bot = {{0.05f, 0.40f, 215, 205, 500, 900, 1.0f},
                                 {0.45f, 0.75f, 205, 195, 650, 1100, 0.9f},
                                 {0.95f, 1.35f, 200, 175, 700, 1250, 1.0f},
                                 {1.40f, 1.85f, 180, 160, 400, 2200, 0.8f}};
    std::vector<Hiss> bot_hiss = {{0.78f, 0.93f, 2500, 5000, 0.8f}};

    voice::Levels levels;
    voice::SpectrumAnalyzer mic(rate), speaker(rate);
    auto feed = [&](const std::vector<int16_t>& audio, voice::SpectrumAnalyzer& an,
                    wave::Source who) {
        for (size_t i = 0; i + column <= audio.size(); i += column) {
            an.Process(audio.data() + i, column, levels);
            uint8_t rows[wave::kSpecRows];
            for (int r = 0; r < wave::kSpecRows; r++) {
                rows[r] = levels.spectrum[r].exchange(0);
            }
            bool any = false;
            for (uint8_t v : rows) any |= v > 40;
            wave::PushColumn(spec, rows, any ? who : wave::Source::kNone);
        }
    };
    feed(Synthesize(2.0f, you, you_hiss, rate), mic, wave::Source::kMic);
    std::vector<int16_t> gap(rate * 3 / 10, 0);
    feed(gap, mic, wave::Source::kNone);
    feed(Synthesize(2.0f, bot, bot_hiss, rate), speaker, wave::Source::kSpeaker);
}

// --- Minimal PNG writer (stored deflate blocks, no dependencies) ---
uint32_t Crc32(const uint8_t* data, size_t len, uint32_t crc = 0) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t n = 0; n < 256; n++) {
            uint32_t c = n;
            for (int k = 0; k < 8; k++) {
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }
            table[n] = c;
        }
        init = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return ~crc;
}

void Put32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back(x >> 24);
    v.push_back(x >> 16);
    v.push_back(x >> 8);
    v.push_back(x);
}

void Chunk(FILE* f, const char* type, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> buf;
    Put32(buf, data.size());
    buf.insert(buf.end(), type, type + 4);
    buf.insert(buf.end(), data.begin(), data.end());
    uint32_t crc = Crc32(buf.data() + 4, buf.size() - 4);
    Put32(buf, crc);
    fwrite(buf.data(), 1, buf.size(), f);
}

bool WritePng(const std::string& path) {
    const int w = kW * kScale;
    const int h = kH * kScale;
    std::vector<uint8_t> raw;
    raw.reserve((w * 3 + 1) * h);
    for (int y = 0; y < h; y++) {
        raw.push_back(0);  // filter: none
        for (int x = 0; x < w; x++) {
            uint16_t p = g_frame[(y / kScale) * kW + (x / kScale)];
            uint8_t r = (p >> 11) & 0x1F, g = (p >> 5) & 0x3F, b = p & 0x1F;
            raw.push_back((r << 3) | (r >> 2));
            raw.push_back((g << 2) | (g >> 4));
            raw.push_back((b << 3) | (b >> 2));
        }
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    for (size_t pos = 0; pos < raw.size();) {
        size_t n = raw.size() - pos;
        if (n > 65535) n = 65535;
        bool last = pos + n == raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(n & 0xFF);
        z.push_back(n >> 8);
        z.push_back(~n & 0xFF);
        z.push_back((~n >> 8) & 0xFF);
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    }
    Put32(z, (b << 16) | a);

    FILE* f = fopen(path.c_str(), "wb");
    if (f == nullptr) {
        return false;
    }
    const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    fwrite(sig, 1, 8, f);
    std::vector<uint8_t> ihdr;
    Put32(ihdr, w);
    Put32(ihdr, h);
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});  // 8-bit RGB
    Chunk(f, "IHDR", ihdr);
    Chunk(f, "IDAT", z);
    Chunk(f, "IEND", {});
    fclose(f);
    return true;
}

// --- Copy of the firmware's emoji-style layout with the WaveLcdDisplay palette ---
struct Screen {
    lv_obj_t* wave = nullptr;
    lv_obj_t* status = nullptr;
    lv_obj_t* bottom = nullptr;
    lv_obj_t* chat = nullptr;
};

Screen BuildScreen() {
    Screen s;
    const lv_font_t* text_font = &font_noto_sans_basic_16_4;
    const int spacing = 2;  // LvglTheme::spacing_

    lv_obj_t* screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, wave::Ink(), 0);
    lv_obj_set_style_text_color(screen, wave::Foam(), 0);
    lv_obj_set_style_text_font(screen, text_font, 0);

    s.wave = lv_obj_create(screen);
    lv_obj_remove_style_all(s.wave);
    lv_obj_set_size(s.wave, kW, kH);
    lv_obj_center(s.wave);
    lv_obj_add_event_cb(s.wave, DrawWave, LV_EVENT_DRAW_MAIN, nullptr);

    lv_obj_t* top = lv_obj_create(screen);
    lv_obj_remove_style_all(top);
    lv_obj_set_size(top, kW, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(top, spacing * 2, 0);
    lv_obj_set_style_pad_hor(top, spacing * 4, 0);
    lv_obj_align(top, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_t* network = lv_label_create(top);
    lv_obj_set_style_text_font(network, &font_material_symbols_16_4, 0);
    lv_label_set_text(network, MATERIAL_SYMBOLS_WIFI);

    lv_obj_t* status_bar = lv_obj_create(screen);
    lv_obj_remove_style_all(status_bar);
    lv_obj_set_size(status_bar, kW, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(status_bar, spacing * 2, 0);
    lv_obj_align(status_bar, LV_ALIGN_TOP_MID, 0, 0);
    s.status = lv_label_create(status_bar);
    lv_obj_set_width(s.status, kW * 3 / 4);
    lv_obj_set_style_text_align(s.status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s.status, LV_ALIGN_CENTER, 0, 0);

    s.bottom = lv_obj_create(screen);
    lv_obj_remove_style_all(s.bottom);
    lv_obj_set_size(s.bottom, kW, text_font->line_height + spacing * 8);
    lv_obj_set_style_pad_hor(s.bottom, spacing * 4, 0);
    lv_obj_align(s.bottom, LV_ALIGN_BOTTOM_MID, 0, 0);
    s.chat = lv_label_create(s.bottom);
    lv_obj_set_width(s.chat, kW - spacing * 8);
    lv_label_set_long_mode(s.chat, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_align(s.chat, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s.chat, LV_ALIGN_CENTER, 0, 0);
    return s;
}

void Render(Screen& s, const char* status, const char* chat, const std::string& path) {
    lv_label_set_text(s.status, status);
    lv_label_set_text(s.chat, chat);
    if (chat[0] == '\0') {
        lv_obj_add_flag(s.bottom, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(s.bottom, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(nullptr);
    if (WritePng(path)) {
        printf("wrote %s\n", path.c_str());
    } else {
        fprintf(stderr, "cannot write %s\n", path.c_str());
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : ".";

    lv_init();
    lv_display_t* disp = lv_display_create(kW, kH);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp, g_draw_buf, nullptr, sizeof(g_draw_buf),
                           LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(disp, Flush);

    Screen s = BuildScreen();

    // Listening: your voice, a vowel with some consonant hiss (strong low and mid).
    g_state = {};
    g_state.mode = wave::Mode::kListening;
    g_state.bands[0] = 0.80f;
    g_state.bands[1] = 0.62f;
    g_state.bands[2] = 0.35f;
    g_state.phase = 3.0f;
    wave::Update(g_state, kH);
    Render(s, "Listening...", "Tell me a story about the sea", out + "/listening.png");

    // Speaking: the machine's voice mid-sentence, on an "s" (more high band).
    g_state = {};
    g_state.mode = wave::Mode::kSpeaking;
    g_state.bands[0] = 0.55f;
    g_state.bands[1] = 0.70f;
    g_state.bands[2] = 0.60f;
    g_state.phase = 5.2f;
    wave::Update(g_state, kH);
    Render(s, "Speaking...", "Once upon a time, a wave...", out + "/speaking.png");

    // Spectrogram mode: your question, a short gap, then the machine answering.
    g_state = {};
    g_state.mode = wave::Mode::kSpeaking;
    g_state.visual = wave::Visual::kSpectrogram;
    FillSpectrogram(g_state.spec);
    Render(s, "Speaking...", "Once upon a time, a wave...", out + "/spectrogram.png");

    // Idle: ripples a few seconds in, clock in the status bar, no subtitle.
    g_state = {};
    g_state.mode = wave::Mode::kIdle;
    g_state.time_ms = 4350;
    Render(s, "20:15", "", out + "/idle.png");

    return 0;
}
