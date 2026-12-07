/* File-input driver for the `cli` target: nvtop's real main() (src/nvtop.c, compiled with
 * -Dmain=nvtop_main) over upstream's deterministic fixture devices (tests/processFilterCliFixture.c,
 * the same sources upstream's processFilterCliTests use). It reaches the getopt_long option parsing
 * (--delay, --encode-hide, --type, --user, --hide-user, --loop, ...), the process filters and the
 * snapshot JSON printer.
 *
 * Usage: nvtop_cli <file>. The file holds the argument vector, NUL-separated. "-s" is always passed
 * first, so nvtop prints a snapshot instead of starting the ncurses interface (which needs a
 * terminal). Each input is its own process: an exit() from --help, --version or an option error
 * ends it, as it ends nvtop.
 *
 * The only mock is the environment's clock sleep: nanosleep() returns at once. `--loop` prints
 * snapshots until SIGINT (upstream's processFilterCliTests ends it the same way); after
 * MAX_SNAPSHOTS sleeps the mock raises SIGINT, which nvtop's own handler turns into the end of
 * the loop. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_SNAPSHOTS 3

int nvtop_main(int argc, char **argv);

static unsigned sleeps;

int nanosleep(const struct timespec *req, struct timespec *rem) {
  (void)req;
  if (rem) {
    rem->tv_sec = 0;
    rem->tv_nsec = 0;
  }
  if (++sleeps > MAX_SNAPSHOTS)
    raise(SIGINT); // the user's Ctrl-C: nvtop's handler sets signal_exit and the loop ends
  return 0;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <file of NUL-separated arguments>\n", argv[0]);
    return 2;
  }
  FILE *f = fopen(argv[1], "rb");
  if (!f) {
    perror(argv[1]);
    return 2;
  }
  size_t cap = 4096, size = 0;
  char *buf = malloc(cap + 1);
  if (!buf)
    abort();
  size_t n;
  while ((n = fread(buf + size, 1, cap - size, f)) > 0) {
    size += n;
    if (size == cap) {
      cap *= 2;
      buf = realloc(buf, cap + 1);
      if (!buf)
        abort();
    }
  }
  fclose(f);
  buf[size] = '\0';

  size_t nargs = 0;
  for (size_t pos = 0; pos < size; pos += strlen(buf + pos) + 1)
    ++nargs;
  char **args = calloc(nargs + 3, sizeof(*args));
  if (!args)
    abort();
  int ac = 0;
  args[ac++] = "nvtop";
  args[ac++] = "-s"; // first, so a "--" in the input cannot hide it
  for (size_t pos = 0; pos < size; pos += strlen(buf + pos) + 1)
    args[ac++] = buf + pos;
  args[ac] = NULL;
  return nvtop_main(ac, args);
}
