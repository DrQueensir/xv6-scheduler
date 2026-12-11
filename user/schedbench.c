// Standardized scheduling benchmark for CFS and Lottery in xv6.
//
// Usage: schedbench MODE N AMOUNT TRIAL
//
// MODE:
//   cpu     - equal CPU-bound jobs
//   mixed   - CPU-bound and periodically sleeping jobs
//   io      - all jobs frequently sleep and wake
//   stagger - jobs start useful work at different times
//   finite  - jobs complete different fixed amounts of work
//   weighted - equal CPU-bound jobs given 1:2:...:N shares (setshare)
//
// N      = number of child PROCESSES, from 2 to 8
// AMOUNT = duration in ticks, except finite (workload size)
// TRIAL  = run label; also seeds the lottery RNG (no-op on CFS), so a
//          given trial is reproducible and different trials differ
//
// Kernel metrics cover the entire child's lifetime, including
// startup and exit, not just the timed workload interval. Children
// sleep (not spin) until the common start, so the barrier adds sleep
// time but no CPU time.
//
// Each process also prints one machine-readable line:
//   CSV,mode,n,amount,trial,proc,pid,shares,turnaround,response,
//       waiting,cpu_ticks,sleeping,dispatches,max_wait,select_total,
//       run_time,expected_share_tenths
// run_time is CPU time in hardware timer units (finer than ticks).

#include "kernel/types.h"
#include "kernel/schedstat.h"
#include "user/user.h"

#define MAXCHILD    8
#define BLOCK_ITERS 10000
#define START_DELAY 20

#define MODE_CPU      0
#define MODE_MIXED    1
#define MODE_IO       2
#define MODE_STAGGER  3
#define MODE_FINITE   4
#define MODE_WEIGHTED 5

struct result {
  int pid;
  int reaped;
  struct schedstat st;
};

static void
compute_block(volatile uint64 *checksum)
{
  for (int j = 0; j < BLOCK_ITERS; j++)
    *checksum += (j % 7) + 1;
}

static int
parse_mode(const char *name)
{
  if (strcmp(name, "cpu") == 0)
    return MODE_CPU;
  if (strcmp(name, "mixed") == 0)
    return MODE_MIXED;
  if (strcmp(name, "io") == 0)
    return MODE_IO;
  if (strcmp(name, "stagger") == 0)
    return MODE_STAGGER;
  if (strcmp(name, "finite") == 0)
    return MODE_FINITE;
  if (strcmp(name, "weighted") == 0)
    return MODE_WEIGHTED;

  return -1;
}

static void
usage(void)
{
  printf("Usage: schedbench MODE N AMOUNT TRIAL\n");
  printf("MODE: cpu | mixed | io | stagger | finite | weighted\n");
  printf("N: 2-8 processes (not CPUs)\n");
  printf("AMOUNT: ticks; for finite, work blocks\n");
  printf("TRIAL: run label; also seeds the lottery RNG\n");
}

static void
child_run(int mode, int index, int n, int amount, int start)
{
  volatile uint64 checksum = 0;
  uint64 blocks = 0;
  int own_start = start;

  // Weighted mode: child i receives i + 1 shares (tickets or weight).
  if (mode == MODE_WEIGHTED && setshare(index + 1) < 0) {
    printf("BENCH_FAIL: setshare failed\n");
    exit(1);
  }

  if (mode == MODE_STAGGER)
    own_start += (index * amount) / n;

  // Sleep until the start so waiting does not count as CPU time.
  while (uptime() < own_start)
    pause(1);

  if (mode == MODE_FINITE) {

    // Children perform increasing amounts of fixed work. The factor of
    // 500 makes even the smallest job run for ~2 s of CPU (~18 ticks),
    // so no job finishes within a few ticks (M2 feedback).
    uint64 target = (uint64)amount * (index + 1) * 500;

    while (blocks < target) {
      compute_block(&checksum);
      blocks++;
    }

  } else {

    // Timed workloads share the same final deadline.
    int deadline = start + amount;

    while (uptime() < deadline) {
      compute_block(&checksum);
      blocks++;

      if (mode == MODE_IO && blocks % 2 == 0) {
        pause(2);
      } else if (mode == MODE_MIXED) {

        if (index % 3 == 1 && blocks % 8 == 0)
          pause(1);

        if (index % 3 == 2 && blocks % 4 == 0)
          pause(3);
      }
    }
  }
  if (blocks == 0) {
    printf("BENCH_FAIL: child %d completed no work\n", getpid());
    exit(1);
  }
  exit(0);
}

static int
find_pid(int pid, int *pids, int n)
{
  for (int i = 0; i < n; i++) {
    if (pids[i] == pid)
      return i;
  }

  return -1;
}

static void
print_percent(uint64 tenths)
{
  printf("%ld.%ld%%", tenths / 10, tenths % 10);
}

