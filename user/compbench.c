// Milestone 4 comparison benchmark (shared by the Lottery, CFS and
// Round Robin branches; the file is identical on all three).
//
// Usage:
//   compbench share DUR TRIAL S1 S2 ... Sk    (or: share DUR TRIAL xN)
//       k CPU-bound children (xN = N children with one share each); child i gets Si shares via setshare()
//       (lottery: tickets, CFS: weight, RR: ignored). Measures each
//       child's CPU share against its expected share Si / sum(S).
//   compbench io DUR TRIAL NCPU NIO
//       NCPU CPU-bound children plus NIO I/O-bound children that do a
//       short burst of work (~3 ms) and then sleep for one tick,
//       repeatedly. Measures how quickly a woken I/O-bound process is
//       dispatched (wakeup latency), i.e. its response time.
//
// DUR is the measured interval in ticks (100 ms each). TRIAL seeds the
// lottery RNG (no-op on CFS and RR), so every run is reproducible.
// Children sleep until a common start time so the barrier costs no CPU.
//
// Every child produces one machine-readable line:
//   CMP,test,label,dur,trial,proc,kind,shares,run_time,expected_x1000,
//       total_wait_time,max_wait_time,wake_latency,wakeups,dispatches,
//       select_total,turnaround_ticks
// Times are hardware timer units (10 MHz in QEMU: 10 units = 1 us).
// expected_x1000 is the expected CPU share in thousandths of a percent
// (0 when no share is expected, e.g. I/O-bound children).

#include "kernel/types.h"
#include "kernel/schedstat.h"
#include "user/user.h"

#define MAXCHILD    40
#define START_DELAY 20 // ticks
#define IO_BURST    50 // work blocks per I/O burst (~3 ms)

static volatile uint64 sink;

// Per-child bookkeeping lives in static storage: xv6 gives user
// programs a single 4 KB stack page, too small for these arrays.
static int shares[MAXCHILD];
static int io_kind[MAXCHILD]; // 1 = I/O-bound child
static int pids[MAXCHILD];
static struct schedstat st[MAXCHILD];
static int got[MAXCHILD];

static void
work_block(void)
{
  for (int j = 0; j < 10000; j++)
    sink += j;
}

static void
wait_until(int t)
{
  while (uptime() < t)
    pause(1);
}

static void
cpu_child(int shares, int start, int end)
{
  if (shares > 0 && setshare(shares) < 0) {
    printf("COMPBENCH_FAIL setshare(%d)\n", shares);
    exit(1);
  }
  wait_until(start);
  while (uptime() < end)
    work_block();
  exit(0);
}

static void
io_child(int start, int end)
{
  wait_until(start);
  while (uptime() < end) {
    for (int b = 0; b < IO_BURST; b++)
      work_block();
    pause(1); // block, as if waiting for a device
  }
  exit(0);
}

static void
usage(void)
{
  printf("Usage: compbench share DUR TRIAL S1 ... Sk | xN\n");
  printf("       compbench io DUR TRIAL NCPU NIO\n");
  exit(1);
}

// Print x/1000 as a percentage with 2 decimals (input in thousandths
// of a percent, i.e. share * 100000).
static void
pct(uint64 x)
{
  uint64 hundredths = (x + 5) / 10;
  printf("%ld.%ld%ld%%", hundredths / 100, (hundredths / 10) % 10,
         hundredths % 10);
}

