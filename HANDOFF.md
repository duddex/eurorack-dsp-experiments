# Project Handoff

Date: 2026-12-26
Repository: `eurorack-dsp-experiments`
Remote: `https://github.com/duddex/eurorack-dsp-experiments`

## Current State

The repository was clean before this handoff document was added. The latest
code commit is:

```text
63e4c62 Migrate drumloop to shared drum kit
```

That commit finishes the `drumloop` migration to the shared `drums/drum_kit`
module. The render output was compared with the pre-migration reference and
produced the same SHA256 hash:

```text
4403723F744A1EF7A027180F73E2AACB82A1468EE1772634CBEF3233BFFAE76F
```

The code commit and this handoff document are published on the remote.

## Repository Layout

- `eurorack/`: recursive Mutable Instruments DSP submodule.
- `drums/`: shared Peaks drum voice metadata, pattern parsing, state, and processing.
- `audio/`: shared Windows `waveOut` output used by realtime tools.
- `drumloop/`: offline mono 48 kHz WAV renderer.
- `drummachine/`: realtime looping drum player.
- `drumseq/`: interactive realtime terminal sequencer.
- `numbers_station/`: Peaks number-station renderer.

The firmware sources under `eurorack/` are treated as unmodified dependencies.
Host-side adaptations belong in the top-level tools or shared modules.

## Toolchain

The tools were built on Windows with MSYS2 MinGW-w64 and GNU Make. Before
building from PowerShell:

```powershell
$env:PATH = "C:\msys64\mingw64\bin;C:\msys64\usr\bin;$env:PATH"
```

Required packages from an MSYS2 environment:

```sh
pacman -S mingw-w64-x86_64-gcc make
```

Initialize the repository and nested submodules with:

```powershell
git submodule update --init --recursive
```

## Build and Verification

Each tool has an independent Makefile. Build one tool with:

```powershell
Set-Location drumloop
make clean
make
```

The same commands work in `numbers_station`, `drummachine`, and `drumseq`.
All four tools currently rebuild successfully. Executables use `-static`; the
realtime tools also link `-lwinmm`, so they do not require MSYS2 runtime DLLs
when launched outside the MSYS2 shell.

Focused `drumloop` checks:

```powershell
.\drumloop.exe -t 92 -b 2 --fm "..x...x...x...x." -o after.wav
.\drumloop.exe --bd "zz"
```

The first command should create a WAV and the second should exit nonzero with
an invalid-pattern error.

## Important Implementation Details

- Peaks drum models assume a fixed 48 kHz sample rate.
- Host builds use `-DTEST` to disable firmware-specific `.ramtext` attributes
  and ARM-only inline assembly paths.
- `drums::kVoices` owns shared voice names, options, defaults, and parameters.
- `drums::VelocityFromChar` owns the common pattern character convention.
- `drums::DrumKit` owns initialization, configuration, and processing for the
  four Peaks drum voices.
- `THIRD_PARTY_NOTICES.md` must accompany binaries distributed from this
  repository.

## Recommended Next Actions

1. Inspect the final code commit and push it:

   ```powershell
   git show --stat --oneline HEAD
   git push origin main
   ```

2. Confirm the remote branch contains `63e4c62`:

   ```powershell
   git status -sb
   git log -1 --oneline origin/main
   ```

3. Optionally add automated smoke tests for WAV headers, invalid patterns,
   and the four Makefile builds.

4. Keep generated executables, WAV files, and build directories out of commits;
   use `make clean` before packaging or reviewing the repository.
