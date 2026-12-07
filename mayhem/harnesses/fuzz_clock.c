#include "fuzz_clock.h"
struct timespec fuzz_clock_now;
int fuzz_clock_gettime(clockid_t clock_id, struct timespec *out) {
  (void)clock_id;
  *out = fuzz_clock_now;
  return 0;
}
