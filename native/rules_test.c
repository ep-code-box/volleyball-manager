// 검사: docs/ENGINE_SPEC.md 의 랠리 규칙을 실제 경기에서 매 장 본다 (make -C native rules-check)
// 규칙을 일부러 바꿨으면 문서와 여기를 같이 고친다. 씨앗을 주면 그 경기만: spike_rules 17
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include "host.h"
#include "../nds/source/view.c"
enum { R_DIVE, R_STAY, R_SIDE, R_SIX, R_APEX, R_SERVE, R_NETHAND, R_CALM, R_FARHIT, R_DEF, R_DEFSV, R_RISE, R_RISE_DS, R_TURN, R_BLKFACE, R_BLKRUN, R_FAST, R_PRE, R_HITV, R_FLOW, R_SWING, R_UPHIT, R_THRU, R_ROLLRUN, R_ROLLHIP, R_ROLLEND, R_N };
static const char *NAME[R_N] = {"M1 가까운 공에 몸을 날림", "M2 받은 자세로 미끄러짐", "M3 상대 코트로 넘어감", "P1 코트 위가 여섯 명이 아님", "B2 공이 너무 높이 솟음", "P2 서버가 끝줄 안에서 침", "B3 네트 아래에서 넘어간 손으로 받음", "G5 공이 떴는데 공을 안 다루는 선수가 뜀", "N7 전위 공격을 네트에서 3.5m 넘게 떨어져 뜸", "N8 랠리 중 서두르지 않아 공격 순간 수비 자리를 1.5m 넘게 비움", "N8 서브 직후 서두르지 않아 공격 순간 수비 자리를 1.5m 넘게 비움",
    "N9 받는 자세에서 걸음으로 넘어가며 엉덩이가 한 장에 6cm 넘게 솟음 (PC)", "N9 받는 자세에서 걸음으로 넘어가며 엉덩이가 1/60초에 6cm 넘게 솟음 (DS)", "N9 받는 자세에서 걸음으로 넘어가며 몸이 한 장에 6도 넘게 돎", "N10 블로킹하고 곧 때리는 선수가 네트를 100도 넘게 등짐",
    "N11 블로킹하고 곧 때리는 선수가 서 있다 뜸 (뜨기 전 0.3초 초속 2.5m 미만)", "N12 공을 안 다루는 수비 선수가 너무 빨리 뜀 (초속 6.3m, 서브 넣고 들어오는 선수 5.8m, 방금 일어선 선수 4.3m)",
    "M8 몸을 날리는 디그: 접촉 0.25초 전에 이미 낮은 자세", "M8 몸을 날리는 디그: 접촉하는 장이 느림 (구르기·슬라이딩 초속 3m, 한 팔 뻗기 2m)", "M8 몸을 날리는 디그: 접촉 앞뒤 한 장에 속력이 초속 1m 넘게 바뀌거나 닿은 뒤 다시 빨라짐",
    "M9 받는 팔이 접촉 앞 0.1초에 35cm 도 안 움직임", "M9 접촉할 때 손이 위로 초속 2m 로 올라가지 않음", "M9 접촉 뒤 0.1초에 손이 25cm 위로 따라 올라가지 않음", "M10 구르기: 1.3m 도 안 달려가고 구르거나 네트 쪽으로 구름", "M11 구르기: 쳐올린 뒤 골반이 다시 솟거나(2cm) 0.20초까지 바닥에 안 붙음(20cm)", "M11 구르기가 꼭 뒤돌아선 채(10도 안) 끝나지 않음"};
