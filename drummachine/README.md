# drummachine

Plays a drum loop through the speakers in realtime using the four drum models
from [Peaks](https://github.com/pichenettes/eurorack/tree/master/peaks/drums),
looping until you stop it. Same patterns and voices as
[drumloop](../drumloop/README.md), but streamed to the audio device instead of
written to a WAV file.

## Audio output on Windows

Playback goes through **WinMM `waveOut`**, the multimedia API built into
Windows. Nothing needs to be installed: mingw-w64 already ships `mmsystem.h`
and `libwinmm.a`, so the only build difference from the offline tools is
`-lwinmm`.

`waveOut` is not a low-latency API — the default here is 60 ms, split into
three queued buffers. That is irrelevant for a tool that plays a fixed pattern,
and it avoids pulling in WASAPI's COM machinery or a third-party audio library
for no benefit. Lower it with `--latency` if you like; below about 20 ms you can
expect dropouts.

The device code lives in [`audio/`](../audio) at the repository root rather than
in this directory, so other realtime experiments can reuse it.

## Build

From PowerShell, with `C:\msys64\mingw64\bin` and `C:\msys64\usr\bin` on
`PATH`:

```powershell
$env:PATH = "C:\msys64\mingw64\bin;C:\msys64\usr\bin;$env:PATH"
cd drummachine
make
```

This produces `drummachine.exe`. `make demo` builds and starts playing;
`make clean` removes the build artifacts.

## Usage

```powershell
.\drummachine.exe [options]
```

Playback starts immediately and loops forever. Press **any key** to stop
cleanly, or Ctrl+C. A step counter shows the position in the bar while it runs:

```
120.00 BPM, 16 steps per bar, 60 ms latency
  bass drum  gain 1.00  "X..x..X...X..x.."
  snare drum gain 0.80  "....X.......X..."
  high hat   gain 0.45  "x.o.x.o.x.o.x.o."

Playing, press any key to stop.
  step  7/16
```

### Options

| Option | Default | Description |
| --- | --- | --- |
| `-t`, `--tempo BPM` | `120` | Tempo, 20..400 |
| `-s`, `--steps N` | `16` | Steps per bar, 1..64 |
| `-g`, `--gate FRACTION` | `0.5` | Gate length as a fraction of a step |
| `--master GAIN` | `0.5` | Output gain |
| `--latency MS` | `60` | Output latency, 5..500 |
| `--duration SEC` | `0` | Stop after SEC seconds; `0` plays until stopped |
| `--seed N` | `1` | Seed of the noise generator |
| `-h`, `--help` | | Usage summary |

### Per voice options

`VOICE` is `bd`, `sd`, `hh` or `fm` — identical to `drumloop`.

| Option | Description |
| --- | --- |
| `--VOICE PATTERN` | Step pattern, repeated cyclically to fill the bar |
| `--VOICE-gain GAIN` | Gain of the voice in the mix, `0` mutes it |
| `--VOICE-params A,B,C,D` | The four raw Peaks parameters, each `0..65535` |

Pattern characters are the same too: `X` accent, `x` normal, `o` ghost, `1`..`9`
velocity, and `.` `-` `_` `0` for a rest.

There is no `--no-normalize`, because a realtime stream cannot be normalized
after the fact. `--master` defaults to `0.5` instead, and any clipping is
reported when you stop.

## Examples

Start the default pattern:

```powershell
.\drummachine.exe
```

A faster loop with sixteenth-note hats and an FM accent:

```powershell
.\drummachine.exe -t 96 --hh "xoxoxoxoxoxoxoxo" --fm "........x......."
```

Triplet feel, kick and hats only:

```powershell
.\drummachine.exe -s 12 --bd "X..x..X..x.." --sd "" --hh "xoxoxoxoxoxo"
```

Play for exactly ten seconds, useful for scripting:

```powershell
.\drummachine.exe --duration 10
```

Tighter timing at the cost of stability:

```powershell
.\drummachine.exe --latency 25
```

## Implementation notes

- The transport is driven by an absolute sample counter. A step fires on the
  first sample that falls inside it, found by watching for a change in the step
  index — comparing against a rounded step boundary instead would silently drop
  steps whenever the rounding fell the wrong way.
- Gate state (`gate_remaining`, `previous_high`) and the current velocity are
  kept per voice across block boundaries, so a gate that starts near the end of
  one block continues correctly into the next.
- `WaveOut::Write()` blocks until the device frees a buffer, so the audio device
  paces the render loop and no separate timing code is needed.
- The Peaks voices leave part of their state uninitialized in `Init()`, which is
  harmless on the module where RAM starts zeroed but not on a host stack, so
  each voice object is zeroed first.
