#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "vm.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  kexit(n);
  return 0; // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return kfork();
}

uint64
sys_wait(void)
{
  uint64 p;
  argaddr(0, &p);
  return kwait(p);
}
//our modifications start

uint64
sys_waitstat(void)
{
  uint64 status_addr;
  uint64 stats_addr;

  argaddr(0, &status_addr);
  argaddr(1, &stats_addr);

  return kwaitstat(status_addr, stats_addr);
}

// Shared M4 benchmark syscalls

// setseed(s): CFS is deterministic, so this is a no-op kept for
// interface parity with the lottery branch (schedbench calls it).
uint64
sys_setseed(void)
{
  return 0;
}

// setshare(n): give the caller n CPU shares, 1 <= n <= MAX_SHARES.
// CFS maps one share to the default weight of 1024.
uint64
sys_setshare(void)
{
  int n;
  struct proc *p = myproc();

  argint(0, &n);
  if (n < 1 || n > MAX_SHARES)
    return -1;
  acquire(&p->lock);
  p->weight = 1024 * n;
  release(&p->lock);
  return 0;
}

//our modifications end
uint64
sys_sbrk(void)
{
  uint64 addr;
  int t;
  int n;

  argint(0, &n);
  argint(1, &t);
  addr = myproc()->sz;

  if (t == SBRK_EAGER || n < 0) {
    if (growproc(n) < 0) {
      return -1;
    }
  } else {
    // Lazily allocate memory for this process: increase its memory
    // size but don't allocate memory. If the processes uses the
    // memory, vmfault() will allocate it.
    if (addr + n < addr)
      return -1;
    if (addr + n > TRAPFRAME)
      return -1;
    myproc()->sz += n;
  }
  return addr;
}

uint64
sys_pause(void)
{
  int n;
  uint ticks0;

  argint(0, &n);
  if (n < 0)
    n = 0;
  acquire(&tickslock);
  ticks0 = ticks;
  while (ticks - ticks0 < n) {
    if (killed(myproc())) {
      release(&tickslock);
      return -1;
    }
    sleep_prepare(&ticks);
    release(&tickslock);
    sleep();
    acquire(&tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  argint(0, &pid);
  return kkill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}
