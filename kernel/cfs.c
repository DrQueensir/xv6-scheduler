//futher more modifications
#include "types.h"
#include "param.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#include "cfs.h"
// One timer tick's worth of vruntime credit for sleepers.
#define CFS_SLEEPER_CREDIT 1000000ULL
static struct {
  struct spinlock lock;
  struct proc *heap[NPROC];
  int count;
  uint64 min_vruntime;
} runqueue;

// To break ties
static int
cfs_less(struct proc *a, struct proc *b)
{
  if (a->vruntime != b->vruntime) {
    return a->vruntime < b->vruntime;
  }
  return a->pid < b->pid;
}

// ofc to swap to process in the tree/heap
static void
cfs_swap(int i, int j)
{
  struct proc *tmp = runqueue.heap[i];
  runqueue.heap[i] = runqueue.heap[j];
  runqueue.heap[j] = tmp;
}

// adjusting to a new process being add
static void
cfs_sift_up(int i)
{
  while (i > 0) {
    int parent = (i - 1) / 2;
    if (!cfs_less(runqueue.heap[i], runqueue.heap[parent])) {
      break;
    }
    cfs_swap(i, parent);
    i = parent;
  }
}

// recalibrating after the root node is removed
static void
cfs_sift_down(int i)
{
  for (;;) {
    int left = (2 * i) + 1;
    int right = left + 1;
    int smallest = i;

    if (left < runqueue.count &&
        cfs_less(runqueue.heap[left], runqueue.heap[smallest])) {
      smallest = left;
    }

    if (right < runqueue.count &&
        cfs_less(runqueue.heap[right], runqueue.heap[smallest])) {
      smallest = right;
    }

    if (smallest == i) {
      break;
    }

    cfs_swap(i, smallest);
    i = smallest;
  }
}

void
cfs_init(void)
{
  initlock(&runqueue.lock, "cfs");
  runqueue.count = 0;
  runqueue.min_vruntime = 0;
}

// insert new RUNNABle process in runqueue
// caller must hold p->lock.
void
cfs_enqueue(struct proc *p, int normalize)
{
  // M4: heap insertion is part of CFS's scheduling cost, so it is
  // charged to sched_select_time like cfs_peek/cfs_take. Caller holds
  // p->lock.
  uint64 enq_start = r_time();
  acquire(&runqueue.lock);

  if (p->in_runqueue || p->state != RUNNABLE) {
    panic("cfs_enqueue state");
  }

  if (runqueue.count == NPROC) {
    panic("cfs queue full");
  }
  //fix
  if (normalize) {
    uint64 floor = runqueue.min_vruntime > CFS_SLEEPER_CREDIT
                     ? runqueue.min_vruntime - CFS_SLEEPER_CREDIT
                     : 0;
    if (p->vruntime < floor) {
      p->vruntime = floor;
    }
  }
  //fix end
  p->in_runqueue = 1;

  runqueue.heap[runqueue.count] = p;
  cfs_sift_up(runqueue.count);
  runqueue.count++;

  if (runqueue.heap[0]->vruntime > runqueue.min_vruntime) {
    runqueue.min_vruntime = runqueue.heap[0]->vruntime;
  }

  release(&runqueue.lock);
  p->sched_select_time += r_time() - enq_start;
}

// gives the root of the tree
struct proc *
cfs_peek(void)
{
  struct proc *p;
  acquire(&runqueue.lock);
  p = runqueue.count ? runqueue.heap[0] : 0;

  release(&runqueue.lock);
  return p;
}

// removes a process from runqueue
// Caller must hold p->lock.
int
cfs_take(struct proc *p)
{
  int taken = 0;
  acquire(&runqueue.lock);

  if (runqueue.count > 0 && runqueue.heap[0] == p && p->in_runqueue) {
    if (p->vruntime > runqueue.min_vruntime) {
      runqueue.min_vruntime = p->vruntime;
    }

    p->in_runqueue = 0;
    runqueue.count--;

    if (runqueue.count > 0) {
      runqueue.heap[0] = runqueue.heap[runqueue.count];
      cfs_sift_down(0);
    }

    runqueue.heap[runqueue.count] = 0;
    taken = 1;
  }
  release(&runqueue.lock);
  return taken;
}
