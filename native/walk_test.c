// 검사: 랠리 전 제자리로 걸어갈 때 서로 몸이 겹치지 않는지 (make walk-check). -DNO_AVOID 로 피하기를 끈 것과 견준다
#include "../nds/source/view.c"
#include <stdio.h>
#include "host.h"
#include <stdlib.h>
int main(int argc, char **argv) {
    host_init(1, argc > 1 ? atoi(argv[1]) : 777);
    int serves = 0, sv = 0, pairs = 0, walkf = 0; float tsum = 0, tmax = 0, dmin = 9; bool was = false; int hit_serves = 0; bool hit = false;
    for (int f = 0; f < 40000; f++) {
        unsigned d = 0; if (f == 10) d = 128; if (f == 20) d = 1; if (f > 200 && phase == PH_END && f % 120 == 0) d = 8; if (f == 120) d = 8; if (phase == PH_DECIDE && f % 30 == 0) d = 1;
        host_frame(d, d, -1, -1, 0);
        bool go = phase == PH_SETUP && toss_t < 0;
        if (go && phase_t < 0.4f) { was = go; continue; }      // 득점 뒤 둥글게 모여 있던 순간은 빼고
        if (go) {
            walkf++; int s = R.serving; const PState *a = &ps[s][R.server];
            for (int t = 0; t < 2; t++) for (int i = 0; i < MAX_ROSTER; i++) for (int j = i + 1; j < MAX_ROSTER; j++) {
                const PState *p = &ps[t][i], *q = &ps[t][j]; if (!p->on || !q->on || p->an || q->an) continue;
                float x = p->pos.x - q->pos.x, z = p->pos.z - q->pos.z, r = sqrtf(x * x + z * z);
                if (r < 0.45f && (p->vx * p->vx + p->vz * p->vz > 0.1f || q->vx * q->vx + q->vz * q->vz > 0.1f)) { pairs++; if (p == a || q == a) { sv++; hit = true; } }
                if ((p == a || q == a) && r < dmin) dmin = r;
            }
        }
        if (was && !go && phase == PH_SETUP) { serves++; tsum += phase_t; if (phase_t > tmax) tmax = phase_t; hit_serves += hit; hit = false; }
        was = go;
    }
    printf("서브 %d번, 걸어 들어가는 화면 %d장\n서버가 동료와 45cm 안으로 겹친 화면 %d장 (서브 %d번에서), 전체 겹침 %d장, 서버가 가장 가까웠던 거리 %.2fm\n서브 자리까지 평균 %.1f초, 가장 길게 %.1f초\n", serves, walkf, sv, hit_serves, pairs, dmin, tsum / serves, tmax);
    return tmax > 12 || serves < 15 || sv || pairs > 10;      // 규칙 N6: 서버는 0, 전체는 모였다 흩어지는 순간의 몇 장까지
}
