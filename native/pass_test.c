// 검사: 선수끼리 몸이 겹치는지 센다. 몸은 실제보다 1.25배로 그리므로 중심 거리 0.55m 안이면 어깨가 겹쳐 보인다
//   make -C native pass        (자세히: /tmp/spike_pass 프레임 씨앗 v)
#include "view.c"
#include <stdlib.h>
#include "host.h"
#define NEAR 0.55f
#define DEEP 0.32f
static bool blocking(const PState *p) { return blocking_anim(p->an); }
int main(int argc, char **argv) {
    int frames = argc > 1 ? atoi(argv[1]) : 30000, seed = argc > 2 ? atoi(argv[2]) : 777;
    static bool in[24][24], ob[24], hit[24];
    int nn[16] = {0}, dd_[16] = {0}, fr[16] = {0}, tot[16] = {0}, kind[4] = {0}, blocks = 0, over = 0, late = 0;
    host_init(1, seed);
    for (int f = 0; f < frames; f++) {
        unsigned d = f == 10 ? 128 : f == 20 ? 1 : f > 40 && f % 600 == 0 ? 8 : 0;
        host_frame(d, d, -1, -1, 0);
        if (f < 60 || replay_on) { memset(in, 0, sizeof(in)); continue; }
        tot[phase]++;
        for (int a = 0; a < 24; a++) {
            PState *p = &ps[a / 12][a % 12]; bool j = p->on && blocking(p) && p->jt >= 0;
            if (j && !ob[a]) { blocks++; hit[a] = false; float x = p->to.x - p->pos.x, z = p->to.z - p->pos.z; if (x * x + z * z > 0.09f) late++; }
            ob[a] = j;
            if (!p->on) continue;
            for (int b = 0; b < 24; b++) {
                PState *q = &ps[b / 12][b % 12]; if (b == a || !q->on) continue;
                float x = p->pos.x - q->pos.x, z = p->pos.z - q->pos.z, r = sqrtf(x * x + z * z);
                if (j && r < NEAR && !hit[a]) { hit[a] = true; over++; }
                if (b < a) continue;
                if (r < NEAR) {
                    fr[phase]++;
                    if (!in[a][b]) {
                        in[a][b] = true; nn[phase]++;
                        if (phase == PH_PLAY) kind[a / 12 != b / 12 ? 3 : blocking(p) && blocking(q) ? 0 : blocking(p) || blocking(q) ? 1 : 2]++;
                        if (argc > 3) printf("f%d 국면%d 팀%d-%d %d(동작%d at%.2f 점프%.2f z%.1f→%.1f x%.1f→%.1f) %d(동작%d at%.2f 점프%.2f z%.1f→%.1f x%.1f→%.1f)\n", f, phase, a / 12, b / 12, a % 12, p->an, p->at, p->jt, p->pos.z, p->to.z, p->pos.x, p->to.x, b % 12, q->an, q->at, q->jt, q->pos.z, q->to.z, q->pos.x, q->to.x);
                    }
                    if (r < DEEP) dd_[phase]++;
                }
                if (r > NEAR + 0.2f) in[a][b] = false;
            }
        }
    }
    printf("[씨앗 %d] 블로킹 %d번 중 겹쳐 뜬 것 %d, 늦은 것 %d | 랠리 겹침: 블로커끼리 %d, 블로커와 동료 %d, 동료끼리 %d, 상대와 %d |", seed, blocks, over, late, kind[0], kind[1], kind[2], kind[3]);
    for (int k = 0; k < 16; k++) if (tot[k]) printf(" 국면%d: %d번(깊게 %d프레임)/%d프레임", k, nn[k], dd_[k], tot[k]);
    puts("");
    // 규칙 N2: 블로커는 겹치지 않고, 동료끼리는 한 경기에 여섯 번까지 (어깨가 스치는 정도. v0.6.5 에서 20번 안팎으로 는 것을 놓쳤다)
    return over || late || kind[0] || kind[1] || kind[3] || kind[2] > 6;
}
