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

// Lottery scheduling (Milestone 3)

// settickets(n): set the calling process's ticket count.
// Returns 0 on success, -1 if n is outside [1, MAX_TICKETS].
uint64
sys_settickets(void)
{
  int n;
  struct proc *p = myproc();

  argint(0, &n);
  if (n < 1 || n > MAX_TICKETS)
    return -1;
  acquire(&p->lock);
  p->tickets = n;
  release(&p->lock);
  return 0;
}

// gettickets(): return the calling process's ticket count.
uint64
sys_gettickets(void)
{
  return myproc()->tickets;
}

// setseed(s): reseed the scheduler's random number generator so that
// experiments can be repeated exactly.
uint64
sys_setseed(void)
{
  int s;
  argint(0, &s);
  lottery_seed((uint)s);
  return 0;
}

// Shared M4 benchmark syscall

// setshare(n): give the caller n CPU shares, 1 <= n <= MAX_SHARES.
// Lottery maps one share to DEFAULT_TICKETS tickets.
uint64
sys_setshare(void)
{
  int n;
  struct proc *p = myproc();

  argint(0, &n);
  if (n < 1 || n > MAX_SHARES)
    return -1;
  acquire(&p->lock);
  p->tickets = n * DEFAULT_TICKETS;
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
