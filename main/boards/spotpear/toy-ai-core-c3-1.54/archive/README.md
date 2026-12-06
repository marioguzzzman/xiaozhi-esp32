# Archive: every version of the screen

A record of how the visuals changed, oldest first. Each version links to its
commit, so you can check out the exact code behind it. The reasons for every
change are in [DECISIONS.md](../DECISIONS.md).

How these pictures were made:

- **v1** was never captured by the screenshot tool, which came later. Its
  pictures are re-rendered by [`tools/screenshots/archive_v1.cc`](../tools/screenshots/archive_v1.cc),
  a frozen copy of v1's drawing code and screen layout (`make archive` in that folder).
- **v2 and v3** are the screenshots committed with each version, taken out of
  the git history.
- **v4** is the current version. Only its new screen is stored here; the rest
  are unchanged from v3.

All of them use the same made-up levels and subtitles, so the versions can be
compared side by side. On the device the animations move with the voice.

## v4 · Spectrogram mode (current)

2026-12-06 · [`42979e4`](https://github.com/marioguzzzman/xiaozhi-esp32/commit/42979e4)

| Spectrogram (new) | Listening | Speaking | Idle |
|:---:|:---:|:---:|:---:|
| ![v4 spectrogram](v4-spectrogram.png) | ![v3 listening](v3-listening.png) | ![v3 speaking](v3-speaking.png) | ![v2 idle](v2-idle.png) |
| last ~5 s of voice, low tones at the bottom | unchanged from v3 | unchanged from v3 | unchanged from v2 |

A second display mode, chosen by voice ("show the spectrogram" / "go back to
the waves"). The strip at the bottom is dotted for your voice and solid for
the assistant's.

## v3 · Three frequency bands

2026-12-06 · [`2ea8de6`](https://github.com/marioguzzzman/xiaozhi-esp32/commit/2ea8de6)

| Listening | Speaking | Idle |
|:---:|:---:|:---:|
| ![v3 listening](v3-listening.png) | ![v3 speaking](v3-speaking.png) | ![v2 idle](v2-idle.png) |
| your voice, dotted | the assistant's voice, solid | unchanged from v2 |

Both directions now show the same thing: three waves for low tones, the middle
range (vowels) and high tones (consonants), each driven by its own band of the
audio. Mic and speaker differ by line style and travel direction. The v2 bars
are gone.

## v2 · Dark background, ripples

2026-12-06 · [`5977039`](https://github.com/marioguzzzman/xiaozhi-esp32/commit/5977039)

| Listening | Speaking | Idle |
|:---:|:---:|:---:|
| ![v2 listening](v2-listening.png) | ![v2 speaking](v2-speaking.png) | ![v2 idle](v2-idle.png) |
| bars, unchanged | waves, unchanged | rings seen from above |

After the first photo of the device: the blue bars behind the text were
removed so the text sits on the dark background, and the idle drop became a
wave seen from above, rings spreading from the center. The animation area grew
to the full screen.

## v1 · First animations

2026-12-06 · [`451ef96`](https://github.com/marioguzzzman/xiaozhi-esp32/commit/451ef96)

| Listening | Speaking | Idle: drop | Idle: splash |
|:---:|:---:|:---:|:---:|
| ![v1 listening](v1-listening.png) | ![v1 speaking](v1-speaking.png) | ![v1 idle drop](v1-idle-drop.png) | ![v1 idle splash](v1-idle-splash.png) |
| mirrored bars, mic loudness travelling outward | three sine waves following one volume level | a drop falls... | ...and splashes, with rings seen from the side |

The first version on the device. Status and subtitle sat on deep-blue bars, as
in the stock firmware layout. Speaking followed only the overall volume, not
the shape of the voice.
