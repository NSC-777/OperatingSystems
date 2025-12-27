#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "x86.h"
#include "traps.h"
#include "spinlock.h"

// Interrupt descriptor table (shared by all CPUs).
struct gatedesc idt[256];
extern uint vectors[];  // in vectors.S: array of 256 entry pointers
struct spinlock tickslock;
uint ticks;
struct proc *pre_p;

int time_quantum[NQUEUE] = {10, 20, 40, 80}; //각 큐의 Time Quantum

void
tvinit(void)
{
  int i;

  for(i = 0; i < 256; i++)
    SETGATE(idt[i], 0, SEG_KCODE<<3, vectors[i], 0);
  SETGATE(idt[T_SYSCALL], 1, SEG_KCODE<<3, vectors[T_SYSCALL], DPL_USER);

  initlock(&tickslock, "time");
}

void
idtinit(void)
{
  lidt(idt, sizeof(idt));
}

//PAGEBREAK: 41
void
trap(struct trapframe *tf)
{
  if(tf->trapno == T_SYSCALL){
    if(myproc()->killed)
      exit();
    myproc()->tf = tf;
    syscall();
    if(myproc()->killed)
      exit();
    return;
  }

  switch(tf->trapno){
  //타이머 인터럽트 발생 시
  case T_IRQ0 + IRQ_TIMER:
    if(cpuid() == 0){
      acquire(&tickslock);
      ticks++;
      wakeup(&ticks);
      release(&tickslock);
    }
    lapiceoi();
    break;
  case T_IRQ0 + IRQ_IDE:
    ideintr();
    lapiceoi();
    break;
  case T_IRQ0 + IRQ_IDE+1:
    // Bochs generates spurious IDE1 interrupts.
    break;
  case T_IRQ0 + IRQ_KBD:
    kbdintr();
    lapiceoi();
    break;
  case T_IRQ0 + IRQ_COM1:
    uartintr();
    lapiceoi();
    break;
  case T_IRQ0 + 7:
  case T_IRQ0 + IRQ_SPURIOUS:
    cprintf("cpu%d: spurious interrupt at %x:%x\n",
            cpuid(), tf->cs, tf->eip);
    lapiceoi();
    break;

  //PAGEBREAK: 13 
  default:
    if(myproc() == 0 || (tf->cs&3) == 0){
      // In kernel, it must be our mistake.
      cprintf("unexpected trap %d from cpu %d eip %x (cr2=0x%x)\n",
              tf->trapno, cpuid(), tf->eip, rcr2());
      panic("trap");
    }
    // In user space, assume process misbehaved.
    cprintf("pid %d %s: trap %d err %d on cpu %d "
            "eip 0x%x addr 0x%x--kill proc\n",
            myproc()->pid, myproc()->name, tf->trapno,
            tf->err, cpuid(), tf->eip, rcr2());
    myproc()->killed = 1;
  }

  // Force process exit if it has been killed and is in user space.
  // (If it is still executing in the kernel, let it keep running
  // until it gets to the regular system call return.)
  if(myproc() && myproc()->killed && (tf->cs&3) == DPL_USER)
    exit();

  //타이머 인터럽트 발생 시
  if(myproc() && tf->trapno == T_IRQ0 + IRQ_TIMER)
  {
    update_wait_time(myproc()); //현재 프로세스 제외한 나머지의 cpu_wait이나 io_wait_time ++
  }

  //타이머 인터럽트 발생 시 + 현재 프로세스 RUNNING 상태
  if(myproc() && myproc()->state == RUNNING && tf->trapno == T_IRQ0+IRQ_TIMER)
  {
    myproc()->cpu_burst++;  //현재 프로세스의 CPU 사용 시간++
    myproc()->total_cpu_time++;  //현재 프로세스의 누적 cpu 사용량++

    aging(); //오래 대기한 프로세스의 우선순위 높임
    
    //할당한 cpu 시간에 도달한 경우
    if(myproc()->total_cpu_time == myproc()->end_time)
    {
      #ifdef DEBUG
      if(myproc()->exception_process == 0)
      {
        cprintf("PID: %d uses %d ticks in mlfq[%d], total(%d/%d)\n",
                myproc()->pid, myproc()->cpu_burst, myproc()->q_level, myproc()->total_cpu_time, myproc()->end_time);
        cprintf("PID: %d, used %d ticks. terminated\n", myproc()->pid, myproc()->total_cpu_time);
      }
      #endif
      exit(); //현재 프로세스 종료
    }
    //프로세스가 Time Quantum을 초과한 경우
    else if((ticks - myproc()->start_tick) == time_quantum[myproc()->q_level])
    {
      
      #ifdef DEBUG
      if(myproc()->exception_process == 0)
        cprintf("PID: %d uses %d ticks in mlfq[%d], total(%d/%d)\n",
                myproc()->pid, myproc()->cpu_burst, myproc()->q_level, myproc()->total_cpu_time, myproc()->end_time);
      #endif
      pq_level_down(myproc()); //큐 레벨을 낮춤
      
      yield(); //프로세스를 중단하고 스케줄러로 넘김
    }
  }

  // Check if the process has been killed since we yielded
  if(myproc() && myproc()->killed && (tf->cs&3) == DPL_USER)
    exit();
}
