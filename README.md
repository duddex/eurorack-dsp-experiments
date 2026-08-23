# Mutable Instruments Experiments

A workspace for small, standalone command line experiments built on top of the
[Mutable Instruments eurorack](https://github.com/pichenettes/eurorack) DSP
sources. The firmware code is pulled in unmodified as a git submodule; every
experiment lives in `tools/` and links against it directly.

## Layout

| Path | Contents |
| --- | --- |
| `eurorack/` | Submodule: `pichenettes/eurorack` (Peaks, Braids, Clouds, ... plus `stmlib`) |
| `tools/` | The experiments, one directory per program |
| `tools/drumloop/` | Drum loop renderer using the Peaks drum models — see its [README](tools/drumloop/README.md) |

## Getting the sources

```powershell
git clone <this repo>
cd MutableInstrumentsExperiments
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
cd tools\drumloop
make
```

`make clean` removes the build directory and the executable.

## Notes

The Mutable Instruments DSP code is C++ (fixed point, written for an STM32F1 at
48 kHz), so the experiments are C++ too. They are compiled with `-DTEST`, which
disables the `.ramtext` section attribute used by the firmware, and they never
modify anything inside `eurorack/` — any host side workaround for
firmware-specific assumptions belongs in the tool.

## License

The code in `eurorack/` is © Emilie Gillet and is covered by its own licenses
(MIT for most modules, GPLv3 for some files) — see that submodule for details.
The experiments in `tools/` are provided as-is for personal exploration.
