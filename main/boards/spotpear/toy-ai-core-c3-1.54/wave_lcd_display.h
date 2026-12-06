#ifndef _TOY_AI_CORE_WAVE_LCD_DISPLAY_H_
#define _TOY_AI_CORE_WAVE_LCD_DISPLAY_H_

#include "display/lcd_display.h"

// SPI LCD display that replaces the emoji with voice animations, drawn in the
// lospec "5yan" palette:
//   listening: mirrored bars that scroll outward, driven by the microphone level
//   speaking:  three flowing sine waves, driven by the voice being played
//   idle:      a water drop falling into still water, with ripples
// Any other state (connecting, Wi-Fi setup, upgrading...) shows the stock UI.
class WaveLcdDisplay : public SpiLcdDisplay {
public:
    WaveLcdDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel, int width,
                   int height, int offset_x, int offset_y, bool mirror_x, bool mirror_y,
                   bool swap_xy);

    void SetupUI() override;
    void SetTheme(Theme* theme) override;
    void SetPowerSaveMode(bool on) override;

private:
    enum class Mode { kNone, kIdle, kListening, kSpeaking };

    static constexpr int kBars = 17;
    static constexpr int kHistory = (kBars + 1) / 2;

    lv_obj_t* wave_obj_ = nullptr;
    lv_timer_t* wave_timer_ = nullptr;
    Mode mode_ = Mode::kNone;
    uint32_t mode_started_ms_ = 0;
    float mic_env_ = 0.0f;
    float spk_env_ = 0.0f;
    float phase_ = 0.0f;
    float history_[kHistory] = {};
    uint32_t last_push_ms_ = 0;
    bool power_save_ = false;

    void ApplyPalette();
    void SetMode(Mode mode);
    void Tick();
    void Draw(lv_layer_t* layer);
    void DrawListening(lv_layer_t* layer, const lv_area_t& area);
    void DrawSpeaking(lv_layer_t* layer, const lv_area_t& area);
    void DrawIdle(lv_layer_t* layer, const lv_area_t& area);

    static void TimerCb(lv_timer_t* timer);
    static void DrawCb(lv_event_t* e);
};

#endif  // _TOY_AI_CORE_WAVE_LCD_DISPLAY_H_
