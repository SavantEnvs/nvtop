#!/usr/bin/env bash
#
# mayhem/test.sh — run nvtop's own test suite (built by mayhem/build.sh in build/mayhem-tests)
# with ctest and report CTRF counts. The suite asserts decoded values (gpu_metrics tables, fdinfo
# parsing, Intel/NVIDIA refresh results), rendered plots/meters, and golden output of the real CLI
# in snapshot mode (tests/processFilterCliTests.py, tests/layoutPreviewTests.py), and upstream's
# GoogleTest suites (interfaceTests: options/ini/layout/filters; processInfoTests).
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

B=build/mayhem-tests
if [ ! -f "$B/CTestTestfile.cmake" ]; then
  echo "test.sh: $B is missing — mayhem/build.sh did not build the test suite" >&2
  emit_ctrf cmake-ctest 0 1
  exit 1
fi

# Upstream builds its GoogleTest suites only when GTest is found; libgtest-dev is in the image, so a
# missing runner means CMake silently dropped them.
for t in interfaceTests processInfoTests; do
  if [ ! -x "$B/tests/$t" ]; then
    echo "test.sh: $B/tests/$t is missing — GTest was not found, upstream's GoogleTest suite was dropped" >&2
    emit_ctrf cmake-ctest 0 1
    exit 1
  fi
done

log=$(mktemp)
(cd "$B" && ctest --output-on-failure -j"$MAYHEM_JOBS") 2>&1 | tee "$log"
total=$(sed -nE 's/.*tests passed, ([0-9]+) tests failed out of ([0-9]+).*/\2/p' "$log" | tail -1)
failed=$(sed -nE 's/.*tests passed, ([0-9]+) tests failed out of ([0-9]+).*/\1/p' "$log" | tail -1)
skipped=$(grep -cE '\*\*\*Skipped|Not Run' "$log" || true)
rm -f "$log"
if [ -z "$total" ]; then
  echo "test.sh: could not read ctest's summary" >&2
  emit_ctrf cmake-ctest 0 1
  exit 1
fi
passed=$(( total - failed - skipped ))
emit_ctrf cmake-ctest "$passed" "$failed" "$skipped"