int
main(int argc, char *argv[])
{
  if (argc != 5) {
    usage();
    exit(1);
  }

  int mode = parse_mode(argv[1]);
  int n = atoi(argv[2]);
  int amount = atoi(argv[3]);
  int trial = atoi(argv[4]);

  if (mode < 0 || n < 2 || n > MAXCHILD || amount < 20 || amount > 1000 ||
      trial < 1) {
    usage();
    exit(1);
  }

  int pids[MAXCHILD];
  struct result res[MAXCHILD];

  memset(pids, 0, sizeof(pids));
  memset(res, 0, sizeof(res));

  setseed(trial); // reproducible lottery draws; no-op on CFS

  int start = uptime() + START_DELAY;
  int created = 0;
  int failed = 0;

  printf("\n=== SCHEDBENCH: %s ===\n", argv[1]);
  printf("Processes=%d Amount=%d Trial=%d\n", n, amount, trial);
  printf("Run xv6 with CPUS=1 (single CPU)\n");

  // Create the child processes.
  for (int i = 0; i < n; i++) {
    int pid = fork();

    if (pid < 0) {
      printf("BENCH_FAIL: fork failed\n");
      failed = 1;
      break;
    }

    if (pid == 0) {
      child_run(mode, i, n, amount, start);
      exit(1);
    }

    pids[i] = pid;
    res[i].pid = pid;
    created++;
  }

  // Collect kernel statistics from each completed child.
  for (int i = 0; i < created; i++) {
    int status = -1;
    struct schedstat st;

    int pid = waitstat(&status, &st);
    int index = find_pid(pid, pids, created);

    if (pid < 0 || index < 0 || res[index].reaped) {
      failed = 1;
      printf("BENCH_FAIL: missing or unexpected child\n");
      break;
    }

    res[index].reaped = 1;
    res[index].st = st;

    if (status != 0)
      failed = 1;
  }

  if (created != n)
    failed = 1;

  for (int i = 0; i < created; i++) {
    if (!res[i].reaped)
      failed = 1;
  }

  if (failed) {
    printf("BENCH_FAIL: incomplete results\n");
    exit(1);
  }

  // Accumulate the requested scheduling statistics.
  uint64 total_run = 0;
  uint64 total_turn = 0;
  uint64 total_resp = 0;
  uint64 total_wait = 0;
  uint64 total_sleep = 0;
  uint64 total_dispatches = 0;
  uint64 total_max_wait = 0;
  uint64 total_select = 0;
  uint64 total_time = 0;

  uint max_wait_overall = 0;

  for (int i = 0; i < n; i++) {
    struct schedstat *s = &res[i].st;

    total_run += s->total_run_ticks;
    total_turn += s->completion_tick - s->arrival_tick;
    total_resp += s->first_run_tick - s->arrival_tick;
    total_wait += s->total_wait_ticks;
    total_sleep += s->total_sleep_ticks;
    total_dispatches += s->context_switches;
    total_max_wait += s->max_wait_ticks;
    total_select += s->sched_select_time;
    total_time += s->total_run_time;

    if (s->max_wait_ticks > max_wait_overall)
      max_wait_overall = s->max_wait_ticks;
  }

  // Print individual process statistics.
  for (int i = 0; i < n; i++) {
    struct schedstat *s = &res[i].st;

    uint turn = s->completion_tick - s->arrival_tick;
    uint resp = s->first_run_tick - s->arrival_tick;

    uint64 share =
      total_run ? (uint64)s->total_run_ticks * 1000 / total_run : 0;
    uint64 fine_share = total_time ? s->total_run_time * 1000 / total_time : 0;
    uint64 expected = 0;
    int shares = 1;
    if (mode == MODE_CPU)
      expected = 1000 / n;
    if (mode == MODE_WEIGHTED) {
      shares = i + 1;
      expected = (uint64)shares * 1000 / (n * (n + 1) / 2);
    }

    uint64 avg_select =
      s->context_switches ? s->sched_select_time / s->context_switches : 0;

    printf("\nProcess %d (PID %d)\n", i + 1, res[i].pid);

    printf("  Turnaround=%d ticks  Response=%d ticks\n", turn, resp);

    printf("  Waiting=%d ticks  CPU=%d ticks\n", s->total_wait_ticks,
           s->total_run_ticks);

    printf("  Sleeping=%d ticks  MaxWaitInterval=%d ticks\n",
           s->total_sleep_ticks, s->max_wait_ticks);

    printf("  Dispatches=%d\n", s->context_switches);

    printf("  SelectionTotal=%ld hardware timer units\n", s->sched_select_time);

    printf("  SelectionAvg=%ld hardware timer units/dispatch\n", avg_select);

    printf("  RunTime=%ld hardware timer units\n", s->total_run_time);

    printf("  ActualCPUShare=");
    print_percent(share);
    printf(" (ticks)  ");
    print_percent(fine_share);
    printf(" (timer)");

    if (mode == MODE_CPU || mode == MODE_WEIGHTED) {
      printf("  ExpectedCPUShare=");
      print_percent(expected);
    }

    printf("\n");

    printf("CSV,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%ld,%ld,%ld\n",
           argv[1], n, amount, trial, i + 1, res[i].pid, shares, turn, resp,
           s->total_wait_ticks, s->total_run_ticks, s->total_sleep_ticks,
           s->context_switches, s->max_wait_ticks, s->sched_select_time,
           s->total_run_time, expected);
  }

  // Print averages of the requested statistics.
  printf("\n=== AVERAGE RESULTS ===\n");

  printf("AvgTurnaround=%ld ticks  AvgResponse=%ld ticks\n", total_turn / n,
         total_resp / n);

  printf("AvgWaiting=%ld ticks  AvgCPU=%ld ticks\n", total_wait / n,
         total_run / n);

  printf("AvgSleeping=%ld ticks  AvgDispatches=%ld\n", total_sleep / n,
         total_dispatches / n);

  printf("AvgMaxWaitInterval=%ld ticks\n", total_max_wait / n);

  printf("LargestWaitInterval=%d ticks\n", max_wait_overall);

  printf("AvgSelectionOverhead=%ld hardware timer units/dispatch\n",
         total_dispatches ? total_select / total_dispatches : 0);

  if (mode != MODE_CPU && mode != MODE_WEIGHTED) {
    printf("CPU demand/arrivals differ; equal shares are not assumed.\n");
  }

  printf("Measurements include each child's startup and exit.\n");
  printf("BENCH_PASS\n");

  exit(0);
}
