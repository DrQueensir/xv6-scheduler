#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#include "cfs.h"

static struct{
  struct spinlock lock;
  struct proc *heap[NPROC];
  int count;
  uint64 min_vruntime;
}runqueue;


