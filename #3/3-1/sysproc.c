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

//첫 번째 매개변수가 양수인 경우 입력된 페이지의 크기만큼의 메모리를 지연 할당
//첫 번째 매개변수가 음수인 경우 입력된 페이지의 크기만큼의 메모리를 두 번째 매개변수의 tick만큼 지연시킨 후 해제
//성공적으로 할당했다면 할당한 메모리의 주소를 반환
//성공적으로 해제했다면 해제한 메모리의 주소를 반환
//실패 시 -1 리턴
int
sys_ssusbrk(void)
{
  struct proc *p = myproc(); //현 프로세스의 proc 구조체
  int size, ticks; //페이지의 크기, 지연시킬 tick 값

  //인자 값을 받아옴
  if(argint(0, &size) < 0 || argint(1, &ticks) < 0) return -1;
  
  if(size > 0) //메모리 할당
  {
    //페이지 크기의 배수인지
    if(size % PGSIZE != 0) return -1;

    uint cur_size = p->sz; //현재 프로세스의 메모리 크기
    uint new_size = cur_size + size; //새로운 메모리 크기 계산

    //커널 영역 침범하면 안됨
    if(new_size > KERNBASE) return -1;

    p->sz = new_size; //새로운 메모리 크기로 업데이트

    //PTE만 생성 (가상 메모리만)
    if(create_pte(p->pgdir, cur_size, new_size) < 0)
    {
      p->sz = cur_size; //실패 시 메모리 크기 원래대로 복구
      return -1;
    }

    return cur_size; //할당된 메모리의 시작 주소 리턴
  }
  else if(size < 0) //메모리 해제
  {
    size = -size; //양수로 변환
    
    //페이지 크기의 배수인지, ticks가 양수인지
    if(size % PGSIZE != 0 || ticks <= 0) return -1;

    //메모리 크기는 누적, delay tick는 갱신
    p->delay_size += size;
    p->delay_ticks = ticks;

    //현재 시간 출력
    struct rtcdate cur_time;
    cmostime(&cur_time);
    cprintf("Memory deallocation request(%d): %d-%d-%d %d:%d:%d\n",
            ticks, cur_time.year, cur_time.month, cur_time.day,
            cur_time.hour, cur_time.minute, cur_time.second);

    return p->sz - p->delay_size; //해제할 메모리의 주소 리턴
  }
  return -1; //size 0은 잘못된 것
}

//현재 할당된 가상 메모리와 물리 메모리의 정보를 출력하는 시스템 콜
void
sys_memstat(void)
{
  struct proc *p = myproc(); //현 프로세스의 proc 구조체
  pde_t *pgdir = p->pgdir; //프로세스의 페이지 디렉토리 주소
  int vp = 0; //가상 메모리 페이지 수
  int pp = 0; //물리 메모리 페이지 수
  
  uint sz = p->sz; //프로세스의 메모리 크기
  uint va; //가상 주소

  int i, j;

  //페이지 디렉토리를 돌면서
  for(i = 0; i < (KERNBASE >> PDXSHIFT); i++)
  {
    //PDE가 존재하면
    if(pgdir[i] & PTE_P)
    {
      //페이지 테이블의 커널 가상 주소
      pte_t *pgtab = (pte_t*)P2V(PTE_ADDR(pgdir[i]));
      //PTE 돌면서
      for(j = 0; j < NPTENTRIES; j++)
      {
        va = (i << PDXSHIFT) | (j << PTXSHIFT); //가상 주소 계산
        if(va >= sz) break; //프로세스 메모리 범위를 초과하면 안됨

        //유효한 가상, 물리 페이지 개수를 셈
        pte_t pte = pgtab[j];
        if(pte & (PTE_U | PTE_W | PTE_P)) vp++;
        if(pte & PTE_P) pp++; 
      }
    }
  }
  cprintf(" vp: %d, pp: %d\n", vp, pp);

  //위와 동일한 방식으로 살펴봄
  for(i = 0; i < (KERNBASE >> PDXSHIFT); i++)
  {
    if(pgdir[i] & PTE_P)
    {
      cprintf(" PDE - 0x%x\n", pgdir[i]);
      
      cprintf(" PTE");
      pte_t *pgtab = (pte_t*)P2V(PTE_ADDR(pgdir[i]));
      for(j = 0; j < NPTENTRIES; j++)
      {
        va = (i << PDXSHIFT) | (j << PTXSHIFT);
        if(va >= sz) break;
        
        pte_t pte = pgtab[j];
        //물리 메모리가 있고 유저모드에서 접근가능하다면 출력
        if((pte & PTE_P) && (pte & PTE_U)) cprintf(" - 0x%x", pte);
      }
      cprintf("\n");
    }
  }
}
