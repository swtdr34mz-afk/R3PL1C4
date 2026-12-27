# R3PL1C4 · SWTD AUDIO

**Sound design training with your own synth.** R3PL1C4 plays you a target sound, you rebuild it on your hardware
(or any synth), and it tells you how close you got and what to change next: *"Filter too open: turn the cutoff
down about half an octave."* *"Attack too short."* *"Add vibrato: LFO to pitch, about 5.5 Hz."*
Spoken "replica". Free, offline, no account, no tracking.

![R3PL1C4](docs/screenshot.png)

**Download:** [Releases](https://github.com/swtdr34mz-afk/R3PL1C4/releases) ·
**Bugs & ideas:** [Discord](https://discord.gg/QEp8KqBcdG) · **Support:** [Ko-fi](https://ko-fi.com/swtdr34mz) ·
**All tools:** [SWTD AUDIO](https://swtdr34mz-afk.github.io/SWTD.audio/)

## How it works

1. **Connect.** Put R3PL1C4 on the track where your synth comes in (its audio input). In the app (macOS, Linux)
   pick your interface's input under **AUDIO / MIDI**.
2. **Listen.** Pick a target and press **LISTEN** (or the space bar).
3. **Rebuild.** Turn the knobs on your synth, play the key shown on the card and hold it until the bar is full.
   R3PL1C4 hears the note, scores it and shows the next moves.

It only listens to the sound, so it works with every synth: analog, digital, plugins, modular.

## What it hears

| Aspect | What it means on your synth | From level |
|---|---|---|
| Pitch | the right note and octave | 1 |
| Waveform | sine / triangle / square (hollow) / saw (full) | 1 |
| Brightness | filter cutoff | 1 |
| Resonance | filter resonance / emphasis | 2 |
| Attack, decay / sustain, release | the amp envelope | 2 |
| Filter envelope | how much and how fast the filter closes | 3 |
| Vibrato | LFO to pitch: depth and speed | 3 |
| Noise | the noise source | 3 |
| Detune | a second oscillator a few cents off, chorus | 4 |

The target and your try go through exactly the same analysis, so differences between synths (filter types,
envelope curves) matter less than you'd think.

## Levels, stars, endless

- **32 targets in four levels:** BASICS, SHAPE, MOTION, PRO. Each level adds what is scored.
- **Stars:** 75 % = one, 85 % = two, 93 % = three. **HINT** shows the recipe, the target then gives at most two.
- **Endless mode** makes a new target for the level you're on, as often as you like.
- **Your sample:** drop a recording of one note (WAV, AIFF, FLAC, OGG) on the window and rebuild that.

## Modes

- **EARS** (default): you play the note, R3PL1C4 waits for it.
- **AUTO-PLAY**: R3PL1C4 plays the note itself over MIDI (**TRY**), **LOOP** keeps trying every couple of seconds
  while you turn knobs. Route R3PL1C4's MIDI out to your synth (Bitwig, Reaper, Cubase, FL Studio and the app can;
  Ableton Live and Logic don't pass MIDI from effects).
- **KEY** moves all targets up or down, e.g. for a synth that only plays higher notes.
- **MONITOR** passes your synth through (off in the app, where you hear it through your interface).

## 0MN1 LINK

[0MN1](https://swtdr34mz-afk.github.io/0MN1/) (the synth editor in your browser) connects to R3PL1C4 on this
computer: its R3PL1C4 panel shows the target, the match and the tips next to the editor, and plays your synth after
every knob you turn in 0MN1, so the score follows you live. R3PL1C4 only listens on 127.0.0.1 (ports 47310-47313),
never on the network.

## Install

- **macOS:** open the `.pkg`. If macOS says it cannot check it: *System Settings → Privacy & Security* → *Open Anyway*.
- **Windows:** unzip, put `R3PL1C4.vst3` into `C:\Program Files\Common Files\VST3\`.
- **Linux:** unpack; VST3 to `~/.vst3`, LV2 to `~/.lv2`, or run the app `R3PL1C4`.
- Or install and update it with [P0RT4L](https://swtdr34mz-afk.github.io/#p0rt4l).

## Build

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release        # core tests (analysis, scoring, every target)
```

`core/` is plain C++ (reference synth, analysis, scoring, the training), `app/` the JUCE plugin,
`tools/Snap.cpp` takes pictures of the window for reviews (`-DR3_SELFTEST=ON`).
