#include "types.h"
#include "user.h"

int main(int argc, char *argv[])
{
  printf(1, "start scheduler_test\n");
  
  int pid = fork(); //자식 프로세스 생성
  
  if(pid == 0)
  {
    //q_level = 0, cpu_burst = 0, cpu_wait_time = 0, io_wait_time = 0, end_time = 500
    set_proc_info(0, 0, 0, 0, 500);
    while(1); //500tick 쓰기 전에 종료되지 않게 무한 루프
    exit();
  }
  else if(pid > 0) wait(); //부모는 자식 종료까지 대기
  
  printf(1, "end of scheduler_test\n");
  exit();
}
