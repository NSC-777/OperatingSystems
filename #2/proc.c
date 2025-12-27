#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "x86.h"
#include "proc.h"
#include "spinlock.h"


struct {
  struct spinlock lock;
  struct proc proc[NPROC];
} ptable;

static struct proc *initproc;

int nextpid = 1;
extern void forkret(void);
extern void trapret(void);

static void wakeup1(void *chan);

void
pinit(void)
{
  initlock(&ptable.lock, "ptable");
}

// Must be called with interrupts disabled
int
cpuid() {
  return mycpu()-cpus;
}

// Must be called with interrupts disabled to avoid the caller being
// rescheduled between reading lapicid and running through the loop.
struct cpu*
mycpu(void)
{
  int apicid, i;
  
  if(readeflags()&FL_IF)
    panic("mycpu called with interrupts enabled\n");
  
  apicid = lapicid();
  // APIC IDs are not guaranteed to be contiguous. Maybe we should have
  // a reverse map, or reserve a register to store &cpus[i].
  for (i = 0; i < ncpu; ++i) {
    if (cpus[i].apicid == apicid)
      return &cpus[i];
  }
  panic("unknown apicid\n");
}

// Disable interrupts so that we are not rescheduled
// while reading proc from the cpu structure
struct proc*
myproc(void) {
  struct cpu *c;
  struct proc *p;
  pushcli();
  c = mycpu();
  p = c->proc;
  popcli();
  return p;
}


struct priority_queue {
  struct proc *procs[NPROC + 1]; //heap  (0번 칸은 편의를 위해 안 씀)
  int size; //현재 heap 크기
};
struct priority_queue p_q[NQUEUE];  //레벨별 우선순위 큐
int queue_entry_count = 0; //큐 들어간 순서 체크를 위함

//우선순위 비교
int
cmp_priority(struct proc *p1, struct proc *p2)
{
  //동일 큐에서는 io_wait_time 큰 것이 우선
  //그것도 동일하다면 큐에 먼저 들어온 프로세스가 우선
  if(p1->io_wait_time > p2->io_wait_time
     || (p1->io_wait_time == p2->io_wait_time && p1->queue_entry_time > p2->queue_entry_time))
  {
    return 0; //swap x
  }
  return 1; //swap o
}

//교환
void
swap(struct proc **p1, struct proc **p2)
{
    struct proc *temp = *p1;
    *p1 = *p2;
    *p2 = temp;
}

//해당 레벨의 우선순위 큐에 프로세스 추가
void
insert_pq(int level, struct proc *p)
{
  if(level < 0 || level >= NQUEUE)
  {
    cprintf("Error : insert_pq() - invalid level\n");
    return;
  }
  
  //해당 레벨의 우선순위 큐
  struct priority_queue *pq = &p_q[level];
  
  //큐에 처음으로 넣거나 큐를 이동했을 때 큐 입장 번호 갱신
  if(p->queue_entry_time == 0 || p->q_level != level) p->queue_entry_time = ++queue_entry_count;
  p->q_level = level; //큐 레벨 변경
  
  //해당 우선순위 큐 끝에 추가
  pq->size++;
  if(pq->size >= NPROC)
  {
    cprintf("Error : insert_pq() - pq is full\n");
    return;
  }
  pq->procs[pq->size] = p;

  //우선순위 유지를 위해 아래서 위로 살핌
  int child = pq->size;
  int parent = child / 2;
  while(child > 1)
  {
    //우선순위 비교
    if(cmp_priority(pq->procs[parent], pq->procs[child]) == 1)
    {
      swap(&pq->procs[parent], &pq->procs[child]);
      child = parent;
      parent /= 2;
    }
    else break;
  }
}

