#ifndef _TOY_AI_CORE_WAVE_RENDERER_H_
#define _TOY_AI_CORE_WAVE_RENDERER_H_

// Pure LVGL drawing of the voice animations. No ESP-IDF or firmware
// dependencies, so the same code runs on the device and in the desktop
// screenshot tool (tools/screenshots).

#include <lvgl.h>

#include <cstdint>

namespace wave {

enum class Mode { kNone, kIdle, kListening, kSpeaking };

constexpr int kBars = 17;
constexpr int kHistory = (kBars + 1) / 2;

// lospec.com/palette-list/5yan
inline lv_color_t Ink() { return lv_color_hex(0x050505); }    // background
inline lv_color_t Deep() { return lv_color_hex(0x050555); }   // deep blue
inline lv_color_t Teal() { return lv_color_hex(0x055555); }   // dark teal
inline lv_color_t Water() { return lv_color_hex(0x55a5a5); }  // water
inline lv_color_t Foam() { return lv_color_hex(0xa5f5f5); }   // highlight

struct State {
    Mode mode = Mode::kNone;
    float history[kHistory] = {};  // mic level, newest first, 0..1
    float speaker = 0.0f;          // smoothed voice level, 0..1
    float phase = 0.0f;            // running phase for wobble and waves
    uint32_t time_ms = 0;          // time since the mode started
};

// Area that changes in this mode, inside the object's area (smaller is faster on SPI).
lv_area_t DirtyArea(Mode mode, const lv_area_t& area);

// Draw the current frame into `area` (the whole screen-sized object).
void Draw(lv_layer_t* layer, const lv_area_t& area, const State& state);

}  // namespace wave

#endif  // _TOY_AI_CORE_WAVE_RENDERER_H_
