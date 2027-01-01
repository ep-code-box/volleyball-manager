// 매치 엔진: 랠리를 '비트'(공이 한 번 날아가는 구간) 목록으로 만든다. 화면은 재생만 한다.
// 판단 주체: 선수(능력치·특성·습관·서브 시그니처), 감독(전술·작전타임·교체·분석), 코치진(보너스)
// 좌표: x 코트 길이(-9~9, 팀0 왼쪽), z 폭(0~9, 0 = 카메라 쪽), y 높이. 팀 프레임 d(네트까지), zf(그 팀 오른쪽부터)
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "task.h"
#include "strutil.h"

#define NET_H 2.24f

const V2 BASE[7] = {{0, 0}, {7.0f, 1.5f}, {1.6f, 1.5f}, {1.6f, 4.5f}, {1.6f, 7.5f}, {7.0f, 7.5f}, {7.0f, 4.5f}};
static const V2 SET_SPOT = {0.8f, 3.2f};
static const V3 ATTACK_SPOT[6] = {
    {0.9f, 8.2f, 3.0f}, {0.9f, 0.8f, 3.0f}, {0.6f, 4.0f, 2.85f}, {3.4f, 4.5f, 3.05f}, {3.4f, 1.3f, 3.05f}, {0.5f, 3.2f, 2.6f},
};
// 세트플레이 (중계 용어). 공격 종류 안에서 토스 템포·위치로 나눈다: 자막·득점 문구에 쓰고, 블로킹 계산에도 조금씩 차이가 난다
enum { PL_OPEN, PL_FAST_OPEN, PL_TIME, PL_RIGHT, PL_FAST_RIGHT, PL_A, PL_B, PL_MOVE, PL_PIPE, PL_BACK, PL_DUMP };
static const char *PLAY_NAME[] = {"오픈", "빠른 오픈", "시간차", "라이트", "빠른 라이트", "A퀵", "B퀵", "이동 공격", "파이프", "백어택", "투 공격"};
static const V2 SERVE_ZONE[Z_COUNT] = {{7.6f, 1.3f}, {7.6f, 7.7f}, {8.2f, 4.5f}, {3.4f, 4.5f}, {6.8f, 4.5f}};
typedef struct { const char *name; float dur, peak, h, err, ace, cost; } ServeStyle;
static const ServeStyle SERVE_STYLE[4] = {
    {"스파이크 서브", 0.8f, 3.3f, 3.0f, 0.08f, 0.055f, 2.0f},
    {"점프 플로터", 0.98f, 3.4f, 2.85f, 0.05f, 0.05f, 1.4f},
    {"플로터 서브", 1.12f, 3.8f, 2.4f, 0.03f, 0.025f, 0.8f},
    {"언더 서브", 1.3f, 4.6f, 1.05f, 0.015f, 0.012f, 0.5f},   // 범실을 줄이고 넣기만 하는 서브
};

// ─────────────────────────────── 대형의 크기 (docs/ENGINE_SPEC.md E9~E12)
// 2026-12-31 사용자 "포메이션에 따른 차이도 좀 크면 좋겠는데". 서는 자리의 빈 곳 넓이(cov_gap)만으로는 차이가 작아 경기에서 느껴지지 않았다.
// 대형마다 잘 막는 공 하나, 뚫리는 공 하나, 그 구멍을 찌르는 지시 하나를 둔다 (상대 감독 ai_plan 과 작전판 설명이 같은 짝을 쓴다):
//   뒤를 넓게    : 깊게 선 셋이 강타를 받는다 (길게 때린 공도 기다렸다 받는다) / 블록 바로 뒤가 비어 페인트에 뚫린다 ← "앞으로 떨군다"
//   공격 쪽으로  : 공격 쪽으로 몰려 직선 강타를 막는다 / 반대쪽 대각이 빈다 ← "크로스로 때린다"
//   한 명 앞으로 : 블록 바로 뒤의 한 명이 페인트와 떨구는 연타를 받는다 / 뒤에 둘뿐이라 깊은 강타에 뚫린다 ← "길게 때린다"
// 값은 득점·에이스 확률에 더한다. native/form_effect.c 로 재고 form-check 가 지킨다. 맞춘 기준: 지시가 없으면 세 대형의 전체 공격 득점이 같고,
// 같은 팀 대형끼리의 승률이 45~55% 안이다 (어느 대형도 그냥 세지 않다: E11). 하나씩 -D 로 바꿔 잴 수 있다 (예: -DF_ROT_CROSS=0)
// ── 수비 대형: 강타
#ifndef F_PERI_POWER
#define F_PERI_POWER -0.105f     // 뒤를 넓게: 강타 (속공 포함)
#endif
#ifndef F_ROT_QUICK
#define F_ROT_QUICK 0.0f         // 공격 쪽으로: 속공 (옆 방향이 없어 타지 않는다)
#endif
#ifndef F_ROT_CROSS
#define F_ROT_CROSS 0.127f        // 공격 쪽으로: 크로스 강타
#endif
#ifndef F_ROT_LINE
#define F_ROT_LINE -0.30f       // 공격 쪽으로: 직선 강타
#endif
#ifndef F_MID_POWER
#define F_MID_POWER 0.031f       // 한 명 앞으로: 강타 (속공 포함)
#endif
// ── 수비 대형: 떨구는 공 [페인트, 떨구는 연타, 깊은 연타]. 연타는 떨어진 깊이로 가른다 (SOFT_NEAR 안은 떨구는 연타 값, SOFT_FAR 밖은 깊은 연타 값, 사이는 잇는다)
#ifndef F_PERI_TIP
#define F_PERI_TIP 0.09f         // 뒤를 넓게: 페인트 (블록 바로 뒤)
#endif
#ifndef F_ROT_TIP
#define F_ROT_TIP -0.115f
#endif
#ifndef F_MID_TIP
#define F_MID_TIP -0.215f
#endif
#ifndef F_PERI_DROP
#define F_PERI_DROP 0.335f        // 블록 뒤로 떨군 연타 (네트에서 SOFT_NEAR 안. 페인트보다 느려 원래 받기 쉬운 공이다)
#endif
#ifndef F_ROT_DROP
#define F_ROT_DROP F_ROT_TIP
#endif
#ifndef F_MID_DROP
#define F_MID_DROP F_MID_TIP
#endif
#ifndef F_PERI_ROLL
#define F_PERI_ROLL -0.085f         // 깊이 떨어지는 연타: 깊게 선 수비수의 자리라 대형을 거의 타지 않는다 (자리에서 나오는 cov_gap 만)
#endif
#ifndef F_ROT_ROLL
#define F_ROT_ROLL -0.04f
#endif
#ifndef F_MID_ROLL
#define F_MID_ROLL -0.125f
#endif
#ifndef SOFT_NEAR
#define SOFT_NEAR 3.2f           // 네트에서 이만큼 안에 떨어지면 블록 바로 뒤 (m)
#endif
#ifndef SOFT_FAR
#define SOFT_FAR 5.6f            // 이보다 깊으면 깊게 선 수비수의 자리 (m)
#endif
#ifndef DROP_NEAR
#define DROP_NEAR 3.2f           // 떨구는 연타가 떨어지는 깊이 (m): 블록 뒤와 깊게 선 수비 사이
#endif
#ifndef DROP_FAR
#define DROP_FAR 5.6f
#endif
// ── 수비 대형: 밀어 넣기 (블록 바로 뒤 빈 곳에 손바닥으로: 페인트와 같은 자리에 떨어진다)
#ifndef F_PERI_PUSH
#define F_PERI_PUSH 0.32f
#endif
#ifndef F_ROT_PUSH
#define F_ROT_PUSH -0.06f
#endif
#ifndef F_MID_PUSH
#define F_MID_PUSH -0.06f
#endif
#ifndef BAN_PUSH
#define BAN_PUSH 1.3f            // "연타 금지"여도 블록에 걸린 공은 손바닥으로 밀어 넣는다 (페인트·연타만 접는다). 예전에는 밀어 넣기도 반으로 줄어, 블록 뒤가 빈 대형을 상대로 금지의 벌이 너무 컸다
#endif
// ── 수비 대형: "길게 때린다"로 엔드라인 앞에 보낸 공에 더
#ifndef F_PERI_DEEP
#define F_PERI_DEEP 0.02f
#endif
#ifndef F_ROT_DEEP
#define F_ROT_DEEP 0.0f
#endif
#ifndef F_MID_DEEP
#define F_MID_DEEP 0.042f
#endif
// ── 지시가 "맡김"일 때 선수가 수비를 보고 고르는 몫 (경기 지능 100 일 때. 사람 팀·상대 팀 같은 규칙)
#ifndef SEE_TIP_PERI
#define SEE_TIP_PERI 0.5f        // 뒤를 넓게: 페인트를 고르는 무게를 이만큼 늘린다
#endif
#ifndef SEE_TIP_MID
#define SEE_TIP_MID 0.0f        // 한 명 앞으로: 줄인다
#endif
#ifndef SEE_ROLL_PERI
#define SEE_ROLL_PERI 0.0f      // 연타는 절반만
#endif
#ifndef SEE_ROLL_MID
#define SEE_ROLL_MID 0.0f
#endif
#ifndef SEE_CROSS_ROT
#define SEE_CROSS_ROT 0.12f      // 공격 쪽으로: 크로스로 때릴 확률에 더
#endif
#ifndef SEE_DROP_PERI
#define SEE_DROP_PERI 1.0f       // 뒤를 넓게: 연타를 블록 뒤로 짧게 떨구는 비율
#endif
#ifndef BACKOFF_PERI
#define BACKOFF_PERI 0.0f        // 떨구는 공을 안 쓰는 공격수에게 수비가 뒤로 물러나 기다리는 몫 (원래 강타 득점 −5%p 까지): 뒤를 넓게는 이미 물러나 있다
#endif
#ifndef BACKOFF_UP
#define BACKOFF_UP 2.0f          // 같은 몫: 한 명이 올라온 두 대형 (올라온 한 명이 마음 놓고 물러난다)
#endif
#ifndef TIP_MORE_DROP
#define TIP_MORE_DROP 1          // "앞으로 떨군다"로 보낸 연타는 블록 뒤(DROP_NEAR~DROP_FAR)에 떨어진다 (0 이면 예전처럼 깊은 곳)
#endif
#ifndef TIP_MORE_K
#define TIP_MORE_K 0.8f          // "앞으로 떨군다"가 연타·페인트를 늘리는 세기 (1 이면 예전 값)
#endif
#ifndef READ_COURSE_HOLE
#define READ_COURSE_HOLE 1.0f    // 길목에 미리 서는 팀(파스프링스)의 대형 구멍 크기 (1 이면 다른 팀과 같다)
#endif
// ── 서브 받는 인원 [3명, 4명, 5명] (E10)
#ifndef RCV_ACE3
#define RCV_ACE3 0.026f          // 에이스: 셋이 받으면 한 사람이 맡는 넓이가 넓다
#endif
#ifndef RCV_ACE4
#define RCV_ACE4 -0.008f
#endif
#ifndef RCV_ACE5
#define RCV_ACE5 -0.032f
#endif
#ifndef RCV_NARROW4
#define RCV_NARROW4 0.3f         // 넷·다섯이 받으면 약한 리시버(RCV_NARROW_R 아래)도 좁은 자리만 맡아 못 받는 공이 준다: 모자람을 이만큼 메운다 (에이스 계산에서만)
#endif
#ifndef RCV_NARROW5
#define RCV_NARROW5 0.65f
#endif
#ifndef RCV_NARROW_R
#define RCV_NARROW_R 72.0f
#endif
#ifndef RCV_READY3
#define RCV_READY3 1.8f          // 첫 공격의 세기: 받지 않는 공격수는 일찍 준비한다
#endif
#ifndef RCV_READY5
#define RCV_READY5 -1.4f         // 다섯이 받으면 받는 줄에서 나와 뛰어야 한다
#endif
#ifndef RCV_QUICK3
#define RCV_QUICK3 1.3f          // 첫 공격에서 속공·파이프·빠른 공격을 고르는 비율
#endif
#ifndef RCV_QUICK5
#define RCV_QUICK5 0.68f
#endif
#ifndef RCV_SELF_QUICK
#define RCV_SELF_QUICK 0.15f     // 서브를 받은 미들·후위 공격수 본인의 속공·파이프
#endif
#ifndef RCV_SELF_FAST
#define RCV_SELF_FAST 0.75f       // 서브를 받은 선수 본인의 빠른 오픈·빠른 라이트·시간차
#endif
// ── 사이로 서브 (E12): 이득은 받는 사람 사이의 간격에 비례하고, 과녁이 좁은 값은 늘 낸다
#ifndef SEAM_GAP3
#define SEAM_GAP3 1.0f           // 한 사람이 맡는 폭 3.0m (9m ÷ 3)
#endif
#ifndef SEAM_GAP4
#define SEAM_GAP4 0.375f         // 2.25m: (2.25 − 1.8) ÷ (3.0 − 1.8)
#endif
#ifndef SEAM_GAP5
#define SEAM_GAP5 0.0f           // 1.8m: 사이가 없다
#endif
#ifndef SEAM_ACE
#define SEAM_ACE 0.024f           // 셋이 받을 때 사이로 떨어진 서브의 에이스
#endif
#ifndef SEAM_Q
#define SEAM_Q 6.0f              // 셋이 받을 때 사이로 온 서브의 리시브 품질 감점
#endif
#ifndef SEAM_ERR
#define SEAM_ERR 0.008f          // 사이를 노린 서브의 범실
#endif
// ── 상대 감독이 저절로 쓰는 것 (끄고 재 볼 때 0)
#ifndef AI_HOLE_FIRST
#define AI_HOLE_FIRST 1          // 대형의 구멍부터 읽는다 (0 이면 예전 순서: 약한 수비수·높은 블로킹 다음에 "앞으로 떨군다")
#endif
#ifndef AI_READ_PERI
#define AI_READ_PERI 1           // 상대 감독이 뒤를 넓게 선 수비를 보고 "앞으로 떨군다"를 쓴다 (0 이면 안 쓴다: 재 볼 때)
#endif
#ifndef AI_READ_CROSS
#define AI_READ_CROSS 1          // 공격 쪽으로 선 상대에게 "크로스로 때린다"
#endif
#ifndef AI_READ_SEAM
#define AI_READ_SEAM 1           // 셋이 받는 상대에게 "사이로 서브한다" (2 면 공격 지시보다 먼저: 재 볼 때만)
#endif
#ifndef AI_FOLD_TIPS
#define AI_FOLD_TIPS 0           // 1 이면 한 명 앞으로 선 상대에게 떨구던 것을 접는다. 끈 까닭: 팀이 원래 쓰는 "앞으로 떨군다"(그린웨이브)까지 접어 버려, 지시를 안 바꾸는 사람만 손해를 본다 (habit-check 의 "대비를 안 함" 승률이 떨어졌다)
#endif
#ifndef CARD_DEEP_MIDUP
#define CARD_DEEP_MIDUP 1        // "길게 때려라" 카드를 한 명 앞으로 선 상대에게만 앞세운다 (0 이면 예전처럼 공격 쪽으로 선 상대에게도)
#endif
#ifndef SEAM_CALL
#define SEAM_CALL 0.5f           // 사이가 좁으면 둘 가운데 잘 받는 선수가 나서서 받는다: 사이가 없을 때(다섯이 받을 때) 그렇게 하는 비율 (0 이면 가까운 선수가 그대로)
#endif
#ifndef FORM_LEAN_STACK
#define FORM_LEAN_STACK 0        // 1 이면 수비가 코스를 찍어 움직였을 때도 대형 값을 겹쳐 준다 (재 볼 때만)
#endif
static const float F_POWER[DEF_COUNT][3] = {{F_PERI_POWER, F_PERI_POWER, F_PERI_POWER}, {F_ROT_QUICK, F_ROT_CROSS, F_ROT_LINE}, {F_MID_POWER, F_MID_POWER, F_MID_POWER}};      // [대형][속공, 크로스, 직선]
static const float F_TIP[DEF_COUNT] = {F_PERI_TIP, F_ROT_TIP, F_MID_TIP}, F_DROP[DEF_COUNT] = {F_PERI_DROP, F_ROT_DROP, F_MID_DROP}, F_ROLL[DEF_COUNT] = {F_PERI_ROLL, F_ROT_ROLL, F_MID_ROLL}, F_DEEP[DEF_COUNT] = {F_PERI_DEEP, F_ROT_DEEP, F_MID_DEEP}, F_PUSH[DEF_COUNT] = {F_PERI_PUSH, F_ROT_PUSH, F_MID_PUSH};
static const float BACKOFF[DEF_COUNT] = {BACKOFF_PERI, BACKOFF_UP, BACKOFF_UP};
static const float SEE_TIP[DEF_COUNT] = {SEE_TIP_PERI, 0, SEE_TIP_MID}, SEE_ROLL[DEF_COUNT] = {SEE_ROLL_PERI, 0, SEE_ROLL_MID}, SEE_CROSS[DEF_COUNT] = {0, SEE_CROSS_ROT, 0}, SEE_DROP[DEF_COUNT] = {SEE_DROP_PERI, 0, 0};
static const float RCV_AREA[RCV_COUNT] = {RCV_ACE3, RCV_ACE4, RCV_ACE5}, RCV_NARROW[RCV_COUNT] = {0, RCV_NARROW4, RCV_NARROW5}, SEAM_GAP[RCV_COUNT] = {SEAM_GAP3, SEAM_GAP4, SEAM_GAP5};
static const float RCV_READY[RCV_COUNT] = {RCV_READY3, 0, RCV_READY5}, RCV_QUICK[RCV_COUNT] = {RCV_QUICK3, 1.0f, RCV_QUICK5};

#define T(t) (&m->teams[t])
#define P(t, i) (&m->teams[t].roster[i])

// ─────────────────────────────── 기본 도구

int match_swap;
V3 match_world(int team, float d, float zf, float y) {
    return (team ^ match_swap) == 0 ? v3(-d, y, zf) : v3(d, y, 9.0f - zf);
}

static float dist2(V2 a, V2 b) { float dx = a.x - b.x, dy = a.y - b.y; return sqrtf(dx * dx + dy * dy); }
static float dist3(V3 a, V3 b) { float dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }

static int wpick(const float *w, int n) {
    float total = 0;
    for (int i = 0; i < n; i++) total += w[i];
    if (total <= 0) return 0;
    float r = randf() * total;
    for (int i = 0; i < n; i++) { r -= w[i]; if (r <= 0) return i; }
    return n - 1;
}

int match_point_team(const Match *m) {
    int target = m->set_no == 5 ? 15 : 25;
    for (int t = 0; t < 2; t++)
        if (m->score[t] >= target - 1 && m->score[t] > m->score[1 - t]) return t;
    return -1;
}

const char *match_point_state(const Match *m) {
    int t = match_point_team(m);
    if (t < 0) return "";
    return m->sets[t] == 2 ? "MATCH POINT" : "SET POINT";
}

static float pressure(const Match *m) {
    int target = m->set_no == 5 ? 15 : 25;
    int mx = maxi(m->score[0], m->score[1]);
    int diff = abs(m->score[0] - m->score[1]);
    if (match_point_team(m) >= 0 || (mx >= target - 3 && diff <= 2)) return 1.0f;
    if (mx >= target - 6) return 0.5f;
    return 0.0f;
}

static float R(Match *m, int t, int pi, int attr) {
    Player *p = P(t, pi);
    return player_rating(p, attr, pressure(m)) + T(t)->staff[attr] + randfn(0, player_noise(p));
}

void match_court_of(const Match *m, int team, int out[7]) {
    int lib = m->teams[team].libero;
    for (int pos = 1; pos <= 6; pos++) {
        int pi = m->lineup[team][pos - 1];
        if (lib >= 0 && m->teams[team].roster[pi].pos == POS_MB && (pos == 1 || pos == 5 || pos == 6)
            && !(pos == 1 && team == m->serving))
            pi = lib;
        out[pos] = pi;
    }
}

static bool on_court(Match *m, int team, int pi) {
    for (int pos = 1; pos <= 6; pos++) if (m->court[team][pos] == pi) return true;
    return false;
}

static int pos_of(Match *m, int team, int pi) {
    for (int pos = 1; pos <= 6; pos++) if (m->court[team][pos] == pi) return pos;
    return 6;
}

