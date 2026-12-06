# Persona archive

The assistant's personality is set by a role prompt on the xiaozhi.me server,
not in this firmware. This folder keeps every version of that prompt, so the
changes can be compared and rolled back.

| Version | Date | Status | What changed |
|---------|------|--------|--------------|
| [v1 · Voice Research Companion](v1-voice-research-companion.md) | 2026-12-06 | Draft | Curious research partner instead of a comforting friend. Asks one deep question at a time, uses the voice report and the spectrogram as instruments, treats its own synthetic voice as part of the research, answers in English, Spanish or French |
| [v0 · Warm and Sweet Friend](v0-warm-sweet-friend.md) | before 2026-12-06 | Replaced once v1 is applied | The original prompt |

## Applying a version

1. Open [xiaozhi.me](https://xiaozhi.me), go to the console and open the
   agent your device is bound to ("Configure role").
2. Replace the role description with the text inside the code block of the
   version file.
3. Pick the voice (TTS) in the same page; the prompt doesn't choose it.
4. Save, then restart the device or start a new conversation.
5. Mark the version as applied in the table above.

To change the prompt, add a new `vN-name.md` file instead of editing an old
one, and add a row to the table.

## Why it's in the firmware repo

The device tools the prompt refers to (`self.audio.get_voice_report`,
`self.screen.set_visual_mode`) live in this firmware, so the two change
together. See [DECISIONS.md](../main/boards/spotpear/toy-ai-core-c3-1.54/DECISIONS.md).