//해당 레벨의 우선순위 큐의 top 제거
void
remove_top_pq(int level)
{
  if(level < 0 || level >= NQUEUE)
  {
    cprintf("Error : remove_top_pq() - invalid level\n");
    return;
  }

  struct priority_queue *pq = &p_q[level];
  
  if(pq->size == 0)
  {
    cprintf("Error : remove_top_pq() - pq is empty\n");
    return;
  }

  //루트를 마지막 요소로
  pq->procs[1] = pq->procs[pq->size];
  pq->size--;

  //우선순위 유지를 위해 루트에서 아래로
  int parent = 1;
  while(parent * 2 <= pq->size)
  {
    int left = parent * 2;
    int right = left + 1;
    int swap_idx = left;

    //오른쪽 자식이 존재하고, 오른쪽 자식이 더 높은 우선순위를 가지면 오른쪽과 비교
    if(right <= pq->size && cmp_priority(pq->procs[left], pq->procs[right]) == 1)
      swap_idx = right;

    //부모와 선택된 자식의 우선순위를 비교 및 자식의 우선순위가 높으면 교환
    if(cmp_priority(pq->procs[parent], pq->procs[swap_idx]) == 1)
    {
      swap(&pq->procs[parent], &pq->procs[swap_idx]);
      parent = swap_idx;
    }
    else break;
  }
}

//해당 레벨의 우선순위 큐에서 해당 프로세스 제거
void
remove_pq(int level, struct proc *p)
{
  if(level < 0 || level >= NQUEUE)
  {
    cprintf("Error : remove_pq() - invalid level\n");
    return;
  }

  struct priority_queue *pq = &p_q[level];
  
  //임시 저장소
  struct proc *temp[NPROC];
  int temp_count = 0;

  //제거할 프로세스를 찾을 때까지 계속 top 제거
  while(pq->size > 0)
  {
    struct proc *top = pq->procs[1];
    remove_top_pq(level);

    //원하는 걸 제거함
    if(top == p) break;
    
    //원치 않은 것들은 따로 임시 저장
    temp[temp_count++] = top;
  }

  //다시 넣기
  for(int i = 0; i < temp_count; i++)
    insert_pq(level, temp[i]);
    
  //시간나면 효율적이게 수정
}

//PAGEBREAK: 32
// Look in the process table for an UNUSED proc.
// If found, change state to EMBRYO and initialize
// state required to run in the kernel.
// Otherwise return 0.
static struct proc*
allocproc(void)
{
  struct proc *p;
  char *sp;

  acquire(&ptable.lock);

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++)
    if(p->state == UNUSED)
      goto found;

  release(&ptable.lock);
  return 0;

found:
  p->state = EMBRYO;
  p->pid = nextpid++;

  release(&ptable.lock);
  
  // Allocate kernel stack.
  if((p->kstack = kalloc()) == 0){
    p->state = UNUSED;
    return 0;
  }
  sp = p->kstack + KSTACKSIZE;

  // Leave room for trap frame.
  sp -= sizeof *p->tf;
  p->tf = (struct trapframe*)sp;

  // Set up new context to start executing at forkret,
  // which returns to trapret.
  sp -= 4;
  *(uint*)sp = (uint)trapret;

  sp -= sizeof *p->context;
  p->context = (struct context*)sp;
  memset(p->context, 0, sizeof *p->context);
  p->context->eip = (uint)forkret;
  
  //새로운 프로세스의 값들 초기화
  p->cpu_burst = 0;
  p->cpu_wait = 0;
  p->io_wait_time = 0;
  p->end_time = -1; //무한을 의미
  p->total_cpu_time = 0;
  p->queue_entry_time = 0;
  
  return p;
}