static V2 home_of(Match *m, int team, int pi) { return BASE[pos_of(m, team, pi)]; }
// 수비 대형별 자리 (코트 좌표: x = 네트에서 깊이, y = 옆 위치, y 작을수록 오른쪽 = 1·2번 자리 쪽)
//  페리미터(2-0-4): 블록 뒤를 비우고 후위 셋이 가장자리 깊게 — 강타에 강하고 블록 뒤 페인트에 약하다
//  로테이션(2-1-3): 오른쪽 뒤(1번)가 블록 뒤로 올라와 페인트를 받고, 가운데 뒤는 그쪽 깊은 곳으로 돈다 — 깊은 가운데가 빈다
//  미들 업(6번 업): 가운데 뒤(6번)가 블록 뒤로 올라온다 — 페인트에 가장 강하고, 깊은 가운데·대각 깊은 곳이 약하다
// 전위(블로킹에 안 뜬 선수)는 어느 대형이든 네트에서 3.2m 로 물러나 짧은 공을 받는다
// 후위 수비가 서는 가장 앞은 블록 바로 뒤(BEHIND_BLOCK_X)다. 그보다 앞은 블로커가 뜨고 내려오는 자리라 설 수 없다 (규격 N8)
#define BEHIND_BLOCK_X 2.6f
#ifndef LEAN_FRONT_MIN
#define LEAN_FRONT_MIN BEHIND_BLOCK_X      // 앞으로 떨어지는 공을 찍고 기운 수비가 나오는 가장 앞 (-D 로 0 을 주면 예전처럼 블로커 줄 안까지 들어간다: 변이 검사용)
#endif
static const V2 DEF_BACK[DEF_COUNT][3] = {   // [대형][1번, 5번, 6번]
    {{7.0f, 1.0f}, {7.0f, 8.0f}, {8.2f, 4.5f}},
    {{3.6f, 1.8f}, {6.8f, 7.6f}, {7.6f, 2.6f}},
    {{7.4f, 0.9f}, {7.4f, 8.1f}, {BEHIND_BLOCK_X, 4.5f}},
};
V2 match_def_spot(const Match *m, int team, int slot) {
    int d = m->teams[team].coach.defense % DEF_COUNT;
    if (slot == 1) return DEF_BACK[d][0];
    if (slot == 5) return DEF_BACK[d][1];
    if (slot == 6) return DEF_BACK[d][2];
    return v2(3.2f, BASE[slot].y);
}
// 지금 공격이 들어오는 옆 위치 (수비 팀 코트 좌표 y). 블록 뒤 담당은 블록을 따라 이쪽으로 옮겨 선다
static float g_att_y = 4.5f;
// 블록 뒤로 올라오는 후위 자리: 로테이션은 공격 쪽 뒤(오른쪽 공격이면 1번, 왼쪽이면 5번), 미들업은 6번, 페리미터는 없음
static int up_slot(const Match *m, int team) {
    int d = m->teams[team].coach.defense % DEF_COUNT;
    return d == DEF_ROTATION ? (g_att_y < 4.5f ? 1 : 5) : (d == DEF_MIDUP ? 6 : 0);
}
// 수비 때 서는 자리 번호: 전위는 그 자리, 후위는 역할로 바꿔 선다 (5-1 전문 수비 자리)
//  세터·아포짓 → 1번(오른쪽 뒤), 리베로·미들 → 5번(왼쪽 뒤), 아웃사이드 → 6번(가운데 뒤)
//  엔진(누가 받나)과 화면(어디 서 있나)이 같은 기준을 써야 전술대로 선 선수가 공을 받는다
int match_def_slot(const Match *m, int team, int pi) {
    const int *c = m->court[team];
    int pos = 6;
    for (int p = 1; p <= 6; p++) if (c[p] == pi) pos = p;
    if (pos >= 2 && pos <= 4) return pos;
    int used[7] = {0}, mine = 0;
    for (int p = 1; p <= 6; p++) {
        if (p >= 2 && p <= 4) continue;
        int r = m->teams[team].roster[c[p]].pos;
        int sl = (r == POS_S || r == POS_OP) ? 1 : ((r == POS_L || r == POS_MB) ? 5 : 6);
        used[sl]++;
        if (c[p] == pi) mine = sl;
    }
    if (used[1] != 1 || used[5] != 1 || used[6] != 1) return pos;   // 흔치 않은 배치: 로테이션 자리 그대로
    return mine;
}
// 전위 셋의 옆 자리: 0 오른쪽, 1 가운데, 2 왼쪽. 역할대로 서되, 교체로 같은 역할이 둘이면 남은 자리로 간다 (겹쳐 서지 않게)
static int front_lane(const Match *m, int team, int pi) {
    static const int8_t WANT[5] = {[POS_S] = 0, [POS_OP] = 0, [POS_MB] = 1, [POS_OH] = 2, [POS_L] = 1};
    int lane[3], used = 0;
    for (int k = 0; k < 3; k++) {
        int w = WANT[m->teams[team].roster[m->court[team][k + 2]].pos];
        lane[k] = used >> w & 1 ? -1 : w;
        used |= 1 << w;
    }
    for (int k = 0; k < 3; k++) {
        for (int w = 0; w < 3 && lane[k] < 0; w++) if (!(used >> w & 1)) { lane[k] = w; used |= 1 << w; }
        if (m->court[team][k + 2] == pi) return lane[k];
    }
    return 1;
}
// 지금 이 선수가 코트 어디에 서 있나 (코트 좌표). 엔진(누가 공을 받나)과 화면(어디로 움직이나)이 이 함수 하나를 같이 쓴다.
// 따로 계산하던 때는 바로 앞 선수를 두고 4~5m 떨어진 선수가 뛰어갔다 (반응의 13~15%, 2026-12-20)
//  ST_WAIT 상대가 아직 토스 전: 전위는 네트 앞, 후위는 수비 대형 / ST_ATTACK 우리 공격: 도움닫기·커버 자리
//  ST_DEFEND 상대 공격이 옆 위치 ay 에서 온다: 안 뜬 전위는 3.2m 로 물러나고 후위는 대형에 따라 돈다
V2 match_stand(const Match *m, int team, int pi, int state, float ay) {
    int pos = 6, role = m->teams[team].roster[pi].pos;
    for (int p = 1; p <= 6; p++) if (m->court[team][p] == pi) pos = p;
    bool front = pos >= 2 && pos <= 4;
    if (state == ST_ATTACK) {
        if (role == POS_S) return v2(1.0f, 3.2f);                                        // 토스 자리 (후위 세터도 파고든다)
        if (front) { int l = front_lane(m, team, pi); return l == 1 ? v2(2.6f, 4.0f) : v2(4.0f, l == 2 ? 8.2f : 0.8f); }   // 도움닫기 시작
        if (role == POS_L) return v2(3.3f, 6.2f);                                        // 공격 커버
        return v2(5.6f, role == POS_OH ? 4.5f : 1.6f);                                   // 파이프·백어택 준비
    }
    if (front) {
        int l = front_lane(m, team, pi);
        float lane = l == 2 ? 7.6f : (l == 1 ? 4.5f : 1.4f);
        return v2(state == ST_DEFEND ? 3.2f : 0.95f, lane);
    }
    int slot = match_def_slot(m, team, pi);
    V2 b = match_def_spot(m, team, slot);
    if (state != ST_DEFEND || !(slot == 1 || slot >= 5)) return b;
    int d = m->teams[team].coach.defense % DEF_COUNT;
    bool right = ay < 4.5f;
    ay = clampf(ay, 1.2f, 7.8f);
    if (d == DEF_ROTATION) {   // 공격 쪽 뒤가 블록 뒤로, 가운데 뒤는 그쪽 깊은 곳으로, 반대쪽 뒤는 앞으로 돈다
        if (slot == (right ? 1 : 5)) return v2(3.4f, right ? maxf(1.2f, ay + 0.6f) : minf(7.8f, ay - 0.6f));
        if (slot == 6) return v2(7.6f, right ? 2.6f : 6.4f);
        return v2(6.8f, right ? 7.6f : 1.4f);
    }
    if (d == DEF_MIDUP && slot == 6) return v2(BEHIND_BLOCK_X, ay);   // 블록 바로 뒤
    return b;
}
// 공격이 맞는 순간의 자리: 토스가 떠 있던 시간만큼만 옮겨 설 수 있다 (빠른 속공에는 전위가 다 못 물러난다)
// 후위 수비가 코스를 찍고 기운다: 맞히면 정면에서 받고, 틀리면 그만큼 멀어진다
V2 match_lean(const Match *m, int team, int pi, V2 at, int lean, float ay) {
    int pos = 6;
    for (int p = 1; p <= 6; p++) if (m->court[team][p] == pi) pos = p;
    if (!lean || (pos >= 2 && pos <= 4) || at.x < 3.0f) return at;   // 전위와 블록 뒤 담당은 그대로
    // 앞으로 떨어지는 공을 찍으면 1.7m 앞으로 나오되 블록 바로 뒤까지만. 예전엔 '공격 쪽으로'의 블록 뒤 수비(네트 3.4m)가 네트 1.7m,
    // 블로커들이 선 줄 안으로 들어갔다: 화면은 거기 세울 수 없어 비켜 세웠고, 엔진이 본 자리와 1.9m 어긋났다 (2027-01-01, 규격 N8)
    if (lean == LEAN_FRONT) return v2(maxf(at.x - 1.7f, LEAN_FRONT_MIN), at.y);
    float to = lean == LEAN_CROSS ? 9.0f - ay : ay, d = clampf(to - at.y, -1.0f, 1.0f);
    return v2(minf(at.x + 0.35f, 8.4f), at.y + d);
}
// 상대 공격이 맞는 순간 수비 선수가 서 있는 자리 (엔진·화면·검사 공통): 토스 전 자리(ST_WAIT)에서 수비 자리(ST_DEFEND) 쪽으로
// 토스가 떠 있던 시간 move_t 만큼만 옮기고, 찍은 코스(lean)로 기운다. ay: 공격이 오는 옆 위치 (수비 팀 코트 좌표)
V2 match_defend(const Match *m, int team, int pi, float ay, float move_t, int lean) {
    V2 b = match_stand(m, team, pi, ST_DEFEND, ay);
    V2 a = match_stand(m, team, pi, ST_WAIT, 0);
    float dx = b.x - a.x, dy = b.y - a.y, d = sqrtf(dx * dx + dy * dy), reach = maxf(0, move_t - 0.12f) * 4.2f;
    if (d > reach) { float k = reach / d; b = v2(a.x + dx * k, a.y + dy * k); }
    return match_lean(m, team, pi, b, lean, ay);
}
static int g_state = ST_DEFEND, g_lean;
static float g_move_t = 1.0f;
static V3 stand3(const Match *m, int team, int pi) {
    V2 b = g_state == ST_DEFEND ? match_defend(m, team, pi, g_att_y, g_move_t, g_lean) : match_stand(m, team, pi, g_state, g_att_y);
    return match_world(team, b.x, b.y, 0);
}

static bool has_habit(const Player *p, int h) { return (p->habits >> h) & 1; }

bool coach_knows(const Coach *c, int pi, int habit) { return (c->known[pi] >> habit) & 1; }

static void push_event(Match *m, int type, int team, const char *text) {
    if (m->nevents >= 16) return;
    Event *e = &m->events[m->nevents++];
    e->type = type;
    e->team = team;
    str_put(e->text, sizeof(e->text), text);
}

int match_habit_need(const Coach *c) { return 5 + (100 - c->tactics) / 8; }
// 습관이 나왔다 → 상대 감독이 목격. 근거가 쌓이면 간파
static void trigger(Match *m, int team, int pi, int habit) {
    Coach *c = &T(1 - team)->coach;
    if (coach_knows(c, pi, habit)) return;
    const bool eye = c->watch == pi + 1;
    const int need = match_habit_need(c), ev = c->evidence[pi][habit] + (eye ? 4 : 1);
    c->evidence[pi][habit] = (uint8_t)mini(ev, 255);
    if (ev < need) {
        if (eye) { char buf[TXT_LEN]; snprintf(buf, sizeof(buf), "단서 · %s, %s에 버릇이 보인다", P(team, pi)->name, HABITS[habit].role); push_event(m, EV_SCOUT, 1 - team, buf); }
        return;
    }
    {
        c->known[pi] |= 1 << habit;
        char buf[TXT_LEN];
        snprintf(buf, sizeof(buf), "분석 · %s의 '%s' 간파", P(team, pi)->name, HABITS[habit].name);
        push_event(m, EV_SCOUT, 1 - team, buf);
    }
}

static bool known(Match *m, int by_team, int pi, int habit) { return coach_knows(&T(by_team)->coach, pi, habit); }

static void order_hit(Match *m, int t, int id, const char *text) {
    Order *o = &m->orders[t][id];
    if (!o->active || o->hit_rally == m->rally_no) return;
    o->hit_rally = m->rally_no;
    o->hits++;
    char buf[TXT_LEN];
    snprintf(buf, sizeof(buf), "지시 적중! %s", text);
    push_event(m, EV_ORDER, t, buf);
}

static bool ord(Match *m, int t, int id) { return m->orders[t][id].active; }

#ifndef CTR_DIG
#define CTR_DIG 0.22f      // 대비한 코스가 맞았을 때 줄어드는 득점률
#define CTR_BLK 0.09f      // 대비한 토스가 맞았을 때 블로킹
#define CTR_BET 2.0f       // 대비한 토스 쪽에 거는 정도
#endif
#ifndef CTR_COVER_RANK
#define CTR_COVER_RANK 4   // 우리 대형이 이미 막는 공의 버릇은 대비 카드에서 이만큼 뒤로 미룬다 (1 이면 안 미룸)
#endif
#ifndef CTR_COVER_MIN
#define CTR_COVER_MIN 0.05f // 대형이 그 공의 득점을 이만큼 넘게 깎고 있으면 "이미 막는 공"으로 친다
#endif
#ifndef CTR_WRONG
#define CTR_WRONG 0.2f     // 대비로 건 코스가 빗나갔을 때 뚫리는 정도 (K_DWRONG 에 곱한다)
#endif
#ifndef CTR_SEE
#define CTR_SEE 0.3f       // 대비로 건 토스 쪽이 빗나갔을 때 가운데 블로커가 알아채는 눈에 더하는 값
#endif
// ── 버릇 싸움: 대비(상대 버릇 하나에 건다)와 참기(읽힌 우리 버릇을 누른다)
void coach_counter(Coach *c, int pi, int habit) {
    const uint8_t p = pi < 0 ? 0 : pi + 1, h = pi < 0 ? 0 : habit;
    if (c->ctr_pi == p && c->ctr_h == h) return;
    c->ctr_pi = p; c->ctr_h = h; c->ctr_hit = c->ctr_miss = 0;
}
bool habit_holdable(int h) { return h != H_QUICK_JUMPER && h != H_JUMP_SHY; }     // 약점은 참는다고 없어지지 않는다
static bool countering(Match *m, int t, int pi, int habit) { const Coach *c = &T(t)->coach; return c->ctr_pi == pi + 1 && c->ctr_h == habit; }
static bool holds(Match *m, int t, int pi) { return T(t)->coach.hold == pi + 1; }
// 지금 나올 수 있는 버릇 (난수는 참는 선수일 때만 쓴다)
static uint16_t habits_now(Match *m, int t, int pi) { return holds(m, t, pi) && randf() < 0.85f ? 0 : P(t, pi)->habits; }
static void ctr_miss(Match *m, int t) { Coach *c = &T(t)->coach; if (c->ctr_miss < 255) c->ctr_miss++; }
static void ctr_hit(Match *m, int t, const char *text) {
    Coach *c = &T(t)->coach;
    if (c->ctr_hit < 255) c->ctr_hit++;
    if (!text) return;
    for (int i = 0; i < m->nevents; i++) if (m->events[i].type == EV_ORDER && m->events[i].team == t) return;   // 한 랠리에 한 번만 알린다
    char buf[TXT_LEN];
    snprintf(buf, sizeof(buf), "대비 적중! %s", text);
    push_event(m, EV_ORDER, t, buf);
}

static Beat *beat(Match *m, int kind, int team, int pi, V3 to, float dur, float peak, const char *txt) {
    Rally *r = m->cur;
    task_breath();      // DS 는 긴 랠리의 계산을 여러 화면에 나눠 한다 (순서와 난수는 같다)
    if (r->nbeats >= MAX_BEATS) r->nbeats = MAX_BEATS - 1;
    Beat *b = &r->beats[r->nbeats++];
    memset(b, 0, sizeof(*b));
    b->kind = kind; b->team = team; b->pi = pi; b->to = to; b->dur = dur; b->peak = peak;
    b->blk_team = b->decoy = b->fool = b->late = b->guess = -1;
    if (txt) str_put(b->txt, sizeof(b->txt), txt);
    return b;
}

static void mark_hl(Match *m, Beat *b, int kind, float prio) {
    if (prio <= m->hl_best) return;
    if (m->hl_beat >= 0) m->cur->beats[m->hl_beat].hl = HL_NONE;
    b->hl = kind;
    b->hlp = prio;
    m->hl_beat = (int)(b - m->cur->beats);
    m->hl_best = prio;
}

static void end_rally(Match *m, int w, const char *summary) {
    m->cur->winner = w;
    str_put(m->cur->summary, sizeof(m->cur->summary), summary);
}

// 리시브·디그 품질 0(엉망) ~ 1(세터 머리 위로 정확히). 예전엔 3단계(나쁨·보통·좋음)뿐이라 같은 단계 안에서는 토스 위치·품질이 같았다
// (2026-11-26 "엔진 정밀도"). 3단계는 공격수·세트플레이 고르기 같은 갈래에만 쓴다 (경계는 예전과 같은 45·30)
static float qualf(float x) { return clampf((x - 15.0f) / 45.0f, 0, 1); }
static int qstep(float qf) { return qf >= 0.6667f ? 3 : (qf >= 0.3333f ? 2 : 1); }

static void score_mood(Match *m, int t, const Player *scorer) {
    if (!(scorer->traits & TR_MOOD)) return;
    for (int i = 0; i < 6; i++) player_add_conf(P(t, m->lineup[t][i]), 0.05f);
}

// ─────────────────────────────── 서브 목표

static float serve_acc(Match *m, int s, int server) {
    Player *sp = P(s, server);
    return clampf(sp->a[A_SERVE_CTRL] / 100.0f * (0.5f + T(s)->coach.tactics / 200.0f) + ((sp->traits & TR_AIM_SERVE) ? 0.2f : 0.0f), 0, 1);
}

// 서브 리시브: 감독이 정한 인원(3·4·5인)만 받고, 나머지는 공격 준비 자리로 빠진다. view 도 이 자리를 쓴다
//  3인: 리베로 + 아웃사이드 둘 (모자라면 후위 아포짓 → 후위 미들) / 4인: +1 / 5인(W): 세터 빼고 전원
static bool is_receiver(const Match *m, int team, int pi, const int c[7]) {
    int want = 3 + m->teams[team].coach.receive % RCV_COUNT;
    int order[6], n = 0;
    // 받는 순서: 리베로·아웃사이드 → 후위 아포짓 → 후위 미들 → 전위 아포짓 → 전위 미들 (세터는 받지 않는다)
    static const int pri[][2] = {{POS_L, 0}, {POS_OH, 0}, {POS_OP, 1}, {POS_MB, 1}, {POS_OP, 2}, {POS_MB, 2}};
    for (int k = 0; k < 6 && n < 6; k++)
        for (int pos = 1; pos <= 6; pos++) {
            int r = m->teams[team].roster[c[pos]].pos;
            bool back = pos == 1 || pos >= 5;
            if (r != pri[k][0]) continue;
            if (pri[k][1] == 1 && !back) continue;
            if (pri[k][1] == 2 && back) continue;
            order[n++] = c[pos];
        }
    for (int i = 0; i < n && i < want; i++) if (order[i] == pi) return true;
    return false;
}
// c: 그 순간 코트 배치 (랠리 계산·화면은 m->court, 작전판은 다음 랠리 배치)
static V2 receive_spot_c(const Match *m, int team, int pi, const int c[7]) {
    int pos = 6;
    for (int p = 1; p <= 6; p++) if (c[p] == pi) pos = p;
    int role = m->teams[team].roster[pi].pos;
    if (role == POS_S) return v2(1.05f, 2.9f);                // 세터: 네트 앞에 숨어 토스 준비
    if (!is_receiver(m, team, pi, c)) {                        // 리시브에서 빠진 선수: 공격 준비 자리
        if (pos >= 2 && pos <= 4) return v2(pos == 3 ? 2.3f : 1.6f, BASE[pos].y);   // 전위: 네트 근처 (깊이를 엇갈려 겹치지 않게)
        return v2(7.9f, BASE[pos].y < 4.5f ? 0.7f : (BASE[pos].y > 4.5f ? 8.3f : 4.5f));   // 후위: 리시버 뒤 구석에 숨는다
    }
    // 리시버끼리 옆 위치 순서대로 자리 배정 (로테이션 앞뒤·좌우 순서를 크게 어기지 않게)
    int rs[6], n = 0;
    for (int p = 1; p <= 6; p++) if (is_receiver(m, team, c[p], c)) rs[n++] = c[p];
    for (int i = 1; i < n; i++) for (int j = i; j > 0; j--) {   // 옆 위치(y) 순으로 정렬
        int pa = 6, pb = 6;
        for (int p = 1; p <= 6; p++) { if (c[p] == rs[j - 1]) pa = p; if (c[p] == rs[j]) pb = p; }
        if (BASE[pa].y > BASE[pb].y || (BASE[pa].y == BASE[pb].y && pa > pb)) { int t = rs[j]; rs[j] = rs[j - 1]; rs[j - 1] = t; }
    }
    int k = 0;
    for (int i = 0; i < n; i++) if (rs[i] == pi) k = i;
    static const V2 S3[3] = {{6.0f, 1.6f}, {6.5f, 4.5f}, {6.0f, 7.4f}};
    static const V2 S4[4] = {{5.3f, 1.3f}, {6.6f, 3.4f}, {6.6f, 5.6f}, {5.3f, 7.7f}};
    static const V2 S5[5] = {{4.3f, 1.4f}, {7.2f, 2.9f}, {4.6f, 4.5f}, {7.2f, 6.1f}, {4.3f, 7.6f}};   // W
    if (n <= 3) return S3[k < 3 ? k : 2];
    if (n == 4) return S4[k];
    return S5[k < 5 ? k : 4];
}
V2 match_receive_spot(const Match *m, int team, int pi) { return receive_spot_c(m, team, pi, m->court[team]); }
static V2 rcv_spot(Match *m, int team, int pi) { return match_receive_spot(m, team, pi); }

static int receivers(Match *m, int team, int out[6]) {
    const int *c = m->court[team];
    int n = 0;
    for (int pos = 1; pos <= 6; pos++) if (is_receiver(m, team, c[pos], c)) out[n++] = c[pos];
    return n;
}

static int receiver_for_zone(Match *m, int team, int zone) {
    V2 zv = zone < Z_COUNT ? SERVE_ZONE[zone] : v2(6.5f, 4.5f);
    int rs[6], n = receivers(m, team, rs), best = -1;
    float bd = 1e9f;
    for (int i = 0; i < n; i++) {
        float d = dist2(rcv_spot(m, team, rs[i]), zv) + randf() * 1.2f;
        if (d < bd) { bd = d; best = rs[i]; }
    }
    return best >= 0 ? best : m->court[team][6];
}

static int seam_partner(Match *m, int team, int pi) {
    V2 me = rcv_spot(m, team, pi);
    int rs[6], n = receivers(m, team, rs), best = -1;
    float bd = 1e9f;
    for (int i = 0; i < n; i++) {
        if (rs[i] == pi) continue;
        float d = dist2(rcv_spot(m, team, rs[i]), me);
        if (d < bd) { bd = d; best = rs[i]; }
    }
    return best;
}

