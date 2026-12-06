// Re-renders version 1 of the Toy-AI-Core 1.54 animations (commit 451ef96,
// 2026-12-06) for the archive. Version 1 was never photographed by the
// screenshot tool, so this file carries a frozen copy of its drawing code
// (from wave_lcd_display.cc at that commit) and its screen: the stock
// status and subtitle bars, tinted deep blue, with the animation in the
// middle 5/8 of the screen.
//
// Nothing here is used by the firmware. Build and run: `make archive` in
// this folder. The PNGs land in ../../archive/v1-*.png.

#include <lvgl.h>
#include <zlib.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "material_symbols.h"

LV_FONT_DECLARE(font_noto_sans_basic_16_4);
LV_FONT_DECLARE(font_material_symbols_16_4);

namespace {

constexpr int kW = 240;
constexpr int kH = 240;
constexpr int kScale = 2;
constexpr float kPi = 3.14159265f;

uint16_t g_frame[kW * kH];
uint16_t g_draw_buf[kW * kH];

// lospec.com/palette-list/5yan
const lv_color_t kInk = lv_color_hex(0x050505);
const lv_color_t kDeep = lv_color_hex(0x050555);
const lv_color_t kTeal = lv_color_hex(0x055555);
const lv_color_t kWater = lv_color_hex(0x55a5a5);
const lv_color_t kFoam = lv_color_hex(0xa5f5f5);

// --- Version 1 state and drawing, copied from 451ef96 ---
enum class Mode { kListening, kSpeaking, kIdle };
constexpr int kBars = 17;
constexpr int kHistory = (kBars + 1) / 2;

struct V1 {
    Mode mode = Mode::kIdle;
    float spk_env = 0.0f;
    float phase = 0.0f;
    float history[kHistory] = {};
    uint32_t idle_ms = 0;  // time since the idle loop started
} g_v1;

float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

void Line(lv_layer_t* layer, int x1, int y1, int x2, int y2, lv_color_t color, int width,
          lv_opa_t opa = LV_OPA_COVER) {
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = color;
    dsc.width = width;
    dsc.opa = opa;
    dsc.round_start = 1;
    dsc.round_end = 1;
    dsc.p1.x = x1;
    dsc.p1.y = y1;
    dsc.p2.x = x2;
    dsc.p2.y = y2;
    lv_draw_line(layer, &dsc);
}

void Rect(lv_layer_t* layer, int x1, int y1, int x2, int y2, int radius, lv_color_t color,
          lv_opa_t opa = LV_OPA_COVER) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    dsc.bg_opa = opa;
    dsc.radius = radius;
    dsc.border_width = 0;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &dsc, &a);
}

void Circle(lv_layer_t* layer, int cx, int cy, int r, lv_color_t color,
            lv_opa_t opa = LV_OPA_COVER) {
    if (r <= 0) {
        return;
    }
    Rect(layer, cx - r, cy - r, cx + r, cy + r, LV_RADIUS_CIRCLE, color, opa);
}

void Ellipse(lv_layer_t* layer, int cx, int cy, int rx, int ry, lv_color_t color, int width,
             lv_opa_t opa) {
    constexpr int kSegments = 32;
    int px = cx + rx;
    int py = cy;
    for (int i = 1; i <= kSegments; i++) {
        float a = 2.0f * kPi * i / kSegments;
        int x = cx + static_cast<int>(rx * cosf(a));
        int y = cy + static_cast<int>(ry * sinf(a));
        Line(layer, px, py, x, y, color, width, opa);
        px = x;
        py = y;
    }
}

void DrawListening(lv_layer_t* layer, const lv_area_t& area) {
    const int w = lv_area_get_width(&area);
    const int h = lv_area_get_height(&area);
    const int cy = area.y1 + h / 2;
    const int pitch = w / kBars;
    const int bar_w = pitch * 3 / 5;
    const int x0 = area.x1 + (w - pitch * kBars) / 2 + (pitch - bar_w) / 2;
    const int max_half = h * 2 / 5;
    const int center = kBars / 2;

    Line(layer, area.x1 + 8, cy, area.x2 - 8, cy, kDeep, 2);

    for (int i = 0; i < kBars; i++) {
        int d = i > center ? i - center : center - i;
        float v = g_v1.history[d];
        float wobble = 0.5f + 0.5f * sinf(g_v1.phase * 1.7f + i * 0.9f);
        float level = Clamp01(v * (0.85f + 0.3f * wobble));
        int half = 3 + static_cast<int>(level * max_half) + static_cast<int>(wobble * 2);
        int x = x0 + i * pitch;
        lv_color_t body = lv_color_mix(kFoam, kTeal, static_cast<uint8_t>(level * 255));
        Rect(layer, x, cy - half, x + bar_w - 1, cy + half, bar_w / 2, body);
        if (level > 0.55f) {
            Rect(layer, x, cy - half, x + bar_w - 1, cy - half + bar_w - 1, bar_w / 2, kFoam);
            Rect(layer, x, cy + half - bar_w + 1, x + bar_w - 1, cy + half, bar_w / 2, kFoam);
        }
    }
}