//PAGEBREAK: 32
// Set up first user process.
void
userinit(void)
{
  struct proc *p;
  extern char _binary_initcode_start[], _binary_initcode_size[];

  p = allocproc();
  
  initproc = p;
  if((p->pgdir = setupkvm()) == 0)
    panic("userinit: out of memory?");
  inituvm(p->pgdir, _binary_initcode_start, (int)_binary_initcode_size);
  p->sz = PGSIZE;
  memset(p->tf, 0, sizeof(*p->tf));
  p->tf->cs = (SEG_UCODE << 3) | DPL_USER;
  p->tf->ds = (SEG_UDATA << 3) | DPL_USER;
  p->tf->es = p->tf->ds;
  p->tf->ss = p->tf->ds;
  p->tf->eflags = FL_IF;
  p->tf->esp = PGSIZE;
  p->tf->eip = 0;  // beginning of initcode.S

  safestrcpy(p->name, "initcode", sizeof(p->name));
  p->cwd = namei("/");

  // this assignment to p->state lets other cores
  // run this process. the acquire forces the above
  // writes to be visible, and the lock is also needed
  // because the assignment might not be atomic.
  acquire(&ptable.lock);

  p->state = RUNNABLE;

  release(&ptable.lock);
  
  //init, idle, shell 프로세스는 큐 레벨 3의 특별한 프로세스 (3레벨에 고정)
  p->q_level = 3; 
  p->exception_process = 1;
  insert_pq(p->q_level, p); //해당 레벨의 큐에 추가
}

// Grow current process's memory by n bytes.
// Return 0 on success, -1 on failure.
int
growproc(int n)
{
  uint sz;
  struct proc *curproc = myproc();

  sz = curproc->sz;
  if(n > 0){
    if((sz = allocuvm(curproc->pgdir, sz, sz + n)) == 0)
      return -1;
  } else if(n < 0){
    if((sz = deallocuvm(curproc->pgdir, sz, sz + n)) == 0)
      return -1;
  }
  curproc->sz = sz;
  switchuvm(curproc);
  return 0;
}

// Create a new process copying p as the parent.
// Sets up stack to return as if from system call.
// Caller must set state of returned proc to RUNNABLE.
int
fork(void)
{
  int i, pid;
  struct proc *np;
  struct proc *curproc = myproc();

  // Allocate process.
  if((np = allocproc()) == 0){
    return -1;
  }

  // Copy process state from proc.
  if((np->pgdir = copyuvm(curproc->pgdir, curproc->sz)) == 0){
    kfree(np->kstack);
    np->kstack = 0;
    np->state = UNUSED;
    return -1;
  }
  np->sz = curproc->sz;
  np->parent = curproc;
  *np->tf = *curproc->tf;

  // Clear %eax so that fork returns 0 in the child.
  np->tf->eax = 0;

  for(i = 0; i < NOFILE; i++)
    if(curproc->ofile[i])
      np->ofile[i] = filedup(curproc->ofile[i]);
  np->cwd = idup(curproc->cwd);

  safestrcpy(np->name, curproc->name, sizeof(curproc->name));

  pid = np->pid;

  acquire(&ptable.lock);

  np->state = RUNNABLE;

  release(&ptable.lock);
  
  //init, idle, shell 프로세스는 큐 레벨 3의 특별한 프로세스 (3레벨에 고정)
  if(np->pid < 3 || (strlen("sh") == strlen(np->name) && !strncmp(np->name, "sh", strlen("sh"))))
  {
    np->q_level = 3;
    np->exception_process = 1;
  }
  else //그 외 새로운 프로세스는 큐 레벨 0
  {
    np->q_level = 0;
    np->exception_process = 0;
    #ifdef DEBUG
    cprintf("PID: %d created\n", np->pid);
    #endif
  }
  insert_pq(np->q_level, np); //해당 레벨의 큐에 추가

  return pid;
}

// Exit the current process.  Does not return.
// An exited process remains in the zombie state
// until its parent calls wait() to find out it exited.
void
exit(void)
{
  struct proc *curproc = myproc();
  struct proc *p;
  int fd;
  
  //큐에서 제거
  remove_pq(curproc->q_level, curproc);

  if(curproc == initproc)
    panic("init exiting");

  // Close all open files.
  for(fd = 0; fd < NOFILE; fd++){
    if(curproc->ofile[fd]){
      fileclose(curproc->ofile[fd]);
      curproc->ofile[fd] = 0;
    }
  }

  begin_op();
  iput(curproc->cwd);
  end_op();
  curproc->cwd = 0;

  acquire(&ptable.lock);

  // Parent might be sleeping in wait().
  wakeup1(curproc->parent);

  // Pass abandoned children to init.
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->parent == curproc){
      p->parent = initproc;
      if(p->state == ZOMBIE)
        wakeup1(initproc);
    }
  }

  // Jump into the scheduler, never to return.
  curproc->state = ZOMBIE;
  sched();
  panic("zombie exit");
}