// 상대 에이스를 묶는 서브: 서브를 받는 공격수 가운데 가장 잘 때리는 선수. 없으면 약한 리시버를 노린다
#define SERVE_ACE_BET 0.4f         // 서버마다 다른 목표도 남게, 노릴 수 있는 서브의 이만큼만 (0.6 은 에이스에 기대는 팀을 너무 묶었다)
#ifndef READ_COURSE_EYE
#define READ_COURSE_EYE 0.22f      // 길목을 미리 아는 비율 (native/balance.c 의 "코스 맞힘"으로 맞춘다). 0.16 → 0.22 (v0.6.7): '공격 쪽으로' 서는 팀은 상대가 크로스로 몰려
#endif                             //  코스를 더 맞히게 됐다 (규격 E9). 파스프링스가 그 팀들보다 3%p 넘게 잘 맞힌다는 규격 E5 를 지키려고 올렸다
static int pick_receiver(Match *m, int team, int srv_team, int server);
static int ace_receiver(Match *m, int team, int srv_team, int server) {
    int rs[6], n = receivers(m, team, rs), best = -1;
    for (int i = 0; i < n; i++) {
        const Player *p = P(team, rs[i]);
        if ((p->pos == POS_OH || p->pos == POS_OP) && (best < 0 || p->a[A_SPIKE] > P(team, best)->a[A_SPIKE])) best = rs[i];
    }
    return best >= 0 ? best : pick_receiver(m, team, srv_team, server);
}

// 감독 목적타: 리시브가 약한 선수 + 간파한 '강서브에 위축'
static int pick_receiver(Match *m, int team, int srv_team, int server) {
    Player *sp = P(srv_team, server);
    float acc = serve_acc(m, srv_team, server);
    int rs[6], n = receivers(m, team, rs);
    if (n == 0) return m->court[team][6];
    float w[6];
    for (int i = 0; i < n; i++) {
        Player *p = P(team, rs[i]);
        float base = p->pos == POS_L ? 3.0f : (p->pos == POS_OH ? 2.2f : 0.4f);
        float weak = clampf((100.0f - player_rating(p, A_RECEIVE, 0)) / 25.0f, 0.3f, 3.0f);
        weak *= weak;
        w[i] = lerpf(base, base * weak, acc);
        if (has_habit(p, H_JUMP_SHY) && sp->serve_style == SV_SPIKE && known(m, srv_team, rs[i], H_JUMP_SHY)) w[i] *= countering(m, srv_team, rs[i], H_JUMP_SHY) ? 6.0f : 1.8f;
    }
    return rs[wpick(w, n)];
}

static int setter_for(Match *m, int team, int toucher) {
    for (int pos = 1; pos <= 6; pos++) {
        int pi = m->court[team][pos];
        if (pi != toucher && P(team, pi)->pos == POS_S) return pi;
    }
    int lib = T(team)->libero;
    if (lib != toucher && on_court(m, team, lib)) return lib;
    static const int order[6] = {6, 5, 1, 2, 4, 3};
    for (int i = 0; i < 6; i++) {
        int pi = m->court[team][order[i]];
        if (pi != toucher) return pi;
    }
    return toucher;
}

// ─────────────────────────────── 세터 / 블로킹 / 공격 선택

typedef struct { int pi, kind, habit; } HitPick;
static const float LANE_USUAL[3] = {0.42f, 0.24f, 0.34f};   // 보통 팀의 토스 배분
static int lane_of(int hkind) { return hkind == AK_LEFT ? 0 : (hkind == AK_RIGHT || hkind == AK_BACK ? 2 : 1); }

// rq: 서브를 받고 하는 첫 공격이면 받는 인원에 따른 빠르기 (RCV_QUICK), 아니면 1 (규격 E10)
static int pick_play(Match *m, int team, int hkind, int q, float rq) {
    float tempo = T(team)->coach.tempo * rq;
    bool mb_front = false;   // 시간차는 미들이 먼저 떠 줘야(미끼) 된다
    for (int pos = 2; pos <= 4; pos++) if (P(team, m->court[team][pos])->pos == POS_MB) mb_front = true;
    float r = randf();
    switch (hkind) {
    case AK_QUICK: return q == 3 ? (r < 0.5f ? PL_A : (r < 0.8f ? PL_B : PL_MOVE)) : (r < 0.35f ? PL_A : (r < 0.8f ? PL_B : PL_MOVE));
    case AK_LEFT:
        if (q == 3 && mb_front && r < (T(team)->coach.route % ROUTE_COUNT == ROUTE_MIDDLE ? 0.4f : 0.22f) * rq) return PL_TIME;
        return q >= 2 && randf() < tempo * 0.6f ? PL_FAST_OPEN : PL_OPEN;
    case AK_RIGHT: return q >= 2 && r < tempo * 0.5f ? PL_FAST_RIGHT : PL_RIGHT;
    case AK_PIPE: return PL_PIPE;
    case AK_BACK: return PL_BACK;
    default: return PL_DUMP;
    }
}

// 세터의 공격수 선택: 포지션·리시브 질 × 감독 템포/에이스 의존 × 컨디션 × 세터 습관 × 상대 마크 회피 × 지시
// first: 서브를 받은 선수 (서브를 받고 하는 첫 공격일 때만, 아니면 -1). 받는 사람이 적으면 가운데가 일찍 뜨고, 서브를 받은 미들은 속공에 못 뜬다 (규격 E10)
static HitPick pick_hitter(Match *m, int team, int setter, int q, int first) {
    Coach *coach = &T(team)->coach;
    Player *sp = P(team, setter);
    int opp_focus = T(1 - team)->coach.focus;
    float fast = 0.5f + coach->tempo;
    int opi[9], okind[9];
    float ow[9];
    int n = 0;
    for (int pos = 2; pos <= 4; pos++) {
        int pi = m->court[team][pos];
        int role = P(team, pi)->pos;
        if (pi == setter) {
            if (role == POS_S && q == 3) { opi[n] = pi; okind[n] = AK_DUMP; ow[n++] = 0.18f * ((sp->traits & TR_DUMP) ? 3.0f : 1.0f); }
            continue;
        }
        if (role == POS_OH) { opi[n] = pi; okind[n] = AK_LEFT; ow[n++] = 3.0f + (q == 1 ? 1.5f : 0); }
        else if (role == POS_OP) { opi[n] = pi; okind[n] = AK_RIGHT; ow[n++] = 3.0f + (q == 1 ? 1.0f : 0); }
        else if (role == POS_MB) { static const float QW[3] = {0.15f, 1.2f, 2.6f}; opi[n] = pi; okind[n] = AK_QUICK; ow[n++] = QW[q - 1] * fast; }
    }
    if (q >= 2) {
        static const int back[3] = {1, 5, 6};
        for (int i = 0; i < 3; i++) {
            int pi = m->court[team][back[i]];
            if (pi == setter) continue;
            Player *p = P(team, pi);
            float bonus = (p->traits & TR_BACK_ATTACK) ? 2.0f : 1.0f;
            if (p->pos == POS_OH) { opi[n] = pi; okind[n] = AK_PIPE; ow[n++] = (q == 3 ? 0.5f : 0.25f) * fast * bonus; }
            else if (p->pos == POS_OP) { opi[n] = pi; okind[n] = AK_BACK; ow[n++] = (q == 3 ? 0.9f : 0.5f) * bonus; }
        }
    }
    HitPick hp = {m->court[team][4], AK_LEFT, -1};
    if (n == 0) return hp;
    const uint16_t hb = habits_now(m, team, setter);
    bool clutch = pressure(m) >= 1.0f && (hb >> H_CLUTCH_ACE & 1);
    bool gq = q == 3 && (hb >> H_GOOD_QUICK & 1);
    bool hh = (hb >> H_HOT_HAND & 1) && m->last_kill[team] >= 0;
    int best = -1, bs = -1;
    for (int i = 0; i < n; i++) if (P(team, opi[i])->a[A_SPIKE] > bs) { bs = P(team, opi[i])->a[A_SPIKE]; best = opi[i]; }
    bool qj = false, qjc = false;   // 상대 미들의 '속공부터 뜬다'를 간파 → 날개로 흔든다
    for (int pos = 2; pos <= 4; pos++) {
        int bpi = m->court[1 - team][pos];
        if (has_habit(P(1 - team, bpi), H_QUICK_JUMPER) && known(m, team, bpi, H_QUICK_JUMPER)) { qj = true; qjc |= countering(m, team, bpi, H_QUICK_JUMPER); }
    }
    float ace_pow = 1.0f + coach->ace_reliance * 3.0f + pressure(m) * 1.5f;
    for (int i = 0; i < n; i++) {
        Player *p = P(team, opi[i]);
        float w = ow[i] * powf(p->a[A_SPIKE] / 80.0f, ace_pow);
        w *= 1.0f + p->confidence * 0.5f;
        w *= player_fatigue(p);
        if (opi[i] == opp_focus) w *= lerpf(1.0f, 0.55f, sp->a[A_IQ] / 100.0f);
        if (opi[i] == m->avoid) w *= 0.5f;
        if (clutch && opi[i] == best) w *= 4.0f;
        if (gq && okind[i] == AK_QUICK) w *= 3.0f;
        if (hh && opi[i] == m->last_kill[team]) w *= 2.5f;
        if (qj) w *= okind[i] == AK_QUICK ? (qjc ? 0.2f : 0.6f) : (qjc ? 1.4f : 1.1f);
        {   // 감독 공격 루트: 그쪽 공격을 자주 고른다 / 커버 대형: 커버에 사람을 많이 쓰면 후위 공격 준비가 늦다
            int rt = coach->route % ROUTE_COUNT, k = okind[i];
            bool wing = k == AK_LEFT || k == AK_RIGHT, mid = k == AK_QUICK, back = k == AK_PIPE || k == AK_BACK;
            if (rt == ROUTE_WING) w *= wing ? 1.6f : 0.6f;
            else if (rt == ROUTE_MIDDLE) w *= mid ? 2.2f : (wing ? 0.8f : 0.7f);
            else if (rt == ROUTE_BACK) w *= back ? 2.4f : 0.85f;
            static const float BACKREADY[COVER_COUNT] = {0.7f, 1.0f, 1.4f};
            if (back) w *= BACKREADY[coach->cover % COVER_COUNT];
        }
        if (okind[i] != AK_DUMP) {   // 영리한 세터는 요즘 덜 올린 쪽을 노린다 (상대 블로커가 버릇을 보고 찍으므로)
            int l = lane_of(okind[i]);
            float smart = clampf((sp->a[A_IQ] - 45) / 45.0f, 0, 1) + (ord(m, team, O_FAKE) ? 0.4f : 0);
            w *= clampf(powf(LANE_USUAL[l] / maxf(m->seen[team][l], 0.05f), smart * 0.8f), 0.45f, 1.9f);
        }
        if (ord(m, team, O_FEED) && opi[i] == m->orders[team][O_FEED].pi) w *= 3.0f;
        if (ord(m, team, O_TEMPO)) w *= okind[i] == AK_QUICK ? 2.5f : (okind[i] == AK_PIPE ? 1.6f : 1.0f);
        if (ord(m, team, O_DIG_UP) && okind[i] == AK_QUICK) w *= 0.6f;
        if (first >= 0 && (okind[i] == AK_QUICK || okind[i] == AK_PIPE)) w *= opi[i] == first ? RCV_SELF_QUICK : RCV_QUICK[coach->receive % RCV_COUNT];
        ow[i] = w;
    }
    int k = wpick(ow, n);
    hp.pi = opi[k];
    hp.kind = okind[k];
    if (clutch && hp.pi == best) hp.habit = H_CLUTCH_ACE;
    else if (gq && hp.kind == AK_QUICK) hp.habit = H_GOOD_QUICK;
    else if (hh && hp.pi == m->last_kill[team]) hp.habit = H_HOT_HAND;
    if (hp.habit >= 0) trigger(m, team, setter, hp.habit);
    return hp;
}

static bool in_list(const int *l, int n, int v);
// 미끼: 리시브가 정확하면 우리 전위 미들이 속공처럼 먼저 뜬다. 상대 가운데 블로커가 따라 뜨면(속으면) 진짜 공격의 블로킹에서 빠진다
static int pick_decoy(Match *m, int att, int hitter, int setter, int hkind, float qf) {
    if (hkind == AK_QUICK || hkind == AK_DUMP || qf < 0.4f || P(att, setter)->pos != POS_S) return -1;   // 흔들린 공에는 속공이 안 되니 미끼도 안 통한다
    for (int pos = 2; pos <= 4; pos++) {
        int pi = m->court[att][pos];
        if (P(att, pi)->pos == POS_MB && pi != hitter && pi != setter) return pi;
    }
    return -1;
}
// ── 블로커와 세터의 수 싸움
// 가운데 블로커는 토스가 오르기 전에 한쪽을 찍는다: 요즘 토스 버릇 + 감독이 시킨 것(커밋·집중 마크·간파한 버릇).
// 찍은 곳이 맞으면 먼저 가서 기다린다. 틀리면 토스를 보고 따라가야 하는데, 세터가 손을 숨기거나 토스가 빠르면 늦는다
enum { BS_NORMAL, BS_READ, BS_BEAT };
typedef struct { int state, guess, mid; } BlockRead;
// 상대 세터의 버릇에 대비할 때 찍을 곳. 그 버릇이 나올 상황이 아니면 -1
static int counter_lane(Match *m, int def, int att, int setter, float qf) {
    const Coach *c = &T(def)->coach;
    if (c->ctr_pi != setter + 1) return -1;
    if (c->ctr_h == H_GOOD_QUICK) return qstep(qf) == 3 ? 1 : -1;
    int who = -1;
    if (c->ctr_h == H_HOT_HAND) who = m->last_kill[att];
    else if (c->ctr_h == H_CLUTCH_ACE && pressure(m) >= 1.0f) {
        for (int pos = 1; pos <= 6; pos++) { int pi = m->court[att][pos]; if (pi != setter && P(att, pi)->pos != POS_L && (who < 0 || P(att, pi)->a[A_SPIKE] > P(att, who)->a[A_SPIKE])) who = pi; }
    }
    if (who < 0 || !on_court(m, att, who)) return -1;
    int fp = P(att, who)->pos;
    return fp == POS_OH ? 0 : fp == POS_OP ? 2 : 1;
}
static BlockRead read_toss(Match *m, int def, int att, int hitter, int hkind, int play, int setter, float set_r, int set_habit, float qf) {
    Coach *dc = &T(def)->coach;
    BlockRead br = {BS_NORMAL, -1, m->court[def][3]};
    for (int pos = 2; pos <= 4; pos++) if (P(def, m->court[def][pos])->pos == POS_MB) br.mid = m->court[def][pos];
    if (hkind == AK_DUMP || P(att, setter)->pos != POS_S) return br;
    Player *b = P(def, br.mid);
    int lane = lane_of(hkind);
    float w[3];
    for (int l = 0; l < 3; l++) w[l] = powf(maxf(m->seen[att][l], 0.02f), 1.35f);
    if (qf < 0.4f) w[1] *= 0.15f;                                              // 흔들린 리시브에서 속공은 없다
    float sum = w[0] + w[1] + w[2];
    if (dc->block_commit) w[1] += sum * 0.55f;                                 // 커밋: 속공에 걸고 먼저 뜬다
    if (has_habit(b, H_QUICK_JUMPER)) w[1] += sum * 0.45f;
    int fo = ord(m, def, O_FOCUS) ? m->orders[def][O_FOCUS].pi : dc->focus;
    if (fo >= 0 && on_court(m, att, fo)) {                                     // 노리는 선수 쪽에 건다. 다른 데로 오면 비는 것이 대가다
        int fp = P(att, fo)->pos, fl = fp == POS_OH ? 0 : (fp == POS_OP ? 2 : 1);
        w[fl] += sum * (ord(m, def, O_FOCUS) ? 1.1f : dc->focus_manual ? 0.7f : 0.25f);
    }
    if (set_habit >= 0 && known(m, def, setter, set_habit)) w[lane] += sum * 0.5f;
    int cl = counter_lane(m, def, att, setter, qf);
    if (cl >= 0) w[cl] += sum * CTR_BET;                                          // 대비: 그 상황이면 버릇이 나오든 안 나오든 그쪽에 건다
    br.guess = wpick(w, 3);
    if (br.guess == lane) { br.state = BS_READ; return br; }
    float see = 0.50f + (player_rating(b, A_READ, 0) - 65.0f) * 0.012f;        // 늦게라도 알아채는 눈
    see -= (set_r - 70.0f) * 0.006f + maxf(0, qf - 0.45f) * 0.55f;             // 좋은 리시브에서 좋은 세터는 끝까지 숨긴다
    if (hkind == AK_QUICK) see -= 0.20f;
    else if (play == PL_FAST_OPEN || play == PL_FAST_RIGHT || play == PL_TIME) see -= 0.14f;
    else if (play == PL_OPEN || play == PL_RIGHT) see += 0.10f;
    if (qf < 0.4f) see += 0.30f;
    if (dc->block_commit) see -= 0.05f;
    if (ord(m, att, O_FAKE)) see -= 0.16f;
    if (P(att, setter)->traits & TR_FAST_SET) see -= 0.06f;
    if (cl >= 0 && br.guess == cl) see += CTR_SEE;                             // 대비로 건 쪽이 아니면 곧 알아챈다 (버릇이 나올 낌새만 보고 있었다)
    if (randf() > clampf(see, 0.06f, 0.94f)) br.state = BS_BEAT;
    return br;
}
static void see_toss(Match *m, int att, int hkind) {                           // 방금 토스가 상대 머릿속에 남는다
    if (hkind == AK_DUMP) return;
    for (int l = 0; l < 3; l++) m->seen[att][l] = m->seen[att][l] * 0.86f + (l == lane_of(hkind) ? 0.14f : 0);
}

static int pick_blockers(Match *m, int def, int att, int hitter, float az, int hkind, float sq, int setter, int set_habit, const BlockRead *br, int out[3]) {
    int fooled = br->state == BS_BEAT ? br->mid : -1;
    Coach *coach = &T(def)->coach;
    bool focused = hitter == coach->focus;
    if ((set_habit == H_CLUTCH_ACE || set_habit == H_HOT_HAND) && known(m, def, setter, set_habit)) focused = true;
    if (ord(m, def, O_FOCUS) && m->orders[def][O_FOCUS].pi == hitter) focused = true;
    if (set_habit >= 0 && countering(m, def, setter, set_habit)) focused = true;
    int n = 1;
    float p2 = (1.0f - sq) * 0.9f + (hkind == AK_QUICK ? 0.0f : 0.35f);
    if (hkind != AK_QUICK) p2 += coach->block_commit ? -0.1f : 0.12f;
    if (P(att, setter)->traits & TR_FAST_SET) p2 -= 0.12f;
    if (focused) p2 += 0.2f;
    if (br->state == BS_READ) p2 += 0.32f;
    if (br->state == BS_BEAT) p2 -= 0.35f;
    if (ord(m, att, O_TEMPO)) p2 -= 0.25f;
    if (randf() < p2) {
        n++;
        if (randf() < (1.0f - sq) * 0.5f + (focused ? 0.15f : 0.0f) + (br->state == BS_READ ? 0.10f : 0.0f)) n++;
    }
    int lp[3];
    float ld[3];
    for (int i = 0; i < 3; i++) {
        int pi = m->court[def][i + 2];
        int l = front_lane(m, def, pi);
        float zf = l == 0 ? 1.0f : (l == 2 ? 8.0f : 4.5f);
        lp[i] = pi;
        ld[i] = absf(match_world(def, 0.4f, zf, 0).z - az);
    }
    for (int i = 0; i < 3; i++)     // 레인 거리 순 정렬
        for (int j = i + 1; j < 3; j++)
            if (ld[j] < ld[i]) { float t = ld[i]; ld[i] = ld[j]; ld[j] = t; int u = lp[i]; lp[i] = lp[j]; lp[j] = u; }
    if (fooled >= 0 && in_list(lp, n, fooled)) {   // 미끼에 뜬 블로커는 빠진다. 혼자 막을 차례였으면 옆 블로커가 급히 붙는다
        int k = 0, was = n;
        for (int i = 0; i < 3 && k < maxi(1, was - 1); i++) if (lp[i] != fooled) out[k++] = lp[i];
        return k;
    }
    for (int i = 0; i < n; i++) out[i] = lp[i];
    return n;
}

typedef struct { int shot, dir, habit; } ShotPick;   // dir: 0 없음 1 크로스 2 직선

// 공격 지시: 작전타임 카드가 있으면 그 동안은 카드가 작전판보다 앞선다
static int plan_course(Match *m, int t) { return ord(m, t, O_DEEP) ? CRS_DEEP : T(t)->coach.course % CRS_COUNT; }
static int plan_tips(Match *m, int t) { return ord(m, t, O_NOTIP) ? TIP_BAN : T(t)->coach.tips % TIP_COUNT; }
static int plan_versus(Match *m, int t) { return ord(m, t, O_TOOL) ? BVS_TOOL : T(t)->coach.versus % BVS_COUNT; }
static int plan_aim(Match *m, int t) { return ord(m, t, O_AIM) ? m->orders[t][O_AIM].pi : (int)T(t)->coach.aim - 1; }

