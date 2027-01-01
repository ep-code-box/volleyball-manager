// 3D 컷신: 팀 색·검정·흰색 면만으로 치는 배경 + 살아 있는 3D 선수. NDS 와 PC 가 같은 진행을 쓴다
#pragma once
#include "common.h"
#include "gfx.h"
#include "r3d.h"

enum { CUT3_SPIKE, CUT3_SERVE, CUT3_DIG, CUT3_BLOCK };
bool cut3_start(int kind, const Team *tm, const Player *p);   // 재료를 읽는다. 못 읽으면 false (예전 컷신으로)
bool cut3_draw(float t, Canvas *hud, Canvas *bg);      // 뒤 배경을 새로 그렸으면 true
float cut3_len(void);
void cut3_end(void);

// 컷신 선수: 어느 장면의 몇 번째 자세를 어떻게 그리나 (r3d.c / r3d_host.c)
enum { CUT_FULL, CUT_EYE, CUT_BUST };
typedef struct {
    int shot; float frame;            // 장면(모델), 자세 번호 (소수면 사이를 잇는다)
    bool sil; Col fill;               // 실루엣이면 이 색 한 가지로
    Col rim; float rim_px;            // 둘레 띠
    Col shadow; float shx, shy;       // 뒤로 비낀 그림자 (PC 만, 0 이면 없음)
    float scale, cx, cy, ox, oy;      // 화면에서 (cx,cy) 를 중심으로 키우고 옮긴다
} CutView;
#define CUT_KIND_FRAMES 25       // 종류마다 자세 수: 앞 동작 0~19, 눈 20, 타격 21~23, 마무리 24
bool r3_cut_load(int kind, const uint8_t jersey[3], const uint8_t hair[3], int skin, int num, int kit, const Look *look);      // kit: r3_kit, 리베로는 +8
void r3_cut_warm(const CutView *v);      // 다음 장면의 자세를 미리 셈해 둔다 (DS)
void r3_cut_char(int view, const CutView *v, const V2 *clip, int n);   // clip: PC 에서 이 다각형 안에만 (없으면 전체)
bool r3_cut_ball(float frame, float out[3]);                          // 그 자세의 공 (화면 x, y, 반지름)
void r3_cut_front(void);                                              // 이다음 그리는 것은 선수 앞
void r3_cut_free(void);
void view_ball_at(float x, float y, float r, float ang);              // view.c 의 공 그림
