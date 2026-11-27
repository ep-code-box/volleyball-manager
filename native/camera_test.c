// 근거리 바닥 공이 확대 화면 아래로 빠지지 않는지 검사한다.
#include <assert.h>
#include <stdio.h>
#include "../nds/source/view.c"
int main(void) {
    float th=38.0f*3.14159265f/180.0f;cos_t=cosf(th);sin_t=sinf(th);
    phase=PH_PLAY;camera_frame_dt=1.0f/60;shake_off=v2(0,0);int n=0;
    for(int zi=0;zi<=9;zi++) for(int yi=0;yi<=5;yi++) for(int q=0;q<3;q++) {
        zoom=1.35f+q;focus=v3(0,2.2f,4.5f);cam_x=0;ball=v3(0,yi,zi);
        V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_guard_y=0;camera_keep_ball();
        V3 b=proj(ball);assert(b.y>=23.99f && b.y<=156.01f);n++;
    }
    // 공이 아래로 빠르게 이동해도 여러 프레임에 걸쳐 여백을 유지한다.
    for(int i=0;i<120;i++) {
        zoom=2.6f;focus=v3(0,1.8f,6);ball=v3(0,2.5f*(1-i/119.0f),8-8*i/119.0f);
        V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_keep_ball();
        V3 b=proj(ball);assert(b.y>=23.99f && b.y<=156.01f);n++;
    }
    printf("카메라 공의 세로 여백 %d조건 통과: 화면 y=24~156\n",n);
    return 0;
}
