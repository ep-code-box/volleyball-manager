// 이동 중 수비 자세·서브 우선 통행·다이빙 좌우와 공의 가독성을 검사한다.
#include <assert.h>
#include <stdio.h>
#include "host.h"
#include "../nds/source/view.c"
extern float *r3_host_fb(int *w,int *h);

static V3 server_path(bool obstacle) {
    memset(ps,0,sizeof(ps));phase=PH_SETUP;R.serving=0;R.server=0;toss_t=-1;
    ps[0][0]=(PState){.on=true,.pos={-5,0,1},.home={-9,0,-1},.jt=-1,.jd=-1};
    if(obstacle)ps[0][1]=(PState){.on=true,.pos={-5.2f,0,1},.home={-5.2f,0,1},.jt=-1,.jd=-1};
    for(int i=0;i<60;i++)update_players(1.0f/60);
    V3 after_second=ps[0][0].pos;
    for(int i=0;i<240;i++)update_players(1.0f/60);
    assert(absf(ps[0][0].pos.x+9)<0.035f && absf(ps[0][0].pos.z+1)<0.035f);
    return after_second;
}

int main(void) {
    host_init(1,777);view_init(777);bool flip;
    V3 clear=server_path(false),blocked=server_path(true);
    // 서버는 막는 동료를 비켜 가되(2026-12-23) 걸음이 크게 늦어지지 않는다: 1초 뒤 목표까지 남은 거리 차이
    float left0=sqrtf((clear.x+9)*(clear.x+9)+(clear.z+1)*(clear.z+1)),left1=sqrtf((blocked.x+9)*(blocked.x+9)+(blocked.z+1)*(blocked.z+1));
    assert(absf(left0-left1)<0.6f);
    phase=PH_PLAY;R.nbeats=1;bi=0;R.beats[0].team=1;R.beats[0].kind=BK_ATTACK;
    PState receiver={.an=AN_PASS,.at=-0.18f,.vx=1.5f,.pos={-4,0,3},.to={-3,0,3},.run=true,.jt=-1};
    assert(pick_frame(0,0,&receiver,&flip)!=FR_DIG_MID1);
    receiver.at=0;assert(pick_frame(0,0,&receiver,&flip)==FR_DIG1);
    receiver.at=0.2f;assert(pick_frame(0,0,&receiver,&flip)!=FR_DIG_FOLLOW);
    // 시작 문턱보다 느려져도 정지 문턱까지는 걷는 상태를 유지한다.
    phase=PH_AFTER;receiver=(PState){.vx=0.4f,.jt=-1};pick_frame(0,0,&receiver,&flip);
    receiver.vx=0.2f;pick_frame(0,0,&receiver,&flip);assert(receiver.gait_moving);
    receiver.vx=0.05f;assert(pick_frame(0,0,&receiver,&flip)==FR_IDLE0 && !receiver.gait_moving);
    // 목표 속도 2.2m/s 근처의 오차로 걷기와 조깅이 매번 교체되지 않는다.
    receiver=(PState){.vx=2.19f,.jt=-1};assert(walking_frame(pick_frame(0,0,&receiver,&flip)));
    receiver.vx=2.21f;assert(walking_frame(pick_frame(0,0,&receiver,&flip)));
    receiver.vx=2.6f;assert(!walking_frame(pick_frame(0,0,&receiver,&flip)));
    receiver.vx=2.2f;assert(!walking_frame(pick_frame(0,0,&receiver,&flip)));
    receiver.vx=1.9f;assert(walking_frame(pick_frame(0,0,&receiver,&flip)));
    for(int swap=0;swap<2;swap++)for(int t=0;t<2;t++)for(int d=-1;d<=1;d+=2) {
        match_swap=view_swap=swap;int face=dive_facing(t,v3(0,0,4),v3(d*3,0,7));
        PState dive={.an=AN_DIVE,.at=0,.facing=face};
        assert(pick_frame(t,0,&dive,&flip)==FR_DIVE1);
        assert(flip==(d<0));
        float direction;contact_fr(t,&M.teams[t].roster[0],AN_DIVE,face,&direction);
        assert(direction==(float)d);
    }
    match_swap=view_swap=0;phase=PH_PLAY;R.beats[0].kind=BK_SET;
    memset(ps,0,sizeof(ps));ps[0][0]=(PState){.on=true,.pos={1,0,3.5f},.jt=-1,.jd=-1};
    M.teams[0].roster[0].height=180;M.teams[0].roster[0].hair_style=0;
    ball=v3(1,1.0f,4.5f);focus=ball;cam_x=0;zoom=2;camera_guard_x=camera_guard_y=0;
    V3 f=proj_base(focus);pf=v2(f.x,f.y);shake_off=v2(0,0);foot_p[0][0]=proj(ps[0][0].pos);
    V3 screen=proj(ball);r3_begin();draw_ball();int w,h;float *fb=r3_host_fb(&w,&h),reference[36];
    int n=0;
    for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)for(int c=0;c<4;c++)reference[n++]=fb[(((int)screen.y+y)*w+(int)screen.x+x)*4+c];
    // 공은 깊이 순서대로: 선수가 공보다 멀면 공이 온전히 보이고, 가까우면 몸에 가려진다 (2026-12-20, 예전엔 늘 맨 앞)
    for(int nearer=0;nearer<2;nearer++) {
        ps[0][0].pos=v3(1,0,nearer?4.2f:5.5f);foot_p[0][0]=proj(ps[0][0].pos);
        r3_begin();draw_objects();n=0;int diff=0;
        for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)for(int c=0;c<4;c++)diff+=absf(reference[n++]-fb[(((int)screen.y+y)*w+(int)screen.x+x)*4+c])>0.00001f;
        assert(nearer?diff>0:diff==0);
    }
    puts("서브 우선 통행·수비 이동 분리·걷기 문턱·양 팀과 코트 교대의 다이빙 좌우·공·선수 앞뒤 순서 통과");
    return 0;
}