// Wait for a child process to exit and return its pid.
// Return -1 if this process has no children.
int
wait(void)
{
  struct proc *p;
  int havekids, pid;
  struct proc *curproc = myproc();
  
  acquire(&ptable.lock);
  for(;;){
    // Scan through table looking for exited children.
    havekids = 0;
    for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
      if(p->parent != curproc)
        continue;
      havekids = 1;
      if(p->state == ZOMBIE){
        // Found one.
        pid = p->pid;
        kfree(p->kstack);
        p->kstack = 0;
        freevm(p->pgdir);
        p->pid = 0;
        p->parent = 0;
        p->name[0] = 0;
        p->killed = 0;
        p->state = UNUSED;
        release(&ptable.lock);
        return pid;
      }
    }

    // No point waiting if we don't have any children.
    if(!havekids || curproc->killed){
      release(&ptable.lock);
      return -1;
    }

    // Wait for children to exit.  (See wakeup1 call in proc_exit.)
    sleep(curproc, &ptable.lock);  //DOC: wait-sleep
  }
}


//부모와 계속 비교하여 우선순위 유지되도록
void
heapify_up(int level, int idx)
{
  struct priority_queue *pq = &p_q[level];
  int child = idx;
  int parent = child / 2;

  // 자식이 부모보다 우선순위가 높다면 교환
  while(child > 1 && cmp_priority(pq->procs[parent], pq->procs[child]) == 1)
  {
    swap(&pq->procs[parent], &pq->procs[child]);
    child = parent;
    parent /= 2;
  }
}

//자식과 계속 비교하여 우선순위 유지되도록
void
heapify_down(int level, int idx)
{
  struct priority_queue *pq = &p_q[level];
  int parent = idx;

  //부모가 자식보다 우선순위가 낮다면 교환
  while(parent * 2 <= pq->size)
  {
    int left = parent * 2;
    int right = left + 1;
    int swap_idx = left;

    // 오른쪽 자식이 존재하고, 오른쪽 자식이 더 높은 우선순위를 가지면 swap_idx를 오른쪽으로
    if(right <= pq->size && cmp_priority(pq->procs[left], pq->procs[right]) == 1)
      swap_idx = right;

    // 부모와 선택된 자식의 우선순위를 비교해서 자식의 우선순위가 높으면 교환
    if(cmp_priority(pq->procs[parent], pq->procs[swap_idx]) == 1)
    {
      swap(&pq->procs[parent], &pq->procs[swap_idx]);
      parent = swap_idx;
    }
    else break;
  }
}


//현재 프로세스 제외한 나머지의 cpu_wait이나 io_wait_time 증가
void
update_wait_time(struct proc *selected_proc)
{
  for(int level = 1; level < NQUEUE; level++)
  {
    struct priority_queue *pq = &p_q[level];
    for(int i = 1; i <= pq->size; i++)
    {
      struct proc *p = pq->procs[i];
      if(p != 0)  
      {
        //현재 프로세스 제외한 RUNNABLE인 나머지의 cpu_wait 증가
        if(p->state == RUNNABLE && p != selected_proc) p->cpu_wait++;
        //sleeping 상태라면 io_wait_time 증가
        else if(p->state == SLEEPING)
        {
          p->io_wait_time++;

          // io_wait_time이 변동된 프로세스의 힙 정렬 갱신
          heapify_down(level, i); // 아래로 정렬
          heapify_up(level, i);   // 위로 정렬
        }
      }
    }
  }
}


