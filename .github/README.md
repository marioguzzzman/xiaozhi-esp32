# Xiaozhi voice visuals · Spotpear Toy-AI-Core ESP32-C3

A fork of the open-source [xiaozhi-esp32](https://github.com/78/xiaozhi-esp32)
AI voice assistant firmware that turns its little 1.54" screen into a live view
of the conversation: what your voice is doing while you speak, what the
assistant's voice is doing while it answers, and calm water ripples in between.

![ESP32-C3](https://img.shields.io/badge/chip-ESP32--C3-0a5555)
![ESP-IDF 6.1](https://img.shields.io/badge/ESP--IDF-release%2Fv6.1-0a5555)
![LVGL 9.5](https://img.shields.io/badge/LVGL-9.5-0a5555)
![Screen](https://img.shields.io/badge/screen-240x240%20ST7789-0a5555)
![Palette](https://img.shields.io/badge/palette-lospec%205yan-55a5a5)
![License MIT](https://img.shields.io/badge/license-MIT-a5f5f5)

| Listening (your voice) | Speaking (its voice) | Spectrogram mode | Idle |
|:---:|:---:|:---:|:---:|
| ![Listening](../main/boards/spotpear/toy-ai-core-c3-1.54/screenshots/listening.png) | ![Speaking](../main/boards/spotpear/toy-ai-core-c3-1.54/screenshots/speaking.png) | ![Spectrogram](../main/boards/spotpear/toy-ai-core-c3-1.54/screenshots/spectrogram.png) | ![Idle](../main/boards/spotpear/toy-ai-core-c3-1.54/screenshots/idle.png) |
| Dotted waves, one per frequency band of the microphone | Solid waves, the same bands of the voice being played | Last ~5 s of both voices, frequency upward | Ripples seen from above |

The screenshots are rendered from the firmware's own drawing code on a computer
(the spectrogram from synthetic voices); on the device they move at 12–25 fps.
Every earlier version of the screens is in the
[archive](../main/boards/spotpear/toy-ai-core-c3-1.54/archive/README.md).

## What it does

- **Waves mode (default).** Three waves follow three frequency bands of the voice:
  thick teal = low (pitch and body), middle = vowels, thin bright = consonants
  and breath. Your voice is dotted and flows right to left; the assistant's is
  solid and flows left to right. Same colors for both, so you can compare them.
- **Spectrogram mode.** A scrolling low-resolution spectrogram (60 × 24 cells,
  200 Hz–7.5 kHz). A strip at the bottom shows who was talking: dotted for you,
  solid for the assistant.
- **Switch by voice.** Ask the assistant "show the spectrogram" or "go back to the
  waves". It calls the device tool `self.screen.set_visual_mode`, and the choice
  is remembered after restarts.
- **Voice report.** Ask "how did my voice sound?" and the assistant reads what the
  board measured: loudness, pitch and intonation, tone balance, pace and pauses
  for your recent turns and its own (`self.audio.get_voice_report`).
- **Idle.** Rings spread from the center of the screen every second.
- Text (status and subtitles) sits directly on the black background, in the
  [5yan](https://lospec.com/palette-list/5yan) palette.

## Status

| Item | State |
|------|-------|
| Board support (ES8311 audio, ST7789 screen, button, LED) | Working on hardware |
| Waves, idle ripples, text on black | Working on hardware |
| Three-band analysis (mic and speaker) | On hardware; band balance still to tune on real conversations |
| Spectrogram mode and voice switching | Working on hardware (switched by voice in a real conversation) |
| Voice report (pitch, pace, pauses, tone) | Flashed and tested on synthetic voices; labels to calibrate on real voices |
| Persona v1 (voice research companion) | Drafted in `persona/`, not applied yet |

## Hardware

[Spotpear Toy-AI-Core ESP32-C3 1.54"](https://spotpear.com/wiki/ESP32-mini-C3-AI-Toy-AI-Core-DeepSeek-XiaoZhi-DouBao-1.54-1.28-0.71-inch-LCD.html):
ESP32-C3 with 16 MB flash and no PSRAM, ES8311 codec with speaker amplifier,
1.54" 240×240 IPS (ST7789), BOOT button, WS2812 LED, USB-C.

## Build and flash

Everything is in the board folder:
[`main/boards/spotpear/toy-ai-core-c3-1.54`](../main/boards/spotpear/toy-ai-core-c3-1.54/README.md).
In short, with ESP-IDF `release/v6.1`:

```sh
git clone -b toy-ai-core-c3-1.54-waves https://github.com/marioguzzzman/xiaozhi-esp32.git
cd xiaozhi-esp32
. ~/esp/esp-idf/export.sh
python3 scripts/build.py spotpear/toy-ai-core-c3-1.54
```

Then flash `build/merged-binary.bin` at `0x0` (first time) with esptool. The
board README covers backing up the factory firmware, flashing from Windows or
WSL, first-time Wi-Fi setup, tuning the visuals and troubleshooting.

## Where things are

| File | What it is |
|------|-----------|
| [`board README`](../main/boards/spotpear/toy-ai-core-c3-1.54/README.md) | Full setup, build, flash and tuning guide |
| [`DECISIONS.md`](../main/boards/spotpear/toy-ai-core-c3-1.54/DECISIONS.md) | Why things are the way they are |
| [`persona/`](../persona/README.md) | Every version of the assistant's personality prompt |
| `voice_report.h` | Measures pitch, pace, pauses and tone for the voice report tool |
| [`archive/`](../main/boards/spotpear/toy-ai-core-c3-1.54/archive/README.md) | Every earlier version of the screens, with its commit |
| `voice_analysis.h` | Three-band meter and spectrum analyzer (fixed point) |
| `wave_renderer.cc` | All drawing (plain LVGL) |
| `wave_lcd_display.cc` | Ties state, audio and drawing together on the device |
| `toy_ai_core_c3_1_54_board.cc` | Board pins, codec, screen and the voice-switch tool |
| `tools/screenshots/` | Desktop renderer for the screenshots |

## Credits and license

Built on [xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) by 78 / Shenzhen
Xinzhi Future Technology (MIT License, see [LICENSE](../LICENSE)); the upstream
README is [here](../README.md). Board pin map from Spotpear's own port.
Palette [5yan](https://lospec.com/palette-list/5yan) by windfallapples.
