/* Fuzz the Intel DRM fdinfo parsers (parse_drm_fdinfo_intel_xe / parse_drm_fdinfo_intel_i915),
 * the code nvtop runs on /proc/<pid>/fdinfo/<fd> of every process using an Intel GPU.
 * Build with -DFUZZ_DRIVER_XE or -DFUZZ_DRIVER_I915.
 *
 * Input: up to 8 fdinfo samples separated by NUL bytes, parsed one after the other for the same
 * process; between samples the process cache is rotated as gpuinfo_intel_*_refresh_dynamic_info
 * does, so the usage/delta computations (and their divisions) run on the second sample.
 * The device's pdev is "0000:00:02.0"; a sample naming another drm-pdev is rejected by the parser. */
#include "nvtop/extract_gpuinfo_common.h"
#include "nvtop/extract_processinfo_fdinfo.h"
#include "nvtop/time.h"

#include <limits.h>
#include <stdbool.h>

#include "extract_gpuinfo_intel.h"
#include "fdinfo_samples.h"
#include "fuzz_clock.h"

#include <stdlib.h>

#if defined(FUZZ_DRIVER_XE)
#define FUZZ_PARSER parse_drm_fdinfo_intel_xe
#define FUZZ_DRIVER DRIVER_XE
#elif defined(FUZZ_DRIVER_I915)
#define FUZZ_PARSER parse_drm_fdinfo_intel_i915
#define FUZZ_DRIVER DRIVER_I915
#else
#error "define FUZZ_DRIVER_XE or FUZZ_DRIVER_I915"
#endif

static void free_cache(struct intel_process_info_cache **cache) {
  struct intel_process_info_cache *e, *tmp;
  HASH_ITER(hh, *cache, e, tmp) {
    HASH_DEL(*cache, e);
    free(e);
  }
}

struct ctx {
  struct gpu_info_intel *gpu;
  struct gpu_process proc;
};

static void one_sample(void *vctx, FILE *f, unsigned idx) {
  struct ctx *c = vctx;
  (void)idx;
  fuzz_clock_now.tv_sec += 1;
  /* A new refresh: the process is listed again, fields reset (extract_processinfo_fdinfo does this) */
  memset(&c->proc, 0, sizeof(c->proc));
  c->proc.pid = 4242;
  FUZZ_PARSER(&c->gpu->base, f, &c->proc);
  /* End of the refresh: this sweep's cache becomes the previous one */
  free_cache(&c->gpu->last_update_process_cache);
  c->gpu->last_update_process_cache = c->gpu->current_update_process_cache;
  c->gpu->current_update_process_cache = NULL;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  static struct gpu_info_intel gpu;
  memset(&gpu, 0, sizeof(gpu));
  gpu.driver = FUZZ_DRIVER;
  gpu.card_fd = -1;
  gpu.perf_event_fd = -1;
  strcpy(gpu.base.pdev, "0000:00:02.0");
  fuzz_clock_now.tv_sec = 1000;
  fuzz_clock_now.tv_nsec = 0;

  struct ctx c = {.gpu = &gpu};
  fdinfo_for_each_sample(data, size, one_sample, &c);
  free_cache(&gpu.last_update_process_cache);
  free_cache(&gpu.current_update_process_cache);
  return 0;
}