//250tick이상 CPU를 사용하지 않은 프로세스의 우선순위를 높임
void
aging(void)
{
  //레벨 0을 제외한 큐의 에이징 대상을 찾아서
  for(int level = 1; level < NQUEUE; level++)
  {
    struct priority_queue *pq = &p_q[level];
    for(int i = 1; i <= pq->size; i++)
    {
      struct proc *p = pq->procs[i];
      
      //init, idle, shell 프로세스가 아니고 RUNNABLE로 250tick 이상 기다렸다면
      if(p != 0 && p->state == RUNNABLE && p->exception_process == 0 && p->cpu_wait >= 250)
      {
        #ifdef DEBUG
        cprintf("PID: %d Aging\n", p->pid);
        #endif
        
        // 한 단계 높은 우선순위 큐로 이동
        remove_pq(level, p);
        insert_pq(level - 1, p);  
        p->cpu_wait = 0; //대기 시간 초기화
      }
    }
  }
}

//해당 프로세스의 큐 레벨을 1 낮춤
void
pq_level_down(struct proc *p)
{
  int level = p->q_level;
  
  // 현재 큐에서 프로세스 제거
  remove_pq(level, p);
        
  //하위 레벨 큐에 추가
  if(level + 1 < NQUEUE)
  {
    insert_pq(level + 1, p);
    p->cpu_burst = 0;
    p->cpu_wait = 0;
    p->io_wait_time = 0;
  }
  else //더 내려갈 레벨이 없는 경우
  {
    insert_pq(level, p);
    p->cpu_burst = 0;
  }
}


//우선순위 큐에서 다음에 cpu를 할당해줄 프로세스를 찾음
struct proc*
find_next_process(int level)
{
  if(level < 0 || level >= NQUEUE)
  {
    cprintf("Error : find_next_process() - invalid level\n");
    return 0;
  }

  struct priority_queue *pq = &p_q[level];
  
  //임시 저장소
  struct proc *temp[NPROC];
  int temp_count = 0;

  //조건에 맞는 프로세스를 찾을 때까지 계속 top 제거
  struct proc *top = 0;
  while(pq->size > 0)
  {
    top = pq->procs[1];
    remove_top_pq(level);
    temp[temp_count++] = top;

    //원하는 걸 찾음
    if(top != 0 && top->state == RUNNABLE) break;
  }

  //다시 넣기
  for(int i = 0; i < temp_count; i++)
    insert_pq(level, temp[i]);
    
  return top;
}


//PAGEBREAK: 42
// Per-CPU process scheduler.
// Each CPU calls scheduler() after setting itself up.
// Scheduler never returns.  It loops, doing:
//  - choose a process to run
//  - swtch to start running that process
//  - eventually that process transfers control
//      via swtch back to the scheduler.
void
scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();
  
  c->proc = 0;
  
  for(;;)
  {
    sti(); //이 프로세서에서 인터럽트를 활성화
    
    acquire(&ptable.lock);  //프로세스 테이블 락
    
    //새로이 프로세스를 찾을 예정
    p = 0;
   
    //각 큐를 차례로 검사
    int level;
    for(level = 0; level < NQUEUE; level++)
    {
      p = find_next_process(level);
      if(p != 0) break;
    }
    //실행할 프로세스를 찾았다면
    if(p != 0)
    {
      c->proc = p; //CPU에서 실행할 프로세스로 설정
      switchuvm(p); //프로세스의 페이지 테이블 로드
      p->state = RUNNING; //running 상태로 변경
      p->start_tick = ticks; //문맥 교환 전 틱계산을 위해 저장
      
      swtch(&(c->scheduler), p->context); //문맥 교환 (스케줄러의 상태를 저장 및 프로세스 상태로 전환)
      switchkvm(); //커널 페이지 테이블로 다시 전환
      
      p->cpu_burst = 0; //cpu_burst 초기화
      c->proc = 0; //현재 CPU에서 실행하는 프로세스 없음
    }
    release(&ptable.lock); //프로세스 테이블 락 해제
  }
}

