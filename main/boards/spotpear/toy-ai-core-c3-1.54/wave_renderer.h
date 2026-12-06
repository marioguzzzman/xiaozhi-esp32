#ifndef _TOY_AI_CORE_WAVE_RENDERER_H_
#define _TOY_AI_CORE_WAVE_RENDERER_H_

// Pure LVGL drawing of the voice animations. No ESP-IDF or firmware
// dependencies, so the same code runs on the device and in the desktop
// screenshot tool (tools/screenshots).

#include <lvgl.h>

#include <cstdint>

namespace wave {

enum class Mode { kNone, kIdle, kListening, kSpeaking };

// Frequency bands of the voice, one wave each: low (pitch/body), mid (vowels),
// high (consonants). See audio_level.h.
constexpr int kBands = 3;
constexpr int kStep = 6;                 // pixels between wave points
constexpr int kPoints = 240 / kStep + 1;  // across the 240 px screen

// lospec.com/palette-list/5yan
inline lv_color_t Ink() { return lv_color_hex(0x050505); }    // background
inline lv_color_t Deep() { return lv_color_hex(0x050555); }   // deep blue
inline lv_color_t Teal() { return lv_color_hex(0x055555); }   // dark teal
inline lv_color_t Water() { return lv_color_hex(0x55a5a5); }  // water
inline lv_color_t Foam() { return lv_color_hex(0xa5f5f5); }   // highlight

// What listening and speaking look like. Switchable by voice (MCP tool
// self.screen.set_visual_mode) and remembered across reboots.
enum class Visual { kWaves, kSpectrogram };

// Low-resolution scrolling spectrogram: 60 columns x 24 rows of 4x6 px cells,
// newest column on the right, about 5 seconds of history.
constexpr int kSpecCols = 60;
constexpr int kSpecRows = 24;
enum class Source : uint8_t { kNone, kMic, kSpeaker };

struct Spectrogram {
    uint8_t cells[kSpecCols][kSpecRows] = {};  // 0..255 loudness, row 0 = lowest frequency
    Source source[kSpecCols] = {};             // whose voice each column is
    int head = 0;                              // next column to write = oldest column
};

void PushColumn(Spectrogram& spec, const uint8_t rows[kSpecRows], Source source);

struct State {
    Mode mode = Mode::kNone;
    Visual visual = Visual::kWaves;
    Spectrogram spec;
    float bands[kBands] = {};  // smoothed band levels, 0..1: mic while listening, voice while speaking
    float phase = 0.0f;        // running phase of the waves
    uint32_t time_ms = 0;      // time since the mode started
    int16_t ys[kBands][kPoints] = {};  // wave offsets from the center line, filled by Update()
};

// Compute this frame's wave points from bands and phase. Call once per frame,
// not from the draw callback: LVGL draws in strips and would redo the math.
// The ESP32-C3 has no FPU, so this keeps sinf() to ~250 calls per frame.
void Update(State& state, int screen_height);

// Area that changes in this mode, inside the object's area (smaller is faster on SPI).
lv_area_t DirtyArea(Mode mode, const lv_area_t& area);

// Draw the current frame into `area` (the whole screen-sized object).
void Draw(lv_layer_t* layer, const lv_area_t& area, const State& state);

}  // namespace wave

#endif  // _TOY_AI_CORE_WAVE_RENDERER_H_
