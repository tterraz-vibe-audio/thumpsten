<p align="center"><img src="doc/logo/logo_256.png" width="128" alt="Thumpsten logo"></p>

# Thumpsten

A kick generator for VST3, CLAP and LV2, and a standalone program, made for **hardstyle** and its
neighbours (rawstyle, hardcore, gabber). Each MIDI note plays a kick tuned to that note: a sine
(or a triangle, a saw, a square, or a mix) whose pitch falls fast from a high frequency down to the note, under a volume envelope, distorted
by **three saturation stages** with filters in between, plus a **punch**, a **swept resonant peak**
and a noise **click**.

![Thumpsten, Forge theme, Euphoric preset, a free curve moving the drive and an equalizer band](doc/captures/forge_euphoric.png)

## Features

- **Wave** of the body: sine, triangle, saw, square, and every mix of two neighbours (band-limited);
  the clean **Sub** stays a sine.
- **Pitch**: fall from **Start** to the note in **Time**, its **Curve** between exponential in
  hertz and exponential in octaves; **Tune** against the MIDI note.
- **Amp**: **Attack** (up to 200 ms), **Hold**, **Decay** (to -60 dB) and **Length** up to 3 s, **Fade**.
- **Punch**: a second oscillator (sine, triangle, saw or square, or white noise) whose pitch falls from **Start** to **End**
  whatever the note (or following it), with its own **Decay** and **Tone**; sent into stage 1, 2 or 3 (distorted
  from there on), after the stages (clean) or just before the clipper. Or the start of a **WAV file** instead of the
  oscillator, kept in the project and in your presets.
- **Three distortion stages**: Soft (tanh), Hard (clip), Fold (wave folder), Asym (even
  harmonics), each with **Drive** and a **parametric EQ** (low cut, four bells, high cut), before or after the distortion, drawn and
  edited on its response curve: distort, equalise, distort again.
- **Sweep**: a resonant peak falling from **Start** to **End** between stages 1 and 2, the screech
  of raw kicks.
- **Click**: a short band-passed noise burst, added after the stages or at any of the points of the punch.
- **Sub**: below **Split**, one fader for the body without distortion (**Dry**), one for the distorted kick
  (**Wet**), for a clean low end under a hard drive.
- **Modulation** of the tail: any settings swing back and forth at **Rate**, each between its own bottom and top values, for
  long or held tails.
- **Output**: low cut, gain and a clipper to 0 dBFS (soft or hard, always on).
- **Stereo**: **Width** of the mids and highs (the lows stay centred, and the mono sum too), a stereo click, stereo
  punch samples.
- **Mute, solo, bypass** of each part of the kick, to listen to it or export it alone.
- **Rendered** mode: each kick computed once and replayed (almost no CPU; the kicks of the last 16
  notes are cached). **Live** mode: the head is replayed, the tail runs live: **Sustain** (the tail
  holds while the key is down) and its **Release**, **Glide** of the held tail, **Legato** with **Portamento**,
  **Bend** (and the pitch wheel, 12 semitones each way) and automation of the drives and filters while the tail sounds. Both modes give the same
  samples, to the bit, when nothing of that is used.
- **Oversampling** to at least 352.8 kHz (8x at 44.1 and 48 kHz) and linear-phase half-band
  decimation: no audible aliasing from the saturations; 57 samples of latency at 48 kHz, reported to the host.
- **Curves drawn on the kick**: the volume of the output, that of the body before the stages, and six **free curves**, each moving any number of settings
  (dry/wet, drive and EQ of the stages, wave and pitch of the body, punch, sweep, sub, modulation, output), each
  setting between its own bottom and top values: an automation inside the kick, the same at every note, rendered in
  advance and saved in the presets; points, tension of each segment, held by the sustain.
- **Interface**: sections numbered in the order of the signal, the kick drawn with its pitch, the
  spectrum of its tail, **EXPORT WAV** (the kick at a note, to a file), an on-screen
  keyboard (**KEYS**); factory and user presets, **A/B** comparison, **RANDOM**, dark (Forge) and
  light (Steel) themes, tooltips everywhere, keyboard entry of values, resizable interface.
- **Standalone program**: the same window plus **PLAY** (the chosen note in a loop, one kick per beat, at the **TEMPO**
  set from 40 to 400 BPM), all the MIDI keyboards plugged in when it starts, and their play, stop and bank buttons
  (Mackie Control); WASAPI on Windows, JACK or ALSA on Linux.

![Steel theme, Raw preset, equalizer of stage 2 over the spectrum of its sound](doc/captures/steel_raw_live.png)

## Formats

| Platform | Formats |
|---|---|
| Windows 64-bit | VST3, CLAP, standalone program (installer included) |
| Linux x86-64 | VST3, CLAP, LV2, standalone program |

## Installation

**Windows**: run `Thumpsten-1.5.0-setup.exe` (VST3, optional CLAP, standalone program and user
manuals). Manually: copy the `thumpsten.vst3` folder to `C:\Program Files\Common Files\VST3\` and
`thumpsten.clap` to `C:\Program Files\Common Files\CLAP\`; `thumpsten.exe` runs from anywhere.

**Linux**: copy `thumpsten.vst3` to `~/.vst3/`, `thumpsten.clap` to `~/.clap/` or
`thumpsten.lv2` to `~/.lv2/`; `thumpsten` runs from anywhere (JACK if running, ALSA otherwise).

## Documentation

- **User manual**: [`doc/manual.pdf`](doc/manual.pdf) (English), [`doc/manuel.pdf`](doc/manuel.pdf)
  (French): every setting, the modes, the presets, tips, and a description of the algorithm, with
  figures computed by the engine itself (`doc/figures.py`, through `tools/render.cpp`).
- Developer notes (French): [`LISEZMOI.md`](LISEZMOI.md).

## Building

From Linux with MinGW-w64 (`-posix`), git, `libasound2-dev` (ALSA for the Linux standalone
program), and optionally NSIS: `./build.sh` clones DPF at the tested commit, applies `patches/`,
runs the tests, and builds the Windows and Linux binaries and the installer into `bin/`
(`BENCH=1 ./build.sh` also prints the cost of each preset). Tools: `build/render` writes a kick to a
WAV file (`render -l` lists the parameters), `tools/analyse_kick.py` measures pitch, level and
spectrum of kicks. The manuals need `python3-numpy`, `python3-matplotlib` and `pdflatex`:

```sh
./build.sh tests && cd doc && python3 figures.py
for m in manual manuel; do pdflatex $m.tex && pdflatex $m.tex && pdflatex $m.tex; done
```

## Tests

`tests/test_engine.cpp` (665 checks), built twice (strict, and with the plugin's `-O3
-ffast-math`): latency, determinism, rendered == live to the bit, pitch of the tail, aliasing,
sustain, glide, legato, bend, automation, punch, click, presets at 44.1 to 192 kHz.
`tests/test_player.cpp` (88 checks): MIDI to kicks, cache, legato, no allocation in the audio
thread. Also `tests/test_prefs.cpp` and `tests/test_user_presets.cpp`; an end-to-end check plays
the CLAP plugin in a minimal host (`tools/clap_host.cpp`). Steinberg's VST3 validator passes 47/47
on the Linux and Windows builds.

## Licence

GPL-3.0-or-later (`COPYING`). The binaries also contain DPF (ISC), NanoVG (zlib), pugl (ISC), the
CLAP (MIT) and LV2 (ISC) headers, the DejaVu Sans font, stb (public domain), and, in the standalone
program, RtAudio and RtMidi (MIT-style): their notices are in `THIRD_PARTY_LICENSES.txt`, shipped
with every download.
