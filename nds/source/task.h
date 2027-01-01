// 오래 걸리는 일(다음 랠리 계산, 다시보기 주인공 읽기)을 여러 화면에 나눠 하기. NDS 에서만 나눈다: PC 는 그 자리에서 한 번에 한다
#pragma once
#include <stdbool.h>
#if defined(__NDS__) && !defined(SPIKE_HOST)
bool task_start(void (*fn)(void));      // 일을 맡긴다. 앞의 일이 남아 있으면 거짓
bool task_busy(void);
void task_run(int limit);               // 본체 루프: 이번 화면의 일이 limit 주사선을 쓸 때까지 이어서 한다
void task_finish(void);                 // 남은 일을 지금 다 한다
void task_breath(void);                 // 맡은 일 안에서 가끔 부른다: 시간이 다 됐으면 다음 화면으로 미룬다 (맡긴 일이 아닐 때는 아무것도 안 한다)
void task_pause(void);                  // 다음 화면까지 쉰다
bool task_inside(void);                 // 지금 맡은 일 안인가
#else
#define task_breath() ((void)0)
#endif
