// 동작별 게임 크기 GIF 재료 뽑기 (v0.3 PLAN 축 E): 실제 경기를 돌리며 동작(AN_*)·이동(조깅·뒷걸음)이 나올 때마다
// 그 선수 발 주변을 잘라 PPM 연속 그림으로 저장한다. GIF 로 묶기는 nds/tools/motion_gif.py
//   make -C native motion-gif   (결과: /tmp/spike_motion/<동작>_<번호>/f000.ppm …)
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "host.h"
#include "../nds/source/view.c"

#define S 2               // 위 화면 해상도 배수
#define CW 104            // 자르는 크기 (게임 픽셀)
#define CH 120
#define PER 2             // 동작마다 모을 개수
#define MAXF 90           // 한 클립 최대 프레임

static const char *AN_NAME[AN_COUNT] = {
    "none", "pass", "passside", "overpass", "dig", "dive", "set", "backset", "jumpset", "underset",
    "spike", "quick", "tip", "roll", "push", "dump_tip", "dump_push", "block", "softblock", "helpblock",
    "serve_spike", "serve_jf", "serve_float", "cheer", "cheer2", "sad", "huddle",
    "digknee", "diglow", "digside", "dighigh", "diveroll", "pancake", "hifive", "passlow", "passchest",
    "sad2", "sad3", "sad4", "cheer3", "high2",
#ifdef M3D
    "backattack", "set_fast", "jumpset_fast", "jumpset_back", "runback", "serve_under",
#endif
};
enum { G_JOG = AN_COUNT, G_BACK, G_RUN, G_KINDS };
static const char *G_NAME[] = {"jog", "back", "run"};

typedef struct { int t, pi, kind, n, idx, miss, off; char dir[96]; } Clip;
static Clip live[2][MAX_ROSTER];
static int got[G_KINDS], serial[G_KINDS];   // got: 모은 수, serial: 폴더 번호 (버린 클립 번호는 다시 안 씀)
static uint8_t top[256 * S * 192 * S * 4];

// 선수 키에 맞춰 자른 뒤 OW×OH 로 늘린다 (카메라 확대가 바뀌어도 선수 크기가 일정)
#define OW 120
#define OH 150
static bool on_screen(V3 foot) { V3 f = proj(foot); return f.x > 10 && f.x < 246 && f.y > 30 && f.y < 230; }
static void save_crop(Clip *c, V3 foot, float jy) {
    V3 b = proj(foot), t = proj(v3(foot.x, 2.0f + jy, foot.z));
    float hh = maxf((b.y - t.y) * 1.25f, 24), ww = hh * OW / OH;
    float x0 = b.x - ww / 2, y0 = b.y + hh * 0.08f - hh;
    char path[128]; snprintf(path, sizeof(path), "%s/f%03d.ppm", c->dir, c->n);
    FILE *o = fopen(path, "wb"); if (!o) return;
    fprintf(o, "P6 %d %d 255\n", OW, OH);
    for (int y = 0; y < OH; y++) for (int x = 0; x < OW; x++) {
        int sx = (int)((x0 + (x + 0.5f) * ww / OW) * S), sy = (int)((y0 + (y + 0.5f) * hh / OH) * S); uint8_t px[3] = {16, 16, 16};
        if (sx >= 0 && sy >= 0 && sx < 256 * S && sy < 192 * S) { const uint8_t *p = top + (sy * 256 * S + sx) * 4; px[0] = p[0]; px[1] = p[1]; px[2] = p[2]; }
        fwrite(px, 1, 3, o);
    }
    fclose(o); c->n++;
    if (!on_screen(foot)) c->off++;
}

static int kind_now(int t, int p, PState *st) {
    if (st->an) return st->an;
    float sp = sqrtf(st->vx * st->vx + st->vz * st->vz);
    if (!st->gait_moving) return 0;
    bool in_play = defensive_wait(t, st);
    if (in_play && st->gait_away && st->gait_kind == 0) return G_BACK;
    if (st->gait_kind == 1) return G_JOG;
    if (st->gait_kind == 2 && sp > 3.3f) return G_RUN;
    return 0;
}

int main(int argc, char **argv) {
    int frames = argc > 1 ? atoi(argv[1]) : 30000;
    const char *out = "/tmp/spike_motion";
    mkdir(out, 0755);
    host_init(S, 4242);
    for (int f = 0; f < frames; f++) {
        unsigned down = f == 10 ? 128 : (f == 20 ? 1 : 0);
        host_frame(down, down, -1, -1, 0);
        if (replay_on || phase == PH_CUT) {   // 리플레이·컷신 동안은 끊는다
            for (int t = 0; t < 2; t++) for (int p = 0; p < MAX_ROSTER; p++) live[t][p].kind = 0;
            continue;
        }
        host_top(top);
        for (int t = 0; t < 2; t++) for (int p = 0; p < MAX_ROSTER; p++) {
            PState *st = &ps[t][p]; Clip *c = &live[t][p];
            int k = st->on ? kind_now(t, p, st) : 0;
            if (c->kind && k != c->kind && c->kind >= AN_COUNT && c->miss < 8 && !k) { c->miss++; k = c->kind; }   // 이동은 잠깐 끊겨도 잇는다
            else if (c->kind && k == c->kind) c->miss = 0;
            if (c->kind && (k != c->kind || c->n >= MAXF)) {                         // 끝: 너무 짧은 이동 클립은 버린다
                if ((c->kind >= AN_COUNT && c->n < 20) || c->off * 3 > c->n) {   // 짧은 이동, 1/3 넘게 화면 밖
                     char cmd[128]; snprintf(cmd, sizeof(cmd), "rm -rf '%s'", c->dir); system(cmd); got[c->kind]--; }
                c->kind = 0;
            }
            if (!c->kind && k && got[k] < PER && on_screen(v3(st->pos.x, 0, st->pos.z))) {                                    // 시작
                c->kind = k; c->n = 0; c->miss = 0; c->off = 0; c->t = t; c->pi = p; got[k]++; c->idx = serial[k]++;
                snprintf(c->dir, sizeof(c->dir), "%s/%s_%d", out, k < AN_COUNT ? AN_NAME[k] : G_NAME[k - AN_COUNT], c->idx);
                mkdir(c->dir, 0755);
            }
            if (c->kind) {
                save_crop(c, v3(st->pos.x, 0, st->pos.z), c->kind < AN_COUNT ? 0.9f : 0.2f);   // 동작은 점프 높이만큼 위 여유 (클립 안에서 크기 고정)
            }
        }
    }
    int total = 0;
    for (int k = 1; k < G_KINDS; k++) if (got[k]) { printf("%s %d  ", k < AN_COUNT ? AN_NAME[k] : G_NAME[k - AN_COUNT], got[k]); total += got[k]; }
    printf("\n클립 %d개 → %s\n", total, out);
    return 0;
}
