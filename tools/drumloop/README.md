# drumloop

Renders a drum loop to a WAV file using the four drum models from
[Peaks](https://github.com/pichenettes/eurorack/tree/master/peaks/drums):
the 808-style bass drum, the snare drum, the hi-hat and the FM drum.

Output is 16-bit mono PCM at 48 kHz. The sample rate is fixed because the Peaks
envelopes and filter tables are hardcoded for it.

## Build

From PowerShell, with `C:\msys64\mingw64\bin` and `C:\msys64\usr\bin` on
`PATH`:

```powershell
$env:PATH = "C:\msys64\mingw64\bin;C:\msys64\usr\bin;$env:PATH"
cd tools\drumloop
make
```

This produces `drumloop.exe`. `make demo` builds and renders `drumloop.wav` with
the default pattern; `make clean` removes the build artifacts.

The `Makefile` compiles `drumloop.cc` together with the unmodified submodule
sources `bass_drum.cc`, `snare_drum.cc`, `high_hat.cc`, `fm_drum.cc`,
`resources.cc` and `random.cc`. Override the submodule location with
`make EURORACK=/path/to/eurorack` if needed.

## Usage

```powershell
.\drumloop.exe [options]
```

### Global options

| Option | Default | Description |
| --- | --- | --- |
| `-o`, `--output FILE` | `drumloop.wav` | Output file |
| `-t`, `--tempo BPM` | `120` | Tempo, 20..400 |
| `-b`, `--bars N` | `2` | Number of 4/4 bars, 1..256 |
| `-s`, `--steps N` | `16` | Steps per bar, 1..64 |
| `-g`, `--gate FRACTION` | `0.5` | Gate length as a fraction of a step |
| `--tail MS` | `500` | Extra time rendered after the last step, so decays are not cut off |
| `--master GAIN` | `1.0` | Gain applied after mixing |
| `--no-normalize` | off | Skip peak normalization to −1 dBFS |
| `--seed N` | `1` | Seed of the noise generator (snare, FM noise) |
| `-h`, `--help` | | Usage summary |

### Per voice options

`VOICE` is `bd`, `sd`, `hh` or `fm`.

| Option | Description |
| --- | --- |
| `--VOICE PATTERN` | Step pattern. Repeated cyclically to fill the loop, so its length is independent of `--steps`. An empty pattern mutes the voice. |
| `--VOICE-gain GAIN` | Gain of the voice in the mix, `0` mutes it |
| `--VOICE-params A,B,C,D` | The four raw Peaks parameters, each `0..65535` |

### Pattern characters

| Character | Meaning |
| --- | --- |
| `X` | accent hit, velocity 1.0 |
| `x` | normal hit, velocity 0.85 |
| `o` | ghost hit, velocity 0.5 |
| `1`..`9` | hit with velocity n/9 |
| `.` `-` `_` `0` | rest |

Peaks triggers are gates without velocity, so velocity is applied as a gain on
the rendered voice from the hit until the next one.

### Voice parameters and defaults

| Voice | Parameters (`A,B,C,D`) | Default pattern | Default params | Default gain |
| --- | --- | --- | --- | --- |
| `bd` | frequency, punch, tone, decay | `X..x..X...X..x..` | `32768,40000,32768,32768` | `1.00` |
| `sd` | frequency, tone, snappy, decay | `....X.......X...` | `32768,20000,32768,32768` | `0.80` |
| `hh` | none | `x.o.x.o.x.o.x.o.` | — | `0.45` |
| `fm` | frequency, fm-amount, decay, noise | *(muted)* | `25000,8192,65535,0` | `0.70` |

For `bd` and `sd`, `frequency` is a transposition around a center value: `32768`
is the neutral tuning, lower values tune down, higher values tune up. The hi-hat
has no parameters in Peaks; only its gain and pattern can be changed.

## Examples

Default loop at 92 BPM with sixteenth-note hats:

```powershell
.\drumloop.exe -t 92 --hh "xoxoxoxoxoxoxoxo" -o funk.wav
```

Four bars, tuned-down kick with a long decay, snare with a ghost note:

```powershell
.\drumloop.exe -t 84 -b 4 `
    --bd "X..x..X...X..x.." --bd-params 24000,55000,20000,60000 `
    --sd "....X.....o.X..." `
    -o slow.wav
```

FM drum as a tom-like accent, hi-hat muted, no normalization:

```powershell
.\drumloop.exe --hh-gain 0 --fm "..x...x...x...x." --fm-params 18000,20000,50000,0 `
    --no-normalize --master 0.5 -o toms.wav
```

Triplet feel by using 12 steps per bar:

```powershell
.\drumloop.exe -s 12 --bd "X..x..X..x.." --sd "...X.....X.." --hh "xoxoxoxoxoxo"
```

## Implementation notes

- `HighHat::Init()` and `FmDrum::Init()` leave part of their state
  uninitialized, which is harmless on the module where RAM starts zeroed but not
  on a host stack. Each voice object is therefore zeroed before `Init()`.
- Each voice is rendered into its own buffer in a single `Process()` call over a
  precomputed gate array, then mixed as `double` and normalized before being
  converted to 16-bit. Clipped samples are reported at the end of the run.
