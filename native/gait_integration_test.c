// 실제 경기에서 손을 모은 옆걸음 대체 그림으로 이동하는 경로가 남았는지 검사한다.
#include <assert.h>
#include <stdio.h>
#include "host.h"
#include "../nds/source/view.c"
int main(void) {
    host_init(1,777);int side=0,recovery=0,sliding=0,moving=0,walk=0;
    V3 before[2][MAX_ROSTER];bool was_on[2][MAX_ROSTER];
    for(int f=0;f<12000;f++) {
        for(int t=0;t<2;t++)for(int p=0;p<MAX_ROSTER;p++){before[t][p]=ps[t][p].pos;was_on[t][p]=ps[t][p].on;}
        unsigned down=f==10?128:f==20?1:f==30?8:0;host_frame(down,down,-1,-1,0);
        if(replay_on)continue;
        for(int t=0;t<2;t++)for(int p=0;p<MAX_ROSTER;p++) {
            PState *st=&ps[t][p];if(!st->on || !was_on[t][p])continue;
            float delta=hypotf(st->pos.x-before[t][p].x,st->pos.z-before[t][p].z);
            if(delta<0.005f || delta>0.5f)continue;
            bool flip;int fi=pick_frame(t,p,st,&flip);moving++;
            if(walking_frame(fi))walk++;
            if(fi==FR_SIDE0 || fi==FR_SIDE1 || fi==FR_SIDE2 || fi==FR_SIDE3)side++;
            if(fi==FR_READY0)recovery++;
            V3 target=st->run?st->to:st->home;
            float remaining=absf(target.x-st->pos.x)+absf(target.z-st->pos.z);
            if(receiving_anim(st->an) && remaining>0.04f && (st->at< -0.035f || st->at>0.075f)) {
                bool receive_pose=false;
                for(int k=0;k<ADEF[st->an].n;k++)if(ADEF[st->an].k[k].f==fi)receive_pose=true;
                if(receive_pose)sliding++;
            }
        }
    }
    printf("실제 경기 12000프레임: 이동 표본 %d, 걷기 %d, 손 모은 옆걸음 %d, 정지 준비 자세 %d, 접촉 구간 밖 수비 자세 이동 %d\n",moving,walk,side,recovery,sliding);
    assert(moving>1000 && walk>100);assert(side==0 && recovery==0 && sliding==0);
    return 0;
}
