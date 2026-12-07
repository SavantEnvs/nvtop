/* Fuzz the decoder of the amdgpu sysfs gpu_metrics table (src/extract_gpuinfo_amdgpu_metrics.c),
 * the binary blob nvtop reads from /sys/class/drm/card<N>/device/gpu_metrics on every refresh.
 * The input is the whole table; it is copied to an exact-size heap buffer (as the reader's
 * buffer holds exactly what the read returned) and every public decoder is run on it. */
#include "nvtop/extract_gpuinfo_common.h"
#include "nvtop/extract_gpuinfo_amdgpu_metrics.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  void *buf = malloc(size ? size : 1);
  if (!buf)
    return 0;
  if (size)
    memcpy(buf, data, size);

  nvtop_pcie_link link;
  amdgpu_gpu_metrics_pcie_link(buf, size, &link);
  struct amdgpu_metrics_engine_activity activity;
  amdgpu_gpu_metrics_video_activity(buf, size, &activity);
  unsigned clocks[AMDGPU_METRICS_CLOCK_COUNT];
  amdgpu_gpu_metrics_clocks(buf, size, clocks);
  unsigned mw;
  amdgpu_gpu_metrics_gfx_power(buf, size, &mw);
  unsigned reads, writes;
  amdgpu_gpu_metrics_dram_throughput(buf, size, &reads, &writes);
  struct amdgpu_metrics_npu npu;
  amdgpu_gpu_metrics_npu(buf, size, &npu);
  uint64_t gbps;
  amdgpu_gpu_metrics_pcie_bandwidth(buf, size, &gbps);

  free(buf);
  return 0;
}
