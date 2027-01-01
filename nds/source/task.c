// 나눠 하기 (task.h): 맡은 일을 제 스택이 있는 갈래(cothread)에서 돌리고, 주사선을 보고 시간이 다 되면 본체로 돌아온다.
// 일의 순서와 쓰는 난수는 한 번에 할 때와 같다. 쉬는 동안에는 신호를 기다리게 해서, 본체가 파일을 읽으며 잠깐 비우는 틈에 끼어들지 않는다
#include "task.h"
#if defined(__NDS__) && !defined(SPIKE_HOST)
#include <nds.h>
#include <nds/cothread.h>
#include "game.h"
#define SIG 0x5441534Bu
static uint8_t stack[8192] __attribute__((aligned(32)));
static void (*job)(void);
static bool made, parked, inside;
static int until;
static void park(void) { parked = true; inside = false; cothread_yield_signal(SIG); inside = true; }
static int loop(void *arg) { (void)arg; for (;;) { park(); if (job) { job(); job = NULL; } } return 0; }
bool task_busy(void) { return job != NULL; }
bool task_inside(void) { return inside; }
bool task_start(void (*fn)(void)) {
    if (job) return false;
    if (!made) { if (cothread_create_manual(loop, NULL, stack, sizeof(stack), 0) < 0) { fn(); return true; } made = true; while (!parked) cothread_yield(); }
    job = fn; return true;
}
void task_run(int limit) {
    if (!job || inside) return;
    until = limit; parked = false; cothread_send_signal(SIG);
    while (!parked) cothread_yield();      // 맡은 일이 롬을 읽으며 기다리는 동안에도 여기로 온다: 쉴 때까지 되돌려 준다
}
void task_finish(void) { while (job && !inside) task_run(1 << 30); }
void task_breath(void) { if (inside && plat_lines() >= until) park(); }
void task_pause(void) { if (inside && until < 1 << 30) park(); }
#endif
