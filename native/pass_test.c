// 검사: 랠리 중에 같은 팀 선수가 서로의 몸을 뚫고 지나가는지 센다 (두 몸 중심이 0.32m 안)
//   make -C native pass
#include "view.c"
#include <stdlib.h>
#include "host.h"
int main(int argc, char **argv) {
    int frames = argc > 1 ? atoi(argv[1]) : 30000, seed = argc > 2 ? atoi(argv[2]) : 777;
    static bool in[2][MAX_ROSTER][MAX_ROSTER];
    int play = 0, rally = 0, all = 0, blk = 0, jump = 0, cross = 0, blocks = 0, late = 0, was = -1; float worst = 9;
    static bool jin[2][MAX_ROSTER], ob[2][MAX_ROSTER];
    host_init(1, seed);
    for (int f = 0; f < frames; f++) {
        unsigned d = f == 10 ? 128 : f == 20 ? 1 : f > 40 && f % 600 == 0 ? 8 : 0;
        host_frame(d, d, -1, -1, 0);
        if (phase == PH_PLAY && was != PH_PLAY) rally++;
        was = phase;
        if (phase != PH_PLAY) { memset(in, 0, sizeof(in)); continue; }
        play++;
        for (int t = 0; t < 2; t++) for (int a = 0; a < MAX_ROSTER; a++) {
            PState *p = &ps[t][a]; if (!p->on) { ob[t][a] = jin[t][a] = false; continue; }
            bool ba = p->an == AN_BLOCK || p->an == AN_SOFTBLOCK, j = ba && p->jt >= 0;
            if (j && !ob[t][a]) {      // 뛰는 순간: 제자리에 와 있나
                blocks++; float dx = p->to.x - p->pos.x, dz = p->to.z - p->pos.z; if (dx * dx + dz * dz > 0.3f * 0.3f) late++;
            }
            ob[t][a] = j; if (!j) jin[t][a] = false;
            for (int b = 0; b < MAX_ROSTER; b++) {
                PState *q = &ps[t][b]; if (b == a || !q->on) continue;
                float x = p->pos.x - q->pos.x, z = p->pos.z - q->pos.z, dd = sqrtf(x * x + z * z);
                if (j && dd < 0.45f && !jin[t][a]) { jin[t][a] = true; jump++; }
                if (b < a) continue;
                bool bb = q->an == AN_BLOCK || q->an == AN_SOFTBLOCK;
                if (dd < 0.32f && !in[t][a][b]) { in[t][a][b] = true; all++; if (argc > 3) printf("f%d 팀%d %d(동작%d at%.2f 점프%.2f z%.1f→%.1f x%.1f→%.1f) %d(동작%d at%.2f 점프%.2f z%.1f→%.1f x%.1f→%.1f)\n", f, t, a, p->an, p->at, p->jt, p->pos.z, p->to.z, p->pos.x, p->to.x, b, q->an, q->at, q->jt, q->pos.z, q->to.z, q->pos.x, q->to.x); if (ba || bb) blk++; if (ba && bb) cross++; if (dd < worst) worst = dd; }
                if (dd > 0.6f) in[t][a][b] = false;
            }
        }
    }
    printf("랠리 %d번 (%d프레임)  몸 통과 %d번, 그중 블로커 %d번 (블로커끼리 %d번)  블로킹 점프 %d번 가운데 사람과 겹쳐 뜬 것 %d번, 제자리에 못 온 것 %d번\n", rally, play, all, blk, cross, blocks, jump, late);
    return 0;
}