void DrawSpeaking(lv_layer_t* layer, const lv_area_t& area) {
    const int w = lv_area_get_width(&area);
    const int h = lv_area_get_height(&area);
    const int cy = area.y1 + h / 2;
    const int step = 8;
    const float amp_max = h * 0.42f;

    struct WaveStyle {
        float cycles;
        float speed;
        float scale;
        lv_color_t color;
        int width;
    };
    const WaveStyle waves[] = {
        {1.3f, 0.8f, 1.00f, kTeal, 4},
        {2.1f, -1.1f, 0.75f, kWater, 3},
        {1.7f, 1.5f, 0.55f, kFoam, 2},
    };

    for (const auto& wave : waves) {
        float amp = 2.0f + g_v1.spk_env * amp_max * wave.scale;
        int px = area.x1;
        int py = cy;
        for (int x = step; x <= w; x += step) {
            float t = static_cast<float>(x) / w;
            float taper = sinf(kPi * t);
            taper *= taper;
            float y = sinf(2.0f * kPi * wave.cycles * t + g_v1.phase * wave.speed) * amp * taper;
            int nx = area.x1 + x;
            int ny = cy + static_cast<int>(y);
            Line(layer, px, py, nx, ny, wave.color, wave.width);
            px = nx;
            py = ny;
        }
    }
}

void DrawIdle(lv_layer_t* layer, const lv_area_t& area) {
    constexpr uint32_t kForm = 700;
    constexpr uint32_t kFall = 600;
    constexpr uint32_t kRipple = 2300;
    constexpr uint32_t kCycle = kForm + kFall + kRipple;

    const int w = lv_area_get_width(&area);
    const int h = lv_area_get_height(&area);
    const int cx = area.x1 + w / 2;
    const int top = area.y1 + 14;
    const int surface = area.y1 + h * 3 / 4;
    const int drop_r = 8;

    uint32_t t = g_v1.idle_ms % kCycle;

    Line(layer, area.x1 + 20, surface, area.x2 - 20, surface, kDeep, 2);

    auto draw_drop = [&](int y, int r) {
        lv_draw_triangle_dsc_t tri;
        lv_draw_triangle_dsc_init(&tri);
        tri.color = kWater;
        tri.opa = LV_OPA_COVER;
        tri.p[0].x = cx;
        tri.p[0].y = y - r * 5 / 2;
        tri.p[1].x = cx - r + 1;
        tri.p[1].y = y - r / 3;
        tri.p[2].x = cx + r - 1;
        tri.p[2].y = y - r / 3;
        lv_draw_triangle(layer, &tri);
        Circle(layer, cx, y, r, kWater);
        Circle(layer, cx - r / 3, y - r / 3, r > 4 ? 2 : 1, kFoam);
    };

    if (t < kForm) {
        float k = static_cast<float>(t) / kForm;
        int r = 2 + static_cast<int>(k * (drop_r - 2));
        draw_drop(top + r, r);
        return;
    }
    if (t < kForm + kFall) {
        float k = static_cast<float>(t - kForm) / kFall;
        int y = top + drop_r + static_cast<int>(k * k * (surface - top - 2 * drop_r));
        draw_drop(y, drop_r);
        return;
    }

    uint32_t age = t - kForm - kFall;
    if (age < 450) {
        float k = static_cast<float>(age) / 450.0f;
        int dx = static_cast<int>(k * 26);
        int dy = static_cast<int>(28 * 4 * k * (1.0f - k));
        lv_opa_t opa = static_cast<lv_opa_t>((1.0f - k) * 255);
        Circle(layer, cx - dx, surface - dy, 3, kFoam, opa);
        Circle(layer, cx + dx, surface - dy, 3, kFoam, opa);
        Circle(layer, cx, surface - static_cast<int>(18 * 4 * k * (1.0f - k)), 2, kWater, opa);
    }
    const lv_color_t ring_colors[] = {kFoam, kWater, kTeal};
    for (int i = 0; i < 3; i++) {
        int delay = i * 280;
        if (static_cast<int>(age) < delay) {
            continue;
        }
        float k = static_cast<float>(age - delay) / (kRipple - delay);
        if (k >= 1.0f) {
            continue;
        }
        int rx = 6 + static_cast<int>(k * (w / 2 - 14));
        int ry = 2 + rx / 4;
        lv_opa_t opa = static_cast<lv_opa_t>((1.0f - k) * (1.0f - k) * 255);
        Ellipse(layer, cx, surface, rx, ry, ring_colors[i], 2, opa);
    }
}

void DrawCb(lv_event_t* e) {
    lv_obj_t* obj = static_cast<lv_obj_t*>(lv_event_get_target(e));
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    lv_layer_t* layer = lv_event_get_layer(e);
    switch (g_v1.mode) {
        case Mode::kListening:
            DrawListening(layer, area);
            break;
        case Mode::kSpeaking:
            DrawSpeaking(layer, area);
            break;
        case Mode::kIdle:
            DrawIdle(layer, area);
            break;
    }
}

