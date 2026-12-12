//our modifications start

#ifndef SCHEDSTAT_H
#define SCHEDSTAT_H

struct schedstat {
  uint arrival_tick;
  uint first_run_tick;
  uint completion_tick;
  uint total_wait_ticks;
  uint total_run_ticks;
  uint context_switches;
  uint max_wait_ticks;
  uint total_sleep_ticks;
  uint64 sched_select_time;
  uint64 total_run_time;  // CPU time in hardware timer units (M4)
  uint64 total_wait_time; // RUNNABLE->RUNNING delay, timer units (M4)
  uint64 max_wait_time;   // longest single delay, timer units (M4)
  uint64 wake_latency;    // total wakeup->dispatch delay, timer units (M4)
  uint wakeups;           // number of wakeups measured (M4)
  int tickets;            // lottery tickets held at exit (Milestone 3)
};

#endif

//our modifications end
