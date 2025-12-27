#include "types.h"
#include "user.h"

int main(int argc, char *argv[])
{
  printf(1, "start scheduler_test\n");
  
  int pid;

  //총 3명의 자식
  for(int i = 0; i < 3; i++)
  {
    pid = fork(); //자식 프로세스 생성

    if(pid == 0) //자식이면
    {
      //q_level = 2, cpu_burst = 0, cpu_wait_time = 0, io_wait_time = 0, end_time = 300
      set_proc_info(2, 0, 0, 0, 300);
      while(1); //300tick 쓰기 전에 종료되지 않게 무한 루프
      exit();
    }
  }

  //부모는 모든 자식 종료까지 대기
  for(int i = 0; i < 3; i++) wait();

  printf(1, "end of scheduler_test\n");

  exit();
}
