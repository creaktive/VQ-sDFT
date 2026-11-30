#ifndef VQSDFT
#define VQSDFT

#include <complex.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

// Configuration limits to ensure static sizing without dynamic calls
#define MAX_BANDS 64
#define MAX_KERNEL_LEN 3 // 2 * window_len - 1, for window_len = 2

/* Ring buffer accessors - macros for branchless wrap-around.
 * BUFFER_WRITE(v, s) inserts s at the latest position, increments index.
 * BUFFER_READN(v, n) reads from n-th position (0=latest, 1=previous).
 */
#define BUFFER_SIZE 8192 // must be a power of two!
#define BUFFER_MASK (BUFFER_SIZE - 1)
#define BUFFER_WRITE(v, s)                                                     \
  (((v)->buffer)[((v)->buffer_idx++) & BUFFER_MASK] = (s))
#define BUFFER_READN(v, n)                                                     \
  (((v)->buffer)[((v)->buffer_idx + ~(unsigned)(n)) & BUFFER_MASK])

// Frequency Band configuration
typedef struct {
  float lo;
  float ctr;
  float hi;
} FreqBand;

// Filter coefficients for a single band using static inline arrays
typedef struct {
  int period;
  int kernel_len;

  complex float fiddles[MAX_KERNEL_LEN];
  complex float twiddles[MAX_KERNEL_LEN];
  float reson_coeffs[MAX_KERNEL_LEN];
  float gains[MAX_KERNEL_LEN];

  // Filter states
  complex float coeffs2[MAX_KERNEL_LEN];
  complex float coeffs4[MAX_KERNEL_LEN];
  complex float coeffs5[MAX_KERNEL_LEN];
} sDFT_Coeff;

// Main Context containing only statically sized arrays
typedef struct {
  sDFT_Coeff coeffs[MAX_BANDS];
  int num_coeffs;

  float buffer[BUFFER_SIZE]; // sample history
  unsigned buffer_idx;       // wraps at 2^32, a multiple of BUFFER_SIZE

  float spectrum_data[MAX_BANDS]; // Output array (magnitude)
} VQsDFT;

void vqsdft_init(VQsDFT *v, const FreqBand *bands, int num_bands,
                 const float *window, int window_len, float time_res,
                 int sample_rate);

void vqsdft_analyze_block(VQsDFT *v, const float *samples, int num_samples);

#endif