static ShotPick pick_shot(Match *m, int att, const Player *hp, uint16_t hb, int nb, float sq, int hkind, int ex) {
    ShotPick r = {SH_POWER, 0, -1};
    const int course = plan_course(m, att), tips = plan_tips(m, att), versus = plan_versus(m, att), rough = T(att)->coach.rough % ROUGH_COUNT;
    if (hkind == AK_DUMP) { r.shot = randf() < 0.5f ? SH_TIP : SH_PUSH; return r; }   // 세터 투: 페인트 또는 밀어넣기
    if ((hb >> H_CLUTCH_CROSS & 1) && pressure(m) >= 1.0f && randf() < 0.9f) { r.dir = 1; r.habit = H_CLUTCH_CROSS; return r; }
    if ((hb >> H_FIRST_LINE & 1) && ex == 0 && hkind != AK_QUICK && randf() < 0.75f) { r.dir = 2; r.habit = H_FIRST_LINE; return r; }
    if ((hb >> H_DOUBLE_TIP & 1) && nb >= 2 && randf() < (tips == TIP_BAN ? 0.12f : 0.5f)) { r.shot = SH_TIP; r.habit = H_DOUBLE_TIP; return r; }
    if ((hb >> H_TIRED_ROLL & 1) && hp->energy < 55 && randf() < (tips == TIP_BAN ? 0.15f : 0.6f)) { r.shot = SH_ROLL; r.habit = H_TIRED_ROLL; return r; }
    float smart = hp->a[A_IQ] / 100.0f;
    float w[4] = {
        hp->tend[0] * (1.0f + sq * 0.3f),
        hp->tend[1] * (1.0f + (1.0f - sq) * 1.2f),
        hp->tend[2] * (1.0f + (nb - 1) * 0.6f * smart),
        hp->tend[3] * (nb < 2 ? 0.3f : 1.0f + smart),
    };
    // 밀어넣기: 토스가 네트에 붙거나 블로커가 둘 이상일 때 손바닥으로 빈 곳에
    float wp[5] = {w[0], w[1], w[2], w[3],
                   0.03f + (nb >= 2 ? 0.05f : 0.0f) + (sq < 0.5f ? 0.07f : 0.0f) + (hp->a[A_TECHNIQUE] - 70) * 0.002f};
    if (wp[4] < 0.01f) wp[4] = 0.01f;
    const int form = T(1 - att)->coach.defense % DEF_COUNT;
    // 맡기면 선수가 수비를 보고 고른다 (규격 E9): 블록 뒤가 비면 더 떨구고, 앞을 지키면 덜 떨군다. 영리한 선수일수록 뚜렷하다. 가중치만 바꾸므로 난수 횟수는 같다
    if (tips != TIP_BAN) { wp[SH_TIP] *= 1.0f + SEE_TIP[form] * smart; wp[SH_ROLL] *= 1.0f + SEE_ROLL[form] * smart; }
    if (tips == TIP_BAN) { wp[SH_ROLL] *= 0.05f; wp[SH_TIP] *= 0.05f; wp[SH_PUSH] *= BAN_PUSH; }
    else if (tips == TIP_MORE) { wp[SH_ROLL] = (wp[SH_ROLL] * 1.9f + 0.04f) * TIP_MORE_K; wp[SH_TIP] = (wp[SH_TIP] * 2.1f + 0.05f) * TIP_MORE_K; }
    if (versus == BVS_TOOL && hkind != AK_QUICK) wp[SH_TOOL] = wp[SH_TOOL] * 2.2f + (nb >= 2 ? 0.10f : 0.03f);
    else if (versus == BVS_THROUGH) { wp[SH_TOOL] *= 0.15f; wp[SH_PUSH] *= 0.4f; }
    if (sq < 0.45f && rough == ROUGH_SAFE) { wp[SH_POWER] *= 0.35f; wp[SH_TOOL] *= 0.5f; wp[SH_ROLL] = wp[SH_ROLL] * 1.6f + 0.20f; }      // 세트가 나쁘면 무리하지 않고 넘긴다
    else if (sq < 0.45f && rough == ROUGH_HARD) { wp[SH_ROLL] *= 0.3f; wp[SH_TIP] *= 0.3f; wp[SH_PUSH] *= 0.4f; }
    r.shot = wpick(wp, 5);
    if (r.shot == SH_POWER && hkind != AK_QUICK) r.dir = randf() < (course == CRS_CROSS ? 0.70f + hp->cross * 0.25f : course == CRS_LINE ? hp->cross * 0.32f : hp->cross + SEE_CROSS[form] * smart) ? 1 : 2;
    return r;
}

// ── 후위 수비와 공격수의 수 싸움: 수비는 그 선수가 요즘 때린 코스를 보고 기울고, 눈이 좋은 공격수는 그걸 보고 바꿔 친다
static int shot_class(int shot, int dir) { return shot == SH_POWER ? (dir == 1 ? LEAN_CROSS : dir == 2 ? LEAN_LINE : LEAN_NONE) : (shot == SH_TOOL ? LEAN_NONE : LEAN_FRONT); }
static const uint8_t HABIT_LEAN[H_COUNT] = {[H_CLUTCH_CROSS] = LEAN_CROSS, [H_FIRST_LINE] = LEAN_LINE, [H_DOUBLE_TIP] = LEAN_FRONT, [H_TIRED_ROLL] = LEAN_FRONT};
// 그 버릇의 공을 우리 수비 대형이 이미 막고 있나 (규격 E9): 그런 버릇에 대비하는 것은 값이 적다
static bool form_covers(const Match *m, int def, int h) {
    const int form = m->teams[def].coach.defense % DEF_COUNT;
    const float v = h == H_DOUBLE_TIP ? F_TIP[form] : h == H_TIRED_ROLL ? F_DROP[form] : 0;
    return v <= -CTR_COVER_MIN;
}
// 대비한 버릇이 나올 만한 상황인가
static bool counter_live(Match *m, int def, int hitter, int nb, int ex) {
    const int h = T(def)->coach.ctr_h;
    return (h == H_CLUTCH_CROSS && pressure(m) >= 1.0f) || (h == H_FIRST_LINE && ex == 0) || (h == H_DOUBLE_TIP && nb >= 2) || (h == H_TIRED_ROLL && P(1 - def, hitter)->energy < 55);
}
static int pick_lean(Match *m, int def, int att, int hitter, int hkind, int nb, int ex, const ShotPick *sh) {
    if (hkind == AK_QUICK || hkind == AK_DUMP) return LEAN_NONE;                // 눈앞에서 터지는 속공은 찍을 틈이 없다
    const Coach *dc = &T(def)->coach;
    if (dc->ctr_pi == hitter + 1 && HABIT_LEAN[dc->ctr_h]) {                     // 버릇에 대비하라는 지시: 그 상황이면 무조건 건다. 다르게 오면 뚫린다
        int h = dc->ctr_h;
        if (counter_live(m, def, hitter, nb, ex)) return HABIT_LEAN[h];
    }
    if (sh->habit >= 0 && known(m, def, hitter, sh->habit) && randf() < 0.45f) return HABIT_LEAN[sh->habit];
    if (dc->read_course && sh->habit < 0 && randf() < READ_COURSE_EYE) { int c = shot_class(sh->shot, sh->dir); if (c) return c; }      // 블로커가 남긴 길목에 미리 선다
    if (randf() < (ord(m, def, O_DIG_UP) ? 0.62f : dc->read_course ? 0.05f : 0.38f)) return LEAN_NONE;     // 끝까지 보고 움직인다. 길목에 미리 서는 팀은 거의 늘 찍는다: 속임 동작을 잘 쓰는 공격수에게 그만큼 걸린다
    float w[3];
    for (int k = 0; k < 3; k++) w[k] = powf(maxf(m->shot_seen[att][hitter][k], 0.02f), 1.25f);
    return LEAN_CROSS + wpick(w, 3);
}
static bool try_feint(Match *m, int att, int hitter, int lean, bool beat, float sq, ShotPick *sh) {
    if (sh->habit >= 0 || !lean || shot_class(sh->shot, sh->dir) != lean) return false;   // 버릇대로 치는 순간에는 못 바꾼다
    const Player *hp = P(att, hitter);
    float look = 0.24f + (hp->a[A_TECHNIQUE] - 70) * 0.012f + (hp->a[A_IQ] - 70) * 0.007f + (sq - 0.6f) * 0.3f + (beat ? 0.12f : 0) + (ord(m, att, O_FAKE) ? 0.18f : 0);
    if (randf() > clampf(look, 0.03f, 0.8f)) return false;
    if (lean == LEAN_FRONT) { sh->shot = SH_POWER; sh->dir = randf() < hp->cross ? 1 : 2; }
    else if (randf() < 0.45f) { sh->shot = SH_TIP; sh->dir = 0; }
    else { sh->shot = SH_POWER; sh->dir = lean == LEAN_CROSS ? 2 : 1; }
    return true;
}

// drop: 블록 뒤로 떨구는 연타 ("앞으로 떨군다" 지시, 또는 맡겼을 때 블록 뒤가 빈 것을 본 선수). 어느 가지든 난수를 두 번 부른다
static V3 attack_target(int def, V3 contact, int shot, int dir, int hkind, bool deep, bool drop) {
    float sx = (def ^ match_swap) == 0 ? -1.0f : 1.0f, z = contact.z;
    if (deep && (shot == SH_POWER || shot == SH_ROLL)) {      // 길게: 엔드라인 앞 1.6m 안. 속공은 각이 가팔라 그만큼은 못 보낸다
        float x = hkind == AK_QUICK ? randf_range(4.5f, 7.6f) : randf_range(7.2f, 8.8f);
        return v3(sx * x, 0, clampf((dir == 1 ? 9.0f - z : z) + randf_range(-1.8f, 1.8f), 0.4f, 8.6f));
    }
    if (shot == SH_TIP) return v3(sx * randf_range(0.8f, 2.6f), 0, clampf(z + randf_range(-1.5f, 1.5f), 0.4f, 8.6f));
    if (shot == SH_ROLL && drop) return v3(sx * randf_range(DROP_NEAR, DROP_FAR), 0, clampf(z + randf_range(-2.6f, 2.6f), 0.6f, 8.4f));      // 블록 뒤와 깊게 선 수비 사이
    if (shot == SH_ROLL) return v3(sx * randf_range(5.0f, 8.7f), 0, randf_range(0.4f, 8.6f));
    if (shot == SH_PUSH) return v3(sx * randf_range(1.5f, 5.0f), 0, clampf(9.0f - z + randf_range(-2.0f, 2.0f), 0.4f, 8.6f));
    if (hkind == AK_QUICK) return v3(sx * randf_range(0.8f, 4.0f), 0, clampf(z + randf_range(-2.5f, 2.5f), 0.3f, 8.7f));
    if (dir == 2) return v3(sx * randf_range(4.0f, 8.7f), 0, clampf(z + randf_range(-0.9f, 0.9f), 0.3f, 8.7f));
    return v3(sx * randf_range(2.5f, 7.8f), 0, clampf(9.0f - z + randf_range(-1.5f, 1.5f), 0.3f, 8.7f));
}

static bool in_list(const int *l, int n, int v) {
    for (int i = 0; i < n; i++) if (l[i] == v) return true;
    return false;
}

static int pick_digger(Match *m, int def, const int *blk, int nb, bool tip) {
    int opi[6];
    float w[6];
    int n = 0;
    for (int cp = 1; cp <= 6; cp++) {
        int pi = m->court[def][cp];
        if (in_list(blk, nb, pi)) continue;
        int role = P(def, pi)->pos;
        float x;
        int up = up_slot(m, def);   // 블록 뒤로 올라오는 후위 자리 (페리미터는 없음)
        int pos = match_def_slot(m, def, pi);   // 아래는 수비 때 실제로 서는 자리 번호로 판단 (화면과 같은 기준)
        if (tip) {   // 페인트: 블록 뒤 담당이 있으면 그 선수가 거의 다 받는다
            x = (pos >= 2 && pos <= 4) ? (up ? 1.0f : 2.0f) : 0.8f;
            if (pos == up) x = 3.2f;
            if (role == POS_S && pos != up) x = minf(x, 1.5f);
        } else {     // 강타: 깊게 선 후위가 받는다. 블록 뒤로 올라온 선수는 거의 못 받는다
            x = (pos == 1 || pos >= 5) ? 1.5f : 0.6f;
            if (pos == up) x = 0.5f;
            else if (up && (pos == 1 || pos >= 5)) x = 1.8f;
            if (role == POS_L && pos != up) x = 3.0f; else if (role == POS_S) x *= 0.4f;
        }
        opi[n] = pi; w[n++] = x;
    }
    if (n == 0) return m->court[def][6];
    return opi[wpick(w, n)];
}

static int nearest(Match *m, int team, V3 p, const int *ex, int nex) {
    int best = -1;
    float bd = 1e9f;
    for (int pos = 1; pos <= 6; pos++) {
        int pi = m->court[team][pos];
        if (in_list(ex, nex, pi)) continue;
        float d = dist3(stand3(m, team, pi), p);
        if (d < bd) { bd = d; best = pi; }
    }
    return best;
}

static float avg_dig(Match *m, int team) {
    static const int back[3] = {1, 5, 6};
    float s = 0;
    for (int i = 0; i < 3; i++) s += player_rating(P(team, m->court[team][back[i]]), A_DIG, 0) + T(team)->staff[A_DIG];
    return s / 3.0f;
}

// ─────────────────────────────── 랠리

static void rally_loop(Match *m, int team, int toucher, float qf, int first_kind);

// 공이 오는 자리와 그 선수가 지키던 자리를 견주어 받는 동작을 정한다
static uint8_t receive_motion(int team, V2 home, V3 ball, bool dig, uint8_t *face) {
    V3 hw = match_world(team, home.x, home.y, 0), net = match_world(team, 0, home.y, 0);
    float fx = (ball.x - hw.x) * (net.x > hw.x ? 1.0f : -1.0f), fz = ball.z - hw.z, d = sqrtf(fx * fx + fz * fz);   // fx: 네트 쪽 +
    *face = 0;
    if (dig && d > 1.2f) {
        if (fx < -1.3f && absf(fz) < -fx * 1.2f) { *face = 4; return MV_RUNBACK; }   // 등 뒤로 넘어가는 공: 달려가 뒤로 살린다
        bool fwd = fx >= 0;
        *face = absf(fz) < absf(fx) * 0.4f ? (fwd ? 0 : 4) : fz > 0 ? (fwd ? 1 : 3) : (fwd ? 7 : 5);
        return MV_DIVE;
    }
    if (dig && ball.y > 1.4f) return MV_OVERHAND;
    return ball.y < 0.6f ? MV_RCV_LOW : ball.y > 1.1f ? MV_RCV_HIGH : MV_RCV_MID;
}

// i 번째 비트(공격)가 시작될 때 선수가 선 자리: 앞 비트(토스)의 도착점이 공격 위치다
static V2 stand_at(const Match *m, const Rally *r, int i, int team, int pi) {
    if (i > 0 && r->beats[i].kind == BK_TOUCH) i--;
    if (i < 1 || r->beats[i - 1].kind != BK_SET) return match_stand(m, team, pi, ST_WAIT, 0);
    V3 o = match_world(team, 0, 0, 0), w = match_world(team, 0, 1, 0);
    return match_stand(m, team, pi, ST_DEFEND, (r->beats[i - 1].to.z - o.z) * (w.z - o.z));
}

// 토스가 떠 있는 시간 (초): 빠른 오픈·빠른 라이트 / 시간차. 받은 선수가 올 때까지 가장 높이 띄운 토스(TOSS_HIGH)와 일어서는 시간은 engine.h 에 있다
#define TOSS_FAST 0.72f
#define TOSS_TIME 0.70f
// 낮게 받는 리시브: 선 자리보다 앞에 떨어지거나 옆으로 벗어난 공 (deep: 공이 선 자리보다 뒤로 간 만큼, wide: 옆으로 벗어난 만큼)
#define PASS_LOW(deep, wide) ((deep) < -0.6f || (wide) > 1.3f)
// 방금 공을 받은 선수(pi)가 곧 hit 에서 때리려면 토스가 얼마나 떠 있어야 하나 (초). fb: 그 선수가 받아 세터에게 보낸 비트 (바로 앞 비트가 받은 공).
// 받은 자세에서 일어서고(RISE_*: 리시브 낮게 0.40초·그 밖 0.22초, 디그 몸을 날리면 0.70초·낮게 0.50초·그 밖 0.24초) 발을 떼어 속력이 붙는 데 0.41초,
// 그 뒤 초속 8.2m 로 뛴다고 어림한다. 받은 공이 세터에게 가는 동안 이미 뛰고 있다. 화면이 못 닿는 공격 지점을 선수 쪽으로 당기는
// 기준(view.c start_beat)을 간단히 옮긴 것이다: 이보다 짧은 토스를 주면 공격선 뒤에서 끌려가며 뜬다 (규격 E8·N7)
static float toss_need(Match *m, int team, int pi, const Beat *fb, V3 hit) {
    const Beat *in = fb - 1;
    float rise, dx = hit.x - in->to.x, dz = hit.z - in->to.z;
    if (fb->kind == BK_PASS) {
        V2 h = in->kind == BK_FREE ? home_of(m, team, pi) : rcv_spot(m, team, pi);
        V3 hw = match_world(team, h.x, h.y, 0), net = match_world(team, 0, h.y, 0);
        rise = PASS_LOW((hw.x - in->to.x) * (net.x > hw.x ? 1.0f : -1.0f), absf(in->to.z - hw.z)) ? RISE_PASS_LOW : RISE_PASS;
    } else {
        uint8_t face;
        int mv = in->kind == BK_BLOCK ? MV_RCV_LOW : receive_motion(team, stand_at(m, m->cur, (int)(in - m->cur->beats), team, pi), in->to, true, &face);
        rise = mv == MV_DIVE || mv == MV_RUNBACK ? RISE_DIG_DIVE : mv == MV_RCV_LOW ? RISE_DIG_LOW : RISE_DIG;
    }
    return (sqrtf(dx * dx + dz * dz) / TOSS_RUN_SPEED + TOSS_RUN_START + rise - fb->dur) / TOSS_RUN_SHARE;      // 토스 시간의 1할은 동료를 비켜 도는 여유
}

static void rally_motions(Match *m, Rally *r) {
    for (int i = 0; i < r->nbeats; i++) {
        task_breath();
        Beat *b = &r->beats[i];
        Beat *in = i > 0 ? &r->beats[i - 1] : NULL;
        if (b->kind == BK_ATTACK)
            b->mv = b->akind == AK_DUMP ? MV_DUMP : b->shot == SH_TIP ? MV_TIP : b->shot == SH_ROLL ? MV_ROLL : b->shot == SH_PUSH ? MV_PUSH
                  : b->akind == AK_PIPE || b->akind == AK_BACK ? MV_BACKATK : b->akind == AK_QUICK ? MV_QUICK : MV_SPIKE;
        else if (b->kind == BK_FREE) b->mv = MV_OVERHAND;
        else if (b->kind == BK_PASS && in) {
            // 리시브 높이: 앞에 떨어지는 공·옆으로 벗어난 공은 낮게, 몸 쪽으로 길게 온 공은 높게 받는다
            V2 h = in->kind == BK_FREE ? home_of(m, b->team, b->pi) : rcv_spot(m, b->team, b->pi);
            V3 hw = match_world(b->team, h.x, h.y, 0), net = match_world(b->team, 0, h.y, 0);
            float deep = (hw.x - in->to.x) * (net.x > hw.x ? 1.0f : -1.0f), wide = absf(in->to.z - hw.z);
            in->to.y = PASS_LOW(deep, wide) ? 0.45f : deep > 0.45f ? 1.25f : 0.8f;
            b->mv = receive_motion(b->team, h, in->to, false, &b->face);
        } else if (b->kind == BK_DIG && in) {
            V2 h = stand_at(m, r, i - 1, b->team, b->pi);
            if (in->kind == BK_BLOCK) { b->mv = MV_RCV_LOW; }   // 블로킹에 맞고 떨어지는 공 커버
            else b->mv = receive_motion(b->team, h, in->to, true, &b->face);
        }
        for (int k = 0; k < b->nmoves; k++) {   // 못 받는 공에 몸을 날린다
            Move *v = &b->moves[k];
            V2 h = b->kind == BK_SERVE ? rcv_spot(m, v->team, v->pi) : stand_at(m, r, i, v->team, v->pi);
            receive_motion(v->team, h, v->to, true, &v->face);
            v->mv = MV_DIVE;
        }
    }
}

