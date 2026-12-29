// 낮은 공과 빠른 좌우 이동을 실제 투영으로 검사한다.
#include <assert.h>
#include <stdio.h>
#include "../nds/source/view.c"
int main(void) {
    float th=CAM_DEG*3.14159265f/180.0f;cos_t=cosf(th);sin_t=sinf(th);
    phase=PH_PLAY;camera_frame_dt=1.0f/60;shake_off=v2(0,0);int n=0;
    for(int zi=0;zi<=9;zi++) for(int yi=0;yi<=5;yi++) for(int q=0;q<3;q++) {
        zoom=1.35f+q;focus=v3(0,2.2f,4.5f);cam_x=0;ball=v3(0,yi,zi);
        V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_guard_y=0;camera_keep_ball();
        V3 b=proj(ball);assert(b.y>=CAM_TOP_MIN-.01f && b.y<=CAM_BOTTOM_MAX+.01f);n++;
    }
    // 공이 아래로 빠르게 이동해도 여러 프레임에 걸쳐 여백을 유지한다.
    for(int i=0;i<120;i++) {
        zoom=2.6f;focus=v3(0,1.8f,6);ball=v3(0,2.5f*(1-i/119.0f),8-8*i/119.0f);
        V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_keep_ball();
        V3 b=proj(ball);assert(b.y>=CAM_TOP_MIN-.01f && b.y<=CAM_BOTTOM_MAX+.01f);n++;
    }
    // 추적 초점이 반대쪽에 남은 상태에서 속공·강타·배속을 양방향으로 재생한다.
    for(int dir=-1;dir<=1;dir+=2) for(int rate=1;rate<=4;rate*=2)
    for(int q=0;q<3;q++) {
        zoom=1.35f+q;speed=rate;cam_x=0;focus=v3(-dir*4,1.8f,4.5f);
        camera_guard_x=camera_guard_y=0;
        for(int i=0;i<60;i++) {
            ball=v3(dir*(-7+14*i/59.0f),4.5f*(1-i/59.0f),2+5*i/59.0f);
            ball_v=v3(dir*30,-8,12);
            V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_keep_ball();
            V3 b=proj(ball);
            assert(b.x>=23.99f && b.x<=232.01f);
            assert(b.y>=CAM_TOP_MIN-.01f && b.y<=CAM_BOTTOM_MAX+.01f);n++;
        }
    }
    // 중앙의 느린 공에서는 선읽기 때문에 불필요하게 화면을 흔들지 않는다.
    camera_guard_x=camera_guard_y=0;ball=v3(0,2,4.5f);focus=ball;ball_v=v3(1,0,0);speed=1;
    V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_keep_ball();
    assert(camera_guard_x==0);
    // 서브 이동·드리블에서는 손 프레임이나 공 높이가 바뀌어도 카메라가 따라 떨지 않는다.
    phase=PH_SETUP;R.serving=0;R.server=0;ps[0][0].an=AN_NONE;
    for(int routine=0;routine<2;routine++) {
        toss_t=routine?0.2f:-1;zoom=2.8f;focus=v3(-7,1,1);cam_x=-3;
        cam_cut=true;      // 화면을 새로 놓는다 (camera_glide 가 이어 붙이지 않게)
        V3 f=proj_base(focus);V2 expected=v2(0,0);
        for(int i=0;i<20;i++) {
            pf=v2(f.x,f.y);camera_guard_x=14;camera_guard_y=-9;
            ball=v3(-9+i*0.2f,i*0.25f,1);ball_v=v3(30,-20,0);
            camera_keep_ball();
            if(!i)expected=pf;
            assert(absf(pf.x-expected.x)<0.00001f && absf(pf.y-expected.y)<0.00001f);
            V3 low=proj(v3(ps[0][0].pos.x,0.11f,ps[0][0].pos.z));assert(low.y<=156.01f);
        }
    }
    printf("카메라 공의 가로·세로 여백 %d조건 통과: x=24~232, y=6~166\n",n);
    return 0;
}
