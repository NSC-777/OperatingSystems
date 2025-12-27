#include "types.h"
#include "x86.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"

int
sys_fork(void)
{
  return fork();
}

int
sys_exit(void)
{
  exit();
  return 0;  // not reached
}

int
sys_wait(void)
{
  return wait();
}

int
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

int
sys_getpid(void)
{
  return myproc()->pid;
}

int
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

int
sys_sleep(void)
{
  int n;
  uint ticks0;

  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

// return how many clock tick interrupts have occurred
// since start.
int
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

int
sys_set_proc_info(void)
{
  int q_level, cpu_burst, cpu_wait_time, io_wait_time, end_time;

  //값을 받아오고
  if(argint(0, &q_level) < 0 || argint(1, &cpu_burst) < 0 || argint(2, &cpu_wait_time) < 0 || argint(3, &io_wait_time) < 0 || argint(4, &end_time) < 0)
    return -1;
    
  //현재 프로세스를 가져오고
  struct proc *p = myproc();
  if(p == 0) return -1;
  
  //프로세스에 새로운 값들 설정
  p->q_level = q_level;
  p->cpu_burst = cpu_burst;
  p->cpu_wait = cpu_wait_time;
  p->io_wait_time = io_wait_time;
  p->end_time = end_time;
  p->total_cpu_time = 0;
  p->queue_entry_time = 0;
  p->exception_process = 0;
  
  //큐 위치 수정 (기본 레벨 0 -> 새로운 레벨)
  remove_pq(0, p);
  insert_pq(p->q_level, p);
  
  #ifdef DEBUG
  cprintf("Set process %d's info complete\n", p->pid);
  #endif
  
  return 0;
}