// --- Screen: the stock emoji layout with version 1's blue-tinted bars ---
struct Screen {
    lv_obj_t* status = nullptr;
    lv_obj_t* bottom = nullptr;
    lv_obj_t* chat = nullptr;
};

Screen BuildScreen() {
    Screen s;
    const lv_font_t* text_font = &font_noto_sans_basic_16_4;
    const int spacing = 2;

    lv_obj_t* screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, kInk, 0);
    lv_obj_set_style_text_color(screen, kFoam, 0);
    lv_obj_set_style_text_font(screen, text_font, 0);

    lv_obj_t* wave = lv_obj_create(screen);
    lv_obj_remove_style_all(wave);
    lv_obj_set_size(wave, kW, kH * 5 / 8);
    lv_obj_align(wave, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_event_cb(wave, DrawCb, LV_EVENT_DRAW_MAIN, nullptr);

    lv_obj_t* top = lv_obj_create(screen);
    lv_obj_remove_style_all(top);
    lv_obj_set_size(top, kW, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(top, kDeep, 0);
    lv_obj_set_style_bg_opa(top, LV_OPA_50, 0);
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
    lv_obj_set_style_bg_color(s.bottom, kDeep, 0);
    lv_obj_set_style_bg_opa(s.bottom, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(s.bottom, spacing * 4, 0);
    lv_obj_align(s.bottom, LV_ALIGN_BOTTOM_MID, 0, 0);
    s.chat = lv_label_create(s.bottom);
    lv_obj_set_width(s.chat, kW - spacing * 8);
    lv_label_set_long_mode(s.chat, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_align(s.chat, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s.chat, LV_ALIGN_CENTER, 0, 0);
    return s;
}

void Flush(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
    const uint16_t* src = reinterpret_cast<const uint16_t*>(px_map);
    int w = lv_area_get_width(area);
    for (int y = area->y1; y <= area->y2; y++) {
        memcpy(&g_frame[y * kW + area->x1], src, w * sizeof(uint16_t));
        src += w;
    }
    lv_display_flush_ready(disp);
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
    Put32(buf, crc32(0, buf.data() + 4, buf.size() - 4));
    fwrite(buf.data(), 1, buf.size(), f);
}

bool WritePng(const std::string& path) {
    const int w = kW * kScale;
    const int h = kH * kScale;
    std::vector<uint8_t> raw;
    raw.reserve((w * 3 + 1) * h);
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        for (int x = 0; x < w; x++) {
            uint16_t p = g_frame[(y / kScale) * kW + (x / kScale)];
            uint8_t r = (p >> 11) & 0x1F, g = (p >> 5) & 0x3F, b = p & 0x1F;
            raw.push_back((r << 3) | (r >> 2));
            raw.push_back((g << 2) | (g >> 4));
            raw.push_back((b << 3) | (b >> 2));
        }
    }
    uLongf zlen = compressBound(raw.size());
    std::vector<uint8_t> z(zlen);
    if (compress2(z.data(), &zlen, raw.data(), raw.size(), 9) != Z_OK) {
        return false;
    }
    z.resize(zlen);
    FILE* f = fopen(path.c_str(), "wb");
    if (f == nullptr) {
        return false;
    }
    const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    fwrite(sig, 1, 8, f);
    std::vector<uint8_t> ihdr;
    Put32(ihdr, w);
    Put32(ihdr, h);
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
    Chunk(f, "IHDR", ihdr);
    Chunk(f, "IDAT", z);
    Chunk(f, "IEND", {});
    fclose(f);
    return true;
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

    // Listening: a word spoken a moment ago, its loudness travelling outward.
    g_v1 = {};
    g_v1.mode = Mode::kListening;
    const float word[kHistory] = {0.70f, 0.85f, 0.62f, 0.78f, 0.48f, 0.32f, 0.18f, 0.08f, 0.04f};
    memcpy(g_v1.history, word, sizeof(word));
    g_v1.phase = 3.0f;
    Render(s, "Listening...", "Tell me a story about the sea", out + "/v1-listening.png");

    // Speaking: three sine waves at about two-thirds volume.
    g_v1 = {};
    g_v1.mode = Mode::kSpeaking;
    g_v1.spk_env = 0.65f;
    g_v1.phase = 5.2f;
    Render(s, "Speaking...", "Once upon a time, a wave...", out + "/v1-speaking.png");

    // Idle: the drop halfway down, then the splash and rings after it lands.
    g_v1 = {};
    g_v1.mode = Mode::kIdle;
    g_v1.idle_ms = 700 + 420;
    Render(s, "20:15", "", out + "/v1-idle-drop.png");
    g_v1.idle_ms = 700 + 600 + 330;
    Render(s, "20:15", "", out + "/v1-idle-splash.png");

    return 0;
}
