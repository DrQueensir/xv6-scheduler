// Milestone 4 test suite: runs every comparison test TRIALS times
// (default 10, as the TA asked) by exec'ing compbench. Identical on the
// Lottery, CFS and Round Robin branches.
//
// Usage: m4suite [TRIALS] [PART]
//   PART: all (default) | ratio | converge | scale | io
//
//   ratio    - CPU share vs. share allocation, 100 ticks each:
//              1:1:1:1, 1:2:3:4, 1:9, 1:2:4:8:16, 8:1:1:1:1:1:1:1
//   converge - allocation 1:2:3:4 at run lengths 10, 20, 50 and 200
//              ticks (the 100-tick point is the ratio test's 1:2:3:4
//              run): how close shares get as runs get longer
//   scale    - N equal CPU-bound processes, N = 2, 4, 8, 16, 32
//              (50 ticks): fairness and overhead as N grows
//   io       - 4 CPU hogs plus 1, 2 or 4 I/O-bound processes
//              (100 ticks): response time of processes that sleep often

#include "kernel/types.h"
#include "user/user.h"

static int failures = 0;
static int runs = 0;
static char *part = "all";

static void
run(char **args)
{
  runs++;
  printf("SUITE_RUN %d", runs);
  for (char **a = args + 1; *a; a++)
    printf(" %s", *a);
  printf("\n");
  int pid = fork();
  if (pid < 0) {
    printf("SUITE_FAIL fork\n");
    exit(1);
  }
  if (pid == 0) {
    exec("compbench", args);
    printf("SUITE_FAIL exec\n");
    exit(1);
  }
  int status;
  wait(&status);
  if (status != 0)
    failures++;
}

static int
want(char *name)
{
  return strcmp(part, "all") == 0 || strcmp(part, name) == 0;
}

// itoa into a caller buffer (small non-negative numbers only)
static char *
num(char *buf, int v)
{
  char tmp[12];
  int i = 0;
  do {
    tmp[i++] = '0' + v % 10;
    v /= 10;
  } while (v > 0);
  int j = 0;
  while (i > 0)
    buf[j++] = tmp[--i];
  buf[j] = 0;
  return buf;
}

int
main(int argc, char *argv[])
{
  int trials = argc > 1 ? atoi(argv[1]) : 10;
  if (argc > 2)
    part = argv[2];
  if (trials < 1 || trials > 50) {
    printf("Usage: m4suite [TRIALS] [all|ratio|converge|scale|io]\n");
    exit(1);
  }

  static char *ratios[][10] = {
    {"1", "1", "1", "1", 0},
    {"1", "2", "3", "4", 0},
    {"1", "9", 0},
    {"1", "2", "4", "8", "16", 0},
    {"8", "1", "1", "1", "1", "1", "1", "1", 0},
  };
  static char *durs[] = {"10", "20", "50", "200"};
  static int scale_n[] = {2, 4, 8, 16, 32};
  static char *nio[] = {"1", "2", "4"};

  printf("SUITE_START trials=%d part=%s\n", trials, part);
  for (int t = 1; t <= trials; t++) {
    char tb[12];
    num(tb, t);

    if (want("ratio"))
      for (int r = 0; r < 5; r++) {
        char *args[16] = {"compbench", "share", "100", tb};
        int k = 4;
        for (char **s = ratios[r]; *s; s++)
          args[k++] = *s;
        args[k] = 0;
        run(args);
      }

    if (want("converge"))
      for (int d = 0; d < 4; d++) {
        char *args[] = {"compbench", "share", durs[d], tb, "1",
                        "2",         "3",     "4",     0};
        run(args);
      }

    if (want("scale"))
      for (int s = 0; s < 5; s++) {
        char xb[8] = "x";
        num(xb + 1, scale_n[s]);
        char *args[] = {"compbench", "share", "50", tb, xb, 0};
        run(args);
      }

    if (want("io"))
      for (int i = 0; i < 3; i++) {
        char *args[] = {"compbench", "io", "100", tb, "4", nio[i], 0};
        run(args);
      }
  }
  printf("SUITE_DONE runs=%d failures=%d\n", runs, failures);
  exit(failures ? 1 : 0);
}
