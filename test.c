// Regression tests for vqsdft.c at music-spectrum settings. `make test` runs
// them twice: with double internals and with VQSDFT_FLOAT (the Pico path).
#include <limits.h>
#include <stdio.h>

#include "12tet.h"
#include "spectrum-config.h"
#include "vqsdft.h"

#ifdef VQSDFT_FLOAT
#define TOL THRESHOLD // float drifts between re-anchors; stay below the LEDs
#else
#define TOL 1e-6 // double: anything near THRESHOLD means float crept back
#endif

static VQsDFT v;
static FreqBand bands[MAX_BANDS];
static float blk[BLOCK_SIZE];
static double ph;
static int failures;

#define CHECK(cond, ...)                                                       \
  do {                                                                         \
    if (!(cond)) {                                                             \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);                              \
      printf(__VA_ARGS__);                                                     \
      printf("\n");                                                            \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static void setup(void) {
  float win[2] = {1.0f, 0.5f};
  generate_12tet_bands(bands, START_MIDI_NOTE, MAX_BANDS, BAND_WIDTH);
  vqsdft_init(&v, bands, MAX_BANDS, win, 2, TIME_RES, SAMPLE_RATE);
  v.buffer_idx = UINT_MAX - SAMPLE_RATE / 2; // every test crosses 2^32 wrap
  ph = 0;
}

// Feed one call of `len` samples: a sum of tones at fractional band indexes
// (band 2.5 = halfway between bands 2 and 3)
static void feed(const double *notes, int n, double amp, int len) {
  for (int s = 0; s < len; s++) {
    double x = 0;
    for (int t = 0; t < n; t++)
      x += amp * sin(ph * pow(2, (START_MIDI_NOTE + notes[t] - 69) / 12) * 440);
    blk[s] = (float)x;
    ph += 2 * M_PI / SAMPLE_RATE;
  }
  vqsdft_analyze_block(&v, blk, len);
}

static void play(const double *notes, int n, double amp, int blocks) {
  for (; blocks > 0; blocks--)
    feed(notes, n, amp, BLOCK_SIZE);
}

static double lvl(int b) { return 2.0 * v.spectrum_data[b]; } // LED units
static double db(double x) { return 20 * log10(x); }

// Exact Hann-windowed DFT of the last N buffered samples, in double (LED units)
static double complex exact(int b) {
  int N = v.coeffs[b].period;
  double complex X = 0;
  for (int i = -1; i <= 1; i++) {
    double k = (double)bands[b].ctr * N / SAMPLE_RATE + i;
    double g = (i ? -0.5 : 1.0) / N;
    for (int p = 0; p < N; p++) // p = 0 is the oldest sample in the window
      X += g * (double)BUFFER_READN((&v), (N - 1 - p)) *
           cexp(-2 * M_PI * I * k * p / N);
  }
  return 2 * X;
}

// The same quantity from the live filter state (coeffs4 holds the latest X)
static double complex impl(int b) {
  sDFT_Coeff *c = &v.coeffs[b];
  double complex X = 0;
  for (int j = 0; j < c->kernel_len; j++)
    X += (double complex)c->coeffs4[j] * c->gains[j];
  return 2 * X;
}

static double err(int b) { return cabs(impl(b) - exact(b)); }

// An on-pitch full-scale tone reads 0 dB in its own band, which is the peak
static void test_calibration(void) {
  int notes[] = {0, 12, 36, 60, 63};
  for (int t = 0; t < 5; t++) {
    int b = notes[t], peak = 0;
    double note = b;
    setup();
    play(&note, 1, 1.0, SAMPLE_RATE / BLOCK_SIZE);
    for (int i = 1; i < MAX_BANDS; i++)
      if (lvl(i) > lvl(peak))
        peak = i;
    CHECK(fabs(db(lvl(b))) < 0.3, "band %d reads %.2f dB, want 0", b,
          db(lvl(b)));
    CHECK(peak == b, "tone on band %d peaks in band %d", b, peak);
  }
}

// No gaps: a tone halfway between two notes still lights its two bands
static void test_between_notes(void) {
  for (int b = 0; b + 1 < MAX_BANDS; b++) {
    double note = b + 0.5;
    setup();
    play(&note, 1, 1.0, SAMPLE_RATE / BLOCK_SIZE / 4); // > longest window
    double best = fmax(lvl(b), lvl(b + 1));
    CHECK(db(best) > -2.0, "tone between bands %d and %d peaks at %.1f dB", b,
          b + 1, db(best));
  }
}

// Splitting the same audio into calls of any size leaves the same state
static void test_block_size(void) {
  double chord[] = {0, 7, 30, 63};
  double complex ref[MAX_BANDS];
  setup();
  play(chord, 4, 0.2, SAMPLE_RATE / BLOCK_SIZE);
  for (int b = 0; b < MAX_BANDS; b++)
    ref[b] = impl(b);

  int sizes[] = {1, 7, BLOCK_SIZE, 13, 100}, left = SAMPLE_RATE;
  setup();
  for (int i = 0; left > 0; i = (i + 1) % 5) {
    int len = sizes[i] < left ? sizes[i] : left;
    feed(chord, 4, 0.2, len);
    left -= len;
  }
  for (int b = 0; b < MAX_BANDS; b++)
    CHECK(cabs(impl(b) - ref[b]) < TOL,
          "band %d differs by %.2e across "
          "block sizes",
          b, cabs(impl(b) - ref[b]));
}

// A held bass chord for 60 s: state must match the exact DFT on every band at
// every point of the re-anchor cycle, then fall dark in silence
static void test_drift(void) {
  double chord[] = {0, 12, 24}; // B1, B2, B3: worst float drift
  double worst = 0;
  setup();
  play(chord, 3, 0.3, 59 * SAMPLE_RATE / BLOCK_SIZE);
  for (int n = 0; n < 2 * MAX_BANDS; n++) { // two full re-anchor cycles
    play(chord, 3, 0.3, 1);
    for (int t = 0; t < 3; t++)
      worst = fmax(worst, err((int)chord[t]));
  }
  CHECK(worst < TOL, "held chord: worst error %.2e, want < %.2g", worst, TOL);
  for (int b = 0; b < MAX_BANDS; b++)
    CHECK(err(b) < TOL, "band %d error %.2e after chord, want < %.2g", b,
          err(b), TOL);

  play(chord, 0, 0, SAMPLE_RATE / BLOCK_SIZE); // 1 s of silence
  for (int b = 0; b < MAX_BANDS; b++)
    CHECK(lvl(b) < THRESHOLD, "band %d stuck at %.3f in silence", b, lvl(b));
}

int main(void) {
  test_calibration();
  test_between_notes();
  test_block_size();
  test_drift();
#ifdef VQSDFT_FLOAT
  const char *mode = "float";
#else
  const char *mode = "double";
#endif
  printf("%s: %s\n", mode, failures ? "FAILED" : "ok");
  return failures != 0;
}
