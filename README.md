# eurorack-dsp-experiments

Command line experiments built on Mutable Instruments' open-source eurorack DSP
code. The firmware sources are pulled in unmodified from
[pichenettes/eurorack](https://github.com/pichenettes/eurorack) as a git
submodule; each experiment is a top-level directory that links against it
directly.

This is an unofficial personal project. "Mutable Instruments" is a trademark of
its owner; nothing here is affiliated with or endorsed by it.

The experiments here were built with
[GitHub Copilot](https://github.com/features/copilot), from my prompts and
design decisions.

## Layout

| Path | Contents |
| --- | --- |
| `eurorack/` | Submodule: `pichenettes/eurorack` (Peaks, Braids, Clouds, ... plus `stmlib`) |
| `audio/` | Shared realtime audio output for Windows (`waveOut`) |
| `drums/` | Shared wrapper around the four Peaks drum voices |
| `drumloop/` | Drum loop renderer using the Peaks drum models — see its [README](drumloop/README.md) |
| `drummachine/` | The same drums, played in realtime — see its [README](drummachine/README.md) |
| `drumseq/` | Interactive terminal step sequencer — see its [README](drumseq/README.md) |
| `numbers_station/` | Shortwave numbers station using the Peaks number station model — see its [README](numbers_station/README.md) |

## Getting the sources

```powershell
git clone https://github.com/duddex/eurorack-dsp-experiments.git
cd eurorack-dsp-experiments
git submodule update --init --recursive
```

The `--recursive` flag matters: `eurorack` has its own submodules (`stmlib`,
`avrlib`, `avrlibx`, the bootloaders).

## Prerequisites

A MinGW-w64 toolchain and GNU make. With [MSYS2](https://www.msys2.org/)
installed in `C:\msys64`, from an MSYS2 shell:

```sh
pacman -S mingw-w64-x86_64-gcc make
```

The tools are then built from PowerShell after putting the toolchain on `PATH`:

```powershell
$env:PATH = "C:\msys64\mingw64\bin;C:\msys64\usr\bin;$env:PATH"
```

## Building

Each tool has its own `Makefile`:

```powershell
cd drumloop
make
```

`make clean` removes the build directory and the executable.

The executables are linked with `-static`, so they run without MSYS2 on the
`PATH`. Realtime tools additionally link `-lwinmm` for Windows `waveOut`
playback. Neither needs extra packages — mingw-w64 already provides the header
and the import library.

## Notes

The Mutable Instruments DSP code is C++ (fixed point, written for an STM32F1 at
48 kHz), so the experiments are C++ too. They are compiled with `-DTEST`, which
disables the `.ramtext` section attribute used by the firmware, and they never
modify anything inside `eurorack/` — any host side workaround for
firmware-specific assumptions belongs in the tool.

## License

The experiments in this repository are released under the
[MIT License](LICENSE).

The DSP code they build on comes from `eurorack/`, which is © Emilie Gillet.
Everything used here (Peaks and `stmlib`) is MIT licensed, and its notice is
reproduced in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) — that file must
accompany any binary built from this repository. Other parts of the submodule
are GPLv3 (the AVR modules, `peaks/test/peaks_test.cc`, `stmlib/ui/event_queue.h`)
and are not used.
