// 검사: 화면에 그려진 몸과 공이 한 장 사이에 튀지 않는가 (make -C native jump-check, 2026-12-29 사용자 "아직도 순간이동 있음")
// 몸 자리 = 선수 자리 + 동작 속 엉덩이 이동. 엔진이 아니라 그린 결과를 잰다. 씨앗을 주면 그 경기만 본다: spike_jump 27 47
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include "host.h"
#include "../nds/source/view.c"
#define MAXC 96
static struct { char name[17]; int n, w; float *k; } clip[MAXC];
static int nclip;
static void load_motion(void) {
    FILE *f = fopen("../assets/player3d/motion.bin", "rb"); uint32_t h[2], lk[2]; assert(f);
    fread(h, 4, 2, f); fseek(f, 32 * h[1], SEEK_CUR); nclip = h[0]; assert(nclip <= MAXC);
    for (int c = 0; c < nclip; c++) {
        fread(clip[c].name, 1, 16, f); fread(lk, 4, 2, f);
        clip[c].n = lk[1]; clip[c].w = 4 + 4 * h[1]; clip[c].k = malloc(4 * clip[c].n * clip[c].w);
        fread(clip[c].k, 4, clip[c].n * clip[c].w, f);
    }
    fclose(f);
}
static float hip(int c, float t) {      // 동작이 몸을 앞으로 옮긴 거리
    c = c >= M3_LUNGE ? c - M3_LUNGE + M3_MOVES : c;
    if (c < 0 || c >= nclip) return 0;
    int i = 0; while (i + 1 < clip[c].n && clip[c].k[(i + 1) * clip[c].w] <= t) i++;
    return clip[c].k[i * clip[c].w + 3];
}
int main(int argc, char **argv) {
    r3_gpu = r3_models = 1; load_motion(); view_drawn_on = true;
    int bad = 0, seen = 0, balls = 0, pops = 0; float worst = 0, worst_turn = 0, worst_ball = 0;
    host_init(1, argc > 1 ? atoi(argv[1]) : 17);
    static struct { float x, z, th; int clip; bool on; } was[2][MAX_ROSTER]; static bool on0[2][MAX_ROSTER];
    V2 c0 = {0}; V3 at0 = {0}; bool cut0 = true; int cams = 0; float worst_cam = 0;
    V3 b0 = ball; int ph0 = -1; bool rp0 = false;
    int len = argc > 2 ? atoi(argv[2]) : 40000;
    for (int f = 0; f < len; f++) {
        unsigned d = f == 10 ? 128 : f == 20 ? 1 : f == 120 ? 8 : 0;
        if (phase == PH_DECIDE && f % 30 == 0) d = 1;
        if (f > 200 && phase == PH_END && f % 120 == 0) d = 8;
        memset(view_drawn, 0, sizeof view_drawn);
        int set0 = M.set_no; host_frame(d, d, -1, -1, 0);
        bool cut = f < 300 || replay_on || rp0 || phase == PH_CUT || ph0 == PH_CUT || M.set_no != set0 || phase == PH_END || (ph0 == PH_SETBREAK && phase != ph0);      // 마지막: 5세트 코트 교대
        for (int t = 0; t < 2; t++) for (int i = 0; i < MAX_ROSTER; i++) {
            Drawn *n = &view_drawn[t][i]; bool on = n->on && !cut && body_seen(v3(n->x, 0, n->z));
            float x = n->x + hip(n->clip, n->now) * cosf(n->th), z = n->z + hip(n->clip, n->now) * sinf(n->th);
            if (on && was[t][i].on) {
                float dx = x - was[t][i].x, dz = z - was[t][i].z, m = sqrtf(dx * dx + dz * dz), a = remainderf(n->th - was[t][i].th, 6.28319f);
                a = absf(a) * 57.3f; if (n->clip == M3_DIGROLL || was[t][i].clip == M3_DIGROLL) a = minf(a, absf(a - 180));
                seen++; worst = maxf(worst, m); worst_turn = maxf(worst_turn, a);
                if (m > 0.30f || a > 40) { if (bad++ < 12) printf("  튐: 장면 %d 팀%d 선수%d 단계%d 동작 %d->%d 몸 %.2fm 방향 %.0f도\n", f, t, i, phase, was[t][i].clip, n->clip, m, a); }
            }
            if (!cut && ph0 >= 0 && ps[t][i].on != on0[t][i]) {      // 화면 안에서 나타나거나 사라진 선수
                V3 at = ps[t][i].pos; V2 foot = p2(at), head = p2(v3(at.x, 1.8f, at.z));
                if (foot.x > 0 && foot.x < 256 && head.y < 192) { if (pops++ < 12) printf("  %s: 장면 %d 팀%d 선수%d 단계%d 자리 %.1f %.1f\n", ps[t][i].on ? "갑자기 나타남" : "갑자기 사라짐", f, t, i, phase, at.x, at.z); }
            }
            on0[t][i] = ps[t][i].on;
            was[t][i].on = on; was[t][i].x = x; was[t][i].z = z; was[t][i].th = n->th; was[t][i].clip = n->clip;
        }
        V2 c1 = p2(at0);      // 앞 장면에서 화면 가운데 있던 곳이 옮겨 간 거리 = 카메라가 움직인 양
        if (!cut && !cut0) {
            float m = maxf(absf(c1.x - c0.x), absf(c1.y - c0.y)); worst_cam = maxf(worst_cam, m);
            if (m > 24) { if (cams++ < 12) printf("  카메라 튐: 장면 %d 단계 %d->%d %.0f점\n", f, ph0, phase, m); }
        }
        at0 = v3(focus.x, 1, 4.5f); c0 = p2(at0); cut0 = cut;
        if (!cut) {
            float dx = ball.x - b0.x, dy = ball.y - b0.y, dz = ball.z - b0.z, m = sqrtf(dx * dx + dy * dy + dz * dz);
            V2 q0 = p2(b0), q1 = p2(ball); bool hid = (q0.x < -8 || q0.x > 264) && (q1.x < -8 || q1.x > 264) || (q0.y > 200 && q1.y > 200);      // 둘 다 화면 밖이면 아무도 못 본다
            if (!hid) worst_ball = maxf(worst_ball, m);
            if (m > 1.0f && !hid) { if (balls++ < 12) printf("  공 튐: 장면 %d 단계 %d->%d %.2fm (%.1f %.1f %.1f -> %.1f %.1f %.1f)\n", f, ph0, phase, m, b0.x, b0.y, b0.z, ball.x, ball.y, ball.z); }
        }
        b0 = ball; ph0 = phase; rp0 = replay_on;
    }
    printf("몸 %d번 잼: 튐 %d, 가장 큰 이동 %.2fm·돌기 %.0f도 | 공 튐 %d, 가장 큰 이동 %.2fm | 화면 안에서 나타나거나 사라짐 %d | 카메라 튐 %d, 가장 큰 %.0f점 | 안전장치 걸림 %d\n", seen, bad, worst, worst_turn, balls, worst_ball, pops, cams, worst_cam, guard_hits);
    return seen < 1000 || bad || balls || pops || cams || guard_hits > 0;
}
