// 위 화면: TV 중계 (사이드 하이 앵글) + 하이라이트 컷인
#pragma once
#include "engine.h"
#include "gfx.h"

extern Match M;
#ifdef SPIKE_HOST
#define VIEW_W_MAX 456
void view_set_wide(int w, bool land);
extern int view_w;       // 중계 화면 폭. PC·안드로이드 가로 모드에서는 256 보다 넓다 (높이는 언제나 192, 늘어난 만큼 양옆이 더 보인다)
extern bool view_land;   // 지금 가로 모드인가 (타이틀의 화면 단추 이름)
void plat_turn(void);    // 세로 ↔ 가로 (Godot 이 바꾼다)
#else
#define view_w 256
#endif
#define VX0 (-(view_w - 256) / 2)      // 보이는 왼쪽·오른쪽 끝 (화면 가운데는 언제나 128)
#define VX1 (256 + (view_w - 256) / 2)
extern int view_me;   // 이 화면의 감독이 맡은 팀 (혼자 할 때와 방을 만든 쪽 0, 온라인 손님 1)

enum { VENUE_ARENA, VENUE_RBT, VENUE_PNK, VENUE_GRN, VENUE_STW, VENUE_HGE, VENUE_PN2, VENUE_HBU, VENUE_FINAL, VENUE_PAS, VENUE_N };   // 경기장: 중립(오픈컵), 팀마다 홈, 결승
void view_set_venue(int k);
float view_crowd_level(void);
int view_music(void);                    // 지금 어울리는 음악 (music.h MU_*)   // 관중 소리 크기
void view_init(uint32_t seed);
void view_update(float dt);
void view_draw(Canvas *hud, Canvas *crowd, bool *crowd_dirty);
void view_skip_set(void);
void view_demo_cut(void);
void view_cam(float *zoom, float *tex_x, float *tex_y);   // 관중 배경 확대용
#define VIEW_HUD_ROWS 40              // 윗줄 표시(점수판·세트 표시·LIVE)가 놓이는 줄 수. 그 아래의 자막 띠·배너·카드는 옅어지지 않는다
int view_hud_fade(void);              // 공이 윗줄 표시 뒤로 지나갈 때 그 줄을 얼마나 옅게 얹나: 0(또렷) ~ 10 (16분의 몇을 뒤 그림에 내주나)
extern int view_hud_from;                // 이번 장의 표시는 이 줄부터 아래만 바뀌었다 (0 = 모두)
extern const uint8_t *view_crowd_src;      // 관중 그림이 미리 그려 둔 것이면 그 자리 (없으면 NULL: crowd 캔버스)
void view_resolve(int card);          // 결정 카드 선택
void view_set_speed(float s);
float view_speed(void);
void view_toggle_cut(void);
const char *view_debug(void);
void view_init_teams(const Team *a, const Team *b, uint32_t seed);
bool view_over(void);
bool view_cutting(void);   // 컷신: 256 폭에 맞춘 그림이라 가로 모드에서도 넓히지 않는다

// 무대: 스토리 장면·허브·훈련 (위 화면에 배경 + 인물을 크게)
enum { BG_BLACK, BG_GYM, BG_OFFICE, BG_LOCKER, BG_COURT, BG_NIGHT, BG_TITLE, BG_COUNT };
#define STAGE_MAX 4
#define STAGE_COACH (-1)
#define STAGE_STAFF (-2)
void view_stage(const Team *a, const Team *b);   // 팀(외모·팔레트)만 싣고 무대 모드로
void view_stage_off(void);
bool view_stage_active(void);
void view_stage_bg(int bg);
void view_stage_actor(int i, int team, int pi, int frame, int frame2, float x, float scale, bool flip, bool lit);
void view_stage_portrait(int side, int id, bool lit);   // side 0 왼쪽 / 1 오른쪽, id -1 = 없음 (얼굴 컷)
void view_stage_hide(int i);   // -1: 모두
void view_stage_tick(float dt);
bool view_cut_enabled(void);
bool view_deciding(void);
bool view_over(void);
void view_debug_cut(void);   // 시험용: 스파이크 컷신 바로 재생 (L+SELECT)
void view_contact_stats(int *n, float *dx, float *dy, float *mx, int *badf);   // 접촉 순간 손-공 거리 (검사용)
void view_contact_stats2(float *dz, int *moving);   // 접촉 순간 깊이 어긋남 평균, 아직 달리던 접촉 수

bool view_replay_active(void);
bool view_replay_skip(void);      // 하이라이트 넘기기. 온라인에서는 득점한 쪽만 (못 넘기면 false)
extern int view_skips[3];         // 검사용: 내가 넘김 / 넘기려다 막힘 / 상대가 넘김

// 관리 화면의 작은 기존 초상. 일반 대사 초상 배치와 독립적이다.
void view_stage_portrait_rect(int side, int id, bool lit, int x, int y, int w, int h);
bool view_rally_busy(void);      // 다음 랠리를 나눠 계산하는 중 (DS): 그동안 조작을 붙들어 둔다
int view_scene(void);            // 지금 장면의 종류 (단계·다시보기): 화면 빠르기를 장면마다 정한다 (main.c)
enum { VIEW_SCENE_RALLY = 1, VIEW_SCENE_CUT = 2 };      // view.c 의 PH_PLAY·PH_CUT (거기서 같은지 확인한다)
