//futher modifications
#include "kernel/types.h"
#include "kernel/schedstat.h"
#include "user/user.h"

#define NCHILD         3
#define TEST_TICKS     120
#define DEFAULT_WEIGHT 1024

int
main(void)
{
  int start = uptime() + 10;
  int status;
  int pid;
  struct schedstat st;
  int pids[NCHILD];
  uint cpu[NCHILD];
  uint dispatches[NCHILD];
  uint64 select_times[NCHILD];

  uint64 total_cpu = 0;
  uint total_weight = NCHILD * DEFAULT_WEIGHT;

  printf("Starting CFS fairness test\n");

  for (int i = 0; i < NCHILD; i++) {
    pid = fork();
    if (pid < 0) {
      printf("fork failed\n");
      exit(1);
    }
    if (pid == 0) {
      volatile uint64 result = 0;
      uint64 work = 0;

      while (uptime() < start)
        ;

      while (uptime() < start + TEST_TICKS) {
        for (int j = 0; j < 10000; j++) {
          result += j % 7;
        }
        work++;
      }
      printf("PID %d: work = %ld\n", getpid(), work);
      (void)result;
      exit(0);
    }
  }
  for (int i = 0; i < NCHILD; i++) {
    pid = waitstat(&status, &st);
    if (pid < 0) {
      printf("waitstat failed\n");
      exit(1);
    }
    pids[i] = pid;
    cpu[i] = st.total_run_ticks;
    dispatches[i] = st.context_switches;
    select_times[i] = st.sched_select_time;
    total_cpu += cpu[i];
    printf("\nPID %d Scheduling Metrics:\n", pid);

    printf("  Turnaround Time: %d ticks\n",
           st.completion_tick - st.arrival_tick);

    printf("  Response Time: %d ticks\n", st.first_run_tick - st.arrival_tick);

    printf("  Waiting Time: %d ticks\n", st.total_wait_ticks);

    printf("  CPU Runtime: %d ticks\n", st.total_run_ticks);

    printf("  Scheduling Dispatches: %d\n", st.context_switches);

    printf("  Maximum Wait Interval: %d ticks\n", st.max_wait_ticks);

    printf("  Sleeping Time: %d ticks\n", st.total_sleep_ticks);
  }

  for (int i = 0; i < NCHILD; i++) {
    uint64 actual = 0;

    if (total_cpu > 0) {
      actual = (uint64)cpu[i] * 1000 / total_cpu;
    }

    uint64 expected = (uint64)DEFAULT_WEIGHT * 1000 / total_weight;

    uint64 difference =
      actual > expected ? actual - expected : expected - actual;
    uint64 avg_overhead = 0;

    if (dispatches[i] > 0) {
      avg_overhead = select_times[i] / dispatches[i];
    }
    printf("PID %d: CPU=%d ticks\n", pids[i], cpu[i]);

    printf(" Actual=%ld.%ld percent, Expected=%ld.%ld percent\n", actual / 10,
           actual % 10, expected / 10, expected % 10);

    printf("  Difference=%ld.%ld percentage points\n", difference / 10,
           difference % 10);

    printf("  Average selection overhead=%ld timer units\n", avg_overhead);
  }

  printf("CFS fairness test complete\n");
  exit(0);
}
