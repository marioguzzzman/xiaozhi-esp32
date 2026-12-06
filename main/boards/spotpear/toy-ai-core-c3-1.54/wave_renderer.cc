#include "wave_renderer.h"

#include <cmath>

namespace wave {
namespace {

constexpr float kPi = 3.14159265f;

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

// The three band waves, from points computed once per frame in Update().
// Speaking (the machine): solid lines flowing left to right.
// Listening (you): the same bands and colors, drawn as dots flowing right to left.
void DrawBands(lv_layer_t* layer, const lv_area_t& area, const State& s, bool dotted) {
    const int h = lv_area_get_height(&area);
    const int cy = area.y1 + h / 2;
    // Back to front: low band is the widest, high band the thinnest and brightest.
    const lv_color_t colors[kBands] = {Teal(), Water(), Foam()};
    const int widths[kBands] = {4, 3, 2};

    for (int b = 0; b < kBands; b++) {
        if (dotted) {
            int r = widths[b] / 2 + 1;
            for (int i = 0; i < kPoints; i += 2) {  // every other point, 12 px apart
                int x = area.x1 + i * kStep;
                int y = cy + s.ys[b][i];
                Rect(layer, x - r, y - r, x + r, y + r, LV_RADIUS_CIRCLE, colors[b]);
            }
        } else {
            for (int i = 1; i < kPoints; i++) {
                Line(layer, area.x1 + (i - 1) * kStep, cy + s.ys[b][i - 1], area.x1 + i * kStep,
                     cy + s.ys[b][i], colors[b], widths[b]);
            }
        }
    }
}

// Scrolling spectrogram: frequency upward, time to the left, brightness =
// loudness through the palette (ink, deep, teal, water, foam). The strip at
// the bottom says whose voice it was: dotted for you, solid for the machine.
// LVGL draws in 20-line strips, so only the rows inside the current strip are
// issued, and runs of equal color in a row become one rectangle.
void DrawSpectrogram(lv_layer_t* layer, const lv_area_t& area, const State& s) {
    constexpr int kCellW = 4;
    constexpr int kCellH = 6;
    constexpr int kLevels = 32;
    constexpr int kMarkerH = 3;
    static lv_color_t lut[kLevels];
    static bool lut_ready = false;
    if (!lut_ready) {
        const lv_color_t stops[] = {Ink(), Deep(), Teal(), Water(), Foam()};
        for (int i = 0; i < kLevels; i++) {
            float t = static_cast<float>(i) / (kLevels - 1) * 4.0f;
            int k = static_cast<int>(t);
            if (k > 3) k = 3;
            float f = t - k;
            lut[i] = lv_color_mix(stops[k + 1], stops[k], static_cast<uint8_t>(f * 255));
        }
        lut_ready = true;
    }

    const int w = kSpecCols * kCellW;
    const int h = kSpecRows * kCellH;
    const int x0 = area.x1 + (lv_area_get_width(&area) - w) / 2;
    const int y0 = area.y1 + (lv_area_get_height(&area) - h - kMarkerH - 1) / 2;
    const lv_area_t& clip = layer->_clip_area;

    for (int r = 0; r < kSpecRows; r++) {
        int y1 = y0 + (kSpecRows - 1 - r) * kCellH;  // low frequencies at the bottom
        int y2 = y1 + kCellH - 1;
        if (y2 < clip.y1 || y1 > clip.y2) {
            continue;
        }
        int run_start = 0;
        int run_level = -1;
        for (int c = 0; c <= kSpecCols; c++) {
            int level = -1;
            if (c < kSpecCols) {
                uint8_t v = s.spec.cells[(s.spec.head + c) % kSpecCols][r];
                level = v < 40 ? -1 : v * kLevels / 256;  // very quiet cells stay background
            }
            if (level != run_level) {
                if (run_level >= 0) {
                    Rect(layer, x0 + run_start * kCellW, y1, x0 + c * kCellW - 1, y2, 0, lut[run_level]);
                }
                run_start = c;
                run_level = level;
            }
        }
    }

    int my1 = y0 + h + 1;
    if (my1 + kMarkerH - 1 >= clip.y1 && my1 <= clip.y2) {
        for (int c = 0; c < kSpecCols; c++) {
            Source src = s.spec.source[(s.spec.head + c) % kSpecCols];
            int x = x0 + c * kCellW;
            if (src == Source::kSpeaker) {
                Rect(layer, x, my1, x + kCellW - 1, my1 + kMarkerH - 1, 0, Foam());
            } else if (src == Source::kMic && (c & 1) == 0) {
                Rect(layer, x + 1, my1, x + kCellW - 2, my1 + kMarkerH - 1, 0, Foam());
            }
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

void PushColumn(Spectrogram& spec, const uint8_t rows[kSpecRows], Source source) {
    for (int r = 0; r < kSpecRows; r++) {
        spec.cells[spec.head][r] = rows[r];
    }
    spec.source[spec.head] = source;
    spec.head = (spec.head + 1) % kSpecCols;
}

void Update(State& s, int height) {
    if (s.mode != Mode::kListening && s.mode != Mode::kSpeaking) {
        return;
    }
    const int band_h = height * 5 / 8;
    const float amp_max = band_h * 0.42f;
    // Low band: long slow wave; high band: short fast ripples, like the sound itself.
    const float cycles[kBands] = {1.2f, 2.3f, 3.8f};
    const float speeds[kBands] = {0.9f, 1.4f, 2.2f};
    const float scale[kBands] = {1.0f, 0.85f, 0.7f};
    const float dir = s.mode == Mode::kListening ? 1.0f : -1.0f;
    const int last = kPoints - 1;

    for (int b = 0; b < kBands; b++) {
        float amp = 1.5f + s.bands[b] * amp_max * scale[b];
        for (int i = 0; i < kPoints; i++) {
            float t = static_cast<float>(i) / last;
            float taper = sinf(kPi * t);
            taper *= taper;
            float y = sinf(2.0f * kPi * cycles[b] * t + dir * s.phase * speeds[b]) * amp * taper;
            s.ys[b][i] = static_cast<int16_t>(y);
        }
    }
}

lv_area_t DirtyArea(Mode mode, const lv_area_t& area) {
    if (mode == Mode::kListening || mode == Mode::kSpeaking) {
        return Band(area);
    }
    return area;
}

void Draw(lv_layer_t* layer, const lv_area_t& area, const State& state) {
    switch (state.mode) {
        case Mode::kListening:
        case Mode::kSpeaking:
            if (state.visual == Visual::kSpectrogram) {
                DrawSpectrogram(layer, Band(area), state);
            } else {
                DrawBands(layer, Band(area), state, state.mode == Mode::kListening);
            }
            break;
        case Mode::kIdle:
            DrawIdle(layer, area, state);
            break;
        default:
            break;
    }
}

}  // namespace wave
