// Milestone 3: Lottery scheduling proportional-share test.
//
// Usage: lotterytest [duration_ticks] [tickets ...]
//   default: lotterytest 300 30 20 10
//
// The parent forks one CPU-bound child per ticket value. Every child
// spins until the same absolute deadline (start + duration), so all
// children compete for the CPU over exactly the same time window. When
// they finish, the parent collects each child's CPU runtime with
// waitstat() (Milestone 2) and compares the observed CPU share with the
// share predicted by lottery scheduling: tickets_i / sum(tickets).
//
// Run with CPUS=1 so that the children really compete for one CPU.

#include "kernel/types.h"
#include "kernel/schedstat.h"
#include "user/user.h"

#define MAXCHILD 8

struct result {
  int pid;
  int tickets;
  struct schedstat st;
};

// Print x/10 with one decimal place (xv6 printf has no floats).
static void
print_tenths(int x)
{
  printf("%d.%d", x / 10, x % 10);
}

int
main(int argc, char *argv[])
{
  int duration = 300;
  int tickets[MAXCHILD] = {30, 20, 10};
  int n = 3;

  if (argc >= 2)
    duration = atoi(argv[1]);
  if (argc >= 3) {
    n = argc - 2;
    if (n > MAXCHILD)
      n = MAXCHILD;
    for (int i = 0; i < n; i++)
      tickets[i] = atoi(argv[i + 2]);
  }

  int total_tickets = 0;
  for (int i = 0; i < n; i++)
    total_tickets += tickets[i];

  setseed(377); // reproducible lottery draws

  int start = uptime();
  int deadline = start + duration;
  int pids[MAXCHILD];
  int parent_tickets = gettickets();

  printf("lotterytest: %d children, %d ticks, tickets:", n, duration);
  for (int i = 0; i < n; i++)
    printf(" %d", tickets[i]);
  printf("\n");

  for (int i = 0; i < n; i++) {
    // Set our own tickets first so the child inherits them at fork:
    // the child then holds the right count from its very first lottery.
    if (settickets(tickets[i]) < 0) {
      printf("settickets(%d) failed\n", tickets[i]);
      exit(1);
    }
    int pid = fork();
    if (pid < 0) {
      printf("fork failed\n");
      exit(1);
    }
    if (pid == 0) {
      volatile uint64 x = 0;
      while (uptime() < deadline) {
        for (int j = 0; j < 10000; j++)
          x += j;
      }
      exit(0);
    }
    pids[i] = pid;
  }
  settickets(parent_tickets);

  // Collect results; waitstat returns children in completion order,
  // so match each one back to its ticket count by pid.
  struct result res[MAXCHILD];
  int total_run = 0;
  for (int k = 0; k < n; k++) {
    int status;
    struct schedstat st;
    int pid = waitstat(&status, &st);
    if (pid < 0) {
      printf("waitstat failed\n");
      exit(1);
    }
    for (int i = 0; i < n; i++) {
      if (pids[i] == pid) {
        res[i].pid = pid;
        res[i].tickets = st.tickets;
        res[i].st = st;
        total_run += st.total_run_ticks;
      }
    }
  }

  printf("PID Tickets CPU Wait Resp Switch Expected%% Observed%%\n");
  for (int i = 0; i < n; i++) {
    struct schedstat *s = &res[i].st;
    int expected = (res[i].tickets * 1000) / total_tickets;
    int observed = total_run ? (int)(s->total_run_ticks * 1000) / total_run : 0;
    printf("%d  %d  %d  %d  %d  %d  ", res[i].pid, res[i].tickets,
           s->total_run_ticks, s->total_wait_ticks,
           s->first_run_tick - s->arrival_tick, s->context_switches);
    print_tenths(expected);
    printf("  ");
    print_tenths(observed);
    printf("\n");
  }
  printf("total CPU ticks measured: %d\n", total_run);
  exit(0);
}
