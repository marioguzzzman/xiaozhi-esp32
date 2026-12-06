#include "wave_lcd_display.h"

#include "application.h"
#include "audio_level.h"

#include <esp_log.h>

#include <cmath>

#define TAG "WaveLcdDisplay"

namespace {

// lospec.com/palette-list/5yan
const lv_color_t kInk = lv_color_hex(0x050505);    // background
const lv_color_t kDeep = lv_color_hex(0x050555);   // deep blue
const lv_color_t kTeal = lv_color_hex(0x055555);   // dark teal
const lv_color_t kWater = lv_color_hex(0x55a5a5);  // water
const lv_color_t kFoam = lv_color_hex(0xa5f5f5);   // highlight

constexpr uint32_t kFrameMs = 40;    // ~25 fps
constexpr uint32_t kHistoryMs = 70;  // how fast listening bars scroll outward
constexpr float kPi = 3.14159265f;

float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// Fast attack, slow release, so the picture follows syllables without flicker.
float Follow(float env, float target, float attack, float release) {
    return env + (target - env) * (target > env ? attack : release);
}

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

}  // namespace

WaveLcdDisplay::WaveLcdDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                               int width, int height, int offset_x, int offset_y, bool mirror_x,
                               bool mirror_y, bool swap_xy)
    : SpiLcdDisplay(panel_io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y,
                    swap_xy) {}