// Enter scheduler.  Must hold only ptable.lock
// and have changed proc->state. Saves and restores
// intena because intena is a property of this
// kernel thread, not this CPU. It should
// be proc->intena and proc->ncli, but that would
// break in the few places where a lock is held but
// there's no process.
void
sched(void)
{
  int intena;
  struct proc *p = myproc();

  if(!holding(&ptable.lock))
    panic("sched ptable.lock");
  if(mycpu()->ncli != 1)
    panic("sched locks");
  if(p->state == RUNNING)
    panic("sched running");
  if(readeflags()&FL_IF)
    panic("sched interruptible");
  intena = mycpu()->intena;
  swtch(&p->context, mycpu()->scheduler);
  mycpu()->intena = intena;
}

// Give up the CPU for one scheduling round.
void
yield(void)
{
  acquire(&ptable.lock);  //DOC: yieldlock
  myproc()->state = RUNNABLE;
  sched();
  release(&ptable.lock);
}

// A fork child's very first scheduling by scheduler()
// will swtch here.  "Return" to user space.
void
forkret(void)
{
  static int first = 1;
  // Still holding ptable.lock from scheduler.
  release(&ptable.lock);

  if (first) {
    // Some initialization functions must be run in the context
    // of a regular process (e.g., they call sleep), and thus cannot
    // be run from main().
    first = 0;
    iinit(ROOTDEV);
    initlog(ROOTDEV);
  }

  // Return to "caller", actually trapret (see allocproc).
}

// Atomically release lock and sleep on chan.
// Reacquires lock when awakened.
void
sleep(void *chan, struct spinlock *lk)
{
  struct proc *p = myproc();
  
  if(p == 0)
    panic("sleep");

  if(lk == 0)
    panic("sleep without lk");

  // Must acquire ptable.lock in order to
  // change p->state and then call sched.
  // Once we hold ptable.lock, we can be
  // guaranteed that we won't miss any wakeup
  // (wakeup runs with ptable.lock locked),
  // so it's okay to release lk.
  if(lk != &ptable.lock){  //DOC: sleeplock0
    acquire(&ptable.lock);  //DOC: sleeplock1
    release(lk);
  }
  // Go to sleep.
  p->chan = chan;
  p->state = SLEEPING;

  sched();

  // Tidy up.
  p->chan = 0;

  // Reacquire original lock.
  if(lk != &ptable.lock){  //DOC: sleeplock2
    release(&ptable.lock);
    acquire(lk);
  }
}

//PAGEBREAK!
// Wake up all processes sleeping on chan.
// The ptable lock must be held.
static void
wakeup1(void *chan)
{
  struct proc *p;

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++)
    if(p->state == SLEEPING && p->chan == chan)
      p->state = RUNNABLE;
}

// Wake up all processes sleeping on chan.
void
wakeup(void *chan)
{
  acquire(&ptable.lock);
  wakeup1(chan);
  release(&ptable.lock);
}

// Kill the process with the given pid.
// Process won't exit until it returns
// to user space (see trap in trap.c).
int
kill(int pid)
{
  struct proc *p;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid){
      p->killed = 1;
      // Wake process from sleep if necessary.
      if(p->state == SLEEPING)
        p->state = RUNNABLE;
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}

//PAGEBREAK: 36
// Print a process listing to console.  For debugging.
// Runs when user types ^P on console.
// No lock to avoid wedging a stuck machine further.
void
procdump(void)
{
  static char *states[] = {
  [UNUSED]    "unused",
  [EMBRYO]    "embryo",
  [SLEEPING]  "sleep ",
  [RUNNABLE]  "runble",
  [RUNNING]   "run   ",
  [ZOMBIE]    "zombie"
  };
  int i;
  struct proc *p;
  char *state;
  uint pc[10];

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state == UNUSED)
      continue;
    if(p->state >= 0 && p->state < NELEM(states) && states[p->state])
      state = states[p->state];
    else
      state = "???";
    cprintf("%d %s %s", p->pid, state, p->name);
    if(p->state == SLEEPING){
      getcallerpcs((uint*)p->context->ebp+2, pc);
      for(i=0; i<10 && pc[i] != 0; i++)
        cprintf(" %p", pc[i]);
    }
    cprintf("\n");
  }
}


