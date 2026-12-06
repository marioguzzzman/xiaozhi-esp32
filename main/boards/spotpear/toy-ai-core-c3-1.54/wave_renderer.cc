#include "wave_renderer.h"

#include <cmath>

namespace wave {
namespace {

constexpr float kPi = 3.14159265f;

float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

void Line(lv_layer_t* layer, int x1, int y1, int x2, int y2, lv_color_t color, int width) {
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = color;
    dsc.width = width;
    dsc.opa = LV_OPA_COVER;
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

void Ring(lv_layer_t* layer, int cx, int cy, int r, int width, lv_color_t color, lv_opa_t opa) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_opa = LV_OPA_TRANSP;
    dsc.radius = LV_RADIUS_CIRCLE;
    dsc.border_width = width;
    dsc.border_color = color;
    dsc.border_opa = opa;
    lv_area_t a = {cx - r, cy - r, cx + r, cy + r};
    lv_draw_rect(layer, &dsc, &a);
}

// The listening and speaking animations use the middle 5/8 of the screen.
lv_area_t Band(const lv_area_t& area) {
    int h = lv_area_get_height(&area);
    int band = h * 5 / 8;
    lv_area_t b = area;
    b.y1 = area.y1 + (h - band) / 2;
    b.y2 = b.y1 + band - 1;
    return b;
}

// Mirrored bars: the newest mic level sits in the middle and older levels
// travel outward, so a spoken word ripples across the screen.
void DrawListening(lv_layer_t* layer, const lv_area_t& area, const State& s) {
    const int w = lv_area_get_width(&area);
    const int h = lv_area_get_height(&area);
    const int cy = area.y1 + h / 2;
    const int pitch = w / kBars;
    const int bar_w = pitch * 3 / 5;
    const int x0 = area.x1 + (w - pitch * kBars) / 2 + (pitch - bar_w) / 2;
    const int max_half = h * 2 / 5;
    const int center = kBars / 2;

    Line(layer, area.x1 + 8, cy, area.x2 - 8, cy, Deep(), 2);

    for (int i = 0; i < kBars; i++) {
        int d = i > center ? i - center : center - i;
        float v = s.history[d];
        // A little breathing so silence is never a dead flat line.
        float wobble = 0.5f + 0.5f * sinf(s.phase * 1.7f + i * 0.9f);
        float level = Clamp01(v * (0.85f + 0.3f * wobble));
        int half = 3 + static_cast<int>(level * max_half) + static_cast<int>(wobble * 2);
        int x = x0 + i * pitch;
        lv_color_t body = lv_color_mix(Foam(), Teal(), static_cast<uint8_t>(level * 255));
        Rect(layer, x, cy - half, x + bar_w - 1, cy + half, bar_w / 2, body);
        if (level > 0.55f) {
            // Bright caps on the loud bars.
            Rect(layer, x, cy - half, x + bar_w - 1, cy - half + bar_w - 1, bar_w / 2, Foam());
            Rect(layer, x, cy + half - bar_w + 1, x + bar_w - 1, cy + half, bar_w / 2, Foam());
        }
    }
}

// Three sine waves of different length and speed, tapered at the edges,
// whose height follows the voice being played.
void DrawSpeaking(lv_layer_t* layer, const lv_area_t& area, const State& s) {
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
        {1.3f, 0.8f, 1.00f, Teal(), 4},
        {2.1f, -1.1f, 0.75f, Water(), 3},
        {1.7f, 1.5f, 0.55f, Foam(), 2},
    };

    for (const auto& wave : waves) {
        float amp = 2.0f + s.speaker * amp_max * wave.scale;
        int px = area.x1;
        int py = cy;
        for (int x = step; x <= w; x += step) {
            float t = static_cast<float>(x) / w;
            float taper = sinf(kPi * t);
            taper *= taper;
            float y = sinf(2.0f * kPi * wave.cycles * t + s.phase * wave.speed) * amp * taper;
            int nx = area.x1 + x;
            int ny = cy + static_cast<int>(y);
            Line(layer, px, py, nx, ny, wave.color, wave.width);
            px = nx;
            py = ny;
        }
    }
}

// Ripples seen from above: rings start at the center, spread out to the edge
// of the screen and fade, a new one every second. Loops forever.
void DrawIdle(lv_layer_t* layer, const lv_area_t& area, const State& s) {
    constexpr uint32_t kSpawnMs = 1000;
    constexpr uint32_t kLifeMs = 3800;
    constexpr int kRings = (kLifeMs + kSpawnMs - 1) / kSpawnMs;

    const int w = lv_area_get_width(&area);
    const int h = lv_area_get_height(&area);
    const int cx = area.x1 + w / 2;
    const int cy = area.y1 + h / 2;
    const int r_max = (w < h ? w : h) / 2 - 6;

    const uint32_t t = s.time_ms;
    const uint32_t since_spawn = t % kSpawnMs;

    // Oldest first, so younger, brighter rings draw on top.
    for (int i = kRings - 1; i >= 0; i--) {
        uint32_t age = since_spawn + i * kSpawnMs;
        if (age >= kLifeMs || age > t) {
            continue;
        }
        float k = static_cast<float>(age) / kLifeMs;
        // Mostly constant speed, slowing a little toward the edge.
        float spread = k * (1.3f - 0.3f * k);
        int r = 3 + static_cast<int>(spread * (r_max - 3));
        int width = k < 0.35f ? 3 : (k < 0.7f ? 2 : 1);
        lv_color_t color = k < 0.5f ? lv_color_mix(Water(), Foam(), static_cast<uint8_t>(k * 2 * 255))
                                    : lv_color_mix(Teal(), Water(),
                                                   static_cast<uint8_t>((k - 0.5f) * 2 * 255));
        float fade = 1.0f - k;
        Ring(layer, cx, cy, r, width, color, static_cast<lv_opa_t>(fade * fade * 255));
    }

    // The source: a soft point that pulses each time a ring is born.
    float pulse = 1.0f - static_cast<float>(since_spawn) / kSpawnMs;
    int dot = 2 + static_cast<int>(pulse * pulse * 3);
    Rect(layer, cx - dot, cy - dot, cx + dot, cy + dot, LV_RADIUS_CIRCLE, Water(),
         static_cast<lv_opa_t>(120 + pulse * 135));
}

}  // namespace

lv_area_t DirtyArea(Mode mode, const lv_area_t& area) {
    if (mode == Mode::kListening || mode == Mode::kSpeaking) {
        return Band(area);
    }
    return area;
}

void Draw(lv_layer_t* layer, const lv_area_t& area, const State& state) {
    switch (state.mode) {
        case Mode::kListening:
            DrawListening(layer, Band(area), state);
            break;
        case Mode::kSpeaking:
            DrawSpeaking(layer, Band(area), state);
            break;
        case Mode::kIdle:
            DrawIdle(layer, area, state);
            break;
        default:
            break;
    }
}

}  // namespace wave
