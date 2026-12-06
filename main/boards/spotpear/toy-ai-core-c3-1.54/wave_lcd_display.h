#ifndef _TOY_AI_CORE_WAVE_LCD_DISPLAY_H_
#define _TOY_AI_CORE_WAVE_LCD_DISPLAY_H_

#include "display/lcd_display.h"
#include "wave_renderer.h"

#include <atomic>

// SPI LCD display that replaces the emoji with voice animations in the lospec
// "5yan" palette, with the status and subtitle text straight on the dark
// background (no bar behind them):
//   listening: three dotted waves, one per frequency band of the microphone
//   speaking:  the same three bands of the voice being played, as solid waves
//   idle:      ripples spreading from the center, like water seen from above
// Any other state (connecting, Wi-Fi setup, upgrading...) shows the stock emoji.
// The drawing itself is in wave_renderer.cc.
class WaveLcdDisplay : public SpiLcdDisplay {
public:
    WaveLcdDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel, int width,
                   int height, int offset_x, int offset_y, bool mirror_x, bool mirror_y,
                   bool swap_xy);

    void SetupUI() override;

    // Waves or spectrogram while listening/speaking. Thread-safe; saved to NVS.
    void SetVisual(wave::Visual visual);
    wave::Visual GetVisual() const { return visual_.load(); }
    void SetTheme(Theme* theme) override;
    void SetPowerSaveMode(bool on) override;

private:
    lv_obj_t* wave_obj_ = nullptr;
    lv_timer_t* wave_timer_ = nullptr;
    wave::State state_;
    uint32_t mode_started_ms_ = 0;
    uint32_t last_blocks_ = 0;
    uint32_t missed_frames_ = 0;
    uint32_t frame_ = 0;
    bool power_save_ = false;
    std::atomic<wave::Visual> visual_{wave::Visual::kWaves};

    void ApplyPalette();
    void SetMode(wave::Mode mode);
    void Tick();

    static void TimerCb(lv_timer_t* timer);
    static void DrawCb(lv_event_t* e);
};

#endif  // _TOY_AI_CORE_WAVE_LCD_DISPLAY_H_
