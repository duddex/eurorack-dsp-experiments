# numbers_station

Renders a shortwave numbers station transmission to a WAV file using the
[number station](https://github.com/pichenettes/eurorack/tree/master/peaks/number_station)
model from Peaks — a hidden mode of the module that reads digits in a distorted,
static-drenched synthetic voice.

Output is 16-bit mono PCM at 48 kHz. The sample rate is fixed because the Peaks
filters and the baked-in digit samples are hardcoded for it.

## What is a numbers station?

A [numbers station](https://en.wikipedia.org/wiki/Numbers_station) is a shortwave
radio station that broadcasts nothing but formatted streams of spoken numbers.
A typical transmission opens with an interval signal — a snatch of music, a
repeated tone, or a spoken call-up identifying the intended recipient — and then
reads a message as groups of digits, usually five at a time, often repeating the
whole thing before signing off. No station announces who operates it.

They are widely understood to be a one-way channel for intelligence services to
reach agents abroad. The appeal is the asymmetry: the sender needs a powerful
transmitter, but the recipient needs only an ordinary shortwave receiver, which
is legal to own anywhere and reveals nothing when searched. If the digits encode
a message with a correctly used [one-time pad](https://en.wikipedia.org/wiki/One-time_pad),
the traffic is mathematically unbreakable, and there is no way to tell who is
listening. That combination is why a technology this old has never really been
retired.

Numbers stations date back at least to the First World War, proliferated through
the Cold War, and a number of them are still on the air. Broadcasts have surfaced
as evidence in espionage prosecutions, most notably in the Cuban "Atención"
station traffic used in the trial of the Cuban Five.

Some well known examples:

- **The Lincolnshire Poacher** — an English-language station that announced
  itself with bars of the folk tune of the same name, believed to have been
  operated from Cyprus, off the air since around 2008.
- **Swedish Rhapsody** — a music-box interval signal followed by digits read in
  what sounds like a child's voice, produced by a speech synthesiser.
- **UVB-76 / "The Buzzer"** — a Russian channel that transmits a monotonous
  buzzing tone for years on end, interrupted occasionally by voice messages.
- **The Conet Project** (1997) — a four-hour compilation of numbers station
  recordings that brought the phenomenon to a wider audience and has been sampled
  widely in music since.

The Peaks mode is a caricature of all this: a wavering carrier, narrow-band
static, interference tones, and a voice that has clearly travelled a long way to
reach you.

## Build

From PowerShell, with `C:\msys64\mingw64\bin` and `C:\msys64\usr\bin` on
`PATH`:

```powershell
$env:PATH = "C:\msys64\mingw64\bin;C:\msys64\usr\bin;$env:PATH"
cd tools\numbers_station
make
```

This produces `numbers_station.exe`. `make demo` builds and renders
`numbers_station.wav`; `make clean` removes the build artifacts.

The `Makefile` compiles `numbers_station.cc` together with the unmodified
submodule sources `number_station.cc`, `resources.cc` and `random.cc`. Override
the submodule location with `make EURORACK=/path/to/eurorack` if needed.

## Usage

```powershell
.\numbers_station.exe [options]
```

The digits are printed as they are rendered, so you can check what the station
actually said:

```
Transmission:
    1: 8 6 0 7 7
    2: 9 1 0 1 0
    3: 9 1 7 7 3
```

### Structure options

| Option | Default | Description |
| --- | --- | --- |
| `-o`, `--output FILE` | `numbers_station.wav` | Output file |
| `-m`, `--mode MODE` | `voice` | `voice` for spoken digits, `tone` for a tone-based transmission |
| `-n`, `--groups N` | `8` | Number of digit groups, 1..1000 |
| `-d`, `--digits N` | `5` | Digits per group, 1..100 |
| `-r`, `--repeat N` | `1` | Times each group is repeated, 1..10 |
| `--slot MS` | `900` | Length of one digit slot |
| `--gate MS` | `400` | Gate length inside a slot |
| `--pause MS` | `1200` | Silence between groups |
| `--intro MS` | `2000` | Carrier noise before the first group |
| `--tail MS` | `1500` | Carrier noise after the last group |

### Sound options

Each takes a raw Peaks parameter value in `0..65535`.

| Option | Default | Description |
| --- | --- | --- |
| `--tone N` | `32768` | Pitch. In voice mode this is the playback speed of the digit samples: lower is slower and deeper, higher is faster and thinner. In tone mode it sets the base frequency. |
| `--transition N` | `65535` | Probability that a new digit is drawn at each slot. Lower values make the station stutter and repeat digits. |
| `--noise N` | `32768` | Amount of static. High values also punch dropouts into the signal. |
| `--distortion N` | `32768` | Amount of distortion, ring modulation and wavefolding. |

### Output options

| Option | Default | Description |
| --- | --- | --- |
| `--master GAIN` | `1.0` | Gain applied to the render |
| `--no-normalize` | off | Skip peak normalization to −1 dBFS |
| `--seed N` | `1` | Seed of the random generator — the same seed always transmits the same digits |
| `-h`, `--help` | | Usage summary |

## Examples

A five second sample, for a quick listen — one group of four digits, with the
carrier fading up before it and out after:

```powershell
.\numbers_station.exe --intro 500 -n 1 -d 4 --pause 0 --tail 900 -o example.wav
```

A standard transmission — ten groups of five, each read twice:

```powershell
.\numbers_station.exe -n 10 -d 5 -r 2 -o transmission.wav
```

A distant, barely readable station:

```powershell
.\numbers_station.exe --noise 55000 --distortion 50000 --tone 20000 `
    --intro 4000 --tail 4000 -o distant.wav
```

A slow, deep voice with a station that keeps losing its place:

```powershell
.\numbers_station.exe --tone 4000 --transition 30000 --slot 1400 -o drifting.wav
```

Tone mode, closer to a pre-speech-synthesis station:

```powershell
.\numbers_station.exe -m tone -n 12 -d 5 --slot 500 --gate 250 -o tones.wav
```

Beeps only — tone mode with the static and grit turned down:

```powershell
.\numbers_station.exe -m tone --noise 0 --distortion 0 `
    --slot 400 --gate 200 --pause 600 --intro 0 --tail 300 -o beeps.wav
```

The model always mixes in a little noise and always runs its ring modulator and
wavefolder, so the result is quiet rather than silent between beeps — roughly
40 dB below the tones.

Reproduce a specific transmission by fixing the seed:

```powershell
.\numbers_station.exe --seed 1963 -n 6 -o archive.wav
```

## Implementation notes

- `NumberStation::Process()` renders four samples per iteration of its inner
  loop, so every chunk length passed to it must be a multiple of four. All slot
  durations are rounded down accordingly.
- `NumberStation::Init()` leaves part of its state untouched, which is harmless
  on the module where RAM starts zeroed but not on a host stack, so the object is
  zeroed before `Init()`.
- The transmission is rendered one slot at a time, which is what allows the
  chosen digit to be read back via `NumberStation::digit()` and printed.
- In voice mode the digits come from a sample bank baked into the Peaks
  firmware (`wav_digits` in `peaks/resources.cc`), played back at roughly 6 kHz
  at the default pitch. In tone mode the model emits one of only four pitches,
  so printed digits are `0`..`3` rather than `0`..`9`.
- A digit plays to the end of its sample regardless of the gate, so `--slot`
  is what decides whether it is heard in full. The samples run from about 0.47 s
  ("eight") to about 0.82 s ("zero") at the default pitch, which is why the
  default slot is 900 ms. Lowering `--tone` slows playback down and needs a
  longer slot to match.
- The model runs its noise generator continuously, so the intro, the gaps
  between groups and the tail are not silence — they are the carrier hiss the
  station sits in.
