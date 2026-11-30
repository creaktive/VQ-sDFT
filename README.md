# VQ-sDFT

Embedded-friendly implementation of the Variable-Q Sliding DFT, for real-time
constant-Q spectrum analysis on microcontrollers (e.g. Raspberry Pi Pico) and
desktop Linux.

Port of [TF3RDL's VQ-sDFT](https://gist.github.com/TF3RDL/1810c570bad4f75f77941c981c65723f),
based on ["Application of Improved Sliding DFT Algorithm for Non-Integer k"](https://acoustics.asn.au/conference_proceedings/AAS2021/papers/p60.pdf)
by Carl Q. Howard.

Unlike a standard FFT, each frequency band is tracked incrementally as new
samples arrive (an O(1) update per sample per band, not a fixed-size block
transform), and each band's bandwidth/period can be set independently,
enabling constant-Q analysis (e.g. one band per musical semitone) without the
frequency-resolution trade-offs of a fixed-size FFT.

## Files

- `vqsdft.h` / `vqsdft.c` - core algorithm: Variable-Q Sliding DFT
  with configurable per-band frequency ranges. No dynamic allocation; all
  buffers sized at compile time (`MAX_BANDS`, `MAX_KERNEL_LEN`, `BUFFER_SIZE`).
- `spectrum-config.h` - `music-spectrum` analysis settings (sample rate,
  block size, band layout, LED threshold), shared with the tests.
- `12tet.h` / `12tet.c` - helper to generate 12-tone equal temperament
  frequency bands (one per semitone) from a starting MIDI note.
- `benchmark.c` - throughput benchmark (samples/sec), runs standalone on
  Linux or on a Pico via `TARGET_PICO`.
- `music-spectrum.c` - Linux demo that captures live audio via ALSA and drives a [WS2811](https://github.com/jgarff/rpi_ws281x) LED strip (64 semitone bands from B1, 24kHz sample rate).
- `test.c` - regression tests, run by `make test`.

## Precision

The sliding DFT's resonators have their poles exactly on the unit circle, so
float32 rounding error never decays: after a loud bass note, band levels stay
stuck on. The filter therefore runs in `double` on Linux (on a Pi Zero this
costs about 1% throughput). The Pico 2's FPU is single-precision only (double
is about 10x slower there), so the Pico build (`TARGET_PICO`, which sets
`VQSDFT_FLOAT`) stays in float and, every block, resets one band's state to
the exact DFT of its window from the sample history. That bounds the error
below the LED threshold and still runs faster than real time (~12 960
samples/s against 11 025 needed).

## Building & Running

Linux (benchmark + ALSA demo):

```sh
make
./benchmark
./music-spectrum [alsa-device] # default device: plug:dsnoop
make test                      # both the double and the float (Pico) paths
```

Raspberry Pi Pico (benchmark only, via [pico-sdk](https://github.com/raspberrypi/pico-sdk)):

```sh
cmake -DPICO_SDK_PATH=.../pico-sdk -DPICO_BOARD=pico2 -B build
cmake --build build
picotool load -f build/benchmark.uf2
```
