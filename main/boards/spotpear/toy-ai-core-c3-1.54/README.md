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
| Ink       | `#050505` | background (also behind the status text and subtitles) |
| Deep blue | `#050555` | quiet spectrogram cells          |
| Teal      | `#055555` | low band wave, outer rings       |
| Water     | `#55a5a5` | mid band wave, ripple source     |
| Foam      | `#a5f5f5` | text, high band wave, new rings  |

| Listening | Speaking | Spectrogram | Idle |
|:---------:|:--------:|:-----------:|:----:|
| ![Listening](screenshots/listening.png) | ![Speaking](screenshots/speaking.png) | ![Spectrogram](screenshots/spectrogram.png) | ![Idle](screenshots/idle.png) |

Earlier versions of these screens, from the first blue-bar design on, are in
the [archive](archive/README.md).

| Device state | Animation |
|--------------|-----------|
| Listening    | Your voice from the microphone: three **dotted** waves, one per frequency band, flowing right to left. |
| Speaking     | The machine's voice: the same three bands as **solid** waves, flowing left to right. |
| Idle         | Ripples seen from above: a ring is born at the center every second, spreads to the edge of the screen and fades from foam to teal, while the center point pulses. |
| Anything else (Wi-Fi setup, connecting, activating, upgrading) | The stock emoji screen. |

Both voices use the same bands and colors, so you can compare them:

| Wave  | Color | Band          | What it shows in a voice |
|-------|-------|---------------|--------------------------|
| Thick, long, slow | Teal  | below ~400 Hz | the fundamental: pitch and body of the voice (strong on vowels and deep voices) |
| Middle            | Water | ~400-2000 Hz  | vowels and formants (changes between "a", "e", "o"...) |
| Thin, short, fast | Foam  | above ~2000 Hz | consonants and breath ("s", "t", "f", "sh") |

Each wave's height is the loudness of its band in the last ~60 ms audio block
(-60 dB = flat, 0 dB = full height). Heights rise within a frame or two and fall in
about a quarter of a second; when blocks stop arriving for 120 ms the waves settle flat, so
pauses read clearly. The motion speeds up a little with loudness. Pitch itself
(the exact note) is not measured; it shows only indirectly as energy moving
between the low and mid bands.

### Spectrogram mode

A second look for listening and speaking: a scrolling spectrogram of the last
~5 seconds. Time runs right to left (newest on the right), frequency goes up
(24 log-spaced rows from 200 Hz to 7.5 kHz), and loudness is color, from black
through deep blue, teal and water to foam. The strip under the columns shows
whose voice it was: dotted for you, solid for the machine. A new column is
added every 80 ms.

It is low resolution on purpose (60 × 24 cells of 4 × 6 px): enough to see
syllables, pauses, consonant hiss and pitch moving up or down, not single
harmonics. A 256-point fixed-point FFT runs on each audio block only while this
mode is on.

#### How to read it

Think of it as sheet music drawn by the sound itself: time runs left to right,
and higher on the screen means a higher-pitched part of the sound.

The 24 rows are spaced like piano keys (each row is about 16% higher in
frequency than the one below), so the screen splits roughly like this:

| Part of the screen | Frequencies | What shows there |
|--------------------|-------------|------------------|
| Bottom 5 rows | 200–400 Hz | The voice's own pitch and body. A deep voice lives low here; a higher voice reaches the top of this zone |
| Middle (rows 6–15) | 400 Hz–2 kHz | Vowels. Each vowel has its own pattern of bright bands (formants): "a" sits lower, "i" and "e" spread higher |
| Top third (rows 16–24) | 2–7.5 kHz | Consonants and breath: "s", "sh", "f", "t" and airy voices |

What to look for:

- **Syllables** are bright vertical blocks; the dark columns between them are
  pauses. Short gaps are breaths between words, long ones are the end of a phrase.
- **Intonation** shows as the bright bands drifting up or down across a
  syllable. A question usually rises at the end; a statement falls.
- **Hiss** ("s", "sh") is a patch at the top with little underneath, because
  there is no voiced tone in it.
- **Loudness** is brightness: foam is loud, deep blue is quiet. Whispering
  shows mostly in the top rows and the middle, with little at the bottom.
- **Voice character**: a "warm" or "dark" voice keeps most of its energy in the
  bottom and middle; a "bright" or "thin" voice has more in the upper middle and
  top. The assistant's synthetic voice tends to look more regular than yours,
  with evenly spaced syllables and smooth pitch.
- **Who spoke**: the strip underneath is dotted while you talk and solid while
  the assistant talks.

