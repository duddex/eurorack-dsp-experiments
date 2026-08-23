# Third party notices

The programs in this repository link against DSP code from
[Mutable Instruments' eurorack](https://github.com/pichenettes/eurorack)
repository, included here as the `eurorack/` git submodule. That code is not
redistributed in this repository, but it *is* part of any binary built from it,
so the notice below must accompany such binaries.

## Mutable Instruments eurorack / stmlib

Copyright 2012 Emilie Gillet (emilie.o.gillet@gmail.com)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.

## Files used

The `drumloop` tool compiles the following upstream sources, all of which carry
the MIT notice above:

- `eurorack/peaks/drums/bass_drum.cc` and `.h`
- `eurorack/peaks/drums/snare_drum.cc` and `.h`
- `eurorack/peaks/drums/high_hat.cc` and `.h`
- `eurorack/peaks/drums/fm_drum.cc` and `.h`
- `eurorack/peaks/drums/excitation.h`, `eurorack/peaks/drums/svf.h`
- `eurorack/peaks/gate_processor.h`
- `eurorack/peaks/resources.cc` and `.h`
- `eurorack/stmlib/stmlib.h`
- `eurorack/stmlib/utils/dsp.h`
- `eurorack/stmlib/utils/random.cc` and `.h`

## Parts of the submodule that are *not* MIT

These are deliberately not used by anything in `tools/`, and must not be linked
into a tool that is distributed under a permissive license:

- `eurorack/peaks/test/peaks_test.cc` — GPLv3
- `eurorack/stmlib/ui/event_queue.h` — GPLv3
- `eurorack/stmlib/programming/serial/stm32loader.py` — GPLv3
- The AVR based projects in the submodule (`edges`, `grids`, `branches`, ...,
  and `avrlib` / `avrlibx`) — GPLv3
- `third_party/STM` — STMicroelectronics license
- All hardware design files — CC BY-SA 3.0
