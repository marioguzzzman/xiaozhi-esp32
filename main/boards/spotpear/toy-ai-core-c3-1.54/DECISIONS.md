# Decisions log

Choices made while building the voice visuals for the Spotpear Toy-AI-Core
ESP32-C3 1.54" board, newest last. Each entry says what was decided, why, and
what was left out.

## 2026-12-06 · Setup

**Fork of 78/xiaozhi-esp32, work on branch `toy-ai-core-c3-1.54-waves`.**
Keeps upstream `main` clean for syncing; everything for this board lives in
`main/boards/spotpear/toy-ai-core-c3-1.54/` plus one entry each in
`main/Kconfig.projbuild` and `main/CMakeLists.txt`, so rebases rarely conflict.

**ESP-IDF `release/v6.1` (6.1.1) in WSL Ubuntu 22.04, no sudo.**
The firmware requires IDF 6.0.1+ and recommends the `release/v6.1` branch over
the `v6.1` tag, which has an ESP32-C3 Wi-Fi bug (upstream #2344). cmake and
ninja come from ESP-IDF's own tools because the WSL user has no sudo.

**Board config ported from Spotpear's own source.**
Upstream has no config for this board. Spotpear's xiaozhi-esp32 2.0.3 zip has
`toy-ai-core-c3-1.54` (ES8311, ST7789 on SPI). Pins kept exactly; code updated
to the current board API. Added the Xmini C3's ES8311 chip-ID check before the
permanent `VDD_SPI_AS_GPIO` eFuse write (the fuse was already set on this board).

**Flash from Windows with esptool, not through WSL.**
The board already appears as COM3 on Windows; passing USB into WSL needs
usbipd and an admin step. Full 16 MB factory backup taken before the first flash.
Later updates flash only the app (`0x20000`) and reset `otadata`, so Wi-Fi and
activation survive.

## 2026-12-06 · First animations

**All visuals are board-local.** `WaveLcdDisplay` extends `SpiLcdDisplay`;
audio is measured by wrapping the ES8311 codec (`LevelMeterEs8311AudioCodec`).
No core firmware file changes, per the repo's AGENTS.md rule that core code must
not depend on a board.

**Palette: lospec 5yan** (`#050505 #050555 #055555 #55a5a5 #a5f5f5`), black background.

**Drawn with LVGL primitives, no image buffers.** The C3 has no PSRAM and
~30 KB free RAM at the low point, so lines, rounded rectangles and ring borders
are drawn directly each frame. 25 fps timer; only the moving band is redrawn.

## 2026-12-06 · Feedback round 1 (photo of the screen)

**Removed the blue top and bottom bars; text sits on the black background.**

**Idle: ripples seen from above instead of a falling drop.** Rings born at the
center every second, spreading and fading teal-ward.

**Screenshots are rendered on a computer from the firmware's own code.**
`tools/screenshots` builds the same LVGL 9.5, fonts and `wave_renderer.cc` for
the desktop. Real device captures were not possible: an LVGL snapshot needs
~115 KB, more than the free RAM. The drawing code was split out of the display
class (`wave_renderer.cc`, plain LVGL) to make this possible.

**Note on phone photos:** the camera brightens the dark IPS screen, so black
looks grey-green and deep blue looks bright blue. The screenshots show the
real colors.

## 2026-12-06 · Feedback round 2 (does it follow the voice?)

**Three frequency bands instead of one loudness value.** Low (<400 Hz, pitch and
body), mid (400–2000 Hz, vowels), high (>2 kHz, consonants). Each of the three
waves follows one band.
- Integer one-pole crossovers, not FFT or float biquads: the C3 has no FPU;
  this costs ~1% CPU for both streams.
- Mid +6 dB and high +14 dB so normal speech moves all three similarly
  (estimated, to be tuned on real conversations).

**Same bands for the microphone, distinguished by style, not color.**
Listening (you) = dotted waves moving right to left; speaking (machine) = solid
waves moving left to right. Same colors per band, so the two voices can be
compared directly.

**Flutter fix.** Audio blocks arrive every 60 ms (speaker) while frames come every
40 ms; levels are now held between blocks and count as silence only after
120 ms without blocks.

**Wave points computed once per frame**, not in LVGL's draw callback, which runs
once per 20-line strip (soft-float `sinf` is expensive on the C3).

**Not done: pitch tracking.** Pitch shows only indirectly (energy moving between
low and mid). Could be added later with autocorrelation.

## 2026-12-06 · Spectrogram mode and voice switching

**Second visual mode: low-resolution spectrogram, kept alongside the waves.**
60 columns × 24 log-spaced rows (200 Hz–7.5 kHz), 4×6 px cells, a column every
80 ms (~5 s of history), colored through the 5yan palette. A strip under the
columns marks whose voice it was: dotted for you, solid for the machine.
- 256-point fixed-point FFT with a Hann window; rows take the loudest bin in
  their range, 50 dB scale tilted +12 dB toward high frequencies.
- Runs only in spectrogram mode; its ~3 KB per stream is allocated on first use.
- Drawing issues only the rows inside the strip LVGL is rendering and merges
  equal-color runs into one rectangle; the area redraws 12.5 times per second.
- Too coarse for single harmonics; shows syllables, pauses, consonant hiss and
  rising or falling pitch as moving bands. Higher resolution was rejected for
  RAM and CPU (Wi-Fi, Opus and wake word share the single core).

**Switch by voice through a device MCP tool, `self.screen.set_visual_mode`**
(`waves` | `spectrogram`), so you can tell the assistant "show the spectrogram".
The choice is saved in NVS (namespace `toy_screen`, key `visual`).
A BOOT double-click toggle was considered and left out: the button's single
click already starts/stops a chat and would fire on the first click too.

**Spectrogram screenshot uses synthetic voices** (harmonics with vowel
formants, pitch glides and noise bursts) run through the firmware's own
`SpectrumAnalyzer`, since real audio can't be captured into the desktop tool.

**Project README in `.github/README.md`.** GitHub shows it on the repo page
instead of upstream's root README, and upstream's README.md stays untouched,
so syncing with upstream doesn't conflict.

## 2026-12-06 · Archive of the visuals

**Every version of the screen is kept in [`archive/`](archive/README.md)**, one
section per version with its date and commit, newest first.
- v1 (blue bars, falling drop) predates the screenshot tool, so it is
  re-rendered by `tools/screenshots/archive_v1.cc`, a frozen copy of v1's
  drawing code and layout. Re-rendering from the code was chosen over a
  photo so it matches the other pictures pixel for pixel in size and samples.
- v2 and v3 are the screenshots committed with them, taken from git history.
- Screens that did not change in a version point to the older image instead
  of storing a duplicate.

**The screenshot PNGs are now zlib-compressed** (about 690 KB to 5–8 KB
each), so keeping a history of images costs almost nothing in the repo.

## 2026-12-06 · Voice report and persona archive

**The assistant gets a measured voice report, not the audio itself.** The
xiaozhi.me assistant only receives transcribed text, so it can't tell how
something was said. The board now measures both streams and the device tool
`self.audio.get_voice_report` returns a short text summary per turn
(loudness, pitch and intonation, tone balance, pace, pauses).
- Text over a picture of the spectrogram: the image path (camera upload) costs
  too much RAM on the C3, and numbers are clearer for a language model.
- Real listening (emotion, accent) needs an audio-capable model on a
  self-hosted server; left for the self-hosted server work.
- Pitch: autocorrelation on audio decimated to ~6 kHz, 70-400 Hz, every
  100 ms; the first peak within 85% of the best avoids octave errors. Desktop
  test on synthetic voices: true 130->180 Hz rising read as 133-187 Hz,
  +5.3 st (truth +5.6); 226->182 Hz falling read as -3.4 st (truth -3.8).
- Pace: syllable onsets from a 10 ms loudness envelope against a slow one.
- Memory: 160 frames x 8 bytes per stream plus a 1 KB pitch buffer
  (about 2.8 KB per stream); silence is not stored, pauses are time gaps.
- The mic is recorded only in the listening state (not during wake-word
  idle), so the report covers what was said to the assistant.
- Tone and pace labels are uncalibrated thresholds (the synthetic test voice
  reads "bright"); to revisit with real recordings.

**Tool descriptions were shortened.** The first build with the new tool
crashed with an out-of-memory abort while sending the tool list (the message
is built from several ~6 KB strings). Shorter descriptions, a 160-frame
history and a shorter report fixed it. Free RAM in a conversation now dips to
about 22 KB (was about 30 KB), so keep new tools and descriptions small.

**Persona prompts are archived in [`persona/`](../../../../persona/README.md)**,
one file per version, never edited in place. v0 is the original "Warm and
Sweet Friend"; v1 (draft) is a voice research companion that asks one deep
question at a time and uses the voice report and spectrogram as instruments.
The prompt lives on xiaozhi.me, so applying it is a manual paste.
