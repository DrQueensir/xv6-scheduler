//futher modifications
#include "kernel/types.h"
#include "kernel/schedstat.h"
#include "user/user.h"

#define NCHILD 3
#define TEST_TICKS 60

int main(void){
  int start=uptime()+10;
  int status;
  int pid;
  struct schedstat st;

  printf("Starting CFS fairness test\n");

  for(int i=0;i<NCHILD;i++){
    pid=fork();
    if(pid<0){
      printf("fork failed\n");
      exit(1);
    }
    if(pid==0){
      volatile uint64 result=0;
      uint64 work=0;

      while(uptime()<start)
        ;
 
      while(uptime()<start+TEST_TICKS){
        for(int j=0;j<10000;j++){
          result+=j%7;
	}
        work++;
      }
      printf("PID %d: work = %ld\n",getpid(),work);
      (void)result;
      exit(0);
    }
  }
  for(int i=0;i<NCHILD;i++){
    pid=waitstat(&status,&st);
    if(pid<0){
      printf("waitstat failed\n");
      exit(1);
    }
    printf("PID %d: CPU=%d Wait=%d Dispatches=%d\n",pid,st.total_run_ticks,st.total_wait_ticks,st.context_switches);
  }

  printf("CFS fairness test complete\n");
  exit(0);
}