static int n[R_N], seen[R_N];
static void rule(int r, bool ok, int f, int t, int i, float v) {
    seen[r]++;
    if (!ok && n[r]++ < 4) printf("  어김 %s: 장면 %d 팀%d 선수%d 값 %.2f\n", NAME[r], f, t, i, v);
}
// N8: 상대가 공을 때리는 순간 후위 수비(1·5·6번 자리, 리베로 포함)가 엔진이 결과를 낼 때 본 수비 자리에 있나.
// 엔진이 본 자리 = engine.c 가 결과를 낼 때 쓰는 식(stand3)과 같다: 토스 전 자리(ST_WAIT)에서 수비 자리(ST_DEFEND) 쪽으로 (토스 시간 - 0.12초) × 초속 4.2m 까지만 옮기고 찍은 코스로 기운다.
// 공격 옆 위치는 엔진이 계산한 토스 도착점(z)으로 잰다: 화면은 공이 닿는 손 자리로 b->to 를 고치므로 고치기 전 값을 따로 적어 둔다
#define DEF_OFF 1.5f      // 이보다 멀면 벗어난 것 (m)
static V3 def_spot(int t, int pi, const Beat *sb, float z) {
    V3 o = match_world(t, 0, 0, 0), w = match_world(t, 0, 1, 0);
    float ay = (z - o.z) * (w.z - o.z);
    V2 a = match_stand(&M, t, pi, ST_WAIT, 0), b = match_stand(&M, t, pi, ST_DEFEND, ay);
    float dx = b.x - a.x, dy = b.y - a.y, d = sqrtf(dx * dx + dy * dy), reach = maxf(0, sb->dur - 0.12f) * 4.2f;
    if (d > reach) { float k = reach / d; b = v2(a.x + dx * k, a.y + dy * k); }
    b = match_lean(&M, t, pi, b, sb->lean, ay);
    return match_world(t, b.x, b.y, 0);
}
// 서 있다가 출발해 sec 초 동안 갈 수 있는 거리: ACCEL 로 빨라져 그 선수의 최고 속력 v 까지 (update_players 의 걸음과 같은 수치)
static float can_go(float sec, float v) { float ta = v / ACCEL; return sec <= 0 ? 0 : sec < ta ? 0.5f * ACCEL * sec * sec : v * sec - v * v / (2.0f * ACCEL); }
static int def_n[2], def_off[2];      // [0 랠리 중, 1 서브 직후] 잰 횟수, 벗어난 수
// N8 과 N12 는 같은 상한을 쓴다: 토스가 올라 수비 자리로 재촉하는 걸음은 초속 6.0m(서브를 넣고 들어오는 선수 5.5m, 몸을 날려 받고 방금 일어선 선수 4.0m)까지다.
// 그래서 N8 의 "닿을 수 있었나"와 "힘껏 뛰었나"도 선수 최고 속력이 아니라 그 상한으로 잰다.
// 숫자는 규격(docs/ENGINE_SPEC.md G5·N8·N12)의 것을 여기 그대로 적는다. view.c 의 상수(HURRY_V 등)를 가져다 쓰면 코드의 값을 올려도 검사가 따라 올라가 걸리지 않는다
#define S_CALM 2.2f        // G5: 받은 공이 떠 있는 동안 자리를 고치는 걸음
#define S_SERVER_IN 4.0f   // G5: 서브를 넣고 끝줄 밖에서 들어오는 걸음
#define S_HURRY 6.0f       // N8: 토스가 오른 뒤 재촉 상한
#define S_HURRY_SV 5.5f    // N8: 서브를 넣고 들어오던 선수의 재촉 상한
#define S_HURRY_UP 4.0f    // G5·N8: 몸을 날려 받고 방금 일어선 선수 (일어선 뒤 S_UP_T 초)
#define S_UP_T 1.0f
#define S_FAST 6.3f        // N12: 공을 안 다루는 수비 선수의 속력 한도
#define S_FAST_SV 5.8f     // N12: 서브를 넣고 들어오는 선수
#define S_FAST_UP 4.3f     // N12: 방금 일어선 선수
// ── N9~N12: 화면에 그려진 몸으로 잰다 (view_drawn). 엉덩이 높이는 동작 자료(motion.bin)에서 읽는다
#define MAXC 96
static struct { char name[17]; int n, w, loop; float *k; } clip[MAXC];
static int nclip, arm_bone[9];
static const char *ARM_NAME[9] = {"J_Bip_C_Hips", "J_Bip_C_Spine", "J_Bip_C_Chest", "J_Bip_C_UpperChest", "J_Bip_L_Shoulder", "J_Bip_L_UpperArm", "J_Bip_L_LowerArm", "J_Bip_L_Hand", "J_Bip_L_Middle1"};
static void load_motion(void) {
    FILE *f = fopen("../assets/player3d/motion.bin", "rb"); uint32_t h[2], lk[2]; assert(f);
    fread(h, 4, 2, f);
    for (uint32_t b = 0; b < h[1]; b++) { char nm[33] = {0}; fread(nm, 1, 32, f); for (int k = 0; k < 9; k++) if (!strcmp(nm, ARM_NAME[k])) arm_bone[k] = b; }
    nclip = h[0]; assert(nclip <= MAXC);
    for (int c = 0; c < nclip; c++) {
        fread(clip[c].name, 1, 16, f); fread(lk, 4, 2, f);
        clip[c].loop = lk[0]; clip[c].n = lk[1]; clip[c].w = 4 + 4 * h[1]; clip[c].k = malloc(4 * clip[c].n * clip[c].w);
        fread(clip[c].k, 4, clip[c].n * clip[c].w, f);
    }
    fclose(f);
}
static int clip_of(int c) {      // 화면의 동작 번호 → motion.bin 의 번호 (위·아래로 걷는 그림은 같은 걸음이다)
    static const int base[] = {M3_WALK, M3_WALK, M3_JOG, M3_JOG, M3_SET, M3_SET, M3_SETFAST, M3_SETFAST, M3_BACKSET, M3_BACKSET, M3_JSET, M3_JSET, M3_JSETFAST, M3_JSETFAST, M3_JBACKSET, M3_JBACKSET};
    c = c >= M3_LUNGE ? c - M3_LUNGE + M3_MOVES : c >= M3_WALK_UP ? base[c - M3_WALK_UP] : c;
    return c < 0 || c >= nclip ? -1 : c;
}
static bool gait_clip(int c) { c = clip_of(c); return c >= 0 && clip[c].loop; }      // 걷기·뛰기·서 있기·옆걸음처럼 되풀이되는 동작
static float hip_y(int c, float t) {      // 그 동작의 그 시각에 엉덩이 높이 (m)
    c = clip_of(c); if (c < 0) return 1;
    int i = 0; while (i + 1 < clip[c].n && clip[c].k[(i + 1) * clip[c].w] <= t) i++;
    float a = clip[c].k[i * clip[c].w + 2];
    if (i + 1 < clip[c].n) { float t0 = clip[c].k[i * clip[c].w], t1 = clip[c].k[(i + 1) * clip[c].w], b = clip[c].k[(i + 1) * clip[c].w + 2]; if (t1 > t0) a += (b - a) * clampf((t - t0) / (t1 - t0), 0, 1); }
    return a;
}
// M9: 받는 손(왼손)이 몸에 대해 어디 있나. motion.bin 의 뼈 회전을 골반에서 손까지 이어 푼다.
// 뼈 사이 거리는 선수 모델(nds/art/model3d/player_v16.glb)의 것을 옮겨 적었다. 모델이 바뀌면 아래 self_check 가 hand3d_data.h 와 견줘 알려 준다
static const V3 ARM[9] = {{0, 0, 0}, {0, 0.0515f, 0.0124f}, {0, 0.1118f, 0.0030f}, {0, 0.1065f, -0.0145f}, {0.0216f, 0.1046f, -0.0297f}, {0.0762f, 0.0095f, 0}, {0.2332f, 0.0012f, 0}, {0.2236f, 0, 0.0004f}, {0.0653f, 0.0082f, 0.0023f}};      // ARM_NAME 순서
static void qmul(const float *a, const float *b, float *o) { float r[4] = {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1], a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0], a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3], a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]}; memcpy(o, r, 16); }
static V3 qrot(const float *q, V3 v) { float p[4] = {v.x, v.y, v.z, 0}, c[4] = {-q[0], -q[1], -q[2], q[3]}, t[4]; qmul(q, p, t); qmul(t, c, t); return v3(t[0], t[1], t[2]); }
static V3 hand_at(int c, float t, V3 *hip) {      // 화면 크기(m)로. *hip = 골반 자리
    c = clip_of(c); if (c < 0) { *hip = v3(0, 0, 0); return *hip; }
    int i = 0; while (i + 1 < clip[c].n && clip[c].k[(i + 1) * clip[c].w] <= t) i++;
    const float *a = clip[c].k + i * clip[c].w, *b = i + 1 < clip[c].n ? a + clip[c].w : a; float u = b > a ? clampf((t - a[0]) / (b[0] - a[0]), 0, 1) : 0, Q[4] = {0, 0, 0, 1};
    V3 p = *hip = v3(lerpf(a[1], b[1], u), lerpf(a[2], b[2], u), lerpf(a[3], b[3], u));
    for (int k = 0; k < 9; k++) {
        V3 d = qrot(Q, v3(ARM[k].x, ARM[k].y, ARM[k].z)); p = v3(p.x + d.x, p.y + d.y, p.z + d.z);
        float q[4], l = 0; const float *qa = a + 4 + 4 * arm_bone[k], *qb = b + 4 + 4 * arm_bone[k]; float dot = qa[0]*qb[0] + qa[1]*qb[1] + qa[2]*qb[2] + qa[3]*qb[3];
        for (int j = 0; j < 4; j++) { q[j] = qa[j] * (1 - u) + qb[j] * (dot < 0 ? -u : u); l += q[j] * q[j]; }
        for (int j = 0; j < 4; j++) q[j] /= sqrtf(l);
        qmul(Q, q, Q);
    }
    *hip = v3(hip->x * BODY_SCALE, hip->y * BODY_SCALE, hip->z * BODY_SCALE); return v3(p.x * BODY_SCALE, p.y * BODY_SCALE, p.z * BODY_SCALE);
}
static void self_check(void) {
    V3 hip, h = hand_at(M3_DIVE, 0, &hip);      // hand3d_data.h 는 손바닥에서 공 반지름만큼 떨어진 공 중심이다
    float d = sqrtf(powf(h.z / BODY_SCALE - HAND3D[M3_DIVE][0], 2) + powf(h.y / BODY_SCALE - HAND3D[M3_DIVE][1], 2) + powf(h.x / BODY_SCALE - HAND3D[M3_DIVE][2], 2));
    if (d > 0.13f) { printf("선수 모델의 뼈 길이가 rules_test.c 의 ARM 과 다르다 (손 자리 차이 %.2fm)\n", d); exit(2); }
}
// M8·M9 에 쓰는 지난 장면들: 화면에 그려진 동작과 걸음
#define HIST 128
typedef struct { uint8_t clip, on; float now, v; } Past;
static Past past[2][MAX_ROSTER][HIST];
static struct { int hit, an; } fly[2][MAX_ROSTER];
static int fly_n, fly_kind[4]; static float fly_v = 99, fly_dv, fly_sw = 99, fly_up = 99, fly_th = 99;
// 선수마다 기억하는 것. 받는 동작은 끝까지 가도 반쯤 웅크린 채라(엉덩이 0.59~0.79m, 걸음은 1.0m) 걸음으로 바뀌는 장의 높이 차는 그리는 쪽이 이어 붙여 메운다.
// 그래서 엉덩이 높이는 두 판이 저마다 그리는 대로 잰다: 동작이 바뀌면 앞 자세에서 0.10초(일어서는 높이만큼 더, 0.25초까지)에 걸쳐 이어진다.
//  PC: scripts/players3d.gd 의 BLEND 식을 여기 옮겨 적었다 (GDScript 라 불러 쓸 수 없다)
//  DS: live3d.c 의 pose() 가 쓰는 r3d.h 의 r3_blend_len()·r3_blend_mix() 를 그대로 부른다. 시간을 1/60초로 세므로 초당 60장([0])으로도 30장([1])으로도 잰다
typedef struct { int clip, seen, len, t0, from, pos; } DsHip;      // 지금 동작, 마지막으로 그린 장면, 잇는 시간·시작한 장면 (1/60초), 앞 자세·그려진 높이 (1/4096 m)
typedef struct {
    int clip, seen; float blend, len, from, pos;      // 이어 붙이기: 지금 동작, 마지막으로 그린 장면, 섞인 정도·걸리는 시간, 앞 자세의 높이, 그려진 높이
    DsHip ds[2]; float raw;                           // DS 식으로 그린 높이, 이어 붙이기 전(동작 자료 그대로)의 높이
    float th; int dclip; bool drawn;                  // 앞 장면에 그려진 몸 방향·동작
    int n9;                                           // N9: 받는 자세에서 걸음으로 넘어간 뒤 지켜보는 마지막 장면 (0 = 없음)
    int land, hitk; float dev;                        // N10·N11: 블로킹 착지 장면(-1 = 없음), 때릴 비트, 네트 쪽에서 가장 많이 벗어난 각도
    V3 tr[19];                                        // 지난 0.3초의 자리
    int up;                                           // 몸을 날린 동작이 마지막으로 보인 장면
    int busy;                                         // 공을 다루거나 곧 다룰 선수였던 마지막 장면
} Mv;
static Mv mv[2][MAX_ROSTER];
static float roll_bump, roll_sit, roll_end;
static void roll_check(void) {      // M11: 구르기는 경기마다 나오지는 않으므로 동작 자료를 그대로 잰다. 접촉 뒤 0.10~0.55초에 골반은 내려가기만 하고, 0.20초에는 이미 바닥에 붙어 있다
    float low = 9; roll_sit = hip_y(M3_DIGROLL, 0.20f);
    for (int k = 6; k <= 33; k++) { float h = hip_y(M3_DIGROLL, k / 60.0f); low = minf(low, h); roll_bump = maxf(roll_bump, h - low); rule(R_ROLLHIP, h - low <= 0.02f && (k < 12 || h <= 0.20f), k, -1, -1, h * 100); }
    V3 e[2]; for (int k = 0; k < 2; k++) { int c = clip_of(k ? M3_LUNGE : M3_DIGROLL); e[k] = qrot(clip[c].k + (clip[c].n - 1) * clip[c].w + 4 + 4 * arm_bone[0], v3(0, 0, 1)); }
    roll_end = atan2f(-e[0].x * e[1].z + e[0].z * e[1].x, -e[0].x * e[1].x - e[0].z * e[1].z) * 57.3f; rule(R_ROLLEND, absf(roll_end) <= 10, 0, -1, -1, roll_end);      // 다른 디그가 끝나는 준비 자세와 꼭 반 바퀴 차이여야 한다: view.c 가 그렇게 보고 다음 방향을 잇는다 (st->rolled)
}
static int n9_n, blk_n, blk_run_n; static float n9_hip, n9_ds[2], n9_raw, n9_turn, blk_dev, blk_slow = 99, fast_def, fast_sv, fast_up;
int main(int argc, char **argv) {
    r3_gpu = r3_models = 1; load_motion(); self_check(); roll_check(); view_drawn_on = true; host_init(1, argc > 1 ? atoi(argv[1]) : 17);
    for (int t = 0; t < 2; t++) for (int i = 0; i < MAX_ROSTER; i++) { mv[t][i].clip = mv[t][i].land = mv[t][i].ds[0].clip = mv[t][i].ds[1].clip = -1; mv[t][i].up = -999; }
    static float at0[2][MAX_ROSTER]; static int up8[MAX_ROSTER];
    static int an0[2][MAX_ROSTER], blk[2][MAX_ROSTER]; static float jt0[2][MAX_ROSTER]; static V3 p0[2][MAX_ROSTER]; int ph0 = -1, bi0 = -1; bool rp0 = false;
    static float z0[MAX_BEATS], d8[MAX_ROSTER], v8[MAX_ROSTER], sv_v, sv_d; static V3 e8[MAX_ROSTER]; static int fr8, free8[MAX_ROSTER], set8 = -1;      // N8: 화면이 고치기 전 비트 도착점, 토스가 뜬 순간 수비 자리까지 거리·토스 동안 낸 최고 속력·그 자리, 토스 동안 지난 장면·발이 자유로웠던 장면, 재는 토스 비트. 서버가 받은 공이 떠 있는 동안 낸 최고 속력·토스가 뜬 순간 기다리는 자리까지 거리
    for (int f = 0; f < 40000; f++) {
        unsigned d = f == 10 ? 128 : f == 20 ? 1 : f == 120 ? 8 : 0;
        if (phase == PH_DECIDE && f % 30 == 0) d = 1;
        if (f > 200 && phase == PH_END && f % 120 == 0) d = 8;
        if (!replay_on) for (int k = phase == PH_PLAY ? bi + 1 : 0; k < R.nbeats; k++) z0[k] = R.beats[k].to.z;      // 화면은 시작하는 비트의 도착점만 고친다 (start_beat)
        memset(view_drawn, 0, sizeof view_drawn);
        host_frame(d, d, -1, -1, 0);
        bool play = f > 300 && phase == PH_PLAY && ph0 == PH_PLAY && !replay_on && !rp0;
        // N8: 토스 비트가 시작되면 수비 팀 후위가 엔진 수비 자리에서 얼마나 떨어져 있는지 적어 두고, 공격 비트가 시작되는 순간(공격수가 때리는 때) 다시 잰다.
        //  벗어남 = 그 순간 DEF_OFF 넘게 떨어져 있다. 실패 = 벗어났는데 ① 닿을 수 있었고: 토스가 뜬 순간의 거리에서 DEF_OFF 를 뺀 만큼을, 토스 동안 발이 자유로웠던 시간(동작·점프 중이 아닌 시간)에
        //  서 있다가 출발해 그 선수의 최고 속력으로 갈 수 있었다 ② 그런데도 힘껏 뛰지 않았다: 토스 동안 낸 최고 속력이 그 선수 최고 속력 - 0.3 에 못 미친다.
        //  뛰어도 못 닿는 것(속공 토스, 반격 직전 멀리 있던 선수)과 힘껏 뛰었지만 동료를 비켜 도느라 늦은 것은 벗어난 수에만 든다.
        //  서버는 하나 더 본다: 서브 직후 벗어났는데, 토스가 뜬 순간 기다리는 자리(ST_WAIT)까지 DEF_OFF 넘게 남았고 받은 공이 떠 있는 동안 SERVER_IN_V - 0.3 까지도 내지 않았으면(걸어 들어왔으면) 실패다
        if (phase != PH_PLAY || bi < set8) set8 = -1;
        if (play && bi == 1 && R.beats[1].kind == BK_PASS) { PState *sv = &ps[R.serving][R.server]; if (bi0 != 1) sv_v = 0; if (sv->an == AN_NONE && sv->cs > sv_v) sv_v = sv->cs; }
        if (play && bi != bi0 && R.beats[bi].kind == BK_SET && bi + 1 < R.nbeats && R.beats[bi + 1].kind == BK_ATTACK) {
            int t = 1 - R.beats[bi].team; set8 = bi; fr8 = 0;
            for (int q = 0; q < 3; q++) {
                int i = R.lineup[t][q ? q + 4 : 1]; e8[i] = def_spot(t, i, &R.beats[bi], z0[bi]); free8[i] = 0; v8[i] = 0; up8[i] = f - mv[t][i].up <= S_UP_T * 60;
                d8[i] = hypotf(p0[t][i].x - e8[i].x, p0[t][i].z - e8[i].z);
                if (bi == 2 && t == R.serving && i == R.server) { V2 w = match_stand(&M, t, i, ST_WAIT, 0); V3 w3 = match_world(t, w.x, w.y, 0); sv_d = hypotf(p0[t][i].x - w3.x, p0[t][i].z - w3.z); }
            }
        }
        if (play && set8 >= 0 && bi == set8) { int t = 1 - R.beats[bi].team; fr8++; for (int q = 0; q < 3; q++) { int i = R.lineup[t][q ? q + 4 : 1]; free8[i] += ps[t][i].an == AN_NONE && ps[t][i].jt < 0; if (ps[t][i].cs > v8[i]) v8[i] = ps[t][i].cs; if (diving_anim(ps[t][i].an)) up8[i] = 1; } }
        if (play && set8 >= 0 && bi == set8 + 1 && bi != bi0) {
            const Beat *sb = &R.beats[set8]; int t = 1 - sb->team, sv = bi == 3 && t == R.serving;
            for (int q = 0; q < 3; q++) {
                int i = R.lineup[t][q ? q + 4 : 1]; PState *s = &ps[t][i];
                if (!s->on || s->leaving) continue;
                float de = hypotf(p0[t][i].x - e8[i].x, p0[t][i].z - e8[i].z), run = minf(quirk_of(&M.teams[t].roster[i]).run, up8[i] ? S_HURRY_UP : sv && i == R.server ? S_HURRY_SV : S_HURRY);      // 이 선수가 이 토스 동안 낼 수 있던 가장 빠른 걸음 (N12 의 상한)
                bool off = de > DEF_OFF, slack = d8[i] - DEF_OFF <= can_go(sb->dur * free8[i] / (fr8 > 0 ? fr8 : 1), run) && v8[i] < run - 0.3f;
                bool walked = sv && i == R.server && R.beats[1].kind == BK_PASS && sv_d > DEF_OFF && sv_v < S_SERVER_IN - 0.3f;
                def_n[sv]++; def_off[sv] += off;
#ifdef RULES_DBG
                if (off && (slack || walked)) printf("    [N8] 장면 %d 팀%d 선수%d 벗어남 %.2f 토스 때 거리 %.2f 토스 %.2f초 자유 %d/%d 최고 %.1f 상한 %.1f 서버 %d 일어섬 %d 자리 %.1f %.1f → %.1f %.1f\n", f, t, i, de, d8[i], sb->dur, free8[i], fr8, v8[i], run, sv, up8[i], p0[t][i].x, p0[t][i].z, e8[i].x, e8[i].z);
#endif
                rule(sv ? R_DEFSV : R_DEF, !(off && (slack || walked)), f, t, i, de);
            }
            set8 = -1;
        }
        for (int t = 0; t < 2; t++) {
            int on = 0;
            for (int i = 0; i < MAX_ROSTER; i++) {
                PState *s = &ps[t][i]; on += s->on && !s->leaving;
                if (play && s->on && !s->leaving) {
                    float mx = s->pos.x - p0[t][i].x, mz = s->pos.z - p0[t][i].z, m = sqrtf(mx * mx + mz * mz), tx = s->to.x - s->pos.x, tz = s->to.z - s->pos.z;      // 동작은 이동을 끝낸 뒤 정한다
                    if (diving_anim(s->an) && !diving_anim(an0[t][i])) rule(R_DIVE, sqrtf(tx * tx + tz * tz) >= 1.19f, f, t, i, sqrtf(tx * tx + tz * tz));
                    if (receiving_anim(s->an) && !diving_anim(s->an) && s->an == an0[t][i] && s->at > 0.05f && s->at < up_at(s->an)) rule(R_STAY, m < 0.03f, f, t, i, m);
                    if (blocking_anim(s->an)) blk[t][i] = f;
                    Mv *q = &mv[t][i]; const Drawn *dn = &view_drawn[t][i];
                    if (diving_anim(s->an)) q->up = f;
                    // N10·N11: 블로킹하고 내려온 선수가 세 박자 안(받고·올리고·때린다)에 때리면, 착지에서 뜰 때까지 지켜본다
                    if (blocking_anim(an0[t][i]) && jt0[t][i] >= 0 && s->jt < 0) {
                        q->land = -1;
                        for (int k = bi + 1; k <= bi + 3 && k < R.nbeats; k++) {
                            if (R.beats[k].team != t || R.beats[k].pi != i || R.beats[k].kind == BK_BLOCK || R.beats[k].kind == BK_TOUCH) continue;
                            if (R.beats[k].kind == BK_ATTACK && R.beats[k - 1].kind == BK_SET) { q->land = f; q->hitk = k; q->dev = 0; }
                            break;
                        }
                    }
                    if (q->land >= 0 && bi > q->hitk) q->land = -1;
                    if (q->land >= 0 && dn->on) q->dev = maxf(q->dev, absf(remainderf(dn->th - (side(t) == 0 ? 0 : 3.14159265f), 6.2831853f)) * 57.29578f);
                    if (q->land >= 0 && s->jt >= 0 && jt0[t][i] < 0 && !blocking_anim(s->an)) {      // 때리러 떴다
                        float T = (f - q->land) / 60.0f + 0.34f, v = 0;
                        for (int k = 0; k < 18; k++) { const V3 a = q->tr[(f - k + 18) % 19], b = q->tr[(f - k + 17) % 19]; v += hypotf(a.x - b.x, a.z - b.z); }
                        v /= 0.3f;
                        blk_n++; blk_dev = maxf(blk_dev, q->dev);
                        rule(R_BLKFACE, q->dev <= 100.0f, f, t, i, q->dev);
                        if (T >= 0.9f) { blk_run_n++; blk_slow = minf(blk_slow, v); rule(R_BLKRUN, v >= 2.5f, f, t, i, v); }
#ifdef RULES_DBG
                        if (T >= 0.9f && v < 2.5f) printf("    [N11] 장면 %d 팀%d 선수%d 착지 %d T %.2f 속력 %.1f 뜬 자리 %.2f %.2f\n", f, t, i, f - (int)((T - 0.34f) * 60 + 0.5f), T, v, s->pos.x, s->pos.z);
#endif
                        q->land = -1;
                    }
                    // N9: 받는 자세(리시브·디그·몸을 날려 받기)가 걸음으로 바뀐 장면부터 0.5초 동안, 그려진 엉덩이 높이와 몸 방향이 한 장에 얼마나 바뀌나
                    if (dn->on) {
                        float h = hip_y(dn->clip, dn->now), was = q->pos;
                        if (q->clip != dn->clip) { q->blend = q->clip < 0 || q->seen < f - 3 ? 1 : 0; q->from = q->pos; q->len = 0.10f + clampf(h - q->from - 0.1f, 0, 0.3f) * 0.5f; q->clip = dn->clip; }
                        q->seen = f; q->blend = minf(1, q->blend + (1.0f / 60) / q->len);
                        float w = q->blend * q->blend * (3 - 2 * q->blend); q->pos = w < 1 ? q->from + (h - q->from) * w : h;
                        // DS: 화면을 그리는 장면마다 (초당 60장이면 매 장면, 30장이면 두 장면에 한 번) live3d.c 의 pose() 와 같은 순서로
                        float dsd[2] = {0, 0};      // 이번 화면에서 엉덩이가 1/60초에 바뀐 높이 (m)
                        for (int r = 0; r < 2; r++) {
                            DsHip *e = &q->ds[r]; const int step = r + 1, hi = (int)(h * 4096);
                            if (f % step) continue;
                            const int was_i = e->pos; const bool cont = e->clip >= 0 && e->seen == f - step;
                            if (e->clip != dn->clip) {
                                e->len = 0;
                                if (e->clip >= 0 && e->seen + 3 * step >= f) { e->from = e->pos; e->len = r3_blend_len(hi - e->from); e->t0 = f - step; }
                                e->clip = dn->clip;
                            }
                            e->seen = f;
#ifdef N9_DS_OLD      // 고치기 전 live3d.c: 높이와 상관없이 세 화면 동안 고르게 이었다 (이 검사가 그것을 잡는지 볼 때만 쓴다)
                            if (e->len) e->len = e->t0 == f - step ? 3 : e->len - 1;
                            const int mix = e->len * 1024;
#else
                            const int mix = e->len ? r3_blend_mix(f - e->t0, e->len) : 0;
                            if (!mix) e->len = 0;
#endif
                            e->pos = hi + (((e->from - hi) * mix) >> 12);
                            if (cont) dsd[r] = absf((e->pos - was_i) / 4096.0f) / step;
                        }
                        const float raw0 = q->raw; q->raw = h;
                        if (q->drawn && gait_clip(dn->clip) && !gait_clip(q->dclip) && (receiving_anim(an0[t][i]) || diving_anim(an0[t][i])) && at0[t][i] > 0) { q->n9 = f + 30; n9_n++; n9_raw = maxf(n9_raw, absf(h - raw0)); }
                        if (q->n9 && (!gait_clip(dn->clip) || f > q->n9)) q->n9 = 0;
                        if (q->n9 && q->drawn) {
                            float dh = absf(q->pos - was), a = absf(remainderf(dn->th - q->th, 6.2831853f)) * 57.29578f;
                            if (q->dclip == M3_DIGROLL) a = minf(a, absf(a - 180));      // 구르기는 뒤돌아선 채 끝나고 다음 동작이 그 방향을 이어받는다
                            n9_hip = maxf(n9_hip, dh); n9_turn = maxf(n9_turn, a);
                            for (int r = 0; r < 2; r++) { n9_ds[r] = maxf(n9_ds[r], dsd[r]); rule(R_RISE_DS, dsd[r] <= 0.06f, f, t, i, dsd[r] * 100); }
                            rule(R_RISE, dh <= 0.06f, f, t, i, dh * 100); rule(R_TURN, a <= 6.05f, f, t, i, a);
                        }
                    } else q->n9 = 0;
                    q->drawn = dn->on; q->th = dn->th; q->dclip = dn->clip;
                    const Beat *b = &R.beats[bi]; bool idle = f - blk[t][i] > 120 && bi + 1 < R.nbeats && bi == bi0 && s->an == AN_NONE && an0[t][i] == AN_NONE;      // 공을 만지거나 곧 만질 사람, 블로킹하고 내려와 물러나는 사람은 뺀다. 자리를 고치는 선수뿐 아니라 제자리로 돌아가는 선수도 잰다
                    for (int k = bi; k <= bi + 2 && k < R.nbeats; k++) if (R.beats[k].team == t && R.beats[k].pi == i) idle = false;
                    if (idle && (b->kind == BK_PASS || b->kind == BK_DIG || b->kind == BK_FREE) && bt > 0.4f) rule(R_CALM, s->cs < (bi == 1 && t == R.serving && i == R.server ? S_SERVER_IN : S_CALM) + 0.3f, f, t, i, s->cs);      // 서브를 넣고 들어오는 선수만 가볍게 뛴다
                    rule(R_SIDE, side(t) == 0 ? s->pos.x < 0 : s->pos.x > 0, f, t, i, s->pos.x);
                    // N12: 공을 안 다루는 수비 선수의 속력. 공을 받으러 가는 선수·블로커(막고 내려와 물러나는 선수까지)·곧 공을 만질 선수는 뺀다
                    {   int own = -1; bool soon = false, decoy = false, sv = t == R.serving && i == R.server && bi <= 2 && R.beats[0].kind == BK_SERVE;
                        for (int k = bi + 1; k < R.nbeats; k++) if (R.beats[k].kind != BK_BLOCK && R.beats[k].kind != BK_TOUCH && R.beats[k].pi >= 0) { own = R.beats[k].team; break; }
                        for (int k = bi; k <= bi + 3 && k < R.nbeats; k++) if (R.beats[k].team == t && R.beats[k].pi == i) soon = true;
                        if (R.beats[bi].kind == BK_ATTACK && R.beats[bi].team == t) for (int pos = 2; pos <= 4; pos++) if (R.lineup[t][pos] == i) decoy = true;      // 같이 도움닫기한 전위 (미끼): 공격이 날아가는 동안 뛰어든 걸음을 마저 딛는다
                        if (!(s->an == AN_NONE && an0[t][i] == AN_NONE && s->jt < 0 && !soon && !decoy)) q->busy = f;      // 공을 다루던 걸음을 늦추는 0.3초는 재지 않는다
                        else if (f - q->busy > 18 && bi + 1 < R.nbeats) {
                            bool def = own >= 0 && own != t && f - blk[t][i] > 120, up = f - q->up <= S_UP_T * 60;
                            if (def) fast_def = maxf(fast_def, s->cs);
                            if (def && sv) fast_sv = maxf(fast_sv, s->cs);
                            if (up) fast_up = maxf(fast_up, s->cs);
#ifdef RULES_DBG
                            if ((def || up) && s->cs > (up ? S_FAST_UP : sv ? S_FAST_SV : S_FAST) && n[R_FAST] < 40) printf("    [N12] 장면 %d 팀%d 선수%d 속력 %.1f 비트 %d 종류 %d bt %.2f/%.2f own %d 서버 %d 일어섬 %d run %d spd %.1f 블록뒤 %d 남은 %.1f\n", f, t, i, s->cs, bi, R.beats[bi].kind, bt, R.beats[bi].dur, own, sv, up, s->run, s->spd, f - blk[t][i], hypotf(s->to.x - s->pos.x, s->to.z - s->pos.z));
#endif
                            if (def || up) rule(R_FAST, s->cs <= (up ? S_FAST_UP : sv ? S_FAST_SV : S_FAST), f, t, i, s->cs);
                        }
                    }
                    if (s->jt >= 0 && jt0[t][i] < 0)      // 방금 떴다: 앞줄 공격(왼쪽·오른쪽·속공)이면 네트 가까이에서 떠야 한다. 받은 자리에 서 있다 끌려가며 뜨면 걸린다
                        for (int k = bi; k <= bi + 1 && k < R.nbeats; k++) if (R.beats[k].kind == BK_ATTACK && R.beats[k].team == t && R.beats[k].pi == i && (R.beats[k].akind == AK_LEFT || R.beats[k].akind == AK_RIGHT || R.beats[k].akind == AK_QUICK)) { rule(R_FARHIT, absf(s->pos.x) <= 3.5f, f, t, i, absf(s->pos.x)); break; }
                }
                // M8·M9·M10: 몸을 날리는 디그 넷. 접촉하는 장(비트가 넘어가는 장)과 그 앞 0.25초, 그 뒤를 화면에 그려진 대로 본다
                if (!replay_on) {
                    Past *h = past[t][i]; const Drawn *dn = &view_drawn[t][i]; const int a = s->an; const float v = hypotf(s->pos.x - p0[t][i].x, s->pos.z - p0[t][i].z) * 60;
                    h[f % HIST] = (Past){(uint8_t)dn->clip, dn->on && s->on && phase == PH_PLAY, dn->now, v};
                    if (play && bi != bi0 && s->on && s->toucher && R.beats[bi].team == t && R.beats[bi].pi == i && (diving_anim(a) || a == AN_DIGSIDE)) {
                        const Past *e = &h[(f - 15 + HIST) % HIST]; float need = a == AN_DIGSIDE ? 2.0f : 3.0f, dv = absf(v - h[(f - 1) % HIST].v);
                        fly[t][i].hit = f; fly[t][i].an = a; fly_n++; fly_kind[a == AN_DIVEROLL ? 0 : a == AN_DIGSIDE ? 1 : a == AN_PANCAKE ? 2 : 3]++;
                        if (e->on) rule(R_PRE, gait_clip(e->clip), f, t, i, e->clip);
                        fly_v = minf(fly_v, v - need); fly_dv = maxf(fly_dv, dv); rule(R_HITV, v >= need - 0.01f, f, t, i, v); rule(R_FLOW, dv <= 1.0f, f, t, i, dv);
                        if (a == AN_DIVEROLL) {      // 얼마나 달려왔나: 멈춰 있던 때까지 거슬러 잰다
                            float run = 0; for (int k = 0; k < 90 && h[(f - k + HIST) % HIST].v > 0.5f; k++) run += h[(f - k + HIST) % HIST].v / 60;
                            rule(R_ROLLRUN, run >= 1.3f && s->slx * (side(t) == 0 ? 1 : -1) <= 0.51f, f, t, i, run);
                        }
                    }
                    if (fly[t][i].hit) {
                        const int k = f - fly[t][i].hit;
                        if (!play || s->an != fly[t][i].an || k > 90) fly[t][i].hit = 0;
                        else {
                            if (k > 0) { float dv = h[f % HIST].v - h[(f - 1) % HIST].v; fly_dv = maxf(fly_dv, absf(dv)); rule(R_FLOW, dv <= 0.1f && dv >= -1.0f, f, t, i, dv); }
                            if (k == 6 && h[(f - 12 + HIST) % HIST].on) {
                                V3 hd[19], bd[3], x; for (int q = 0; q <= 12; q++) { const Past *e = &h[(f - 12 + q + HIST) % HIST]; hd[q] = hand_at(e->clip, e->now, q == 0 ? &bd[0] : q == 6 ? &bd[1] : &x); }
                                float sw = sqrtf(powf(hd[6].x - bd[1].x - hd[0].x + bd[0].x, 2) + powf(hd[6].y - bd[1].y - hd[0].y + bd[0].y, 2) + powf(hd[6].z - bd[1].z - hd[0].z + bd[0].z, 2)), up = (hd[7].y - hd[5].y) * 30, th = hd[12].y - hd[6].y;
                                fly_sw = minf(fly_sw, sw); rule(R_SWING, sw >= 0.35f, f, t, i, sw * 100);
                                if (s->an != AN_PANCAKE) { fly_up = minf(fly_up, up); fly_th = minf(fly_th, th); rule(R_UPHIT, up >= 2.0f, f, t, i, up); rule(R_THRU, th >= 0.25f, f, t, i, th * 100); }      // 팬케이크는 손등에 튀긴다: 손이 바닥에 남는다
                            }
                        }
                    }
                }
                if (!play || !s->on || s->leaving) { mv[t][i].drawn = false; mv[t][i].n9 = 0; mv[t][i].land = -1; if (!play) mv[t][i].up = -999; }
                mv[t][i].tr[f % 19] = s->pos;
                an0[t][i] = s->an; at0[t][i] = s->at; p0[t][i] = s->pos; jt0[t][i] = s->jt;
            }
            if (play) rule(R_SIX, on == 6, f, t, -1, on);
        }
        if (play) {
            rule(R_APEX, ball.y < 11.5f, f, -1, -1, ball.y);
            if (bi != bi0 && bi + 1 < R.nbeats && R.beats[bi + 1].team >= 0 && (R.beats[bi + 1].kind == BK_DIG || R.beats[bi + 1].kind == BK_PASS) && R.beats[bi].to.y < 2.24f) {
                float x = R.beats[bi].to.x * (side(R.beats[bi + 1].team) == 0 ? -1 : 1); rule(R_NETHAND, x > 0, f, R.beats[bi + 1].team, R.beats[bi + 1].pi, x);
            }
        }
        if (f > 300 && phase == PH_PLAY && ph0 == PH_SETUP) rule(R_SERVE, absf(R.serve_pos.x) >= 9, f, R.serving, R.server, R.serve_pos.x);
        ph0 = phase; bi0 = bi; rp0 = replay_on;
    }
    int bad = 0;
    printf("N8 수비 자리: 랠리 중 잰 %d 벗어남 %d 실패 %d | 서브 직후 잰 %d 벗어남 %d 실패 %d\n", def_n[0], def_off[0], n[R_DEF], def_n[1], def_off[1], n[R_DEFSV]);
    printf("N9 받는 자세→걸음 %d번: 엉덩이 한 장 최대 PC %.1fcm · DS 1/60초에 %.1fcm (초당 30장으로 그릴 때 %.1fcm) · 이어 붙이기 전 높이 차 최대 %.1fcm, 몸 방향 한 장 최대 %.1f도 | N10·N11 블로킹 뒤 공격 %d번: 네트에서 가장 많이 벗어난 각 %.0f도, 뜨기 전 0.3초 가장 느린 속력 %.1fm/s (%d번 잼) | N12 수비 최고 %.1f, 서버 최고 %.1f, 방금 일어선 선수 최고 %.1fm/s\n", n9_n, n9_hip * 100, n9_ds[0] * 100, n9_ds[1] * 100, n9_raw * 100, n9_turn, blk_n, blk_dev, blk_run_n ? blk_slow : 0, blk_run_n, fast_def, fast_sv, fast_up);
    printf("M8~M10 만진 몸 날리기 %d번 (구르기 %d · 한 팔 뻗기 %d · 팬케이크 %d · 슬라이딩 %d): 접촉 속력 기준보다 %+.1fm/s 이상, 한 장 속력 변화 최대 %.2fm/s, 받는 손 앞 0.1초 %.0fcm · 접촉 때 위로 %.1fm/s · 뒤 0.1초 %.0fcm 이상 | M11 구르기 골반: 0.20초에 %.0fcm, 다시 솟은 높이 %.1fcm, 끝 방향 어긋남 %.0f도\n", fly_n, fly_kind[0], fly_kind[1], fly_kind[2], fly_kind[3], fly_v, fly_dv, fly_sw * 100, fly_up, fly_th * 100, roll_sit * 100, roll_bump * 100, roll_end);
    for (int r = 0; r < R_N; r++) { printf("%s %d/%d%s", NAME[r], n[r], seen[r], r + 1 < R_N ? " | " : "\n"); bad += n[r] || (!seen[r] && r != R_ROLLRUN); }      // 구르기는 없는 경기도 있다
    return bad;
}