static void sim_rally(Match *m, Rally *r);
void match_sim_rally(Match *m, Rally *r) { sim_rally(m, r); rally_motions(m, r); }
static void sim_rally(Match *m, Rally *r) {
    memset(r, 0, sizeof(*r));
    g_att_y = 4.5f; g_state = ST_DEFEND; g_lean = 0; g_move_t = 1.0f;      // 앞 랠리에서 쓰던 값을 물려받지 않는다: 랠리는 경기 상태와 난수로만 정해진다
    m->cur = r;
    m->rally_no++;
    m->hl_beat = -1;
    m->hl_best = 0;
    m->avoid = -1;
    match_court_of(m, 0, m->court[0]);
    match_court_of(m, 1, m->court[1]);
    memcpy(r->lineup, m->court, sizeof(r->lineup));
    int s = m->serving, rv = 1 - s;
    int server = m->court[s][1];
    Player *sp = P(s, server);
    Coach *coach = &T(s)->coach;
    char buf[TXT_LEN];

    // 서브 종류 (습관: 범실 뒤엔 넣는 서브)
    int style = sp->serve_style;
    const uint16_t shb = habits_now(m, s, server);
    bool safe = sp->last_serve == 1 && (shb >> H_SAFE_AFTER_ERR & 1);
    if (safe) { style = SV_FLOAT; trigger(m, s, server, H_SAFE_AFTER_ERR); }
#ifdef M3D   // 언더 서브 그림은 3D 모델 동작 시험판에만 있다
    if (style == SV_FLOAT && (safe || ord(m, s, O_SERVE_SAFE) || sp->a[A_SERVE_POWER] < 52)) style = SV_UNDER;
#endif
    const ServeStyle *sty = &SERVE_STYLE[style];

    // 목표: 습관 > 작전판 > 감독 목적타 > 서버 본인의 구역 선호
    int receiver = -1, zone = -1, tied = -1;      // tied: 서브로 묶으려는 상대 에이스
    bool same = sp->last_serve == 2 && (shb >> H_SAME_TARGET & 1) && sp->last_target >= 0 && on_court(m, rv, sp->last_target);
    if (same) { receiver = sp->last_target; zone = Z_AIM; trigger(m, s, server, H_SAME_TARGET); }
    else if (m->plan_pi[s] >= 0 && on_court(m, rv, m->plan_pi[s]) && randf() < serve_acc(m, s, server) + 0.2f) {
        receiver = m->plan_pi[s]; zone = Z_AIM;
    } else if (m->plan_zone[s] >= 0 && randf() < serve_acc(m, s, server) + 0.25f) {
        zone = m->plan_zone[s]; receiver = receiver_for_zone(m, rv, zone);
    } else if (coach->serve_ace && !match_is_human(m, s) && randf() < serve_acc(m, s, server) * SERVE_ACE_BET) {
        receiver = tied = ace_receiver(m, rv, s, server); zone = Z_AIM;
    } else if (m->plan_pi[s] < 0 && m->plan_zone[s] < 0 && coach->serve_weak && randf() < serve_acc(m, s, server)) {
        receiver = pick_receiver(m, rv, s, server); zone = Z_AIM;
    } else {
        zone = wpick(sp->zones, Z_COUNT);
        receiver = receiver_for_zone(m, rv, zone);
    }
    if (ord(m, s, O_SERVE_TARGET) && !same && on_court(m, rv, m->orders[s][O_SERVE_TARGET].pi)) {
        receiver = m->orders[s][O_SERVE_TARGET].pi; zone = Z_AIM;
    }
    V2 hz = rcv_spot(m, rv, receiver), spot;
    if (zone == Z_AIM) spot = v2(clampf(hz.x + randf_range(-0.8f, 1.0f), 3.0f, 8.6f), clampf(hz.y + randf_range(-1, 1), 0.5f, 8.5f));
    else if (zone == Z_SHORT) spot = v2(randf_range(2.6f, 4.0f), clampf(hz.y + randf_range(-1, 1), 1.0f, 8.0f));
    else if (zone == Z_SEAM) {
        int other = seam_partner(m, rv, receiver);
        V2 oz = other >= 0 ? rcv_spot(m, rv, other) : hz;
        spot = v2((hz.x + oz.x) * 0.5f + randf_range(-0.4f, 0.4f), (hz.y + oz.y) * 0.5f + randf_range(-0.4f, 0.4f));
    } else spot = v2(SERVE_ZONE[zone].x + randf_range(-0.6f, 0.5f), SERVE_ZONE[zone].y + randf_range(-0.8f, 0.8f));

    {   // 실제로 떨어질 곳에 가장 가까운 선수가 받는다 (세터 빼고). 리시브에서 빠진 공격수는 눈에 띄게 더 가까울 때만 — 짧은 서브가 발 앞에 떨어질 때
        float bd = 1e9f;
        const int *c = m->court[rv];
        for (int pos = 1; pos <= 6; pos++) {
            if (P(rv, c[pos])->pos == POS_S) continue;
            float d = dist2(rcv_spot(m, rv, c[pos]), spot) + (is_receiver(m, rv, c[pos], c) ? 0.0f : 0.6f);
            if (d < bd) { bd = d; receiver = c[pos]; }
        }
    }
    if (zone == Z_SEAM) {      // 사이로 온 공: 사이가 좁을수록(받는 사람이 많을수록) 둘 가운데 잘 받는 선수가 나서서 받는다 (규격 E12. 난수를 새로 뽑지 않는다)
        const int other = seam_partner(m, rv, receiver);
        if (other >= 0 && P(rv, other)->a[A_RECEIVE] > P(rv, receiver)->a[A_RECEIVE]
            && (unsigned)(m->rally_no * 37 + server * 11) % 100u < (1.0f - SEAM_GAP[T(rv)->coach.receive % RCV_COUNT]) * SEAM_CALL * 100.0f) receiver = other;
    }
    Player *rp = P(rv, receiver);

    float serve_z = randf_range(1.2f, 7.8f);
    float start_d = sp->serve_spot + (style == SV_SPIKE ? 2.2f : (style == SV_JFLOAT ? 1.2f : 0.0f));
    V3 contact = match_world(s, sp->serve_spot, serve_z, sty->h + (sp->height - 180.0f) * 0.01f);
    r->server = server; r->serving = s; r->serve_style = style; r->routine = sp->routine;
    r->serve_pos = match_world(s, start_d, serve_z, 0);
    r->serve_contact = contact;

    // 위력 vs 리시브
    float sv_pow = R(m, s, server, A_SERVE_POWER), sv_ctl = R(m, s, server, A_SERVE_CTRL) - (holds(m, s, server) ? 5.0f : 0), sv_flt = R(m, s, server, A_FLOAT_MOVE);
    float S = style == SV_SPIKE ? sv_pow * 0.75f + sv_ctl * 0.25f
            : style == SV_JFLOAT ? sv_pow * 0.3f + sv_ctl * 0.35f + sv_flt * 0.35f
            : sv_pow * 0.15f + sv_ctl * 0.45f + sv_flt * 0.4f - (style == SV_UNDER ? 12.0f : 5.0f);
    float risk = coach->serve_risk + ((sp->traits & TR_POWER_SERVE) ? 0.15f : 0.0f);
    risk = clampf(risk - pressure(m) * 0.15f, 0, 1);
    if (safe) risk = 0;
    if (ord(m, s, O_SERVE_HARD)) { risk = minf(1, risk + 0.3f); S += 6; }
    bool targeted = ord(m, s, O_SERVE_TARGET) && m->orders[s][O_SERVE_TARGET].pi == receiver;
    float Rr = R(m, rv, receiver, A_RECEIVE) - (targeted ? 10.0f : 0.0f);
    if (style == SV_SPIKE && has_habit(rp, H_JUMP_SHY)) { Rr -= 10; trigger(m, rv, receiver, H_JUMP_SHY); }
    if ((safe && known(m, rv, server, H_SAFE_AFTER_ERR)) || (same && known(m, rv, server, H_SAME_TARGET))) Rr += 5;
    if ((sp->last_serve == 1 && countering(m, rv, server, H_SAFE_AFTER_ERR)) || (sp->last_serve == 2 && countering(m, rv, server, H_SAME_TARGET))) {
        if (sp->last_serve == 1 ? safe : same) { Rr += 12; ctr_hit(m, rv, NULL); } else { Rr -= 8; ctr_miss(m, rv); }   // 기다린 서브가 아니면 발이 늦다
    }
    // 사이로 서브는 과녁이 좁아 범실이 는다 (받는 인원과 상관없이: 규격 E12)
    float p_err = clampf(sty->err + risk * 0.08f - (sv_ctl - 70) * 0.002f + (zone == Z_SHORT ? 0.03f : zone == Z_SEAM ? SEAM_ERR : 0), 0.02f, 0.22f);
    // 서브 받는 인원 (규격 E10): 적을수록 한 사람이 맡는 넓이가 넓어 에이스를 먹는다. 많으면 좁은 자리만 맡아 약한 리시버도 공을 띄우기는 한다
    // (정확히 올리는 것은 여전히 못 해서 리시브 질은 떨어진다). 대신 받느라 공격 준비가 늦다: rally_loop 의 RCV_READY·RCV_QUICK
    // 사이로 서브의 이득은 받는 사람 사이의 간격(SEAM_GAP)에 비례한다: 셋이 받으면 크고 다섯이 받으면 없다
    int rcvn = T(rv)->coach.receive % RCV_COUNT;
    const float seam = zone == Z_SEAM ? SEAM_GAP[rcvn] : 0;
    float Ra = Rr < RCV_NARROW_R ? Rr + (RCV_NARROW_R - Rr) * RCV_NARROW[rcvn] : Rr;
    float p_ace = clampf(sty->ace + risk * 0.04f + (S - Ra) * 0.003f + RCV_AREA[rcvn] + seam * SEAM_ACE, 0.01f, 0.2f);
    if (ord(m, s, O_SERVE_SAFE)) { p_err *= 0.35f; p_ace *= 0.7f; }
    float wob = style == SV_SPIKE ? 0.0f : (sp->a[A_FLOAT_MOVE] / 100.0f) * (style == SV_FLOAT ? 0.35f : style == SV_UNDER ? 0.08f : 0.28f);
    char stxt[TXT_LEN];
    snprintf(stxt, sizeof(stxt), "%s %s", sp->name, sty->name);
    player_spend(sp, sty->cost, T(s)->staff[A_STAMINA]);
    sp->last_target = receiver;
    float dur = sty->dur + (zone == Z_SHORT ? 0.1f : 0.0f);
    float peak = sty->peak - (zone == Z_SHORT ? 0.4f : 0.0f);
    float roll = randf();

    if (roll < p_err) {
        sp->st_err++;
        player_add_conf(sp, -0.12f);
        sp->last_serve = 1;
        Beat *b;
        if (randf() < (zone == Z_SHORT ? 0.7f : 0.45f)) {
            float nz = clampf(serve_z + randf_range(-1.5f, 1.5f), 0.5f, 8.5f);
            b = beat(m, BK_SERVE, s, server, match_world(s, 0.15f, nz, 1.6f), dur * 0.75f, peak - 0.3f, stxt);
            b->has_from = true; b->from = contact; b->wobble = wob;
            beat(m, BK_LAND, -1, -1, match_world(s, 0.8f, nz, 0), 0.4f, 0, NULL);
        } else {
            float oz = randf_range(0.5f, 8.5f), od = randf_range(9.5f, 11.0f);
            if (randf() < 0.3f) { oz = randf() < 0.5f ? -0.9f : 9.9f; od = randf_range(4.0f, 8.5f); }
            b = beat(m, BK_SERVE, s, server, match_world(rv, od, oz, 0), dur + 0.05f, peak, stxt);
            b->has_from = true; b->from = contact; b->wobble = wob;
        }
        snprintf(buf, sizeof(buf), "%s 서브 범실", sp->name);
        end_rally(m, rv, buf);
        return;
    }

    rp->st_rcv++;
    if (roll < p_err + p_ace) {
        V3 land = match_world(rv, spot.x, spot.y, 0);
        Beat *b = beat(m, BK_SERVE, s, server, land, dur - 0.05f, peak, stxt);
        b->has_from = true; b->from = contact; b->wobble = wob;
        b->moves[b->nmoves++] = (Move){rv, receiver, v3(land.x, 0, land.z)};
        const char *why = "";
        if (zone == Z_SEAM) {
            int other = seam_partner(m, rv, receiver);
            if (other >= 0) b->moves[b->nmoves++] = (Move){rv, other, v3(land.x, 0, land.z)};
            why = " (리시버 사이)";
        }
        sp->st_ace++; sp->st_pts++;
        player_add_conf(sp, 0.15f);
        player_add_conf(rp, -0.15f);
        sp->last_serve = 2;
        float ace_p = 2.6f + (style == SV_SPIKE ? 1.0f : 0.0f) + randf() * 1.2f;
        if (targeted) { snprintf(buf, sizeof(buf), "%s 공략 — 서브 에이스", rp->name); order_hit(m, s, O_SERVE_TARGET, buf); ace_p += 2; }
        else if (ord(m, s, O_SERVE_HARD)) { snprintf(buf, sizeof(buf), "%s 강서브 에이스", sp->name); order_hit(m, s, O_SERVE_HARD, buf); ace_p += 2; }
        mark_hl(m, b, HL_ACE, ace_p);
        snprintf(buf, sizeof(buf), "%s 서브 에이스%s", sp->name, why);
        end_rally(m, s, buf);
        return;
    }

    sp->last_serve = 3;
    Beat *sb = beat(m, BK_SERVE, s, server, match_world(rv, spot.x, spot.y, 0.7f), dur, peak, stxt);
    sb->has_from = true; sb->from = contact; sb->wobble = wob;
    float qf = qualf(Rr * 0.6f - S * 0.35f - risk * 6.0f + randf() * 50.0f - seam * SEAM_Q);
    int q = qstep(qf);
    if (q == 3) rp->st_rcv_good++;
    else if (q == 1 && targeted) { snprintf(buf, sizeof(buf), "%s 리시브를 흔들었다", rp->name); order_hit(m, s, O_SERVE_TARGET, buf); }
    player_spend(rp, 0.6f, T(rv)->staff[A_STAMINA]);
    if ((zone == Z_SHORT && (rp->pos == POS_OH || rp->pos == POS_OP)) || receiver == tied) m->avoid = receiver;   // 짧은 서브나 자기를 노린 서브를 받은 공격수는 준비가 늦다
    rally_loop(m, rv, receiver, qf, BK_PASS);
}

