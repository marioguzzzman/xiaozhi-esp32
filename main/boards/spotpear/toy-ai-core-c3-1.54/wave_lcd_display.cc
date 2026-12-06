#include "wave_lcd_display.h"

#include "application.h"
#include "audio_level.h"
#include "settings.h"

#include <esp_log.h>

#define TAG "WaveLcdDisplay"

namespace {

constexpr uint32_t kFrameMs = 40;                // ~25 fps
constexpr uint32_t kMissedFramesForSilence = 3;  // no audio block for 120 ms = silence
constexpr uint32_t kFramesPerColumn = 2;         // spectrogram: a column every 80 ms
constexpr float kTwoPi = 6.2831853f;
constexpr const char* kSettingsNs = "toy_screen";
constexpr const char* kVisualKey = "visual";

static_assert(wave::kSpecRows == voice::kSpectrumRows, "spectrogram rows must match the analyzer");

// Fast attack, slow release, so the picture follows syllables without flicker.
float Follow(float env, float target, float attack, float release) {
    return env + (target - env) * (target > env ? attack : release);
}

}  // namespace

WaveLcdDisplay::WaveLcdDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                               int width, int height, int offset_x, int offset_y, bool mirror_x,
                               bool mirror_y, bool swap_xy)
    : SpiLcdDisplay(panel_io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y,
                    swap_xy) {
    Settings settings(kSettingsNs, false);
    bool spectrogram = settings.GetString(kVisualKey, "waves") == "spectrogram";
    visual_ = spectrogram ? wave::Visual::kSpectrogram : wave::Visual::kWaves;
    audio_level::spectrum_enabled = spectrogram;
}

void WaveLcdDisplay::SetVisual(wave::Visual visual) {
    visual_ = visual;
    audio_level::spectrum_enabled = visual == wave::Visual::kSpectrogram;
    {
        Settings settings(kSettingsNs, true);
        settings.SetString(kVisualKey, visual == wave::Visual::kSpectrogram ? "spectrogram" : "waves");
    }
    DisplayLockGuard lock(this);
    if (wave_obj_ != nullptr) {
        lv_obj_invalidate(wave_obj_);
    }
}