The resolution is too coarse to see individual harmonics or name a musical
note, so read it for shape and rhythm, not exact pitch.

### Voice report: the assistant can read how voices sounded

The board keeps a rolling memory of the conversation's sound (about 16 s of
speech per side; silences are not stored) and hands a summary to the assistant
through a device tool, `self.audio.get_voice_report`. Ask "how did my voice
sound?", "was I speaking fast?" or "compare your voice and mine" and it answers
from measurements instead of guessing. Per turn it reports:

- **loudness** (median and how much it varies)
- **pitch** (median, range in semitones, rising or falling overall, how much was voiced)
- **tone balance** (share of low, mid and high bands: warm, balanced or bright)
- **pace** (syllables per second) and **pauses** inside the turn

Your microphone is recorded only while the device is listening to you, not
while it waits for the wake word. Words, emotion and accent are not measured,
and the labels are rough thresholds that still need calibrating on real voices.
`make -C main/boards/spotpear/toy-ai-core-c3-1.54/tools/screenshots report-test`
prints the report for synthetic voices with known pitch and pace. The code is
in `voice_report.h`.

#### How the voice report measures

All of it runs on the chip in integer or simple float math, on the raw 16-bit
audio at 24 kHz, separately for the microphone and the speaker.

- **Frames.** The audio is cut into 100 ms frames. A frame quieter than
  -50 dBFS counts as silence and is not stored; pauses are the time gaps
  between stored frames. Each stored frame keeps 8 bytes (time, pitch,
  loudness, two band shares, syllable count); 160 frames per side.
- **Loudness.** RMS (root mean square) of the frame in dBFS (decibels below
  digital full scale). Per turn: the median, and the spread between the 10th
  and 90th percentile. Labels: under 6 dB "steady", under 14 dB "some
  dynamics", otherwise "very dynamic".
- **Pitch (fundamental frequency, F0).** Time-domain autocorrelation: the audio
  is decimated to about 6 kHz by averaging groups of 4 samples, then the last
  256 samples (about 43 ms) are compared with delayed copies of themselves
  for delays matching 70-400 Hz, using normalized autocorrelation. If the best
  match is below 0.55 the frame is "unvoiced" (breath, hiss, noise). Otherwise
  the first peak within 85% of the best is taken (avoids octave errors) and
  refined by parabolic interpolation. Per turn: median, 10th-90th percentile
  range in semitones (12 x log2 of the ratio), and the trend as the median of
  the last third of voiced frames against the first third. Labels: range under
  3 semitones "monotone", under 7 "normal melody", otherwise "very
  expressive"; trend over +1.5 semitones "rising", under -1.5 "falling".
- **Tone balance.** The same crossover filters as the waves: cascaded one-pole
  low-pass filters (12 dB/octave) at 400 Hz and 2 kHz split the signal into
  low, mid and high bands. Their energies are weighted +0 / +6 / +14 dB
  (a fixed pre-emphasis, since voices have less energy up high) and shown as
  shares. Labels: low over 50% "warm, dark", high over 35% "bright, airy or
  hissy", otherwise "balanced". This is a coarse spectral-tilt measure, close
  in spirit to a spectral centroid.
- **Pace.** Onset detection: every 10 ms a fast loudness envelope is compared
  with a slow one (exponential smoothing, about 80 ms). A jump of more than
  6 dB above the slow envelope counts as a syllable onset, re-armed when it
  falls back. Syllables per second = onsets / turn length. Labels: under 3
  "slow", under 5.5 "moderate", otherwise "fast".
- **Turns.** Frames of one side separated by more than 1.5 s of silence start a
  new turn; turns under 0.3 s of sound are dropped. Gaps of 0.3 s or more
  inside a turn are counted as pauses.

Test on synthetic voices (`make report-test`): a rise from 130 to 180 Hz read
as +5.3 semitones (true +5.6), a fall from 226 to 182 Hz as -3.4 (true -3.8).
The thresholds are common rules of thumb, not calibrated on your voice yet.

The assistant's personality lives on xiaozhi.me, not here; its versions are
archived in [`persona/`](../../../../persona/README.md).

### Switching modes by voice

The board adds a device tool, `self.screen.set_visual_mode` (`waves` or
`spectrogram`), which the assistant sees. Say "show the spectrogram" or "switch
back to the waves". The choice is saved (NVS namespace `toy_screen`, key
`visual`) and survives restarts.

Why things are built this way: see [DECISIONS.md](DECISIONS.md).

The status text at the top and the subtitles at the bottom sit directly on the
dark background, with no bar behind them. The animation pauses when the
power-save timer puts the screen to sleep.

