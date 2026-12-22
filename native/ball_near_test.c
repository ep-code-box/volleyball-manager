// 코트 밖으로 튄 공이 카메라 코앞까지 와서 화면을 덮지 않는지 (2026-12-22: "화면이 공 색깔로 깨진다")
#include <assert.h>
#include <stdio.h>
#include "host.h"
#include "view.c"
int main(void) {
    host_init(1, 777);
    int points = 0, big_points = 0, frames = 0, big = 0; float worst = 0, zmin = 99, zmax = -99;
    for (int g = 0; g < 12; g++) {
        view_init(900 + g * 31); view_set_speed(4); bool seen = false;
        for (int f = 0; f < 30000 && !view_over(); f++) {
            int was = phase;
            if (view_deciding()) view_resolve(0);
            view_update(1 / 60.0f);
            if (phase == PH_CUT && was != PH_CUT) cut_t = 99;   // 컷신은 바로 넘긴다
            if (phase == PH_AFTER && was != PH_AFTER) { points++; seen = false; }
            if (phase != PH_PLAY && phase != PH_AFTER) continue;
            V3 fb = proj_base(focus); pf = v2(fb.x, fb.y);
            float r = ball_radius(ball); frames++;
            if (r > worst) worst = r;
            zmin = minf(zmin, ball.z); zmax = maxf(zmax, ball.z);
            if (r > BALL_R_MAX) { big++; if (!seen) { big_points++; seen = true; } }
        }
    }
    printf("%d득점 %d프레임: 공 반지름 최대 %.1f픽셀, 지나치게 큰 득점 %d·프레임 %d, 공 앞뒤 위치 %.1f~%.1fm\n", points, frames, worst, big_points, big, zmin, zmax);
    assert(points > 300 && big == 0);
    return 0;
}
