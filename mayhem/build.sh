#!/usr/bin/env bash
#
# mayhem/build.sh — build nvtop's fuzz harnesses and upstream's test suite.
#
# Runs inside the commit image as `mayhem` in /mayhem. The base image exports CC, CXX,
# SANITIZER_FLAGS (ASan+UBSan, halting), LIB_FUZZING_ENGINE, STANDALONE_FUZZ_MAIN and SRC.
#
# nvtop is a single CLI binary (no library), so each harness is compiled together with the
# upstream sources that hold the code it reaches, all with $SANITIZER_FLAGS $DEBUG_FLAGS — the same
# source lists upstream's tests/CMakeLists.txt uses. Outputs: /mayhem/<target> (libFuzzer) and
# /mayhem/<target>-standalone (run-once reproducer). The test suite is upstream's CMake/ctest
# build with normal flags in build/mayhem-tests (gitignored by upstream's `build/`).
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
H=mayhem/harnesses
OUT="$SRC"
OBJ="$SRC/build/mayhem-fuzz"
mkdir -p "$OBJ"

# Same feature macros upstream builds nvtop with (src/CMakeLists.txt, tests/CMakeLists.txt).
CFLAGS_FUZZ="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -std=gnu11 -D_GNU_SOURCE -DHAS_REALLOCARRAY -DUSING_LIBUDEV \
  -Iinclude -Isrc -I$H $(pkg-config --cflags libdrm)"
LIBS="-ludev $(pkg-config --libs libdrm) -lm -ldl"

$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.c -o "$OBJ/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"

# build_target <name> <extra cflags> <sources...>: the libFuzzer binary and its standalone twin.
build_target() {
  local name="$1" extra="$2"
  shift 2
  # shellcheck disable=SC2086
  $CC $CFLAGS_FUZZ $extra $LIB_FUZZING_ENGINE "$@" "$OBJ/lsan_off.o" $LIBS -o "$OUT/$name"
  # shellcheck disable=SC2086
  $CC $CFLAGS_FUZZ $extra "$OBJ/standalone_main.o" "$@" "$OBJ/lsan_off.o" $LIBS -o "$OUT/$name-standalone"
}

# The fdinfo parsers read the time; a fake clock makes every input deterministic.
CLOCK="-Dclock_gettime=fuzz_clock_gettime"
FDINFO_COMMON="$H/fuzz_clock.c src/device_discovery_linux.c src/extract_gpuinfo.c src/extract_processinfo_fdinfo.c \
  src/get_process_info_linux.c src/time.c"
INTEL_SRC="src/extract_gpuinfo_intel.c src/extract_gpuinfo_intel_i915.c src/extract_gpuinfo_intel_xe.c"

# shellcheck disable=SC2086
build_target fdinfo_intel_xe "-DFUZZ_DRIVER_XE $CLOCK" $H/fuzz_fdinfo_intel.c $INTEL_SRC $FDINFO_COMMON
# shellcheck disable=SC2086
build_target fdinfo_intel_i915 "-DFUZZ_DRIVER_I915 $CLOCK" $H/fuzz_fdinfo_intel.c $INTEL_SRC $FDINFO_COMMON
build_target config "" $H/fuzz_config.c src/interface_options.c src/ini.c src/extract_processinfo_fdinfo.c
build_target amdgpu_metrics "" $H/fuzz_amdgpu_metrics.c src/extract_gpuinfo_amdgpu_metrics.c

# Static per-driver parsers: the harness includes the driver's .c (as upstream's tests do).
for d in amdgpu msm v3d panfrost panthor amdxdna intel_vpu; do
  case $d in
    amdgpu) X="src/extract_gpuinfo_amdgpu_metrics.c src/extract_gpuinfo_amdgpu_utils.c" ;;
    msm) X="src/extract_gpuinfo_msm_utils.c" ;;
    v3d) X="src/extract_gpuinfo_v3d_utils.c" ;;
    panfrost) X="src/extract_gpuinfo_mali_common.c src/extract_gpuinfo_panfrost_utils.c" ;;
    panthor) X="src/extract_gpuinfo_mali_common.c src/extract_gpuinfo_panthor_utils.c" ;;
    amdxdna) X="src/extract_gpuinfo_amdgpu_metrics.c" ;;
    intel_vpu) X="" ;;
  esac
  D=$(echo "$d" | tr '[:lower:]' '[:upper:]')
  # shellcheck disable=SC2086
  build_target "fdinfo_$d" "-DFUZZ_DRIVER_$D $CLOCK" $H/fuzz_fdinfo_driver.c $X $FDINFO_COMMON
done

# Upstream's test suite (ctest), NORMAL flags, every Linux backend that has tests enabled.
env -u CFLAGS -u CXXFLAGS -u LDFLAGS cmake -S . -B build/mayhem-tests \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DNVTOP_BUILD_LAYOUT_PREVIEW=ON \
  -DNVIDIA_SUPPORT=ON -DAMDGPU_SUPPORT=ON -DINTEL_SUPPORT=ON -DMSM_SUPPORT=ON \
  -DPANFROST_SUPPORT=ON -DPANTHOR_SUPPORT=ON -DV3D_SUPPORT=ON -DINTEL_NPU_SUPPORT=ON -DAMD_NPU_SUPPORT=ON \
  -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS"
cmake --build build/mayhem-tests -j"$MAYHEM_JOBS"

# The real nvtop CLI (src/nvtop.c main: getopt option parsing, process filters, snapshot JSON
# output) over upstream's deterministic fixture devices (tests/processFilterCliFixture.c, the same
# sources as upstream's processFilterCliTests). `cli` is a FILE-INPUT target: the driver
# mayhem/harnesses/fuzz_cli.c reads NUL-separated argv from its file argument and calls the real
# main() (renamed nvtop_main), so an exit() ends the process as it ends nvtop. Every source,
# nvtop.c included, gets SanCov (-fsanitize=fuzzer-no-link) so Mayhem sees nvtop's own edges; no
# libFuzzer runtime is linked, and the binary itself is the run-once reproducer.
# Uses the version.h the CMake configure above generated.
CLI_SRC="src/nvtop.c src/info_messages_linux.c tests/processFilterCliFixture.c \
  src/interface.c src/interface_layout_selection.c src/interface_options.c src/interface_setup_win.c \
  src/interface_ring_buffer.c src/extract_gpuinfo.c src/pcie_utilization.c src/time.c src/plot.c src/meter.c \
  src/ini.c src/get_process_info_linux.c src/extract_processinfo_fdinfo.c src/nvlink_nvidia_disabled.c"
CLI_CFLAGS="$SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS -O1 -std=gnu11 -D_GNU_SOURCE -DHAS_REALLOCARRAY \
  -Iinclude -Ibuild/mayhem-tests/include"
# Only nvtop.c defines main, so the rename touches nothing else; the driver is linked separately.
mkdir -p "$OBJ/cli"
for f in $CLI_SRC; do
  # shellcheck disable=SC2086
  $CC $CLI_CFLAGS -Dmain=nvtop_main -c "$f" -o "$OBJ/cli/$(basename "${f%.c}").o"
done
# shellcheck disable=SC2086
$CC $CLI_CFLAGS $H/fuzz_cli.c "$OBJ"/cli/*.o "$OBJ/lsan_off.o" -lncurses -lm -ldl -o "$OUT/nvtop_cli"
