// 실제 리플레이 중 점수가 멈추고 A로 정상 복귀하는지 검사한다.
#include <assert.h>
#include <stdio.h>
#include "host.h"
#include "view.h"
int main(void) {
    host_init(1,777);
    int f;
    for(f=0;f<9000 && !view_replay_active();f++) {      // 네 점에 한 번이라 첫 차례가 컷신이면 다섯째 점수까지 간다
        unsigned down=f==10?128:f==20?1:f==30?8:0;
        if(view_deciding() && f%30==0) down=1;      // 지시 창이 뜨면 골라서 넘긴다
        host_frame(down,down,-1,-1,0);
    }
    assert(view_replay_active());
    int a=M.score[0],b=M.score[1],set=M.set_no;
    for(int i=0;i<12;i++) {
        host_frame(0,0,-1,-1,0);
        assert(M.score[0]==a && M.score[1]==b && M.set_no==set);
    }
    host_frame(1,1,-1,-1,0);
    assert(!view_replay_active());
    assert(M.score[0]==a && M.score[1]==b && M.set_no==set);
    puts("실제 리플레이 진입·점수 중복 반영 방지·A 건너뛰기 통과");
    return 0;
}
