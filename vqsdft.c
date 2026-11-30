/*
 * Single file implementation of variable-Q sliding DFT (VQ-sDFT)
 * Embedded-friendly port of
 * https://gist.github.com/TF3RDL/1810c570bad4f75f77941c981c65723f by TF3RDL
 * This algorithm is derived from the paper "Application of Improved Sliding DFT
 * Algorithm for Non-Integer k" by Carl Q. Howard
 * (https://acoustics.asn.au/conference_proceedings/AAS2021/papers/p60.pdf)
 */

#include <stdio.h>
#include <stdlib.h>

#include "vqsdft.h"

void vqsdft_init(VQsDFT *v, const FreqBand *bands, int num_bands,
                 const float *window, int window_len, float time_res,
                 int sample_rate) {
  if (num_bands > MAX_BANDS) {
    printf("%d bands requested while MAX_BANDS=%d!\n", num_bands, MAX_BANDS);
    exit(1);
  }
  v->num_coeffs = num_bands;
  v->buffer_idx = 0;
  v->anchor_band = 0;

  for (int i = 0; i < BUFFER_SIZE; i++)
    v->buffer[i] = 0.0f;

  for (int b = 0; b < num_bands; b++) {
    sDFT_Coeff *coeff = &v->coeffs[b];

    float period_float = (float)sample_rate /
                         (fabsf(bands[b].hi - bands[b].lo) + 1.0f / time_res);
    coeff->period = (int)period_float;
    if (coeff->period >= BUFFER_SIZE) {
      printf("period for band %d exceeds BUFFER_SIZE!\n", b);
      exit(2);
    }

    int min_idx = -window_len + 1;
    int max_idx = window_len;
    int kernel_len = max_idx - min_idx;

    if (kernel_len > MAX_KERNEL_LEN) {
      printf("kernel length for band %d is larger than MAX_KERNEL_LEN!\n", b);
      exit(3);
    }
    coeff->kernel_len = kernel_len;

    // Reset filter state arrays
    for (int j = 0; j < coeff->kernel_len; j++) {
      coeff->coeffs2[j] = 0.0;
      coeff->coeffs4[j] = 0.0;
      coeff->coeffs5[j] = 0.0;
    }

    for (int i = min_idx; i < max_idx && (i - min_idx) < MAX_KERNEL_LEN; i++) {
      int j = i - min_idx;

      double amplitude = window[abs(i)] * (double)(-(abs(i) % 2) * 2 + 1);
      double k = (double)bands[b].ctr * coeff->period / sample_rate + i;
      double fid = -2.0 * M_PI * k;
      double twid = 2.0 * M_PI * k / coeff->period;
      double reson = 2.0 * cos(twid);

      coeff->fiddles[j] = (complex VQ_REAL)(cos(fid) + sin(fid) * I);
      coeff->twiddles[j] = (complex VQ_REAL)(cos(twid) + sin(twid) * I);
      coeff->reson_coeffs[j] = (VQ_REAL)reson;
      coeff->gains[j] = (VQ_REAL)(amplitude / coeff->period);
    }
  }
}

#ifdef VQSDFT_FLOAT
// Reset the band's state to the exact DFT of its window,
// X(n) = sum_p x(n-N+1+p) e^{-j theta p} (p = 0 oldest), and
// X(n-1) = X(n) e^{-j theta} - comb(n), from X(n) = e^{j theta}(X(n-1)+comb(n))
static void reanchor(VQsDFT *v, sDFT_Coeff *coeff) {
  int N = coeff->period;
  for (int j = 0; j < coeff->kernel_len; j++) {
    complex float rot = conjf(coeff->twiddles[j]); // e^{-j theta}
    complex float r = 1.0f, X = 0.0f;
    for (int p = 0; p < N; p++) {
      X += BUFFER_READN(v, N - 1 - p) * r;
      r *= rot;
    }
    coeff->coeffs4[j] = X;
    coeff->coeffs5[j] = X * rot - coeff->coeffs2[j];
  }
}
#endif

void vqsdft_analyze_block(VQsDFT *v, const float *samples, int num_samples) {
  for (int i = 0; i < v->num_coeffs; i++)
    v->spectrum_data[i] = 0.0;

  for (int s = 0; s < num_samples; s++) {
    float buf_latest = samples[s];
    BUFFER_WRITE(v, buf_latest);

    for (int i = 0; i < v->num_coeffs; i++) {
      sDFT_Coeff *coeff = &v->coeffs[i];
      float buf_oldest = BUFFER_READN(v, coeff->period);

      complex VQ_REAL sum = 0.0f;

      for (int j = 0; j < coeff->kernel_len; j++) {
        complex VQ_REAL comb = buf_latest * coeff->fiddles[j] - buf_oldest;
        complex VQ_REAL c1 = comb * coeff->twiddles[j] - coeff->coeffs2[j];

        coeff->coeffs2[j] = comb;

        complex VQ_REAL c3 =
            c1 + coeff->reson_coeffs[j] * coeff->coeffs4[j] - coeff->coeffs5[j];

        coeff->coeffs5[j] = coeff->coeffs4[j];
        coeff->coeffs4[j] = c3;

        sum += c3 * coeff->gains[j];
      }

      float mag_sq =
          (float)(__real__ sum * __real__ sum + __imag__ sum * __imag__ sum);
      if (v->spectrum_data[i] < mag_sq)
        v->spectrum_data[i] = mag_sq;
    }
  }

  for (int i = 0; i < v->num_coeffs; i++)
    v->spectrum_data[i] = sqrtf(v->spectrum_data[i]);

#ifdef VQSDFT_FLOAT
  reanchor(v, &v->coeffs[v->anchor_band]);
  v->anchor_band = (v->anchor_band + 1) % v->num_coeffs;
#endif
}
