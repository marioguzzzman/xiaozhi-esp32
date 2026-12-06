# Spotpear Toy-AI-Core ESP32-C3 1.54"

ESP32-C3 "AI toy core" from Spotpear with an ES8311 codec, speaker amplifier,
WS2812 LED, BOOT button and a 1.54-inch 240x240 ST7789 IPS screen.

- Product wiki: https://spotpear.com/wiki/ESP32-mini-C3-AI-Toy-AI-Core-DeepSeek-XiaoZhi-DouBao-1.54-1.28-0.71-inch-LCD.html
- Pin map taken from Spotpear's own xiaozhi-esp32 2.0.3 port (`boards/toy-ai-core-c3-1.54`).

## Screen

The emoji area is replaced by voice animations in the lospec
[5yan](https://lospec.com/palette-list/5yan) palette:

| State     | Animation                                                         |
|-----------|-------------------------------------------------------------------|
| Listening | mirrored bars scrolling outward, driven by the microphone level   |
| Speaking  | three flowing sine waves, driven by the voice being played        |
| Idle      | a water drop falling into still water, with a splash and ripples  |

Other states (Wi-Fi setup, connecting, upgrading) show the stock UI.
The code is in `wave_lcd_display.cc`; audio levels come from
`LevelMeterEs8311AudioCodec` in `audio_level.h`.

## Build

```sh
source ~/esp/esp-idf/export.sh   # ESP-IDF release/v6.1
python3 scripts/build.py spotpear/toy-ai-core-c3-1.54
```

Or `idf.py set-target esp32c3`, then in `idf.py menuconfig` choose
Xiaozhi Assistant -> Board Type -> Spotpear Toy-AI-Core ESP32-C3 1.54.

## Flash

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

Note: like the Xmini C3, this firmware burns `ESP_EFUSE_VDD_SPI_AS_GPIO`
(GPIO11 drives the amplifier). It only does so after reading the ES8311 chip ID,
so it stops on a board without that codec.
