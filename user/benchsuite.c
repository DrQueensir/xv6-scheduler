// Runs the full M4 benchmark matrix by exec'ing schedbench.
//
// Usage: benchsuite [TRIALS]   (default 3)
//
// Matrix: modes {cpu, mixed, io, stagger, finite, weighted}
//         x processes {2, 4, 8} x TRIALS, amount 100.
// Each schedbench run prints CSV lines that collect.py extracts.

#include "kernel/types.h"
#include "user/user.h"

static char *modes[] = {"cpu", "mixed", "io", "stagger", "finite", "weighted"};
static char *procs[] = {"2", "4", "8"};

int
main(int argc, char *argv[])
{
  int trials = argc > 1 ? atoi(argv[1]) : 3;
  int nmodes = sizeof(modes) / sizeof(modes[0]);
  int nprocs = sizeof(procs) / sizeof(procs[0]);
  int total = nmodes * nprocs * trials;
  int run = 0;
  int failures = 0;

  if (trials < 1 || trials > 20) {
    printf("Usage: benchsuite [TRIALS 1-20]\n");
    exit(1);
  }

  printf("SUITE_START runs=%d\n", total);
  for (int m = 0; m < nmodes; m++) {
    for (int p = 0; p < nprocs; p++) {
      for (int t = 1; t <= trials; t++) {
        char trial[4];
        trial[0] = '0' + t / 10;
        trial[1] = '0' + t % 10;
        trial[2] = 0;
        char *args[] = {"schedbench",
                        modes[m],
                        procs[p],
                        "100",
                        t < 10 ? trial + 1 : trial,
                        0};

        run++;
        printf("SUITE_RUN %d/%d %s %s %d\n", run, total, modes[m], procs[p], t);
        int pid = fork();
        if (pid < 0) {
          printf("SUITE_FAIL fork\n");
          exit(1);
        }
        if (pid == 0) {
          exec("schedbench", args);
          printf("SUITE_FAIL exec\n");
          exit(1);
        }
        int status;
        wait(&status);
        if (status != 0)
          failures++;
      }
    }
  }
  printf("SUITE_DONE runs=%d failures=%d\n", total, failures);
  exit(failures ? 1 : 0);
}