void WaveLcdDisplay::SetupUI() {
    if (setup_ui_called_) {
        return;
    }
    SpiLcdDisplay::SetupUI();

    DisplayLockGuard lock(this);
    lv_obj_t* screen = lv_screen_active();

    wave_obj_ = lv_obj_create(screen);
    lv_obj_remove_style_all(wave_obj_);
    lv_obj_set_size(wave_obj_, width_, height_);
    lv_obj_align(wave_obj_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_remove_flag(wave_obj_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(wave_obj_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(wave_obj_, DrawCb, LV_EVENT_DRAW_MAIN, this);
    lv_obj_add_flag(wave_obj_, LV_OBJ_FLAG_HIDDEN);
    // Sit just above the background so the status and subtitle text stay on top.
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

// Dark background everywhere, text in the light palette color, and no
// backgrounds behind the status bar or subtitles. Caller holds the display lock.
void WaveLcdDisplay::ApplyPalette() {
    lv_obj_t* screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, wave::Ink(), 0);
    lv_obj_set_style_text_color(screen, wave::Foam(), 0);
    if (container_ != nullptr) {
        lv_obj_set_style_bg_image_src(container_, nullptr, 0);
        lv_obj_set_style_bg_color(container_, wave::Ink(), 0);
    }
    if (top_bar_ != nullptr) {
        lv_obj_set_style_bg_opa(top_bar_, LV_OPA_TRANSP, 0);
    }
    if (bottom_bar_ != nullptr) {
        lv_obj_set_style_bg_opa(bottom_bar_, LV_OPA_TRANSP, 0);
    }
    lv_obj_t* labels[] = {network_label_, status_label_, notification_label_, mute_label_,
                          battery_label_, emoji_label_,  chat_message_label_};
    for (lv_obj_t* label : labels) {
        if (label != nullptr) {
            lv_obj_set_style_text_color(label, wave::Foam(), 0);
        }
    }
}

// Caller holds the display lock (LVGL task).
void WaveLcdDisplay::SetMode(wave::Mode mode) {
    if (mode == state_.mode) {
        return;
    }
    state_.mode = mode;
    mode_started_ms_ = lv_tick_get();
    if (mode == wave::Mode::kNone) {
        lv_obj_add_flag(wave_obj_, LV_OBJ_FLAG_HIDDEN);
        if (emoji_box_ != nullptr) {
            lv_obj_remove_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
        }
    } else {
        if (emoji_box_ != nullptr) {
            lv_obj_add_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_remove_flag(wave_obj_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(wave_obj_);  // clear what the previous mode drew
    }
}

void WaveLcdDisplay::TimerCb(lv_timer_t* timer) {
    static_cast<WaveLcdDisplay*>(lv_timer_get_user_data(timer))->Tick();
}

void WaveLcdDisplay::DrawCb(lv_event_t* e) {
    auto* self = static_cast<WaveLcdDisplay*>(lv_event_get_user_data(e));
    lv_area_t area;
    lv_obj_get_coords(self->wave_obj_, &area);
    wave::Draw(lv_event_get_layer(e), area, self->state_);
}

void WaveLcdDisplay::Tick() {
    if (wave_obj_ == nullptr || power_save_) {
        return;
    }

    wave::Mode mode;
    switch (Application::GetInstance().GetDeviceState()) {
        case kDeviceStateListening:
            mode = wave::Mode::kListening;
            break;
        case kDeviceStateSpeaking:
            mode = wave::Mode::kSpeaking;
            break;
        case kDeviceStateIdle:
            mode = wave::Mode::kIdle;
            break;
        default:
            mode = wave::Mode::kNone;
            break;
    }
    SetMode(mode);
    if (state_.mode == wave::Mode::kNone) {
        return;
    }

    // Listening shows the microphone, speaking shows the voice being played.
    voice::Levels& src =
        state_.mode == wave::Mode::kSpeaking ? audio_level::speaker : audio_level::mic;
    uint32_t blocks = src.blocks.load(std::memory_order_relaxed);
    if (blocks != last_blocks_) {
        last_blocks_ = blocks;
        missed_frames_ = 0;
    } else if (missed_frames_ < kMissedFramesForSilence) {
        missed_frames_++;
    }
    // Blocks come every ~60 ms and frames every 40 ms: hold the last block's
    // levels between blocks, and only fall to silence when blocks really stop.
    bool silent = missed_frames_ >= kMissedFramesForSilence;
    float loudest = 0.0f;
    for (int b = 0; b < wave::kBands; b++) {
        float target = silent ? 0.0f : src.band[b].load(std::memory_order_relaxed);
        state_.bands[b] = Follow(state_.bands[b], target, 0.65f, 0.3f);
        loudest = state_.bands[b] > loudest ? state_.bands[b] : loudest;
    }

    uint32_t now = lv_tick_get();
    state_.time_ms = lv_tick_diff(now, mode_started_ms_);
    state_.phase += 0.12f + 0.2f * loudest;
    if (state_.phase > 1000.0f * kTwoPi) {
        state_.phase -= 1000.0f * kTwoPi;
    }
    frame_++;

    lv_area_t area;
    lv_obj_get_coords(wave_obj_, &area);
    wave::Visual visual = visual_.load();
    if (visual != state_.visual) {
        state_.visual = visual;
        lv_obj_invalidate(wave_obj_);
    }
    bool talking = state_.mode == wave::Mode::kListening || state_.mode == wave::Mode::kSpeaking;
    if (talking && visual == wave::Visual::kSpectrogram) {
        // The spectrogram only changes when a column is added (12.5 per second).
        if (frame_ % kFramesPerColumn != 0) {
            return;
        }
        uint8_t rows[wave::kSpecRows];
        for (int r = 0; r < wave::kSpecRows; r++) {
            rows[r] = silent ? 0 : src.spectrum[r].exchange(0, std::memory_order_relaxed);
        }
        wave::Source who = silent ? wave::Source::kNone
                           : state_.mode == wave::Mode::kSpeaking ? wave::Source::kSpeaker
                                                                  : wave::Source::kMic;
        wave::PushColumn(state_.spec, rows, who);
    } else {
        wave::Update(state_, lv_area_get_height(&area));
    }
    lv_area_t dirty = wave::DirtyArea(state_.mode, area);
    lv_obj_invalidate_area(wave_obj_, &dirty);
}
