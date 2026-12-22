// 실제 경기의 랠리에서 카메라가 얼마나 움직이는지 잰다 (정신없는 화면 방지).
#include <assert.h>
#include <stdio.h>
#include "host.h"
#ifndef VIEW_C
#define VIEW_C "../nds/source/view.c"
#endif
#include VIEW_C
static int cmp_f(const void *a,const void *b){float x=*(float*)a,y=*(float*)b;return x<y?-1:x>y;}
int main(void) {
    static float step[60000],turn[60000];int n=0,nt=0,rallies=0,flips=0,out=0,seen=0,balls=0,run=0;double tx=0,ty=0,travel=0,ztravel=0,tops=0;float zlo=99,zhi=0;
    for(int seed=1;seed<=3;seed++) {
        host_init(1,777*seed);bool prev=false;V2 at={0,0},vel={0,0};float pz=0,peak=0;int dir=0;bool have_v=false;
        for(int f=0;f<16000;f++) {
            unsigned down=f==10?128:f==20?1:f==30?8:0;host_frame(down,down,-1,-1,0);
            bool on=phase==PH_PLAY && !replay_on && hitstop<=0;
            if(!on){if(phase!=PH_PLAY || replay_on)prev=false;continue;}
            V3 c=proj(v3(0,0,4.5f));V2 now=v2(c.x-shake_off.x,c.y-shake_off.y);
            if(!prev){rallies++;dir=0;peak=zoom;have_v=false;}
            else {
                V2 v=v2(now.x-at.x,now.y-at.y);float d=hypotf(v.x,v.y);if(n<60000)step[n++]=d;travel+=d;tx+=absf(v.x);ty+=absf(v.y);ztravel+=absf(logf(zoom/pz));run++;
                if(have_v && nt<60000)turn[nt++]=hypotf(v.x-vel.x,v.y-vel.y);vel=v;have_v=true;
                // 확대가 4% 넘게 되돌아간 횟수
                if(dir>=0 && zoom<peak*0.96f){if(dir>0)flips++;dir=-1;peak=zoom;}
                else if(dir<=0 && zoom>peak*1.04f){if(dir<0)flips++;dir=1;peak=zoom;}
                if(dir>0)peak=maxf(peak,zoom);else if(dir<0)peak=minf(peak,zoom);
            }
            zlo=minf(zlo,zoom);zhi=maxf(zhi,zoom);
            V3 b=proj(ball);balls++;if(b.x<0||b.x>256||b.y<0||b.y>192)out++;
            for(int t=0;t<2;t++)for(int p=0;p<MAX_ROSTER;p++)if(ps[t][p].on){V3 q=proj(v3(ps[t][p].pos.x,1,ps[t][p].pos.z));if(q.x>0&&q.x<256&&q.y>0&&q.y<192)seen++;}
            at=now;pz=zoom;prev=true;
        }
    }
    qsort(step,n,4,cmp_f);qsort(turn,nt,4,cmp_f);float sec=run/60.0f,move=travel/sec,p95=step[n*95/100]*60,jerk=turn[nt*95/100];
    printf("랠리 %d번 %.0f초: 화면 이동 평균 %.0f px/초 (가로 %.0f, 세로 %.0f), 빠를 때(95%%) %.0f px/초, 움직임 급변(95%%) %.2f px/프레임\n",rallies,sec,move,tx/sec,ty/sec,p95,jerk);
    printf("  확대 배율 %.2f~%.2f, 1초에 %.1f%% 변화, 확대↔축소 뒤집힘 랠리당 %.2f번, 공이 화면 밖 %.2f%%, 화면에 보이는 선수 평균 %.1f명\n",zlo,zhi,100*ztravel/sec,(float)flips/rallies,100.0f*out/balls,(float)seen/balls);
#ifdef LIMIT
    assert(out==0);assert(flips<rallies*0.6f);assert(ty/sec<20);   // 하단 고정 줌(2026-12-22)은 높은 공에 살짝 넓힌다. 대신 위아래로는 거의 안 움직인다
    assert(move<LIMIT);
#endif
    return 0;
}
