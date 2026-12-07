/* Splits a fuzz input into successive fdinfo samples of the same DRM client.
 * Samples are separated by a NUL byte. The per-driver parsers only compute usage (and divide)
 * when they see a client a second time, so a harness feeds every sample in turn to the parser,
 * rotating the driver's process cache between them exactly like a refresh does. */
#ifndef NVTOP_FDINFO_SAMPLES_H
#define NVTOP_FDINFO_SAMPLES_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FDINFO_MAX_SAMPLES 8

/* Calls fn(ctx, FILE*, index) for each sample; returns the number of samples. */
static inline unsigned fdinfo_for_each_sample(const uint8_t *data, size_t size,
                                              void (*fn)(void *ctx, FILE *f, unsigned idx), void *ctx) {
  unsigned n = 0;
  size_t pos = 0;
  while (pos <= size && n < FDINFO_MAX_SAMPLES) {
    const uint8_t *start = data + pos;
    const uint8_t *nul = memchr(start, 0, size - pos);
    size_t len = nul ? (size_t)(nul - start) : size - pos;
    /* fmemopen of an empty buffer fails; an empty sample is an empty file */
    char empty = 0;
    FILE *f = len ? fmemopen((void *)start, len, "r") : fmemopen(&empty, 1, "r");
    if (f) {
      if (!len)
        fgetc(f);
      fn(ctx, f, n);
      fclose(f);
    }
    n++;
    if (!nul)
      break;
    pos += len + 1;
  }
  return n;
}
#endif
