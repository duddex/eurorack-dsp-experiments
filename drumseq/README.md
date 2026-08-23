# drumseq

An interactive terminal step sequencer for the
[Peaks](https://github.com/pichenettes/eurorack/tree/master/peaks/drums) drum
models. The grid plays through the speakers while you edit it, so changes are
audible on the next pass.

```
  drumseq  110.0 BPM  16 steps  playing

        1 . . . 2 . . . 3 . . . 4 . . .
> BD    X . . x . . X . . . X . . x . .
  SD    . . . . X . . . . . . . X . . .
  HH    x . o . x . o . x . o . x . o .
  FM    . . . . . . . . . . . . . . . .

  master 0.50   latency 45 ms

  [space] toggle  [a] accent  [g] ghost  [1-9] velocity  [c/C] clear
  [arrows] move  [m] mute  [p] pause  [-/+] [[/]] tempo  [q] quit
```

The playing column is highlighted in green, the edit cursor is shown inverted,
and muted rows are dimmed.

## Build

From PowerShell, with `C:\msys64\mingw64\bin` and `C:\msys64\usr\bin` on
`PATH`:

```powershell
$env:PATH = "C:\msys64\mingw64\bin;C:\msys64\usr\bin;$env:PATH"
cd drumseq
make
```

This produces `drumseq.exe`, which is linked statically and runs without MSYS2
on the `PATH`. `make clean` removes the build artifacts.

Audio output uses WinMM `waveOut` through the shared [`audio/`](../audio)
module; the voices come from the shared [`drums/`](../drums) module. See the
[drummachine README](../drummachine/README.md) for why `waveOut` and what it
costs in latency.

## Usage

```powershell
.\drumseq.exe [options]
```

### Keys

| Key | Action |
| --- | --- |
| arrows | Move the cursor around the grid |
| `space` | Toggle the step under the cursor |
| `a` | Set an accent hit (`X`) |
| `x` | Set a normal hit (`x`) |
| `g` | Set a ghost hit (`o`) |
| `1`..`9` | Set an explicit velocity, n/9 |
| `.` or backspace | Clear the step |
| `c` | Clear the current row |
| `C` | Clear the whole grid |
| `m` | Mute or unmute the current voice |
| `p` | Pause or resume the transport |
| `-` / `+` | Tempo down / up by 1 BPM |
| `[` / `]` | Tempo down / up by 5 BPM |
| `q` or `Esc` | Quit |

### Options

| Option | Default | Description |
| --- | --- | --- |
| `-t`, `--tempo BPM` | `120` | Initial tempo, 20..400 |
| `-s`, `--steps N` | `16` | Steps in the grid, 1..32 |
| `-g`, `--gate FRACTION` | `0.5` | Gate length as a fraction of a step |
| `--master GAIN` | `0.5` | Output gain |
| `--latency MS` | `45` | Output latency, 5..500 |
| `--seed N` | `1` | Seed of the noise generator |
| `--bd`, `--sd`, `--hh`, `--fm PATTERN` | | Initial pattern for a voice, repeated to fill the grid |
| `-h`, `--help` | | Usage summary |

## Exporting a pattern

On exit the grid is printed as a `drumloop` command line, with muted and empty
voices left out:

```
Equivalent drumloop command:

  .\drumloop.exe -t 115 -s 16 --sd "....X.......X..." --hh "x.o.x.o.x.o.x.o."
```

Paste that into [drumloop](../drumloop/README.md) to render the pattern to a
WAV file. Editing here and rendering there keeps the sequencer free of file
handling, and the offline renderer can normalize, which a live stream cannot.

## Examples

Start with an empty grid at 100 BPM:

```powershell
.\drumseq.exe -t 100 --bd "." --sd "." --hh "."
```

Two bars of sixteenths to work with:

```powershell
.\drumseq.exe -s 32
```

A triplet grid:

```powershell
.\drumseq.exe -s 12 -t 96
```

## Implementation notes

- Single threaded. `WaveOut::Write()` blocks until the device frees a buffer,
  so the audio device paces the loop; the keyboard is polled once per block,
  which at the default latency is every 15 ms.
- Tempo and gate length are recomputed every block, so tempo changes take
  effect immediately without disturbing the transport position.
- A step fires on the first sample that falls inside it, detected by watching
  for a change in the step index. Comparing against a rounded step boundary
  instead would silently drop steps whenever the rounding fell the wrong way.
- Drawing uses `WriteConsoleOutputCharacter` and `WriteConsoleOutputAttribute`,
  which write straight into the console buffer without moving the cursor or
  scrolling, so there is no flicker and no dependency on VT escape sequences.
  The display is anchored by scrolling its height into view once at startup and
  remembering that origin.
- The screen is redrawn only when a key is pressed or the playhead moves, not
  once per audio block.