// 수 싸움의 크기 (득점 확률에 더하는 값). native/duel_stats.c 로 맞춘다
#ifndef K_BASE
#define K_BASE 0.255f
#define K_BEAT 0.20f
#define K_READ 0.10f
#define K_DREAD 0.12f
#define K_DWRONG 0.13f
#endif
static void rally_loop(Match *m, int team, int toucher, float qf, int first_kind) {
    int att = team, touch = toucher, quality_;
    float dig_hl = 0;
    char dig_txt[TXT_LEN] = "";
    char buf[TXT_LEN];
    for (int ex = 0; ex < 40; ex++) {
        m->cur->exchanges = ex;
        quality_ = qstep(qf);
        int def = 1 - att;
        Player *tp = P(att, touch);
        int setter = setter_for(m, att, touch);
        Player *spp = P(att, setter);
        float sbon = T(att)->staff[A_STAMINA];

        // 1) 첫 터치 (리시브/디그) → 세터 쪽으로
        V2 st = SET_SPOT;
        {   // 품질이 나쁠수록 네트에서 멀고 옆으로 벗어난다 (평균: 품질 0.9 → 0.1m, 0.5 → 1.1m, 0.15 → 2.6m)
            float miss = 1.0f - qf;
            st.x += 3.4f * powf(miss, 1.6f) * randf_range(0.65f, 1.35f);
            st.y += randf_range(-1, 1) * miss * 1.4f + miss * miss * 1.2f;
        }
        V3 set_pos = match_world(att, st.x, st.y, 2.5f);
        char t1[TXT_LEN] = "";
        if (dig_txt[0]) snprintf(t1, sizeof(t1), "%s", dig_txt);
        else if (first_kind == BK_PASS && quality_ == 1) snprintf(t1, sizeof(t1), "%s 리시브가 흔들립니다", tp->name);
        else if (first_kind == BK_DIG && quality_ >= 2) snprintf(t1, sizeof(t1), "%s 디그!", tp->name);
        dig_txt[0] = 0;
        float qhi = clampf((qf - 0.2f) / 0.3f, 0, 1);   // 나쁜 공은 높고 길게 띄워 올린다
        Beat *fb = beat(m, first_kind, att, touch, set_pos, 1.15f - 0.2f * qhi, 5.6f - 1.0f * qhi, t1);
        if (dig_hl > 0) { mark_hl(m, fb, HL_DIG, dig_hl); dig_hl = 0; }
        player_spend(spp, 0.5f, sbon);

        // 1-b) 찬스볼
        if (qf < 0.3333f && randf() < (0.32f - R(m, att, setter, A_SETTING) * 0.0015f) * minf(1.0f, (0.3333f - qf) / 0.3333f * 1.6f)) {
            int recv = pick_digger(m, def, NULL, 0, false);
            g_state = ST_WAIT;
            V2 dh = match_stand(m, def, recv, ST_WAIT, 0);
            V3 fp = match_world(def, clampf(dh.x + randf_range(-1, 1), 3.5f, 8.0f), clampf(dh.y + randf_range(-1, 1), 0.8f, 8.2f), 0.7f);
            recv = nearest(m, def, fp, NULL, 0);   // 떨어질 곳에 정말 가장 가까운 선수가 받는다
            beat(m, BK_FREE, att, setter, fp, 1.25f, 5.6f, "찬스볼");
            att = def; touch = recv; qf = randf_range(0.75f, 0.95f); first_kind = BK_PASS; m->avoid = -1;
            continue;
        }

        // 2) 토스
        const bool first_atk = ex == 0 && first_kind == BK_PASS;      // 서브를 받고 하는 첫 공격 (찬스볼을 받은 것은 ex 가 1 이상)
        const int rcvn = T(att)->coach.receive % RCV_COUNT;
        HitPick h = pick_hitter(m, att, setter, quality_, first_atk ? touch : -1);
        m->avoid = -1;
        int hitter = h.pi, hkind = h.kind, set_habit = h.habit;
        int play = pick_play(m, att, hkind, quality_, !first_atk ? 1.0f : hitter != touch ? RCV_QUICK[rcvn] : minf(1.0f, RCV_QUICK[rcvn]) * RCV_SELF_FAST);
        V3 spot = ATTACK_SPOT[hkind];
        if (play == PL_B) spot.y = 5.7f;          // B퀵: 세터에서 조금 떨어진 앞
        else if (play == PL_MOVE) spot.y = 1.3f;  // 이동 공격: 세터 뒤로 돌아 라이트 쪽에서
        // 방금 공을 받은 선수에게 올릴 때는 받은 자리에서 공격 자리까지 뛰어올 시간을 준다: 빠른 토스로 못 닿으면 보통 토스로 낮추고,
        // 그래도 모자라면 아래에서 토스를 그만큼 높인다 (구석 깊이 서브를 받은 공격수에게 빠른 오픈을 줘서 네트 4.6m 뒤에서 떴다). 난수는 새로 뽑지 않는다
        const float need = hitter == touch && hkind != AK_DUMP ? toss_need(m, att, touch, fb, match_world(att, spot.x, spot.y, 0)) : 0;
        if (need > TOSS_FAST && (play == PL_FAST_OPEN || play == PL_FAST_RIGHT)) play = play == PL_FAST_OPEN ? PL_OPEN : PL_RIGHT;
        else if (need > TOSS_TIME && play == PL_TIME) play = PL_OPEN;
        Player *hp = P(att, hitter);
        float set_r = R(m, att, setter, A_SETTING) - (holds(m, att, setter) ? 5.0f : 0);
        float sq = clampf((25.0f + qf * 55.0f + set_r * 0.4f + randf() * 20.0f - 50.0f) / 80.0f, 0, 1);
        if (play == PL_FAST_OPEN || play == PL_FAST_RIGHT || play == PL_MOVE) sq = clampf(sq - (100.0f - set_r) * 0.002f, 0, 1);   // 빠른 토스는 세터 실력을 더 탄다
        float noise = 1.0f - sq;
        float a_d = spot.x + randf_range(0, noise * 1.4f);
        float a_z = clampf(spot.y + randf_range(-noise, noise) * 1.2f, 0.4f, 8.6f);
        V3 contact = match_world(att, a_d, a_z, spot.z + (player_attack_reach(hp) - 300.0f) * 0.01f);
        g_att_y = 9.0f - a_z;   // 수비 팀 코트에서 본 공격 옆 위치 (두 팀 코트는 서로 거울)
        int decoy = pick_decoy(m, att, hitter, setter, hkind, qf);
        BlockRead br = read_toss(m, def, att, hitter, hkind, play, setter, set_r, set_habit, qf);
        see_toss(m, att, hkind);
        bool beat_blk = br.state == BS_BEAT;
        int fooled = beat_blk && br.guess == 1 && decoy >= 0 ? br.mid : -1;   // 미끼 속공에 같이 떴다. 나머지는 엉뚱한 쪽으로 뛰었다
        Beat *setb = NULL;
        g_lean = 0;
        g_state = ST_DEFEND; g_move_t = 0;   // 2단 공격은 물러날 틈이 없다
        if (hkind == AK_DUMP) contact = set_pos;
        else {
            float sdur = 0.45f, speak = 3.3f;
            if (hkind == AK_PIPE || hkind == AK_BACK) { sdur = 0.75f; speak = 4.4f; }
            else if (hkind != AK_QUICK) { sdur = 0.95f; speak = 5.2f; }
            if (play == PL_FAST_OPEN || play == PL_FAST_RIGHT) { sdur = TOSS_FAST; speak = 4.0f; }
            else if (play == PL_TIME) { sdur = TOSS_TIME; speak = 4.2f; }
            else if (play == PL_MOVE || play == PL_B) sdur += 0.08f;
            sdur += 0.15f * clampf((0.4f - qf) / 0.3f, 0, 1);   // 흔들린 공에서는 토스가 늦다
            if (need > sdur && sdur < TOSS_HIGH) { sdur = minf(need, TOSS_HIGH); speak = maxf(speak, 2.85f + 2.6f * sdur * sdur); }   // 높은 토스: 받은 선수가 닿을 때까지 떠 있는다. 그래도 모자라면 화면이 공격 지점을 선수 쪽으로 당긴다
            g_move_t = sdur;
            char stxt[TXT_LEN];
            snprintf(stxt, sizeof(stxt), "%s 토스, %s %s", P(att, setter)->name, hp->name, PLAY_NAME[play]);
            Beat *sb2 = beat(m, BK_SET, att, setter, contact, sdur, speak, stxt);
            sb2->akind = hkind;
            sb2->decoy = decoy; sb2->fool = fooled;
            if (beat_blk && fooled < 0) { sb2->late = br.mid; sb2->guess = br.guess; }
            setb = sb2;
            // 토스 종류: 세터 뒤로 보내면 백토스, 빠른 세트플레이면 앞으로 빠른 토스, 나머지는 하이 토스.
            // 리시브가 정확하고 세터가 잘할수록 점프해서 올린다 (난수를 새로 뽑지 않아 경기 결과는 그대로다)
            bool back = hkind == AK_RIGHT || hkind == AK_BACK || play == PL_MOVE;
            bool quick = hkind == AK_QUICK || hkind == AK_PIPE || play == PL_FAST_OPEN || play == PL_TIME;
            float lucky = sq * 997.0f - floorf(sq * 997.0f);
            bool jset = P(att, setter)->pos == POS_S && qf > 0.45f && lucky < (qf - 0.45f) * 1.2f + (set_r - 60.0f) * 0.008f + (quick ? 0.2f : 0.0f);
            sb2->mv = (jset ? MV_JSET_BACK : MV_SET_BACK) + (back ? 0 : quick ? 2 : 1);
            if (P(att, setter)->pos != POS_S) sb2->mv = MV_OVERHAND;   // 세터가 아닌 선수의 2단 연결
        }

        // 3) 블로킹
        bool focus_order = ord(m, def, O_FOCUS) && m->orders[def][O_FOCUS].pi == hitter;
        bool set_counter = set_habit >= 0 && countering(m, def, setter, set_habit);
        { int cl = hkind == AK_DUMP ? -1 : counter_lane(m, def, att, setter, qf); if (cl >= 0) { if (cl == lane_of(hkind)) ctr_hit(m, def, NULL); else ctr_miss(m, def); } }
        bool fed = ord(m, att, O_FEED) && m->orders[att][O_FEED].pi == hitter;
        int blockers[3];
        int nb = pick_blockers(m, def, att, hitter, contact.z, hkind, sq, setter, set_habit, &br, blockers);
        float bsum = 0, rsum = 0, reach = 0, quick_bonus = 0;
        for (int i = 0; i < nb; i++) {
            Player *bp = P(def, blockers[i]);
            bsum += R(m, def, blockers[i], A_BLOCK);
            rsum += player_rating(bp, A_READ, 0);
            reach += player_block_reach(bp);
            player_spend(bp, 2.0f, T(def)->staff[A_STAMINA]);
            if (has_habit(bp, H_QUICK_JUMPER)) {
                if (hkind == AK_QUICK) { quick_bonus += 10; trigger(m, def, blockers[i], H_QUICK_JUMPER); }
                else quick_bonus -= 6;
            }
        }
        float B = bsum / nb + (nb - 1) * 8.0f + (reach / nb - 290.0f) * 0.4f + quick_bonus;
        // 세트플레이로 블로커를 흔든다: 시간차는 먼저 뜬 블로커를 속이고, 빠른 토스·이동 공격은 따라붙기 어렵다
        if (play == PL_TIME) B -= 4;
        else if (play == PL_FAST_OPEN || play == PL_FAST_RIGHT || play == PL_MOVE) B -= 3;
        if (hkind == AK_QUICK) {
            B += (rsum / nb - 65.0f) * 0.2f + (T(def)->coach.block_commit ? 4.0f : -2.0f);
        }

        // 4) 공격
        float A = R(m, att, hitter, A_SPIKE) + sq * 15.0f + (player_attack_reach(hp) - 300.0f) * 0.4f;
        if (holds(m, att, hitter)) A -= 5;                       // 버릇을 참느라 손이 굳는다
        if (hkind == AK_DUMP) A -= 12;
        else if (hkind == AK_PIPE || hkind == AK_BACK) A -= 4;
        if (hp->lefty && (hkind == AK_RIGHT || hkind == AK_BACK)) A += 4;
        // 감독 지시 효과는 확률을 계산하기 전에 (2026-11-26: 확률 계산 뒤에 더해져 득점·범실 확률에 전혀 반영되지 않았다)
        if (fed) A += 12;
        if (first_atk && hkind != AK_DUMP) A += hitter == touch ? minf(0, RCV_READY[rcvn]) : RCV_READY[rcvn];      // 받지 않은 공격수는 일찍 도움닫기를 시작한다. 받은 선수에게는 덤이 없다
        if (focus_order) B += 12;
        if (ord(m, att, O_TEMPO) && (hkind == AK_QUICK || hkind == AK_PIPE)) A += 10;
        float D = avg_dig(m, def);
        float tech = R(m, att, hitter, A_TECHNIQUE);
        ShotPick sh = pick_shot(m, att, hp, habits_now(m, att, hitter), nb, sq, hkind, ex);
        if (sh.habit >= 0) trigger(m, att, hitter, sh.habit);
        int lean = pick_lean(m, def, att, hitter, hkind, nb, ex, &sh);
        bool feint = try_feint(m, att, hitter, lean, beat_blk, sq, &sh);
        const bool deep = plan_course(m, att) == CRS_DEEP && hkind != AK_DUMP && (sh.shot == SH_POWER || sh.shot == SH_ROLL) && sh.habit < 0 && randf() < 0.80f;
        const int form = T(def)->coach.defense % DEF_COUNT;
        // 블록 뒤로 떨구는 연타: "앞으로 떨군다" 지시면 늘, 맡겼으면 블록 뒤가 빈 것을 본 영리한 선수가 (랠리·선수·몇 번째 공격인지로 정한다: 난수를 새로 뽑지 않는다)
        const bool drop = !deep && hkind != AK_DUMP && sh.shot == SH_ROLL
            && ((TIP_MORE_DROP && plan_tips(m, att) == TIP_MORE) || (plan_tips(m, att) == TIP_AUTO && (unsigned)(m->rally_no * 31 + hitter * 17 + ex * 7) % 100u < SEE_DROP[form] * hp->a[A_IQ]));
        int cls = shot_class(sh.shot, sh.dir);
        if (cls && hkind != AK_DUMP) for (int k = 0; k < 3; k++) m->shot_seen[att][hitter][k] = m->shot_seen[att][hitter][k] * 0.80f + (k == cls - 1 ? 0.20f : 0);
        bool read_it = lean && cls == lean, wrong = lean && cls && cls != lean;
        if (setb) setb->lean = lean;
        g_lean = lean;
        const bool atk_counter = read_it && sh.habit >= 0 && countering(m, def, hitter, sh.habit);
        if (lean && T(def)->coach.ctr_pi == hitter + 1 && counter_live(m, def, hitter, nb, ex)) { if (read_it) ctr_hit(m, def, NULL); else ctr_miss(m, def); }
        if (ord(m, def, O_DIG_UP)) D += 12;
        hp->st_att++;
        player_spend(hp, 3.2f * (fed ? 1.7f : 1.0f), sbon);
        char atxt[TXT_LEN];
        if (sh.shot == SH_ROLL && hkind != AK_DUMP) snprintf(atxt, sizeof(atxt), "%s 연타", hp->name);
        else if (sh.shot == SH_TIP && hkind != AK_DUMP) snprintf(atxt, sizeof(atxt), "%s 페인트", hp->name);
        else if (sh.shot == SH_PUSH) snprintf(atxt, sizeof(atxt), "%s 밀어넣기", hp->name);
        else if (sh.shot == SH_POWER && hkind != AK_QUICK && hkind != AK_DUMP)
            snprintf(atxt, sizeof(atxt), "%s %s", hp->name, sh.dir == 1 ? "크로스" : "직선");
        else snprintf(atxt, sizeof(atxt), "%s %s", hp->name, PLAY_NAME[play]);
        if (beat_blk || (feint && wrong)) { char t2[TXT_LEN]; str_put(t2, sizeof(t2), atxt); snprintf(atxt, sizeof(atxt), "%s %s", fooled >= 0 ? "미끼 성공!" : feint && wrong ? "페이크!" : "따돌림!", t2); }
        V3 target = attack_target(def, contact, sh.shot, sh.dir, hkind, deep, drop);
        // 공격 목적타: 받는 게 약한 선수 옆으로 때린다. 몰아 쓰면 옆 선수가 도와준다
        float aim_k = 0;
        {
            int ap = plan_aim(m, att); bool can = ap >= 0 && in_list(m->court[def] + 1, 6, ap) && !in_list(blockers, nb, ap) && hkind != AK_DUMP && sh.shot != SH_TOOL;
            bool aimed = can && randf() < clampf(0.55f + (tech - 70) * 0.01f, 0.35f, 0.85f);
            if (aimed) {
                V3 s = stand3(m, def, ap); float sx = target.x < 0 ? -1.0f : 1.0f;
                target = v3(sx * clampf(absf(s.x) + randf_range(-0.6f, 1.3f), 0.8f, 8.8f), 0, clampf(s.z + (randf() < 0.5f ? -1.0f : 1.0f) * randf_range(0.7f, 1.5f), 0.3f, 8.7f));
                aim_k = clampf((D - R(m, def, ap, A_DIG)) * 0.0065f, -0.05f, 0.16f) - 0.09f * m->aim_seen[att];
            }
            m->aim_seen[att] = m->aim_seen[att] * 0.90f + (aimed ? 0.10f : 0);
        }
        // 공이 떨어질 곳과 가장 가까운 수비수(블로커 제외)의 수비 자리 거리: 빈 곳일수록 득점, 정면이면 디그
        int cov = nearest(m, def, target, blockers, nb);
        float cov_gap = cov >= 0 ? dist3(stand3(m, def, cov), target) : 4.0f;
        // 수비 팀이 방금 공격했다면 커버 대형이 반격 수비에 영향: 커버에 많이 붙었을수록 수비 자리로 늦게 돌아온다
        if (ex >= 1) { static const float BACKTO[COVER_COUNT] = {0.35f, 0.1f, -0.35f}; cov_gap = maxf(0, cov_gap + BACKTO[T(def)->coach.cover % COVER_COUNT]); }

        float p_err, p_stuff, p_touch, p_kill;
        // 능력 차이보다 수 싸움이 크게 가른다: 블로커를 따돌렸나, 수비가 코스를 맞혔나
        const float kb = br.state == BS_BEAT ? K_BEAT : br.state == BS_READ ? -K_READ : 0;
        const bool ctr_lean = lean && T(def)->coach.ctr_pi == hitter + 1 && HABIT_LEAN[T(def)->coach.ctr_h] == lean && counter_live(m, def, hitter, nb, ex);      // 대비 지시로 건 코스
        const float kd = read_it ? -K_DREAD : wrong ? K_DWRONG * (ctr_lean ? CTR_WRONG : 1.0f) : 0;
        if (sh.shot == SH_ROLL) { p_err = 0.04f; p_stuff = 0.03f; p_touch = 0.05f; p_kill = 0.17f + (tech - D) * 0.003f + (nb - 1) * 0.03f + kd * 1.25f; }
        else if (sh.shot == SH_TIP) { p_err = 0.03f; p_stuff = 0.02f; p_touch = 0.03f; p_kill = 0.20f + (tech - D) * 0.003f + (nb - 1) * 0.03f + kd * 1.45f; }
        else if (sh.shot == SH_PUSH) { p_err = 0.04f; p_stuff = br.state == BS_READ ? 0.10f : 0.05f; p_touch = 0.04f; p_kill = 0.24f + (tech - B) * 0.002f + (tech - D) * 0.0015f + kb * 0.4f + kd; }
        else if (sh.shot == SH_TOOL) { p_err = clampf(0.16f - (tech - 70) * 0.003f, 0.06f, 0.25f); p_stuff = 0.06f; p_touch = 0; p_kill = clampf(0.36f + (tech - B) * 0.005f, 0.15f, 0.6f); }
        else {
            p_err = clampf(0.08f - sq * 0.04f + (B - A) * 0.001f + (sh.dir == 2 ? 0.015f : 0), 0.03f, 0.16f);
            p_stuff = 0.092f + (B - A) * 0.0035f + (nb - 1) * 0.03f - (sh.dir == 2 ? 0.02f : 0) + (br.state == BS_BEAT ? -0.06f : br.state == BS_READ ? 0.06f : 0);
            p_stuff = clampf(p_stuff, 0.01f, 0.30f);
            p_touch = 0.1f + (nb - 1) * 0.03f + (br.state == BS_BEAT ? -0.06f : br.state == BS_READ ? 0.04f : 0);
            p_kill = K_BASE + (A - B) * 0.0035f + (A - D) * 0.0015f + sq * 0.06f + kb + kd;
        }
        if (aim_k != 0) p_kill += aim_k;
        // ── 수비 대형의 강한 곳과 구멍 (규격 E9). 길목에 미리 서는 팀은 구멍을 그만큼 메운다 (강한 곳은 그대로)
        const float hole = T(def)->coach.read_course ? READ_COURSE_HOLE : 1.0f;
#define FORM(v) ((v) > 0 ? (v) * hole : (v))
        if (deep) { p_err += 0.024f; p_stuff = maxf(0.01f, p_stuff - 0.030f); p_touch += 0.02f; p_kill += FORM(F_DEEP[form]); }      // 블로커 손 위로 길게: 막히지는 않지만 나가기 쉽다. 뒤가 빈 대형이면 꽂힌다
        // 앞으로 떨어뜨리는 공을 안 쓰는 공격수에게는 수비가 마음 놓고 뒤로 물러나 기다린다
        // (뒤를 넓게는 이미 뒤에 서 있어 더 물러날 것이 없다: BACKOFF)
        if (sh.shot == SH_POWER && hkind != AK_QUICK) p_kill -= clampf((0.20f - m->shot_seen[att][hitter][2]) * 0.32f, 0, 0.05f) * BACKOFF[form];
        // 떨구는 공: 페인트는 페인트 값. 연타는 떨어진 깊이로 가른다: 블록 바로 뒤(SOFT_NEAR 안)는 떨구는 연타 값, 깊게 선 수비수의 자리(SOFT_FAR 밖)는 깊은 연타 값, 그 사이는 잇는다
        // 수비가 코스를 찍어 미리 움직였으면(lean) 그 축에서는 대형 값을 타지 않는다: 대형은 끝까지 보고 움직일 때의 출발 자리이고, 찍었으면 찍은 대로 된다.
        // (겹쳐 주면 "공격 쪽으로"에서 직선은 이미 0 에 가까워 버릇 대비가 더 줄일 것이 없다: habit-check 의 대비 카드 이득이 사라졌다)
        const bool lean_side = !FORM_LEAN_STACK && (lean == LEAN_CROSS || lean == LEAN_LINE), lean_front = !FORM_LEAN_STACK && lean == LEAN_FRONT;
        if ((sh.shot == SH_TIP || sh.shot == SH_ROLL) && !lean_front) {
            const float k = clampf((absf(target.x) - SOFT_NEAR) / (SOFT_FAR - SOFT_NEAR), 0, 1);
            p_kill += FORM(sh.shot == SH_TIP ? F_TIP[form] : lerpf(F_DROP[form], F_ROLL[form], k));
        }
        if (sh.shot == SH_PUSH && !lean_front) p_kill += FORM(F_PUSH[form]);
        if (sh.shot == SH_POWER && sq < 0.45f && T(att)->coach.rough == ROUGH_HARD) { p_err += 0.025f; p_kill += 0.02f; }
        if (ord(m, att, O_FAKE)) p_err += 0.015f;                              // 속이려다 스스로 꼬일 수 있다
        if (sh.shot != SH_TOOL) p_kill = clampf(p_kill + clampf((cov_gap - 1.8f) * 0.06f, -0.08f, 0.13f), 0.05f, 0.85f);
        // 강타: 깊게 선 후위가 셋이면 받기 쉽고, 한 명이 블록 뒤로 올라오면 깊은 곳이 빈다. 공격 쪽으로 몰린 대형은 직선을 막고 대각을 내준다
        if (sh.shot == SH_POWER) p_kill += FORM(F_POWER[form][lean_side ? 0 : sh.dir]);
#undef FORM
        // 건 버릇이 그대로 나왔다: 기다리던 공이라 크게 막는다
        if (atk_counter) p_kill -= CTR_DIG;
        if (set_counter && br.state == BS_READ) { p_stuff += CTR_BLK; p_kill -= CTR_BLK; }
        if (ex >= 6) p_kill += 0.1f;
        V3 bc = v3((def ^ match_swap) == 1 ? 0.25f : -0.25f, NET_H + 0.7f, contact.z);
        float adur = hkind == AK_DUMP ? 0.6f : 0.32f, apeak = hkind == AK_DUMP ? 3.0f : 0.0f;
        float roll = randf();
#define SET_BLK(bt) do { (bt)->blk_team = def; (bt)->nblk = nb; for (int _i = 0; _i < nb; _i++) (bt)->blk[_i] = blockers[_i]; \
                             (bt)->shot = sh.shot; (bt)->akind = hkind; \
                             (bt)->duel = (br.state == BS_READ ? DUEL_BLK_READ : beat_blk ? DUEL_BLK_BEAT : 0) | (read_it ? DUEL_DEF_READ : wrong ? DUEL_DEF_WRONG : 0) | (feint ? DUEL_FEINT : 0); } while (0)

        // ── 범실
        if (roll < p_err) {
            hp->st_err++;
            player_add_conf(hp, -0.18f);
            Beat *eb;
            if (sh.shot != SH_POWER || randf() < 0.55f) {
                float oz = target.z + randf_range(-0.5f, 0.5f), ox = target.x + (target.x < 0 ? -1 : 1) * randf_range(2.0f, 4.0f);
                if (sh.dir == 2 || randf() < 0.4f) { oz = target.z < 4.5f ? -1.0f : 10.0f; ox = target.x; }
                eb = beat(m, BK_ATTACK, att, hitter, v3(ox, 0, oz), 0.45f, apeak, atxt);
            } else {
                eb = beat(m, BK_ATTACK, att, hitter, match_world(att, 0.15f, a_z, 1.5f), 0.25f, 0, atxt);
                beat(m, BK_LAND, -1, -1, match_world(att, 0.7f, a_z, 0), 0.4f, 0, NULL);
            }
            SET_BLK(eb);
            if (focus_order) { snprintf(buf, sizeof(buf), "%s 압박 — 공격 범실 유도", hp->name); order_hit(m, def, O_FOCUS, buf); }
            snprintf(buf, sizeof(buf), "%s 공격 범실", hp->name);
            end_rally(m, def, buf);
            return;
        }
        roll -= p_err;

        // ── 블로킹 득점 (공격 커버 대형이 받아 내면 랠리가 이어진다)
        if (roll < p_stuff) {
            int mb = blockers[0];
            Player *bp = P(def, mb);
            static const float COVER_P[COVER_COUNT] = {0.36f, 0.28f, 0.1f};   // 3-2 / 2-3 / 최소
            int cov_pi = -1;
            {   // 막힌 공은 공격수 앞 네트 가까이 떨어진다 → 공격수 빼고 가장 가까운 우리 선수가 커버
                V3 cp = match_world(att, randf_range(0.8f, 2.8f), clampf(a_z + randf_range(-1.2f, 1.2f), 0.4f, 8.6f), 0);
                int ex1[1] = {hitter};
                g_state = ST_ATTACK;
                cov_pi = nearest(m, att, cp, ex1, 1);
                {   // 세터는 정해진 자리가 아니라 방금 토스한 곳에 있다
                    V3 cw = cov_pi >= 0 ? stand3(m, att, cov_pi) : cp;
                    if (setter != hitter && hkind != AK_DUMP && (cov_pi == setter || dist3(set_pos, cp) < dist3(cw, cp))) {
                        int ex2[2] = {hitter, setter}, o = nearest(m, att, cp, ex2, 2);
                        cov_pi = o >= 0 && dist3(stand3(m, att, o), cp) < dist3(set_pos, cp) ? o : setter;
                    }
                }
                g_state = ST_DEFEND;
                float cskill = cov_pi >= 0 ? (R(m, att, cov_pi, A_DIG) - 65.0f) * 0.004f : 0;
                if (cov_pi >= 0 && randf() < clampf(COVER_P[T(att)->coach.cover % COVER_COUNT] + cskill, 0.03f, 0.55f)) {
                    Beat *ab = beat(m, BK_ATTACK, att, hitter, bc, 0.16f, 0, atxt);
                    SET_BLK(ab);
                    snprintf(buf, sizeof(buf), "%s 블로킹! — %s 커버", bp->name, P(att, cov_pi)->name);
                    beat(m, BK_BLOCK, def, mb, v3(cp.x, 0.6f, cp.z), 0.5f, 2.6f, buf);
                    P(att, cov_pi)->st_dig++;
                    touch = cov_pi; qf = randf_range(0.25f, 0.7f); first_kind = BK_DIG;   // 공격권은 그대로, 커버한 선수가 첫 터치
                    continue;
                }
            }
            Beat *ab = beat(m, BK_ATTACK, att, hitter, bc, 0.16f, 0, atxt);
            SET_BLK(ab);
            V3 land = match_world(att, randf_range(0.6f, 3.5f), clampf(a_z + randf_range(-1.5f, 1.5f), 0.3f, 8.7f), 0);
            snprintf(buf, sizeof(buf), br.state == BS_READ ? "읽었다! %s 블로킹" : "%s 블로킹!", bp->name);
            Beat *lb = beat(m, BK_BLOCK, def, mb, land, 0.45f, 3.2f, buf);
            bp->st_block++; bp->st_pts++;
            player_add_conf(bp, 0.15f);
            player_add_conf(hp, -0.1f);
            score_mood(m, def, bp);
            float bprio = 3.2f + randf() * 1.5f;
            if (focus_order) { snprintf(buf, sizeof(buf), "%s 봉쇄 — %s 블로킹", hp->name, bp->name); order_hit(m, def, O_FOCUS, buf); bprio += 2; }
            else if (set_counter) { snprintf(buf, sizeof(buf), "토스를 읽었다 — %s 블로킹", bp->name); ctr_hit(m, def, buf); bprio += 2; }
            mark_hl(m, lb, HL_BLOCK, bprio);
            snprintf(buf, sizeof(buf), "%s 블로킹 득점", bp->name);
            end_rally(m, def, buf);
            return;
        }
        roll -= p_stuff;

        // ── 득점
        if (roll < p_kill) {
            Beat *kb;
            V3 land = target;
            if (sh.shot == SH_TIP) kb = beat(m, BK_ATTACK, att, hitter, land, 0.55f, 3.1f, atxt);
            else if (sh.shot == SH_ROLL) kb = beat(m, BK_ATTACK, att, hitter, land, 0.6f, 3.7f, atxt);
            else if (sh.shot == SH_PUSH) kb = beat(m, BK_ATTACK, att, hitter, land, 0.45f, 3.0f, atxt);
            else if (sh.shot == SH_TOOL) {
                kb = beat(m, BK_ATTACK, att, hitter, bc, 0.16f, 0, atxt);
                land = match_world(def, randf_range(5.0f, 11.0f), randf() < 0.5f ? -1.6f : 10.6f, 0);
                beat(m, BK_DEFLECT, -1, -1, land, 0.6f, 3.6f, "블로킹 맞고 아웃!");
            } else kb = beat(m, BK_ATTACK, att, hitter, land, adur, apeak, atxt);
            SET_BLK(kb);
            int nd = nearest(m, def, land, blockers, nb);
            if (nd >= 0 && sh.shot != SH_TOOL) kb->moves[kb->nmoves++] = (Move){def, nd, v3(land.x, 0, land.z)};
            hp->st_kill++; hp->st_pts++;
            player_add_conf(hp, 0.12f);
            m->last_kill[att] = hitter;
            score_mood(m, att, hp);
            Coach *dc = &T(def)->coach;    // 상대 감독 분석: 주포 파악
            dc->opp_kills[hitter]++;
            if (!dc->focus_manual && randf() * 100 <= dc->tactics) {
                int best = -1, bk = 2;
                for (int i = 0; i < MAX_ROSTER; i++) if (dc->opp_kills[i] > bk) { bk = dc->opp_kills[i]; best = i; }
                if (best >= 0) dc->focus = best;
            }
            float prio = (ex >= 2 ? 3.0f : 0) + (hp->a[A_SPIKE] >= 88 ? 2.0f : 0) + (sq > 0.8f ? 1.0f : 0) + randf() * 1.5f;
            if (sh.shot == SH_TOOL) prio = 2.5f + randf() * 1.5f;
            else if (sh.shot != SH_POWER) prio = (ex >= 2 ? 3.0f : 0) + randf() * 1.5f;
            if (beat_blk || (feint && wrong)) prio += 0.8f;
            if (ord(m, att, O_AIM) && nd == m->orders[att][O_AIM].pi) { snprintf(buf, sizeof(buf), "%s 쪽이 뚫렸다", P(def, nd)->name); order_hit(m, att, O_AIM, buf); player_add_conf(P(def, nd), -0.08f); prio += 1.5f; }
            else if (aim_k != 0 && nd == plan_aim(m, att)) player_add_conf(P(def, nd), -0.06f);
            if (deep && ord(m, att, O_DEEP)) { snprintf(buf, sizeof(buf), "%s, 엔드라인 앞에 꽂았다", hp->name); order_hit(m, att, O_DEEP, buf); prio += 1.2f; }
            else if (sh.shot == SH_TOOL && ord(m, att, O_TOOL)) { snprintf(buf, sizeof(buf), "%s, 블로커 손을 이용했다", hp->name); order_hit(m, att, O_TOOL, buf); prio += 1.2f; }
            else if (sh.shot == SH_POWER && ord(m, att, O_NOTIP)) { snprintf(buf, sizeof(buf), "%s, 끝까지 때렸다", hp->name); order_hit(m, att, O_NOTIP, buf); prio += 0.8f; }
            if (fooled >= 0 || feint) { if (ord(m, att, O_FAKE)) { snprintf(buf, sizeof(buf), "%s — 상대가 속았다", hp->name); order_hit(m, att, O_FAKE, buf); prio += 1.5f; } }
            if (fed) { snprintf(buf, sizeof(buf), "%s 해결!", hp->name); order_hit(m, att, O_FEED, buf); prio += 2.5f; }
            else if (ord(m, att, O_TEMPO) && (hkind == AK_QUICK || hkind == AK_PIPE)) {
                snprintf(buf, sizeof(buf), "%s %s 성공", hp->name, PLAY_NAME[play]); order_hit(m, att, O_TEMPO, buf); prio += 1.5f;
            }
            mark_hl(m, kb, HL_SPIKE, prio);
            if (sh.shot == SH_TOOL) snprintf(buf, sizeof(buf), "%s 블로킹 맞고 아웃 득점", hp->name);
            else if (sh.shot == SH_ROLL) snprintf(buf, sizeof(buf), "%s 연타 득점", hp->name);
            else if (sh.shot == SH_PUSH) snprintf(buf, sizeof(buf), "%s 밀어넣기 득점", hp->name);
            else if (sh.shot == SH_TIP && hkind != AK_DUMP) snprintf(buf, sizeof(buf), "%s 페인트 득점", hp->name);
            else if (hkind == AK_QUICK || hkind == AK_DUMP || play == PL_TIME) snprintf(buf, sizeof(buf), "%s %s 득점", hp->name, PLAY_NAME[play]);
            else snprintf(buf, sizeof(buf), "%s %s%s %s 득점", hp->name, deep ? "깊은 " : "", sh.dir == 1 ? "크로스" : "직선", PLAY_NAME[play]);
            end_rally(m, att, buf);
            return;
        }
        roll -= p_kill;

        // ── 블로킹 터치 → 수비가 쉬워진다
        if (roll < p_touch) {
            int digger = nearest(m, def, target, blockers, nb);
            Beat *ab2 = beat(m, BK_ATTACK, att, hitter, bc, 0.16f, 0, atxt);
            SET_BLK(ab2);
            beat(m, BK_TOUCH, def, blockers[0], v3(target.x, 0.6f, target.z), 0.65f, 3.8f, "블로킹 터치");
            P(def, digger)->st_dig++;
            att = def; touch = digger; qf = randf_range(0.5f, 0.95f); first_kind = BK_DIG;
            continue;
        }

        // ── 수비 성공 → 공수 교대 (코스에 가장 가까운 수비수)
        int dg = nearest(m, def, target, blockers, nb);
        Player *dp = P(def, dg);
        V3 dig_pt = v3(target.x, sh.shot == SH_POWER ? 0.55f : randf_range(0.6f, 1.7f), target.z);   // 연타·페인트는 높게 온다
        Beat *db = sh.shot == SH_POWER ? beat(m, BK_ATTACK, att, hitter, dig_pt, adur + 0.06f, apeak, atxt)
                                       : beat(m, BK_ATTACK, att, hitter, dig_pt, 0.6f, 3.3f, atxt);
        SET_BLK(db);
        float heat = sh.shot == SH_POWER ? A : tech * 0.7f;
        if (read_it) { heat -= 12; snprintf(dig_txt, sizeof(dig_txt), "%s, 코스를 읽었다!", dp->name); }
        if (wrong) heat += 8;
        if (ord(m, def, O_DIG_UP)) heat -= 6;
        heat += maxf(0, cov_gap - 1.0f) * 7.0f;   // 수비 자리에서 멀리 떨어진 공은 몸을 날려야 한다
        float dqf = qualf(R(m, def, dg, A_DIG) * 0.6f - heat * 0.3f + randf() * 50.0f - 8.0f);
        int dq = qstep(dqf);
        dp->st_dig++;
        player_spend(dp, 0.8f, T(def)->staff[A_STAMINA]);
        if (sh.shot == SH_POWER && A >= 85 && dp->a[A_DIG] >= 78 && dq >= 2) { dig_hl = 3.0f + randf() * 1.6f; player_add_conf(dp, 0.06f); }
        if (atk_counter && dq >= 2) {
            snprintf(buf, sizeof(buf), "%s의 '%s' 읽었다", hp->name, HABITS[sh.habit].name);
            ctr_hit(m, def, buf);
            dig_hl = maxf(dig_hl, 4.6f);
        }
        att = def; touch = dg; qf = dqf; first_kind = BK_DIG;
    }
    end_rally(m, att, "랠리 종료");
}