The screenshots are 2x renders of the real drawing code made on a computer
(see [Regenerating the screenshots](#regenerating-the-screenshots)), not photos
of the screen. On the device the animations move at about 25 fps.

How it works:

- `voice_analysis.h`: the analysis, plain C++ shared with the screenshot tool:
  `BandMeter` (three bands) and `SpectrumAnalyzer` (FFT, 24 rows).
- `audio_level.h`: `LevelMeterEs8311AudioCodec` wraps the ES8311 codec and
  splits every block of microphone input and speaker output into the three
  bands with integer crossover filters (two one-pole low-passes at 400 Hz and
  2 kHz, 12 dB/octave), then measures each band's RMS level. The C3 has no FPU,
  so it is all fixed point; it costs about 1% of the CPU for both streams. Mid
  and high get +6 and +14 dB so the three bands move in a similar range.
- `wave_renderer.cc`: the drawing itself, plain LVGL with no ESP-IDF code, so it
  also builds on a computer for the screenshots. Lines, rounded rectangles and
  ring borders only; nothing is buffered, so it fits the C3's RAM without PSRAM.
- `wave_lcd_display.cc`: `WaveLcdDisplay` extends `SpiLcdDisplay`. An LVGL
  timer runs at 25 fps, reads the device state and the band levels of the
  stream that matters (mic while listening, speaker while speaking), holds them
  between audio blocks, smooths them, computes the wave points once per frame
  and redraws only the part of the screen that moves.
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

| What                     | Where |
|--------------------------|-------|
| Palette                  | `Ink()`, `Deep()`, `Teal()`, `Water()`, `Foam()` in `wave_renderer.h` |
| Band colors and widths   | `colors[]` and `widths[]` in `DrawBands()` |
| Wave shapes              | `cycles[]`, `speeds[]`, `scale[]` in `Update()` (`wave_renderer.cc`) |
| Dot spacing (listening)  | the `i += 2` loop in `DrawBands()` |
| Band crossovers          | 400 Hz and 2000 Hz in `BandMeter` (`audio_level.h`) |
| Band balance             | the 0 / +6 / +14 dB gains in `BandMeter::Process()` |
| Ripple timing            | `kSpawnMs` (a new ring every N ms) and `kLifeMs` (how long a ring lives) in `DrawIdle()` |
| Frame rate               | `kFrameMs` in `wave_lcd_display.cc` (40 ms = 25 fps) |
| Silence detection        | `kMissedFramesForSilence` in `wave_lcd_display.cc` |
| Responsiveness           | the attack/release values in `Tick()` (`Follow(...)`) |
| Sensitivity              | the -60 dB floor in `BandMeter::ToLevel()` |
| Spectrogram range/scale  | 200 Hz-7.5 kHz, 50 dB scale and +12 dB tilt in `SpectrumAnalyzer` |
| Spectrogram speed        | `kFramesPerColumn` in `wave_lcd_display.cc` (2 = a column every 80 ms) |
| Spectrogram cell size    | `kSpecCols`, `kSpecRows` in `wave_renderer.h`, `kCellW`/`kCellH` in `DrawSpectrogram()` |
| Which states animate     | the `switch` in `Tick()` |
| Text and bar backgrounds | `ApplyPalette()` in `wave_lcd_display.cc` |

After a change, rebuild and flash only the app to keep Wi-Fi settings:
`idf.py -p /dev/ttyACM0 app-flash` from WSL.

### Regenerating the screenshots

`tools/screenshots` builds a small desktop program from the firmware's own LVGL
(9.5), fonts and `wave_renderer.cc`, lays out the screen like the firmware does
and writes `screenshots/*.png`. It needs one firmware build first (for
`managed_components/`) and a host `gcc`/`g++`:

```sh
make -C main/boards/spotpear/toy-ai-core-c3-1.54/tools/screenshots
```

The sample levels, texts and times for each picture are at the bottom of
`tools/screenshots/screenshots.cc`.

`make archive` in the same folder re-renders version 1 into `archive/` from
a frozen copy of its drawing code (`archive_v1.cc`). Later versions in the
[archive](archive/README.md) are the screenshots committed with each version.
When the visuals change again, copy the old screenshots into `archive/` as the
next version before regenerating, and add a section to `archive/README.md`.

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
| Black looks grey and dark blue looks bright in phone photos | The camera brightens the dark screen; compare with the screenshots instead |
| Animation stuck on emoji | The device is not idle/listening/speaking yet (Wi-Fi setup or activation); finish setup |
