/* Fuzz nvtop's configuration file loader: load_interface_options_from_config_file, the code
 * `nvtop -c <file>` (and the default ~/.config/nvtop/interface.ini) runs at start-up. It parses
 * the INI file with the bundled inih (src/ini.c) and nvtop_option_ini_handler, then normalizes the
 * process sort and filters. Two devices are present so [Device] sections naming their pdev apply.
 * After a load, the options are saved back to the file and loaded again, as nvtop does when
 * the user saves the setup window (save_interface_options_to_config_file).
 *
 * The input is written to a private temporary file under $TMPDIR (the loader reads a path). */
#include "nvtop/extract_gpuinfo_common.h"
#include "nvtop/interface_options.h"
#include "list.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char path[4096];
static struct gpu_info devices[2];

static void remove_scratch(void) { unlink(path); }

int LLVMFuzzerInitialize(int *argc, char ***argv) {
  (void)argc;
  (void)argv;
  const char *tmp = getenv("TMPDIR");
  if (!tmp || !*tmp)
    tmp = "/tmp";
  snprintf(path, sizeof(path), "%s/nvtop-fuzz-config-XXXXXX", tmp);
  int fd = mkstemp(path);
  if (fd < 0) {
    perror("mkstemp");
    abort();
  }
  close(fd);
  atexit(remove_scratch);
  return 0;
}

static void free_options(nvtop_interface_option *opt) {
  free(opt->gpu_specific_opts);
  free(opt->config_file_location);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  FILE *f = fopen(path, "w");
  if (!f)
    abort();
  if (size && fwrite(data, 1, size, f) != size)
    abort();
  fclose(f);

  LIST_HEAD(devs);
  memset(devices, 0, sizeof(devices));
  strcpy(devices[0].pdev, "0000:01:00.0");
  strcpy(devices[1].pdev, "0000:02:00.0");
  list_add_tail(&devices[0].list, &devs);
  list_add_tail(&devices[1].list, &devs);

  nvtop_interface_option opt;
  memset(&opt, 0, sizeof(opt));
  alloc_interface_options_internals(path, 2, &devs, &opt);
  if (load_interface_options_from_config_file(2, &opt)) {
    if (save_interface_options_to_config_file(2, &opt)) {
      nvtop_interface_option again;
      memset(&again, 0, sizeof(again));
      alloc_interface_options_internals(path, 2, &devs, &again);
      load_interface_options_from_config_file(2, &again);
      free_options(&again);
    }
  }
  free_options(&opt);
  return 0;
}
