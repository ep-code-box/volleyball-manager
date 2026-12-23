// 인물 초상 (대사 장면 위 화면): 8bpp 비트맵 + 인물별 96색 팔레트
#pragma once
#include "gfx.h"
#include "portrait_data.h"

#define PT_BASE0 64    // 왼쪽 초상 팔레트 시작 번호 (64~159)
#define PT_BASE1 160   // 오른쪽 초상 (160~255)

// dim: 밝기 퍼센트 (100 = 그대로, 말하지 않는 사람은 50)
void portrait_pal(int id, int base, int dim);
void portrait_pal_commit(void);   // 프레임 끝에서 한 번 (game.c)
void portrait_blit(Canvas *c, int id, int x, int y, int base, bool lit);

// 초상을 w×h 로 잘라 원래 점 크기 그대로 넣는다 (줄이거나 늘이지 않는다. w ≤ PT_W, h ≤ PT_H)
void portrait_blit_rect(Canvas *c, int id, int x, int y, int w, int h, int base, bool lit);
