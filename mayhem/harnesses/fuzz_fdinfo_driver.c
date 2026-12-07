/* Fuzz one of nvtop's per-driver DRM fdinfo parsers, the callbacks it runs on
 * /proc/<pid>/fdinfo/<fd> of every process holding a GPU/NPU device. The parsers are static, so
 * the driver's source file is included here, as upstream's own tests (tests/*Tests.c) do.
 * Build with exactly one of -DFUZZ_DRIVER_AMDGPU, _MSM, _V3D, _PANFROST, _PANTHOR, _AMDXDNA,
 * _INTEL_VPU.
 *
 * Input: up to 8 fdinfo samples separated by NUL bytes, parsed one after the other for the same
 * process; between samples the driver's process cache is rotated as its refresh does, so the
 * per-client delta/usage code runs on the second sample. The device pdev is "0000:03:00.0". */
#if defined(FUZZ_DRIVER_AMDGPU)
#include "../../src/extract_gpuinfo_amdgpu.c"
typedef struct gpu_info_amdgpu fuzz_gpu_t;
typedef struct amdgpu_process_info_cache fuzz_cache_t;
#define FUZZ_PARSER parse_drm_fdinfo_amd
#define FUZZ_VENDOR gpu_vendor_amdgpu
#define FUZZ_HAS_CACHE 1
#elif defined(FUZZ_DRIVER_MSM)
#include "../../src/extract_gpuinfo_msm.c"
typedef struct gpu_info_msm fuzz_gpu_t;
typedef struct msm_process_info_cache fuzz_cache_t;
#define FUZZ_PARSER parse_drm_fdinfo_msm
#define FUZZ_VENDOR gpu_vendor_msm
#define FUZZ_HAS_CACHE 1
#elif defined(FUZZ_DRIVER_V3D)
#include "../../src/extract_gpuinfo_v3d.c"
typedef struct gpu_info_v3d fuzz_gpu_t;
typedef struct v3d_process_info_cache fuzz_cache_t;
#define FUZZ_PARSER parse_drm_fdinfo_v3d
#define FUZZ_VENDOR gpu_vendor_v3d
#define FUZZ_HAS_CACHE 1
#elif defined(FUZZ_DRIVER_PANFROST)
#include "../../src/extract_gpuinfo_panfrost.c"
typedef struct gpu_info_mali fuzz_gpu_t;
#define FUZZ_PARSER parse_drm_fdinfo_panfrost
#define FUZZ_VENDOR gpu_vendor_panfrost
/* The Mali cache type is private to extract_gpuinfo_mali_common.c: rotate it with the shared
 * refresh entry point, which swaps (and frees) the caches. */
#define FUZZ_HAS_CACHE 0
#define FUZZ_SETUP(g) ((g)->version = MALI_PANFROST)
#define FUZZ_ROTATE(g) mali_common_get_running_processes(&(g)->base, MALI_PANFROST)
#elif defined(FUZZ_DRIVER_PANTHOR)
#include "../../src/extract_gpuinfo_panthor.c"
typedef struct gpu_info_mali fuzz_gpu_t;
#define FUZZ_PARSER parse_drm_fdinfo_panthor
#define FUZZ_VENDOR gpu_vendor_panthor
/* The Mali cache type is private to extract_gpuinfo_mali_common.c: rotate it with the shared
 * refresh entry point, which swaps (and frees) the caches. */
#define FUZZ_HAS_CACHE 0
#define FUZZ_SETUP(g) ((g)->version = MALI_PANTHOR)
#define FUZZ_ROTATE(g) mali_common_get_running_processes(&(g)->base, MALI_PANTHOR)
#elif defined(FUZZ_DRIVER_AMDXDNA)
#include "../../src/extract_npuinfo_amd.c"
typedef struct gpu_info_amd_npu fuzz_gpu_t;
typedef struct amdxdna_process_info_cache fuzz_cache_t;
#define FUZZ_PARSER parse_drm_fdinfo_amdxdna
#define FUZZ_VENDOR gpu_vendor_amd_npu
#define FUZZ_HAS_CACHE 1
#elif defined(FUZZ_DRIVER_INTEL_VPU)
#include "../../src/extract_npuinfo_intel.c"
typedef struct gpu_info_intel_npu fuzz_gpu_t;
#define FUZZ_PARSER parse_drm_fdinfo_intel_vpu
#define FUZZ_VENDOR gpu_vendor_intel_npu
#define FUZZ_HAS_CACHE 0
#else
#error "define one FUZZ_DRIVER_*"
#endif

#ifndef FUZZ_SETUP
#define FUZZ_SETUP(g) ((void)(g))
#endif
#ifndef FUZZ_ROTATE
#define FUZZ_ROTATE(g) ((void)(g))
#endif

#include "fdinfo_samples.h"
#include "fuzz_clock.h"

#include <stdlib.h>

#if FUZZ_HAS_CACHE
static void fuzz_free_cache(fuzz_cache_t **cache) {
  fuzz_cache_t *e, *tmp;
  HASH_ITER(hh, *cache, e, tmp) {
    HASH_DEL(*cache, e);
    free(e);
  }
}
#endif

struct fuzz_ctx {
  fuzz_gpu_t *gpu;
  struct gpu_process proc;
};

static void fuzz_one_sample(void *vctx, FILE *f, unsigned idx) {
  struct fuzz_ctx *c = vctx;
  (void)idx;
  fuzz_clock_now.tv_sec += 1;
  memset(&c->proc, 0, sizeof(c->proc));
  c->proc.pid = 4242;
  FUZZ_PARSER(&c->gpu->base, f, &c->proc);
#if FUZZ_HAS_CACHE
  fuzz_free_cache(&c->gpu->last_update_process_cache);
  c->gpu->last_update_process_cache = c->gpu->current_update_process_cache;
  c->gpu->current_update_process_cache = NULL;
#else
  FUZZ_ROTATE(c->gpu);
#endif
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  static fuzz_gpu_t gpu;
  memset(&gpu, 0, sizeof(gpu));
  strcpy(gpu.base.pdev, "0000:03:00.0");
  gpu.base.vendor = &FUZZ_VENDOR; /* the Mali parser checks drm-driver against the vendor name */
  FUZZ_SETUP(&gpu);
  fuzz_clock_now.tv_sec = 1000;
  fuzz_clock_now.tv_nsec = 0;

  struct fuzz_ctx c = {.gpu = &gpu};
  fdinfo_for_each_sample(data, size, fuzz_one_sample, &c);
#if FUZZ_HAS_CACHE
  fuzz_free_cache(&gpu.last_update_process_cache);
  fuzz_free_cache(&gpu.current_update_process_cache);
#else
  /* two rotations free both caches */
  FUZZ_ROTATE(&gpu);
  FUZZ_ROTATE(&gpu);
#endif
  return 0;
}