// ─────────────────────────────── 점수 · 세트

static float value_now(const Team *t, int i) {
    const Player *p = &t->roster[i];
    return player_ovr(p) * player_fatigue(p) * (1.0f + p->confidence * 0.1f);
}

static int best_bench(const Team *t, int position, const int *ex, int nex) {
    int best = -1;
    float bv = -1;
    for (int i = 0; i < t->n; i++) {
        if (in_list(ex, nex, i) || i == t->libero || t->roster[i].pos != position) continue;
        float v = value_now(t, i);
        if (v > bv) { bv = v; best = i; }
    }
    return best;
}

static void start_set_lineups(Match *m) {
    memset(m->sub_pair, 0, sizeof(m->sub_pair));
    memset(m->sub_used, 0, sizeof(m->sub_used));
    memset(m->sub_req, 0, sizeof(m->sub_req));
    for (int t = 0; t < 2; t++) for (int k = 0; k < SK_COUNT; k++) m->sub_plan[t][k].active = m->sub_plan[t][k].done = false;   // 예약은 다음 세트에도 이어진다
    for (int t = 0; t < 2; t++) {
        Team *tm = T(t);
        int ex[12], nex = 0;
        for (int i = 0; i < 6; i++) ex[nex++] = tm->starters[i];
        for (int i = 0; i < 6; i++) {
            int s = tm->starters[i];
            int alt = best_bench(tm, tm->roster[s].pos, ex, nex);
            if (!tm->lineup_fixed && alt >= 0 && value_now(tm, alt) > value_now(tm, s) * 1.08f) { m->lineup[t][i] = alt; ex[nex++] = alt; }
            else m->lineup[t][i] = s;
        }
    }
}

static void match_setup(Match *m);
void match_init(Match *m, uint32_t seed) {
    memset(m, 0, sizeof(*m));
    rng_seed(seed);
    build_teams(&m->teams[0], &m->teams[1]);
    match_setup(m);
}

// 정해진 두 팀으로 경기 (스토리 모드: 우리 팀 상태·상대 분석이 그대로 들어간다)
void match_init_teams(Match *m, const Team *a, const Team *b, uint32_t seed) {
    memset(m, 0, sizeof(*m));
    rng_seed(seed);
    m->teams[0] = *a;
    m->teams[1] = *b;
    for (int t = 0; t < 2; t++) { Coach *c = &m->teams[t].coach; c->aim = c->watch = c->hold = 0; c->watch_manual = false; coach_counter(c, -1, 0); }      // 상대가 바뀌면 목적타·버릇 지시도 새로
    match_setup(m);
}

#ifndef DAY_FORM
#define DAY_FORM 9.0f   // 팀 컨디션 폭 (능력치 점수, 표준편차 약 DAY_FORM/2)
#endif
static void match_setup(Match *m) {
    for (int t = 0; t < 2; t++) {
        m->plan_zone[t] = -1;
        m->plan_pi[t] = -1;
        m->last_kill[t] = -1;
    }
    // 그날 컨디션: 팀 전체가 같이 좋거나 나쁜 날이 있다. 세트 결과가 서로 이어져 풀세트가 현실 비율(약 20%)로 준다
    for (int t = 0; t < 2; t++) {
        float tf = (randf() + randf() + randf() - 1.5f) * DAY_FORM;
        for (int i = 0; i < m->teams[t].n; i++) m->teams[t].roster[i].day = tf + (randf() - 0.5f) * 2.0f;
    }
    for (int t = 0; t < 2; t++) {   // 첫인상: 보통 팀의 배분에서 시작해 랠리마다 바뀐다
        memcpy(m->seen[t], LANE_USUAL, sizeof(LANE_USUAL));
        for (int i = 0; i < m->teams[t].n; i++) { float c = m->teams[t].roster[i].cross; m->shot_seen[t][i][0] = c * 0.74f; m->shot_seen[t][i][1] = (1 - c) * 0.74f; m->shot_seen[t][i][2] = 0.26f; }
    }
    m->set_no = 1;
    match_swap = 0;
    m->winner = -1;
    m->first_server = randi_range(0, 1);
    m->serving = m->first_server;
    m->human_mask = 1;
    start_set_lineups(m);
}

static bool lineup_has(Match *m, int t, int pi) {
    for (int i = 0; i < 6; i++) if (m->lineup[t][i] == pi) return true;
    return false;
}

PointInfo match_apply_point(Match *m, int w) {
    PointInfo info = {false, false, -1, false};
    m->score[w]++;
    m->run[w]++;
    m->run[1 - w] = 0;
    for (int t = 0; t < 2; t++) {
        for (int i = 0; i < T(t)->n; i++) {
            Player *p = P(t, i);
            p->confidence *= 0.97f;
            if (lineup_has(m, t, i) || i == T(t)->libero) player_add_conf(p, t == w ? 0.02f : -0.015f);
            else player_rest(p, 1.5f);
        }
        for (int k = 0; k < O_COUNT; k++) {
            Order *o = &m->orders[t][k];
            if (o->active && --o->left <= 0) o->active = false;
        }
    }
    if (w != m->serving) {
        int *r = m->lineup[w], first = r[0];
        for (int i = 0; i < 5; i++) r[i] = r[i + 1];
        r[5] = first;
        m->serving = w;
    }
    if (m->set_no == 5 && !m->switched5 && m->score[w] == 8 && m->score[1 - w] < 8) {   // 5세트: 한 팀이 8점에 닿으면 코트 교대
        m->switched5 = true;
        match_swap ^= 1;
        info.side_switch = true;
    }
    int target = m->set_no == 5 ? 15 : 25;
    if (m->score[w] >= target && m->score[w] - m->score[1 - w] >= 2) {
        m->sets[w]++;
        m->set_scores[m->nsets][0] = m->score[0];
        m->set_scores[m->nsets][1] = m->score[1];
        m->nsets++;
        info.set_end = true;
        info.set_winner = w;
        if (m->sets[w] >= 3) { m->finished = true; m->winner = w; info.match_end = true; }
        else {
            m->set_no++;
            m->score[0] = m->score[1] = 0;
            m->run[0] = m->run[1] = 0;
            m->last_kill[0] = m->last_kill[1] = -1;
            memset(m->orders, 0, sizeof(m->orders));
            for (int t = 0; t < 2; t++) if (!match_is_human(m, t)) m->plan_zone[t] = -1;      // 상대 감독이 켠 "사이로 서브"는 세트를 넘기지 않는다 (사람이 작전판에서 고른 것은 그대로: 규격 E12)
            for (int t = 0; t < 2; t++) for (int l = 0; l < 3; l++) m->seen[t][l] = (m->seen[t][l] + LANE_USUAL[l]) * 0.5f;   // 세트 사이에 서로 다시 짠다
            for (int t = 0; t < 2; t++) {
                Team *tm = T(t);
                tm->timeouts_left = 2;
                tm->subs_left = 6;
                memset(tm->coach.opp_kills, 0, sizeof(tm->coach.opp_kills));
                for (int i = 0; i < tm->n; i++) player_rest(&tm->roster[i], 25);
            }
            match_swap = m->set_no == 5 ? 0 : (m->set_no - 1) % 2;   // 세트마다 코트를 바꾼다 (5세트는 처음 방향에서 시작)
            m->switched5 = false;
            m->first_server = 1 - m->first_server;
            m->serving = m->first_server;
            start_set_lineups(m);
        }
    }
    return info;
}

static void timeout_effect(Match *m, int t) {
    Team *tm = T(t);
    for (int i = 0; i < 6; i++) {
        Player *p = P(t, m->lineup[t][i]);
        player_add_conf(p, -p->confidence * 0.6f + tm->coach.motivation * 0.002f);
        player_rest(p, 4);
    }
    player_add_conf(P(t, tm->libero), 0.1f);
    for (int i = 0; i < 6; i++) P(1 - t, m->lineup[1 - t][i])->confidence *= 0.7f;
}

// ─────────────────────────────── 선수 교체

static int slot_of(const Match *m, int t, int pi) {
    for (int i = 0; i < 6; i++) if (m->lineup[t][i] == pi) return i;
    return -1;
}
int match_sub_check(const Match *m, int t, int out, int in) {
    const Team *tm = &m->teams[t];
    if (tm->subs_left <= 0) return SUB_NONE_LEFT;
    if (out < 0 || out >= tm->n || slot_of(m, t, out) < 0) return SUB_NOT_ON;
    if (in < 0 || in >= tm->n || in == tm->libero || slot_of(m, t, in) >= 0) return SUB_NOT_BENCH;
    if (m->sub_used[t][out] >= 2 || m->sub_used[t][in] >= 2) return SUB_DONE;
    int a = m->sub_pair[t][out], b = m->sub_pair[t][in];
    if ((a && a != in + 1) || (b && b != out + 1)) return SUB_PAIR;
    return SUB_OK;
}
int match_sub_skill(const Match *m, int t, int pi, int kind) {
    const Player *p = &m->teams[t].roster[pi];
    if (kind == SK_SERVE) return (p->a[A_SERVE_POWER] + p->a[A_SERVE_CTRL]) / 2;
    if (kind == SK_BLOCK) return (p->a[A_BLOCK] * 2 + p->a[A_JUMP]) / 3;
    if (kind == SK_DEF) return (p->a[A_RECEIVE] + p->a[A_DIG]) / 2;
    return player_ovr(p);
}
static bool do_sub(Match *m, int t, int out, int in, const char *why) {
    if (match_sub_check(m, t, out, in) != SUB_OK) return false;
    bool back = m->sub_pair[t][in] == out + 1;
    m->lineup[t][slot_of(m, t, out)] = in;
    m->teams[t].subs_left--;
    m->sub_pair[t][out] = in + 1; m->sub_pair[t][in] = out + 1;
    m->sub_used[t][out] = m->sub_used[t][in] = back ? 2 : 1;
    char buf[TXT_LEN];
    snprintf(buf, sizeof(buf), "교체(%s) · %s → %s", why, P(t, out)->name, P(t, in)->name);
    push_event(m, EV_SUB, t, buf);
    m->events[m->nevents - 1].p_out = out;
    m->events[m->nevents - 1].p_in = in;
    return true;
}
// 예약한 역할이 지금 필요한 자리인가. 들어갈 때(enter)는 그 역할을 길게 쓸 수 있는 자리에서만
static bool plan_wants(const Match *m, int t, int kind, int slot, bool enter) {
    int pos = slot + 1;
    bool srv = m->serving == t;
    if (kind == SK_SERVE) return pos == 1 && srv;
    if (kind == SK_BLOCK) return enter ? pos == 4 || pos == 3 : pos >= 2 && pos <= 4;
    if (pos == 1 && srv) return false;
    return enter ? pos == 1 || pos == 6 : pos == 1 || pos >= 5;
}
static void run_subs(Match *m, int t) {
    static const char *const WHY[SK_COUNT] = {"감독", "서브", "블로킹", "수비"};
    if (m->score[0] + m->score[1] == 0) return;   // 세트 첫 공 전에는 선발 그대로
    for (int k = SK_SERVE; k < SK_COUNT; k++) {   // 역할이 끝난 선수부터 돌려보낸다
        SubPlan *p = &m->sub_plan[t][k];
        if (!p->active) continue;
        int s = slot_of(m, t, p->in);
        if (s >= 0 && plan_wants(m, t, k, s, false)) continue;
        if (s >= 0) do_sub(m, t, p->in, p->out, "복귀");
        p->active = false; p->done = true;
    }
    if (m->sub_req[t][0]) {
        do_sub(m, t, m->sub_req[t][0] - 1, m->sub_req[t][1] - 1, WHY[SK_NOW]);
        m->sub_req[t][0] = m->sub_req[t][1] = 0;
    }
    for (int k = SK_SERVE; k < SK_COUNT; k++) {
        SubPlan *p = &m->sub_plan[t][k];
        if (!p->on || p->active || p->done || maxi(m->score[0], m->score[1]) < p->from) continue;
        int s = slot_of(m, t, p->out);
        if (s < 0 || !plan_wants(m, t, k, s, true) || m->teams[t].subs_left < 2) continue;   // 돌아올 교체 한 번을 남겨 둔다
        p->active = do_sub(m, t, p->out, p->in, WHY[k]);
    }
}
// 상대 감독: 세트 막판 접전에 서브 차례가 약하면 벤치의 좋은 서버를 한 번 쓴다 (원포인트 서버)
static void ai_pinch(Match *m, int t) {
    SubPlan *p = &m->sub_plan[t][SK_SERVE];
    int hi = maxi(m->score[0], m->score[1]), target = m->set_no == 5 ? 15 : 25;
    if (p->active || p->done || m->serving != t || hi < target - 6 || abs(m->score[0] - m->score[1]) > 4) return;
    int out = m->lineup[t][0], best = -1;
    if (P(t, out)->pos == POS_S) return;          // 세터는 빼지 않는다
    for (int i = 0; i < T(t)->n; i++)
        if (match_sub_check(m, t, out, i) == SUB_OK && (best < 0 || match_sub_skill(m, t, i, SK_SERVE) > match_sub_skill(m, t, best, SK_SERVE))) best = i;
    if (best < 0 || match_sub_skill(m, t, best, SK_SERVE) < match_sub_skill(m, t, out, SK_SERVE) + 6) return;
    if (randf() * 100 > T(t)->coach.tactics) { p->done = true; return; }
    *p = (SubPlan){.out = out, .in = best, .on = true};
}

// 상대 감독: 작전타임마다 우리 대형을 보고 지시를 하나 바꾼다. 바꾼 내용은 알림에 나오므로 보고 받아칠 수 있다 (대형을 바꾸면 다음 작전타임에 다시 본다).
// 읽는 순서 (규격 E9·E12): ① 닫힌 틈을 노리던 지시를 거둔다 ② 수비 대형의 구멍 ③ 서브 받는 줄의 구멍 ④ 약한 수비수 ⑤ 높은 블로킹. 사람이 맡은 팀의 지시는 건드리지 않는다
//  뒤를 넓게 → 앞으로 떨군다 / 공격 쪽으로 → 크로스로 때린다 / 한 명 앞으로 → 길게 때린다 / 셋이 받는다 → 사이로 서브한다 (넷·다섯이 받으면 쓰지 않는다)
static void ai_plan(Match *m, int t, char *say, size_t n) {
    Coach *c = &T(t)->coach;
    const int o = 1 - t, def = T(o)->coach.defense % DEF_COUNT, rcv = T(o)->coach.receive % RCV_COUNT;
    say[0] = 0;
    if (match_is_human(m, t) || randf() * 100 > c->tactics) return;      // 전술 눈이 낮은 감독은 못 보고 지나간다
    if (c->course == CRS_DEEP && def != DEF_MIDUP) c->course = CRS_AUTO;      // 노리던 틈이 닫혔다
    if (AI_FOLD_TIPS && c->tips == TIP_MORE && def == DEF_MIDUP) c->tips = TIP_AUTO;      // (재 볼 때만 켠다) 블록 뒤에 한 명이 기다리면 떨구던 것을 접는다
    if (m->plan_zone[t] == Z_SEAM && rcv != RCV_3) m->plan_zone[t] = -1;      // 받는 사람이 늘어 사이가 좁아졌다
    float blk = 0; int weak = -1, wd = 999, sum = 0;
    for (int i = 0; i < 6; i++) {
        const Player *p = P(o, m->lineup[o][i]);
        blk += p->pos == POS_S ? 0 : p->a[A_BLOCK] / 5.0f;
        if (p->pos == POS_MB) continue;      // 후위에서는 리베로와 바뀐다
        sum += p->a[A_DIG];
        if (p->a[A_DIG] < wd) { wd = p->a[A_DIG]; weak = m->lineup[o][i]; }
    }
    if (def == DEF_MIDUP && c->course != CRS_DEEP) { c->course = CRS_DEEP; c->aim = 0; snprintf(say, n, "길게 때린다"); }
    else if (AI_READ_PERI && AI_HOLE_FIRST && def == DEF_PERIMETER && c->tips == TIP_AUTO) { c->tips = TIP_MORE; snprintf(say, n, "앞으로 떨군다"); }
    else if (AI_READ_CROSS && def == DEF_ROTATION && c->course == CRS_AUTO) { c->course = CRS_CROSS; snprintf(say, n, "크로스로 때린다"); }
    else if (AI_READ_SEAM == 2 && rcv == RCV_3 && m->plan_zone[t] < 0 && m->plan_pi[t] < 0 && !c->serve_ace) { m->plan_zone[t] = Z_SEAM; snprintf(say, n, "사이로 서브한다"); }
    else if (weak >= 0 && sum / 4 - wd >= 5 && c->aim != weak + 1) { c->aim = (uint8_t)(weak + 1); snprintf(say, n, "%s 쪽을 노린다", P(o, weak)->name); }
    else if (blk >= 72 && c->versus == BVS_AUTO) { c->versus = BVS_TOOL; snprintf(say, n, "블로커 손을 노린다"); }
    else if (AI_READ_PERI && !AI_HOLE_FIRST && def == DEF_PERIMETER && c->tips == TIP_AUTO) { c->tips = TIP_MORE; snprintf(say, n, "앞으로 떨군다"); }
    // 서브 지시는 공격 지시를 다 본 다음에: 세트마다 다시 켜야 해서, 앞에 두면 다른 지시가 밀려 끝내 못 나온다
    else if (AI_READ_SEAM == 1 && rcv == RCV_3 && m->plan_zone[t] < 0 && m->plan_pi[t] < 0 && !c->serve_ace) { m->plan_zone[t] = Z_SEAM; snprintf(say, n, "사이로 서브한다"); }
}