void WaveLcdDisplay::SetupUI() {
    if (setup_ui_called_) {
        return;
    }
    SpiLcdDisplay::SetupUI();

    DisplayLockGuard lock(this);
    lv_obj_t* screen = lv_screen_active();

    wave_obj_ = lv_obj_create(screen);
    lv_obj_remove_style_all(wave_obj_);
    lv_obj_set_size(wave_obj_, width_, height_ * 5 / 8);
    lv_obj_align(wave_obj_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_remove_flag(wave_obj_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(wave_obj_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(wave_obj_, DrawCb, LV_EVENT_DRAW_MAIN, this);
    lv_obj_add_flag(wave_obj_, LV_OBJ_FLAG_HIDDEN);
    // Sit just above the background so the status and subtitle bars stay on top.
    lv_obj_move_to_index(wave_obj_, 1);

    ApplyPalette();

    wave_timer_ = lv_timer_create(TimerCb, kFrameMs, this);
}

void WaveLcdDisplay::SetTheme(Theme* theme) {
    SpiLcdDisplay::SetTheme(theme);
    DisplayLockGuard lock(this);
    ApplyPalette();
}

void WaveLcdDisplay::SetPowerSaveMode(bool on) {
    SpiLcdDisplay::SetPowerSaveMode(on);
    DisplayLockGuard lock(this);
    power_save_ = on;
    if (wave_timer_ != nullptr) {
        if (on) {
            lv_timer_pause(wave_timer_);
        } else {
            lv_timer_resume(wave_timer_);
        }
    }
}

// Caller holds the display lock.
void WaveLcdDisplay::ApplyPalette() {
    lv_obj_t* screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, kInk, 0);
    lv_obj_set_style_text_color(screen, kFoam, 0);
    if (container_ != nullptr) {
        lv_obj_set_style_bg_image_src(container_, nullptr, 0);
        lv_obj_set_style_bg_color(container_, kInk, 0);
    }
    if (top_bar_ != nullptr) {
        lv_obj_set_style_bg_color(top_bar_, kDeep, 0);
    }
    if (bottom_bar_ != nullptr) {
        lv_obj_set_style_bg_color(bottom_bar_, kDeep, 0);
    }
    lv_obj_t* labels[] = {network_label_, status_label_, notification_label_, mute_label_,
                          battery_label_, emoji_label_,  chat_message_label_};
    for (lv_obj_t* label : labels) {
        if (label != nullptr) {
            lv_obj_set_style_text_color(label, kFoam, 0);
        }
    }
}

// Caller holds the display lock (LVGL task).
void WaveLcdDisplay::SetMode(Mode mode) {
    if (mode == mode_) {
        return;
    }
    mode_ = mode;
    mode_started_ms_ = lv_tick_get();
    if (mode == Mode::kNone) {
        lv_obj_add_flag(wave_obj_, LV_OBJ_FLAG_HIDDEN);
        if (emoji_box_ != nullptr) {
            lv_obj_remove_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
        }
    } else {
        if (emoji_box_ != nullptr) {
            lv_obj_add_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_remove_flag(wave_obj_, LV_OBJ_FLAG_HIDDEN);
    }
}

void WaveLcdDisplay::TimerCb(lv_timer_t* timer) {
    static_cast<WaveLcdDisplay*>(lv_timer_get_user_data(timer))->Tick();
}

void WaveLcdDisplay::DrawCb(lv_event_t* e) {
    auto* self = static_cast<WaveLcdDisplay*>(lv_event_get_user_data(e));
    self->Draw(lv_event_get_layer(e));
}

void WaveLcdDisplay::Tick() {
    if (wave_obj_ == nullptr || power_save_) {
        return;
    }

    Mode mode;
    switch (Application::GetInstance().GetDeviceState()) {
        case kDeviceStateListening:
            mode = Mode::kListening;
            break;
        case kDeviceStateSpeaking:
            mode = Mode::kSpeaking;
            break;
        case kDeviceStateIdle:
            mode = Mode::kIdle;
            break;
        default:
            mode = Mode::kNone;
            break;
    }
    SetMode(mode);
    if (mode_ == Mode::kNone) {
        return;
    }

    float mic = audio_level::mic.load(std::memory_order_relaxed);
    // Output blocks stop arriving when the voice stops, so consume the value
    // and let the envelope fall back on its own.
    float spk = audio_level::speaker.exchange(0.0f, std::memory_order_relaxed);
    mic_env_ = Follow(mic_env_, mic, 0.6f, 0.15f);
    spk_env_ = Follow(spk_env_, spk, 0.7f, 0.12f);

    uint32_t now = lv_tick_get();
    if (lv_tick_diff(now, last_push_ms_) >= kHistoryMs) {
        last_push_ms_ = now;
        for (int i = kHistory - 1; i > 0; i--) {
            history_[i] = history_[i - 1];
        }
        history_[0] = mic_env_;
    }

    phase_ += mode_ == Mode::kSpeaking ? 0.22f + 0.25f * spk_env_ : 0.12f;
    if (phase_ > 2000.0f * kPi) {
        phase_ -= 2000.0f * kPi;
    }

    lv_obj_invalidate(wave_obj_);
}

void WaveLcdDisplay::Draw(lv_layer_t* layer) {
    lv_area_t area;
    lv_obj_get_coords(wave_obj_, &area);
    switch (mode_) {
        case Mode::kListening:
            DrawListening(layer, area);
            break;
        case Mode::kSpeaking:
            DrawSpeaking(layer, area);
            break;
        case Mode::kIdle:
            DrawIdle(layer, area);
            break;
        default:
            break;
    }
}

// Mirrored bars: the newest mic level sits in the middle and older levels
// travel outward, so a spoken word ripples across the screen.
void WaveLcdDisplay::DrawListening(lv_layer_t* layer, const lv_area_t& area) {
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
        float v = history_[d];
        // A little breathing so silence is never a dead flat line.
        float wobble = 0.5f + 0.5f * sinf(phase_ * 1.7f + i * 0.9f);
        float level = Clamp01(v * (0.85f + 0.3f * wobble));
        int half = 3 + static_cast<int>(level * max_half) + static_cast<int>(wobble * 2);
        int x = x0 + i * pitch;
        lv_color_t body = lv_color_mix(kFoam, kTeal, static_cast<uint8_t>(level * 255));
        Rect(layer, x, cy - half, x + bar_w - 1, cy + half, bar_w / 2, body);
        if (level > 0.55f) {
            // Bright caps on the loud bars.
            Rect(layer, x, cy - half, x + bar_w - 1, cy - half + bar_w - 1, bar_w / 2, kFoam);
            Rect(layer, x, cy + half - bar_w + 1, x + bar_w - 1, cy + half, bar_w / 2, kFoam);
        }
    }
}

// Three sine waves of different length and speed, tapered at the edges,
// whose height follows the voice being played.
void WaveLcdDisplay::DrawSpeaking(lv_layer_t* layer, const lv_area_t& area) {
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
        float amp = 2.0f + spk_env_ * amp_max * wave.scale;
        int px = area.x1;
        int py = cy;
        for (int x = step; x <= w; x += step) {
            float t = static_cast<float>(x) / w;
            float taper = sinf(kPi * t);
            taper *= taper;
            float y = sinf(2.0f * kPi * wave.cycles * t + phase_ * wave.speed) * amp * taper;
            int nx = area.x1 + x;
            int ny = cy + static_cast<int>(y);
            Line(layer, px, py, nx, ny, wave.color, wave.width);
            px = nx;
            py = ny;
        }
    }
}

// A drop forms, falls, splashes, and leaves rings on still water. Loops forever.
void WaveLcdDisplay::DrawIdle(lv_layer_t* layer, const lv_area_t& area) {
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

    uint32_t t = lv_tick_diff(lv_tick_get(), mode_started_ms_) % kCycle;

    // Still water.
    Line(layer, area.x1 + 20, surface, area.x2 - 20, surface, kDeep, 2);

    auto draw_drop = [&](int y, int r) {
        // Round body with a pointed top.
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
        // Swelling at the top, like a tap about to let go.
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

    // Splash: two droplets thrown up and out, falling back.
    if (age < 450) {
        float k = static_cast<float>(age) / 450.0f;
        int dx = static_cast<int>(k * 26);
        int dy = static_cast<int>(28 * 4 * k * (1.0f - k));
        lv_opa_t opa = static_cast<lv_opa_t>((1.0f - k) * 255);
        Circle(layer, cx - dx, surface - dy, 3, kFoam, opa);
        Circle(layer, cx + dx, surface - dy, 3, kFoam, opa);
        Circle(layer, cx, surface - static_cast<int>(18 * 4 * k * (1.0f - k)), 2, kWater, opa);
    }

    // Rings spreading on the surface, each later one fainter.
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
