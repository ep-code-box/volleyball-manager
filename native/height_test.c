// 검사: 막는 손·때리는 손·네트의 높이 관계 (m, 네트 2.24)
//   make -C native height   (docs/PLAN_v0.6.6.md 높이 정리)
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../nds/source/view.c"
static float hand(int t, int i, int an) {
    const Player *p = &M.teams[t].roster[i]; PState *st = &ps[t][i]; float dx;
    const SprFrame *fr = touch_fr(t, p, an, st->facing, st->yaw, &dx, NULL);
    return hand_world(p, st->pos, st->jh, fr, dx).y;
}
int main(void) {
    r3_gpu = r3_models = 1; host_init(1, 777);
    static float was[2][MAX_ROSTER];
    int nb = 0, na = 0, low = 0, rally = 0, out = 0; float sb = 0, sa = 0, jb = 0, ja = 0, mnb = 9, mxb = 0, top = 999;
    for (int f = 0; f < 60000; f++) {
        unsigned d = f == 10 ? 128 : f == 20 ? 1 : (f > 40 && f % 600 == 0) ? 8 : 0;
        host_frame(d, d, -1, -1, 0);
        for (int t = 0; t < 2; t++) for (int i = 0; i < MAX_ROSTER; i++) {
            PState *st = &ps[t][i];
            if (st->on && st->jt >= 0 && was[t][i] < 0 && phase == PH_PLAY) {
                if (st->an == AN_BLOCK) { float h = hand(t, i, AN_BLOCK); nb++; sb += h; jb += st->jh; mnb = minf(mnb, h); mxb = maxf(mxb, h); if (h < 2.24f) low++; }
                if (st->an == AN_SPIKE && st->toucher) { na++; sa += hand(t, i, AN_SPIKE); ja += st->jh; }
            }
            was[t][i] = st->jt;
        }
        if (phase == PH_PLAY && !rc.on) { float y = proj(ball).y; rally++; if (y < 0) out++; top = minf(top, y); }
    }
    if (!nb || !na || !rally) { puts("잰 것이 없음"); return 1; }
    float b = sb / nb, a = sa / na;
    printf("블로킹 %d번: 점프 %.2f 막는 손 %.2f (%.2f~%.2f), 네트보다 낮은 손 %d번\n", nb, jb / nb, b, mnb, mxb, low);
    printf("스파이크 %d번: 점프 %.2f 때리는 손 %.2f, 막는 손보다 %.0fcm 높음\n", na, ja / na, a, (a - b) * 100);
    printf("공이 화면 위로 나간 프레임 %d/%d, 가장 높은 곳 y=%.0f\n", out, rally, top);
    bool ok = a - b >= 0.05f && a - b <= 0.20f && !low && !out;
    puts(ok ? "높이 통과" : "높이 실패");
    return !ok;
}