// 버릇 싸움에서 코치가 알아서 하는 일 (두 팀 모두, 2026-12-27 사용자 "감독이 너무 바빠지지 않을까"): 아직 못 읽은 주포를 지켜보고, 거듭 당하는 우리 버릇은 참게 한다
static void staff_habits(Match *m, int t) {
    Coach *c = &T(t)->coach; const int o = 1 - t; const Coach *oc = &T(o)->coach;
    if (!c->watch_manual) {
        int c7[7], top = -1; match_court_of(m, o, c7);
        for (int pos = 1; pos <= 6; pos++) if (!c->known[c7[pos]] && (top < 0 || P(o, c7[pos])->st_att > P(o, top)->st_att)) top = c7[pos];
        c->watch = top + 1;
    }
    if (oc->ctr_pi && oc->ctr_hit >= oc->ctr_miss + 3 && habit_holdable(oc->ctr_h)) {
        if (c->hold == oc->ctr_pi || randf() * 100 >= c->tactics * 0.15f) return;
        c->hold = oc->ctr_pi;
        char buf[TXT_LEN]; snprintf(buf, sizeof(buf), "코치 · %s, 읽힌 버릇을 참는다", P(t, c->hold - 1)->name); push_event(m, EV_SCOUT, t, buf);
    } else if (c->hold && oc->ctr_pi != c->hold && randf() < 0.1f) c->hold = 0;
}
// 상대 감독이 읽은 버릇 하나에 거는 것. 사람 감독은 지시 카드나 작전판에서 고른다
static void ai_counter(Match *m, int t) {
    Coach *c = &T(t)->coach; const int o = 1 - t;
    int c7[7], pi[24], h[24], n = 0;
    match_court_of(m, o, c7);
    for (int pos = 1; pos <= 6; pos++) for (int k = 0; k <= H_HOT_HAND; k++) if (n < 24 && coach_knows(c, c7[pos], k)) { pi[n] = c7[pos]; h[n++] = k; }
    const bool on = c->ctr_pi && on_court(m, o, c->ctr_pi - 1), bad = c->ctr_miss > c->ctr_hit + 2;
    if (bad || (on && randf() < 0.05f)) coach_counter(c, -1, 0);      // 한 곳만 끝까지 걸지는 않는다
    else if (!on && n && randf() * 100 < c->tactics * 0.04f) { int k = randi_range(0, n - 1); coach_counter(c, pi[k], h[k]); }
}

// 랠리 사이 감독 판단 (AI): 작전타임, 교체. 쌓인 이벤트(간파·지시 적중)도 함께 꺼낸다
int match_coach_decisions(Match *m, Event *out, int max) {
    if (!m->finished) {
        for (int t = 0; t < 2; t++) {
            Team *tm = T(t);
            Coach *c = &tm->coach;
            if (!match_is_human(m, t) && m->run[1 - t] >= c->timeout_run && tm->timeouts_left > 0
                && m->score[t] - m->score[1 - t] < 5) {
                tm->timeouts_left--;
                m->run[1 - t] = 0;
                timeout_effect(m, t);
                char buf[TXT_LEN], say[64];
                ai_plan(m, t, say, sizeof(say));
                if (say[0]) snprintf(buf, sizeof(buf), "작전타임: %s", say);
                else snprintf(buf, sizeof(buf), "작전타임 · %s 감독", c->name);
                push_event(m, EV_TIMEOUT, t, buf);
            }
            bool ai = !match_is_human(m, t);
            staff_habits(m, t);
            if (ai) { ai_pinch(m, t); ai_counter(m, t); }
            run_subs(m, t);
            if ((ai || !m->sub_manual[t]) && tm->subs_left > 0 && m->rally_no - m->last_sub[t] >= 15) {   // 교체는 최소 15랠리 간격
                for (int i = 0; i < 6; i++) {
                    int cur = m->lineup[t][i];
                    Player *p = P(t, cur);
                    bool tired = p->energy < c->sub_energy, slump = p->confidence < -0.7f;
                    if (!(tired || slump)) continue;
                    int alt = best_bench(tm, p->pos, m->lineup[t], 6);
                    if (alt < 0 || value_now(tm, alt) < value_now(tm, cur) * 1.02f) continue;
                    bool planned = false;                 // 예약으로 쓰는 선수는 건드리지 않는다
                    for (int k = SK_SERVE; k < SK_COUNT; k++) {
                        const SubPlan *sp = &m->sub_plan[t][k];
                        if (sp->active || (sp->on && !sp->done)) planned |= sp->in == cur || sp->out == cur || sp->in == alt || sp->out == alt;
                    }
                    if (planned || !do_sub(m, t, cur, alt, tired ? "체력" : "부진")) continue;
                    m->last_sub[t] = m->rally_no;
                    break;
                }
            }
        }
    }
    int n = mini(m->nevents, max);
    memcpy(out, m->events, sizeof(Event) * n);
    m->nevents = 0;
    return n;
}

// ─────────────────────────────── 감독 지시 카드

static void card(Card *c, int id, const char *cat, int pi, int habit, int dur) {
    memset(c, 0, sizeof(*c));
    c->id = id; c->cat = cat; c->pi = pi; c->habit = habit; c->dur = dur;
}

static int make_cards(Match *m, int t, bool clutch, Card out[3]) {
    int o = 1 - t, c[7], oc[7];
    match_court_of(m, t, c);
    match_court_of(m, o, oc);
    Coach *coach = &T(t)->coach;
    static Card pool[O_COUNT];      // DS 스택(15KB)에 두기에는 크다
    bool have[O_COUNT] = {0};
    // 공격
    int best = -1;
    float bv = -1;
    for (int pos = 1; pos <= 6; pos++) {
        Player *p = P(t, c[pos]);
        if (p->pos == POS_L || p->pos == POS_S) continue;
        float v = player_rating(p, A_SPIKE, 0) * (1.0f + p->confidence * 0.3f);
        if (v > bv) { bv = v; best = c[pos]; }
    }
    if (best >= 0) {
        Player *bp = P(t, best);
        card(&pool[O_FEED], O_FEED, "공격", best, -1, clutch ? 6 : 5);
        snprintf(pool[O_FEED].title, sizeof(pool[0].title), "%s에게 맡겨라", bp->name);
        snprintf(pool[O_FEED].desc, sizeof(pool[0].desc), "토스를 몰아준다. 공격력·자신감 상승");
        snprintf(pool[O_FEED].risk, sizeof(pool[0].risk), "%s의 체력이 빠르게 떨어진다", bp->name);
        have[O_FEED] = true;
    }
    card(&pool[O_TEMPO], O_TEMPO, "공격", -1, -1, 5);
    snprintf(pool[O_TEMPO].title, sizeof(pool[0].title), "빠른 배구로 흔들어라");
    snprintf(pool[O_TEMPO].desc, sizeof(pool[0].desc), "A·B퀵, 이동 공격, 파이프 비중을 높여 블로커를 떼어낸다");
    snprintf(pool[O_TEMPO].risk, sizeof(pool[0].risk), "리시브가 흔들리면 무리");
    have[O_TEMPO] = true;
    card(&pool[O_FAKE], O_FAKE, "공격", -1, -1, 5);
    snprintf(pool[O_FAKE].title, sizeof(pool[0].title), "속임수를 걸어라");
    snprintf(pool[O_FAKE].desc, sizeof(pool[0].desc), "토스 손을 숨기고 수비를 보며 바꿔 친다. 최근 안 쓴 쪽을 노린다");
    snprintf(pool[O_FAKE].risk, sizeof(pool[0].risk), "공격 범실이 조금 늘어난다");
    have[O_FAKE] = true;
    {   // 공격 목적타: 후위에서 디그가 가장 약한 상대 (리베로가 아닌)
        int wd = -1; float wdv = 999, sum = 0; int cnt = 0;
        for (int pos = 1; pos <= 6; pos++) { if (pos >= 2 && pos <= 4) continue; float v = player_rating(P(o, oc[pos]), A_DIG, 0); sum += v; cnt++; if (v < wdv) { wdv = v; wd = oc[pos]; } }
        if (wd >= 0 && sum / cnt - wdv > 5) {
            card(&pool[O_AIM], O_AIM, "공격", wd, -1, 5);
            snprintf(pool[O_AIM].title, sizeof(pool[0].title), "공격 목적타: %s", P(o, wd)->name);
            snprintf(pool[O_AIM].desc, sizeof(pool[0].desc), "%s 옆으로 때린다. 뚫리면 자신감 하락", P(o, wd)->name);
            snprintf(pool[O_AIM].risk, sizeof(pool[0].risk), "몰아 때리면 옆 선수가 도와준다");
            have[O_AIM] = true;
        }
    }
    card(&pool[O_DEEP], O_DEEP, "공격", -1, -1, 5);
    snprintf(pool[O_DEEP].title, sizeof(pool[0].title), "길게 때려라");
    snprintf(pool[O_DEEP].desc, sizeof(pool[0].desc), "블로커 손 위로 엔드라인 앞까지. 앞으로 나온 수비의 뒤를 노린다");
    snprintf(pool[O_DEEP].risk, sizeof(pool[0].risk), "밖으로 나가는 공이 늘어난다");
    have[O_DEEP] = true;
    card(&pool[O_NOTIP], O_NOTIP, "공격", -1, -1, 5);
    snprintf(pool[O_NOTIP].title, sizeof(pool[0].title), "연타 금지, 끝까지 때려라");
    snprintf(pool[O_NOTIP].desc, sizeof(pool[0].desc), "페인트와 연타를 접고 강타로 밀어붙인다");
    snprintf(pool[O_NOTIP].risk, sizeof(pool[0].risk), "수비가 뒤로 물러나 기다린다");
    have[O_NOTIP] = true;
    card(&pool[O_TOOL], O_TOOL, "공격", -1, -1, 5);
    snprintf(pool[O_TOOL].title, sizeof(pool[0].title), "블로커 손을 노려라");
    snprintf(pool[O_TOOL].desc, sizeof(pool[0].desc), "높은 블로킹에 맞혀 밖으로 내보낸다");
    snprintf(pool[O_TOOL].risk, sizeof(pool[0].risk), "빗맞으면 그대로 범실");
    have[O_TOOL] = true;
    // 서브
    int weak = -1;
    float wv = 999;
    for (int pos = 1; pos <= 6; pos++) {
        Player *p = P(o, oc[pos]);
        if (!(p->pos == POS_L || p->pos == POS_OH || (p->pos == POS_OP && (pos == 1 || pos >= 5)))) continue;
        float v = player_rating(p, A_RECEIVE, 0);
        if (has_habit(p, H_JUMP_SHY) && coach_knows(coach, oc[pos], H_JUMP_SHY)) v -= 15;
        if (v < wv) { wv = v; weak = oc[pos]; }
    }
    if (weak >= 0) {
        Player *wp = P(o, weak);
        bool shy = has_habit(wp, H_JUMP_SHY) && coach_knows(coach, weak, H_JUMP_SHY);
        card(&pool[O_SERVE_TARGET], O_SERVE_TARGET, "서브", weak, -1, 5);
        snprintf(pool[O_SERVE_TARGET].title, sizeof(pool[0].title), "목적타: %s", wp->name);
        snprintf(pool[O_SERVE_TARGET].desc, sizeof(pool[0].desc), "%s에게 서브 집중%s", wp->name, shy ? " ('강서브에 위축' 간파)" : "");
        snprintf(pool[O_SERVE_TARGET].risk, sizeof(pool[0].risk), "서브 코스가 읽힐 수 있다");
        have[O_SERVE_TARGET] = true;
    }
    card(&pool[O_SERVE_SAFE], O_SERVE_SAFE, "서브", -1, -1, 5);
    snprintf(pool[O_SERVE_SAFE].title, sizeof(pool[0].title), "서브는 넣고 보자");
    snprintf(pool[O_SERVE_SAFE].desc, sizeof(pool[0].desc), "서브 범실을 크게 줄인다");
    snprintf(pool[O_SERVE_SAFE].risk, sizeof(pool[0].risk), "서브 에이스가 줄어든다");
    have[O_SERVE_SAFE] = true;
    card(&pool[O_SERVE_HARD], O_SERVE_HARD, "서브", -1, -1, 5);
    snprintf(pool[O_SERVE_HARD].title, sizeof(pool[0].title), "강서브로 밀어붙여라");
    snprintf(pool[O_SERVE_HARD].desc, sizeof(pool[0].desc), "서브 에이스와 리시브 흔들기를 노린다");
    snprintf(pool[O_SERVE_HARD].risk, sizeof(pool[0].risk), "서브 범실이 늘어난다");
    have[O_SERVE_HARD] = true;
    // 수비: 간파한 상대 버릇 가운데 가장 자주 나오는 것. 지금 대비가 잘 맞고 있으면 더 나은 것이 있을 때만 권한다
    int cpi = -1, ch = -1, cv = 0;
    {
        static const uint8_t OFTEN[H_COUNT] = {3, 7, 9, 5, 2, 1, 8};
        const bool ok = coach->ctr_pi && on_court(m, o, coach->ctr_pi - 1) && coach->ctr_miss <= coach->ctr_hit + 2;
        if (ok) cv = OFTEN[coach->ctr_h] * 256 / (form_covers(m, t, coach->ctr_h) ? CTR_COVER_RANK : 1) + P(o, coach->ctr_pi - 1)->st_att + 64;
        for (int pos = 1; pos <= 6; pos++) for (int h = 0; h < H_COUNT; h++) {
            const int pi = oc[pos], v = OFTEN[h] * 256 / (form_covers(m, t, h) ? CTR_COVER_RANK : 1) + mini(P(o, pi)->st_att, 200);
            if (OFTEN[h] && coach_knows(coach, pi, h) && !countering(m, t, pi, h) && v > cv) { cv = v; cpi = pi; ch = h; }
        }
    }
    if (cpi >= 0) {
        card(&pool[O_COUNTER], O_COUNTER, "수비", cpi, ch, 99);
        snprintf(pool[O_COUNTER].title, sizeof(pool[0].title), "%s '%s' 대비", P(o, cpi)->name, HABITS[ch].name);
        snprintf(pool[O_COUNTER].desc, sizeof(pool[0].desc), "분석 완료 — %s", HABITS[ch].counter);
        snprintf(pool[O_COUNTER].risk, sizeof(pool[0].risk), "그 코스에 거는 만큼 다르게 오면 뚫린다");
        have[O_COUNTER] = true;
    }
    int top = -1, tk = 0;
    for (int pos = 1; pos <= 6; pos++) {
        int pi = oc[pos];
        if (coach->opp_kills[pi] > tk) { tk = coach->opp_kills[pi]; top = pi; }
    }
    if (top >= 0) {
        card(&pool[O_FOCUS], O_FOCUS, "수비", top, -1, 5);
        snprintf(pool[O_FOCUS].title, sizeof(pool[0].title), "%s 집중 마크", P(o, top)->name);
        snprintf(pool[O_FOCUS].desc, sizeof(pool[0].desc), "이번 세트 %d득점. 블로커가 이쪽을 미리 찍는다", tk);
        snprintf(pool[O_FOCUS].risk, sizeof(pool[0].risk), "다른 쪽으로 오면 블로커가 늦는다");
        have[O_FOCUS] = true;
    }
    card(&pool[O_DIG_UP], O_DIG_UP, "수비", -1, -1, 5);
    snprintf(pool[O_DIG_UP].title, sizeof(pool[0].title), "끝까지 걷어 올려라");
    snprintf(pool[O_DIG_UP].desc, sizeof(pool[0].desc), "수비 집중. 디그 성공률 상승");
    snprintf(pool[O_DIG_UP].risk, sizeof(pool[0].risk), "속공을 덜 쓰게 된다");
    have[O_DIG_UP] = true;
    if (!clutch) {
        card(&pool[O_MOOD], O_MOOD, "멘탈", -1, -1, 0);
        snprintf(pool[O_MOOD].title, sizeof(pool[0].title), "괜찮아, 하나씩 가자");
        snprintf(pool[O_MOOD].desc, sizeof(pool[0].desc), "선수들 자신감 회복 (즉시)");
        snprintf(pool[O_MOOD].risk, sizeof(pool[0].risk), "전술 변화는 없다");
        have[O_MOOD] = true;
    }
    // 공격 카드는 지금 상황에 맞는 것이 앞에 온다: 상대 블로킹이 높으면 손 노리기, 수비가 앞으로 나왔으면 길게, 우리 연타가 읽히면 금지
    int atk[7] = {O_FEED, O_FAKE, O_TEMPO, O_AIM, O_DEEP, O_NOTIP, O_TOOL}; float aw[7] = {1.0f, 0.8f, 0.8f, 1.0f, 0.5f, 0.4f, 0.5f};
    {
        float blk = 0, front = 0; int cnt = 0;
        for (int pos = 2; pos <= 4; pos++) blk += player_rating(P(o, oc[pos]), A_BLOCK, 0) / 3;
        for (int pos = 1; pos <= 6; pos++) { const Player *p = P(t, c[pos]); if (p->pos == POS_L || p->pos == POS_S) continue; front += m->shot_seen[t][c[pos]][2]; cnt++; }
        { const int od = T(o)->coach.defense % DEF_COUNT; if (CARD_DEEP_MIDUP ? od == DEF_MIDUP : od != DEF_PERIMETER) aw[4] += 0.6f; }      // 깊은 곳이 비는 것은 한 명이 앞으로 나온 대형이다 (규격 E9)
        if (blk >= 78) aw[6] += 0.6f;
        if (cnt && front / cnt > 0.34f) aw[5] += 0.9f;
        for (int k = 0; k < 7; k++) if (!have[atk[k]]) aw[k] = 0;
    }
    static const int G_DEF[3] = {O_COUNTER, O_FOCUS, O_DIG_UP}, G_SRV[2][3] = {{O_SERVE_TARGET, O_SERVE_HARD, O_MOOD}, {O_SERVE_SAFE, O_SERVE_TARGET, O_SERVE_HARD}};
    int n = 0;
    for (int gi = 0; gi < 3; gi++) {      // 결정적 순간: 공격·수비·서브 / 작전타임: 수비·공격·서브
        if (gi == (clutch ? 0 : 1)) { out[n++] = pool[atk[wpick(aw, 7)]]; continue; }
        const int *g = gi == 2 ? G_SRV[clutch] : G_DEF;
        int avail[3], na = 0;
        for (int k = 0; k < 3; k++) if (have[g[k]]) avail[na++] = g[k];
        if (na == 0) continue;
        int i = 0;
        while (i < na - 1 && avail[0] != O_COUNTER && randf() < 0.3f) i++;      // 새로 읽은 버릇이 있으면 꼭 권한다
        out[n++] = pool[avail[i]];
    }
    return n;
}

bool match_check_decision(Match *m, int h, Decision *d) {
    if (m->finished || !match_is_human(m, h)) return false;
    Team *tm = T(h);
    if (m->run[1 - h] >= 3 && tm->timeouts_left > 0) {
        int n = m->run[1 - h];
        tm->timeouts_left--;
        m->run[1 - h] = 0;
        timeout_effect(m, h);
        d->timeout = true;
        snprintf(d->title, sizeof(d->title), "작전타임 — 상대 %d연속 득점", n);
        d->ncards = make_cards(m, h, false, d->cards);
        return true;
    }
    int pt = match_point_team(m);
    if (pt >= 0 && !(m->offered[h] & (1u << m->set_no))) {
        m->offered[h] |= 1u << m->set_no;
        d->timeout = false;
        snprintf(d->title, sizeof(d->title), "%s %s", pt == h ? "우리" : "상대", match_point_state(m));
        d->ncards = make_cards(m, h, true, d->cards);
        return true;
    }
    return false;
}

void match_apply_order(Match *m, int t, const Card *c) {
    if (c->id == O_MOOD) {
        for (int i = 0; i < 6; i++) player_add_conf(P(t, m->lineup[t][i]), 0.25f);
        player_add_conf(P(t, T(t)->libero), 0.25f);
        return;
    }
    if (c->id == O_COUNTER) { coach_counter(&T(t)->coach, c->pi, c->habit); return; }      // 작전판의 대비와 같은 것
    if (c->id == O_FEED) player_add_conf(P(t, c->pi), 0.15f);
    Order *o = &m->orders[t][c->id];
    o->active = true; o->pi = c->pi; o->habit = c->habit; o->left = c->dur; o->hits = 0; o->hit_rally = -1;
}

void match_mvp(const Match *m, int *team, int *pi) {
    int bp = -1;
    *team = 0; *pi = 0;
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < m->teams[t].n; i++) {
            int pts = m->teams[t].roster[i].st_pts + (t == m->winner ? 3 : 0);
            if (pts > bp) { bp = pts; *team = t; *pi = i; }
        }
}

void match_formation_spots(const Match *m, int team, V2 out[MAX_ROSTER], bool has[MAX_ROSTER]) {
    int c[7];
    match_court_of(m, team, c);
    memset(has, 0, sizeof(bool) * MAX_ROSTER);
    for (int pos = 1; pos <= 6; pos++) { out[c[pos]] = receive_spot_c(m, team, c[pos], c); has[c[pos]] = true; }   // 실제 리시브 대형
}
