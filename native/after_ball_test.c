// 득점 뒤 공의 충돌·에너지와, 실시간 랠리를 끊지 않는 하이라이트 순서를 검사한다.
#include <assert.h>
#include <stdio.h>
#include "host.h"
#include "../nds/source/view.c"

static void reset_ball(V3 p, V3 v) {
    after_ball_pos = ball = p; after_ball_vel = v; ball_spin = ball_ang = 0;
}

static V3 simulate(float dt, V3 p, V3 v) {
    reset_ball(p, v);
    int n = (int)roundf(2.0f / dt);
    for (int i = 0; i < n; i++) { update_after_ball(dt); assert(ball.y >= -0.00001f); }
    return ball;
}

int main(void) {
    host_init(1, 777); view_init(777);
    // 같은 낙하를 다른 프레임 길이로 보아도 튐 높이·구르는 거리가 같아야 한다.
    V3 cases[][2] = {{ {0,0,4}, {18,-16,2} }, {{0,3,4},{3,-2,0}}, {{0,0,4},{0,0,0}}, {{0,0,4},{2,0,1}}};
    float steps[] = {1.0f/30, 1.0f/60, 1.0f/120, 4.0f/60};
    for (unsigned c = 0; c < sizeof(cases)/sizeof(cases[0]); c++) {
        V3 ref = simulate(1.0f/240, cases[c][0], cases[c][1]);
        for (unsigned k = 0; k < sizeof(steps)/sizeof(steps[0]); k++) {
            V3 p = simulate(steps[k], cases[c][0], cases[c][1]);
            assert(absf(p.x-ref.x) < 0.002f && absf(p.y-ref.y) < 0.002f && absf(p.z-ref.z) < 0.002f);
        }
    }
    reset_ball(v3(0,0,4), v3(0,-12,0));
    update_after_ball(0.001f);
    assert(absf(after_ball_vel.y-(12*0.68f-G_EFF*0.001f)) < 0.0001f);
    assert(ball.y > 0);   // 바닥에 붙잡혀 연속 충돌하지 않는다
    reset_ball(v3(0,0,4), v3(0,0,0)); update_after_ball(1);
    assert(ball.y == 0 && after_ball_vel.y == 0);   // 가짜 아래 방향 힘으로 튀지 않는다
    reset_ball(v3(0,1,4), v3(18,-16,2));
    float energy = after_ball_vel.x*after_ball_vel.x + after_ball_vel.y*after_ball_vel.y + after_ball_vel.z*after_ball_vel.z + 2*G_EFF*ball.y;
    for (int i=0;i<600;i++) {
        update_after_ball(1.0f/120);
        float next = after_ball_vel.x*after_ball_vel.x + after_ball_vel.y*after_ball_vel.y + after_ball_vel.z*after_ball_vel.z + 2*G_EFF*ball.y;
        assert(next <= energy + 0.002f); energy = next;
    }
    // 마지막 프레임이 도착 시간을 넘겨도 곡선의 도착 속도는 줄어들지 않는다.
    V3 v, a=v3(-4,3,4), b=v3(4,0,5);
    flight_sample(a,b,0.7f,0.8f,1.35f,&v);
    V3 end=flight(a,b,0.7f,0.7f,1.35f), near=flight(a,b,0.7f,0.6999f,1.35f);
    assert(absf(v.x-(end.x-near.x)/0.0001f)<0.04f && absf(v.y-(end.y-near.y)/0.0001f)<0.04f);

    host_init(1,777);
    int after_frames=0, points=0, presentations=0; V3 landing={0};
    for (int f=0; f<8000 && presentations<2; f++) {
        int previous=phase, old_n=R.nbeats; bool was_replay=replay_on;
        V3 old_end=R.beats[R.nbeats-1].to;
        unsigned down=f==10?128:f==20?1:f==30?8:phase==PH_DECIDE && f%30==0?1:0;   // 일반 대전 → 팀 고르기에서 START, 지시 창은 골라서 넘긴다
        host_frame(down,down,-1,-1,0);
        if (phase==PH_AFTER && previous==PH_PLAY) {
            after_frames=0; points++; landing=ball;
            assert(bi<R.nbeats && R.nbeats==old_n);
            assert(R.beats[R.nbeats-1].to.x==old_end.x && R.beats[R.nbeats-1].to.y==old_end.y && R.beats[R.nbeats-1].to.z==old_end.z);
        }
        if (phase==PH_AFTER && !replay_on) after_frames++;
        if (phase==PH_CUT && previous!=PH_CUT) {
            assert(previous==PH_AFTER && after_frames>=239); presentations++;
        }
        if (replay_on && !was_replay) {
            assert(previous==PH_AFTER && after_frames>=239); presentations++;
            const ReplayFrame *last=&replay_frames[(replay_first+replay_length-1)%REPLAY_N];
            assert(absf(last->ball.x-landing.x)<0.0001f && absf(last->ball.y-landing.y)<0.0001f && absf(last->ball.z-landing.z)<0.0001f);
        }
    }
    assert(points>=2 && presentations>=2);
    printf("바닥 충돌·정지 공·에너지 감소·프레임 길이 독립성·도착 속도 통과, %d득점의 실시간 장면 뒤 하이라이트 %d회\n",points,presentations);
    return 0;
}