int
main(int argc, char *argv[])
{
  if (argc < 4)
    usage();

  int is_share = strcmp(argv[1], "share") == 0;
  int is_io = strcmp(argv[1], "io") == 0;
  if (!is_share && !is_io)
    usage();

  int dur = atoi(argv[2]);
  int trial = atoi(argv[3]);
  int n = 0;
  char label[64];
  int li = 0;

  if (dur < 1 || trial < 1)
    usage();

  if (is_share && argc == 5 && argv[4][0] == 'x') {
    // shorthand "xN": N equal CPU-bound children (exec allows at most
    // MAXARG = 32 arguments, too few to list 32 shares one by one)
    n = atoi(argv[4] + 1);
    if (n < 1 || n > MAXCHILD)
      usage();
    for (int i = 0; i < n; i++) {
      shares[i] = 1;
      io_kind[i] = 0;
    }
    char *src = argv[4];
    while (*src && li < 8)
      label[li++] = *src++;
  } else if (is_share) {
    n = argc - 4;
    if (n < 1 || n > MAXCHILD)
      usage();
    for (int i = 0; i < n; i++) {
      shares[i] = atoi(argv[4 + i]);
      io_kind[i] = 0;
      if (shares[i] < 1 || shares[i] > 100)
        usage();
      // label like 1:2:3:4 (truncated if very long)
      for (char *c = argv[4 + i]; *c && li < 60; c++)
        label[li++] = *c;
      if (i + 1 < n && li < 60)
        label[li++] = ':';
    }
    if (li >= 60) { // long equal allocations: label as Nx1
      li = 0;
      label[li++] = 'x';
    }
  } else {
    if (argc != 6)
      usage();
    int ncpu = atoi(argv[4]);
    int nio = atoi(argv[5]);
    n = ncpu + nio;
    if (ncpu < 0 || nio < 1 || n > MAXCHILD)
      usage();
    for (int i = 0; i < n; i++) {
      shares[i] = 1;
      io_kind[i] = i >= ncpu;
    }
    // label like 4cpu+2io
    label[li++] = '0' + ncpu / 10;
    label[li++] = '0' + ncpu % 10;
    label[li++] = 'c';
    label[li++] = '+';
    label[li++] = '0' + nio / 10;
    label[li++] = '0' + nio % 10;
    label[li++] = 'i';
  }
  label[li] = 0;

  setseed(trial); // reproducible lottery draws; no-op elsewhere

  int start = uptime() + START_DELAY;
  int end = start + dur;
  int total_shares = 0;
  for (int i = 0; i < n; i++)
    if (!io_kind[i])
      total_shares += shares[i];

  for (int i = 0; i < n; i++) {
    int pid = fork();
    if (pid < 0) {
      printf("COMPBENCH_FAIL fork\n");
      exit(1);
    }
    if (pid == 0) {
      if (io_kind[i])
        io_child(start, end);
      else
        cpu_child(is_share ? shares[i] : 0, start, end);
    }
    pids[i] = pid;
  }

  for (int i = 0; i < n; i++)
    got[i] = 0;
  for (int k = 0; k < n; k++) {
    int status;
    struct schedstat s;
    int pid = waitstat(&status, &s);
    if (pid < 0 || status != 0) {
      printf("COMPBENCH_FAIL child\n");
      exit(1);
    }
    for (int i = 0; i < n; i++)
      if (pids[i] == pid) {
        st[i] = s;
        got[i] = 1;
      }
  }

  // CPU shares are computed among the CPU-bound children only.
  uint64 cpu_time = 0;
  for (int i = 0; i < n; i++)
    if (got[i] && !io_kind[i])
      cpu_time += st[i].total_run_time;

  printf("\n=== COMPBENCH %s %s dur=%d trial=%d ===\n", argv[1], label, dur,
         trial);
  for (int i = 0; i < n; i++) {
    struct schedstat *s = &st[i];
    uint64 expected = 0;
    uint64 actual = 0;
    if (!io_kind[i]) {
      expected = (uint64)shares[i] * 100000 / total_shares;
      actual = cpu_time ? s->total_run_time * 100000 / cpu_time : 0;
    }
    uint64 lat_us = s->wakeups ? s->wake_latency / s->wakeups / 10 : 0;
    printf("P%d %s", i + 1, io_kind[i] ? "io " : "cpu");
    if (!io_kind[i]) {
      printf(" shares=%d expected=", shares[i]);
      pct(expected);
      printf(" actual=");
      pct(actual);
    } else {
      printf(" wakeups=%d avg_wake_latency=%ld us max_wait=%ld us", s->wakeups,
             lat_us, s->max_wait_time / 10);
    }
    printf("\n");
    printf("CMP,%s,%s,%d,%d,%d,%s,%d,%ld,%ld,%ld,%ld,%ld,%d,%d,%ld,%d\n",
           argv[1], label, dur, trial, i + 1, io_kind[i] ? "io" : "cpu",
           shares[i], s->total_run_time, expected, s->total_wait_time,
           s->max_wait_time, s->wake_latency, s->wakeups, s->context_switches,
           s->sched_select_time, s->completion_tick - s->arrival_tick);
  }
  printf("COMPBENCH_PASS\n");
  exit(0);
}
