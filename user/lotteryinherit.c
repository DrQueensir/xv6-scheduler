// Milestone 3: functional checks for the lottery system calls.
//
//  1. settickets()/gettickets() round-trip.
//  2. Invalid ticket counts are rejected and leave the count unchanged.
//  3. fork() children inherit the parent's ticket count.
//  4. A child can change its tickets without affecting the parent.

#include "kernel/types.h"
#include "kernel/schedstat.h"
#include "user/user.h"

static int failures = 0;

static void
check(int cond, char *msg)
{
  printf("[%s] %s\n", cond ? "PASS" : "FAIL", msg);
  if (!cond)
    failures++;
}

int
main(void)
{
  printf("default tickets of this shell-spawned process: %d\n", gettickets());

  check(settickets(50) == 0 && gettickets() == 50,
        "settickets(50) then gettickets() == 50");
  check(settickets(0) < 0, "settickets(0) rejected");
  check(settickets(-5) < 0, "settickets(-5) rejected");
  check(settickets(10001) < 0, "settickets(10001) > MAX_TICKETS rejected");
  check(gettickets() == 50, "rejected calls leave tickets unchanged (50)");

  int pid = fork();
  if (pid == 0) {
    // exit status carries the result back to the parent
    int inherited = gettickets();
    settickets(7);
    exit(inherited == 50 && gettickets() == 7 ? 0 : 1);
  }
  int status;
  struct schedstat st;
  waitstat(&status, &st);
  check(status == 0, "child inherited 50 tickets and could change its own");
  check(st.tickets == 7, "waitstat reports child's final tickets (7)");
  check(gettickets() == 50, "parent's tickets unaffected by child (50)");

  printf("%s: %d failure(s)\n", failures ? "FAILED" : "ALL PASSED", failures);
  exit(failures ? 1 : 0);
}
