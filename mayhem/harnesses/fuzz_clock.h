/* Deterministic clock for the fdinfo harnesses.
 * The parsers read the time with nvtop_get_current_time() (clock_gettime); build.sh compiles
 * the parser sources with -Dclock_gettime=fuzz_clock_gettime so each sample of an input is one
 * second after the previous one, independent of host speed. Reset at the start of every input. */
#ifndef NVTOP_FUZZ_CLOCK_H
#define NVTOP_FUZZ_CLOCK_H
#include <time.h>
extern struct timespec fuzz_clock_now;
int fuzz_clock_gettime(clockid_t clock_id, struct timespec *out);
#endif
