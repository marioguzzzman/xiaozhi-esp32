# Spotpear Toy-AI-Core ESP32-C3 1.54"

Xiaozhi firmware for Spotpear's ESP32-C3 "AI toy core" with the 1.54-inch
240x240 ST7789 IPS screen, plus voice animations on the screen.

- Product wiki: https://spotpear.com/wiki/ESP32-mini-C3-AI-Toy-AI-Core-DeepSeek-XiaoZhi-DouBao-1.54-1.28-0.71-inch-LCD.html
- Schematic: https://cdn.static.spotpear.com/uploads/picture/learn/ESP32/ESP32-C3-MINI/Toy-AI-Core-C3-MINI.pdf
- Pin map: taken from Spotpear's own xiaozhi-esp32 2.0.3 port
  (`boards/toy-ai-core-c3-1.54` in their source zip), ported to the current firmware.

## Contents

1. [Hardware](#hardware)
2. [Screen animations](#screen-animations)
3. [Set up ESP-IDF 6 (WSL Ubuntu)](#set-up-esp-idf-6-wsl-ubuntu)
4. [Build](#build)
5. [Back up and flash](#back-up-and-flash)
6. [First boot](#first-boot)
7. [Restore the factory firmware](#restore-the-factory-firmware)
8. [Changing the animations](#changing-the-animations)
9. [Keeping the fork up to date](#keeping-the-fork-up-to-date)
10. [Troubleshooting](#troubleshooting)

## Hardware

| Part            | Detail                                   |
|-----------------|------------------------------------------|
| MCU             | ESP32-C3 (QFN32), 16 MB flash, no PSRAM  |
| Audio           | ES8311 codec, I2C address 0x18, PA on GPIO11 |
| Screen          | 1.54" 240x240 IPS, ST7789, SPI, colors inverted, no backlight pin |
| Button          | BOOT on GPIO9 (click: start/stop a chat) |
| LED             | WS2812 on GPIO2                           |
| USB             | Built-in USB-Serial/JTAG (shows as COMx on Windows, `/dev/ttyACM0` on Linux) |

| Signal        | GPIO |
|---------------|------|
| I2S MCLK      | 10   |
| I2S BCLK      | 8    |
| I2S WS        | 6    |
| I2S DIN (mic) | 7    |
| I2S DOUT (spk)| 5    |
| I2C SDA / SCL | 3 / 4 |
| LCD SCLK      | 0    |
| LCD MOSI      | 21   |
| LCD CS        | 20   |
| LCD DC        | 1    |
| LCD RESET     | not connected |

The firmware writes the `VDD_SPI_AS_GPIO` eFuse so GPIO11 can drive the
amplifier. This is permanent, but Spotpear's factory firmware already sets it,
and the firmware only writes it after reading the ES8311 chip ID, so it stops
on a board without that codec.

## Screen animations

The emoji area is replaced by animations in the lospec
[5yan](https://lospec.com/palette-list/5yan) palette, on a black background:

| Color     | Hex       | Used for                         |
|-----------|-----------|----------------------------------|
| Ink       | `#050505` | background                       |
| Deep blue | `#050555` | top/bottom bars, baseline, water line |
| Teal      | `#055555` | quiet bars, back wave, last ring |
| Water     | `#55a5a5` | drop, middle wave                |
| Foam      | `#a5f5f5` | text, loud bars, front wave, splash |

| Device state | Animation |
|--------------|-----------|
| Listening    | 17 mirrored bars. The newest microphone level is in the middle and older levels travel outward, so each word ripples across the screen. Loud bars get bright caps. |
| Speaking     | Three sine waves of different lengths and speeds, tapered at the edges. Their height follows the voice being played. |
| Idle         | A drop swells at the top, falls, splashes two droplets and leaves three fading rings on still water. Loops every 3.6 s. |
| Anything else (Wi-Fi setup, connecting, activating, upgrading) | The stock emoji screen. |

The status text at the top and the subtitles at the bottom stay on screen.
The animation pauses when the power-save timer puts the screen to sleep.

How it works:

- `audio_level.h`: `LevelMeterEs8311AudioCodec` wraps the ES8311 codec and
  measures the loudness (RMS, -60 to 0 dBFS mapped to 0..1) of every block of
  microphone input and speaker output.
- `wave_lcd_display.cc`: `WaveLcdDisplay` extends `SpiLcdDisplay`. An LVGL
  timer runs at 25 fps, reads the device state and the two levels, smooths them
  (fast attack, slow release) and redraws a single LVGL object with lines,
  rounded rectangles and triangles. Nothing is buffered, so it fits the C3's
  RAM without PSRAM.
- All of it lives in this board folder. No core firmware file is changed.

## Set up ESP-IDF 6 (WSL Ubuntu)

The firmware needs ESP-IDF 6.0.1 or later. Use the `release/v6.1` branch,
not the `v6.1` tag (the tag has an ESP32-C3 Wi-Fi bug, see upstream issue #2344).

These steps work without `sudo`; ESP-IDF downloads its own cmake and ninja.

```sh
mkdir -p ~/esp && cd ~/esp
git clone -b release/v6.1 --recursive --shallow-submodules --depth 1 \
    https://github.com/espressif/esp-idf.git
cd esp-idf
./install.sh esp32c3
# If idf.py later says "cmake must be available on the PATH":
. ./export.sh && python3 tools/idf_tools.py install cmake ninja
```

Get the firmware:

```sh
mkdir -p ~/projects/xiaozhi && cd ~/projects/xiaozhi
git clone https://github.com/marioguzzzman/xiaozhi-esp32.git
cd xiaozhi-esp32
git checkout toy-ai-core-c3-1.54-waves
```

## Build

Open a shell, load ESP-IDF, then build:

```sh
. ~/esp/esp-idf/export.sh
cd ~/projects/xiaozhi/xiaozhi-esp32
python3 scripts/build.py spotpear/toy-ai-core-c3-1.54
```

The first build takes several minutes. The results are in `build/`:

- `build/merged-binary.bin`: one full image (bootloader, partitions, app,
  assets) to write at address `0x0`.
- `build/xiaozhi.bin`: the app alone, for OTA or quick re-flashes.

Alternative, by hand: `idf.py set-target esp32c3`, then `idf.py menuconfig` →
Xiaozhi Assistant → Board Type → *Spotpear Toy-AI-Core ESP32-C3 1.54*, then
`idf.py build`.

## Back up and flash

The board is easiest to flash from Windows, where it already appears as a COM
port, so there is no need to pass USB into WSL.

Install esptool once (Windows PowerShell):

```powershell
python -m pip install --user esptool
```

Find the port (the board shows as "USB JTAG/serial debug unit", for example COM3),
and check the connection:

```powershell
python -m esptool --chip esp32c3 -p COM3 flash-id
```

Back up the whole 16 MB flash before the first flash (about 80 seconds):

```powershell
python -m esptool --chip esp32c3 -p COM3 -b 921600 read-flash 0 ALL factory-backup.bin
```

Flash the merged image. From Windows, the WSL build folder is at
`\\wsl.localhost\Ubuntu-22.04\home\<user>\projects\xiaozhi\xiaozhi-esp32\build\`:

```powershell
python -m esptool --chip esp32c3 -p COM3 -b 921600 write-flash 0x0 merged-binary.bin
```

Writing the merged image erases saved Wi-Fi networks and settings. To keep
them when re-flashing only code changes, write just the app at the `ota_0`
offset shown in `build/partition_table/partition-table.bin` (`idf.py partition-table`
prints it), or use `idf.py app-flash` from WSL.

### Flashing from WSL instead

Pass the board into WSL with [usbipd-win](https://github.com/dorssel/usbipd-win)
(an administrator PowerShell is needed once for `bind`):

```powershell
usbipd list                      # find the "USB JTAG/serial debug unit" BUSID, e.g. 1-7
usbipd bind --busid 1-7          # admin, once
usbipd attach --wsl --busid 1-7
```

Then in WSL: `idf.py -p /dev/ttyACM0 flash monitor`. Detach afterwards with
`usbipd detach --busid 1-7` so Windows sees the port again.

## First boot

1. The screen shows the stock UI and the device opens a Wi-Fi hotspot named
   `Xiaozhi-XXXX`. Join it from a phone and open http://192.168.4.1 to enter
   your Wi-Fi.
2. After it connects, it shows a 6-digit activation code. Add the device with
   that code in the xiaozhi console (https://xiaozhi.me). A full flash gives the
   device a new identity, so a board bound before needs binding again.
3. Once activated it goes idle and the water drop starts. Click BOOT to talk:
   the bars follow your voice; when it answers, the waves follow its voice.

To watch the log: `idf.py -p /dev/ttyACM0 monitor` in WSL, or any serial
terminal at 115200 baud on the COM port.

## Restore the factory firmware

```powershell
python -m esptool --chip esp32c3 -p COM3 -b 921600 write-flash 0x0 factory-backup.bin
```

Spotpear also publishes their factory images on the wiki
(`Toy-AI-Core-C3-1.54-EN-1.bin`, `Toy-AI-Core-C3-1.54-CN.bin`).

## Changing the animations

Everything is in `wave_lcd_display.cc`:

| What                     | Where |
|--------------------------|-------|
| Palette                  | `kInk`, `kDeep`, `kTeal`, `kWater`, `kFoam` at the top |
| Frame rate               | `kFrameMs` (40 ms = 25 fps) |
| How fast bars travel out | `kHistoryMs` |
| Number of bars           | `kBars` in `wave_lcd_display.h` |
| Responsiveness           | the attack/release values in `Tick()` (`Follow(...)`) |
| Mic sensitivity          | the -60 dB floor in `audio_level.h` (`BlockLevel`) |
| Wave shapes              | the `waves[]` table in `DrawSpeaking()` (cycles, speed, height, color, width) |
| Drop timing              | `kForm`, `kFall`, `kRipple` in `DrawIdle()` |
| Which states animate     | the `switch` in `Tick()` |

After a change, rebuild and flash only the app to keep Wi-Fi settings:
`idf.py -p /dev/ttyACM0 app-flash` from WSL.

## Keeping the fork up to date

```sh
git remote add upstream https://github.com/78/xiaozhi-esp32.git   # once
git fetch upstream
git checkout toy-ai-core-c3-1.54-waves
git rebase upstream/main
```

The board touches only two shared files (`main/Kconfig.projbuild` and
`main/CMakeLists.txt`, one entry each), so conflicts are rare. After a rebase
or an ESP-IDF update, run `idf.py fullclean` before building.

## Troubleshooting

| Problem | Fix |
|---------|-----|
| `"cmake" must be available on the PATH` | `python3 $IDF_PATH/tools/idf_tools.py install cmake ninja`, then `. ./export.sh` again |
| esptool can't open COM3 | Close any serial monitor; if the board is attached to WSL, `usbipd detach --busid <id>` |
| Can't connect / stuck flashing | Hold BOOT, tap the power/reset (or replug USB), release BOOT, retry |
| Log repeats "ES8311 not detected" | Wrong firmware for this board; flash the factory backup |
| Colors look negative | `esp_lcd_panel_invert_color` in the board file must stay `true` for this panel |
| Animation stuck on emoji | The device is not idle/listening/speaking yet (Wi-Fi setup or activation); finish setup |
