# VQ-sDFT — Agent Notes

Embedded-friendly C port of TF3RDL's Variable-Q Sliding DFT: per-sample O(1)
update per band, so each band (e.g. one per semitone) has its own bandwidth.
Targets Raspberry Pi Pico (benchmark only) and Linux.

## Build

```sh
make                    # Linux: benchmark + music-spectrum (needs libasound and libws2811)
make benchmark          # core only, no ALSA/LED deps
make test               # test.c in double and VQSDFT_FLOAT (Pico) modes, ~5 s
make clean              # removes *.d, *.o, benchmark, music-spectrum, test binaries
make pretty             # clang-format -i on all .c/.h
```

`make test` runs `test.c` at the `music-spectrum` settings: on-pitch calibration, no gaps between notes, identical state for any block size, levels matching an exact DFT through a 60 s held chord, and all bands dark in the silence after it (catches float drift and re-anchor bugs). `./benchmark` prints samples/sec in an infinite loop (Ctrl+C to stop).

Pico build requires `pico-sdk` and `picotool`; it builds only `benchmark`:

```sh
cmake -DPICO_SDK_PATH=.../pico-sdk -DPICO_BOARD=pico2 -B build
cmake --build build
picotool load -f build/benchmark.uf2
```

## Architecture

- **Core library:** `vqsdft.c/h` — static allocation only (`MAX_BANDS=64`, `MAX_KERNEL_LEN=3`, `BUFFER_SIZE=8192`). No dynamic memory.
  - `vqsdft_init` precomputes per-band coefficients; on bad config it prints and calls `exit()` (codes 1–3) instead of returning an error.
  - Filter math is `double` on hosts (float32 drifts: poles sit on the unit circle, so band levels stick on). With `VQSDFT_FLOAT` (set by `TARGET_PICO`) it is `float`, and each block re-anchors one band to the exact DFT of its window from the ring buffer; worst error ~0.013 at full scale, ≤ 0.64 s at 24 kHz/240-sample blocks.
  - `vqsdft_analyze_block` pushes samples into a shared ring buffer; `spectrum_data[]` holds the **peak** magnitude per band over that block (max of |X|² across samples, then sqrt).
- **Helper:** `12tet.c/h` — generates 12-TET frequency bands from a MIDI note.
- **Input abstraction:** `input.h` (`input_open/read/close`) with two interchangeable implementations — link exactly one:
  - `input-alsa.c` — S16_LE mono capture converted to float; at most 1024 frames per read.
  - `input-file.c` — raw native-endian float32 mono from a file, or stdin when no source is given. Not in any Makefile target; swap it for `input-alsa.o` in the `music-spectrum` link line to debug with recorded audio (still needs the Pi and LED strip, since `ws2811_init` runs before any input is read).
- **Entry points:** `benchmark.c` (throughput, synthetic 440 Hz sine), `music-spectrum.c` (live audio → WS2811 LED strip).

## Gotchas

- `BUFFER_SIZE` must be a power of two (uses bitmask wrap-around).
- Band period = `sample_rate / (|hi - lo| + 1/time_res)` must stay below `BUFFER_SIZE`; kernel length = `2*window_len - 1` must stay ≤ `MAX_KERNEL_LEN`. Higher sample rates, longer `time_res` or narrower bands hit the period limit (`exit(2)`); `window_len > 2` hits the kernel limit (`exit(3)`).
- All buffers are sized at compile time — changing `MAX_BANDS`, `MAX_KERNEL_LEN`, or `BUFFER_SIZE` affects all modules. The analyzer (`sizeof(VQsDFT)`: ~52 KB double, ~43 KB float) and other large buffers in `main()` are `static`: the Pico stack is far smaller. Keep new ones static too.
- `music-spectrum` defaults to ALSA device `plug:dsnoop`; pass a custom device as argument. Its analysis settings (24 kHz, 240-sample blocks, 64 one-semitone bands from MIDI 35 (B1), time_res 0.1, LED threshold) live in `spectrum-config.h`, shared with `test.c`; change them there and run `make test`.
- WS2811 config in `music-spectrum.c`: GPIO pin 12, 128 LEDs (64 bands × 2), GRB strip, DMA channel 10, needs `-lws2811` (https://github.com/jgarff/rpi_ws281x).
- Signal handling lives in `music-spectrum.c` (not `input-alsa.c`) — manages LED lifecycle and clean exit.
- Pico build defines `TARGET_PICO`, which swaps the timer and stdio setup in `benchmark.c`, lowers its rate to 11025 Hz (Linux: 44100 Hz) and switches the core to float (Cortex-M33 has no double FPU; double measured ~10× slower). `CMakeLists.txt` adds `-ffast-math` like the Makefile; without it complex multiply calls `__mulsc3`.
