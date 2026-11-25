// 검사: 창 없이 자유 경기를 돌려 공이 손에 붙는지 잰다 (접촉 순간 손-공 거리, m)
//   make -C native contact   (SPRITE_SPEC.md 4절 4번)
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "view.h"
int main(int argc, char **argv) {
    int frames = argc > 1 ? atoi(argv[1]) : 20000;
    host_init(1, 777);
    for (int f = 0; f < frames; f++) {
        unsigned d = 0;
        if (f == 10) d = 128;            // 아래 (자유 경기)
        if (f == 20) d = 1;              // A
        if (f > 40 && f % 600 == 0) d = 8;   // 가끔 START (경기 끝나면 다음 경기)
        host_frame(d, d, -1, -1, 0);
    }
    int n, bad; float dx, dy, mx;
    view_contact_stats(&n, &dx, &dy, &mx, &bad);
    extern int dbg_backhit;
    printf("뒤돌아 공격 %d번\n", dbg_backhit);
    printf("접촉 %d번  평균 가로 %.2fm 세로 %.2fm  최대 %.2fm  프레임 어긋남 %d\n", n, dx, dy, mx, bad);
    return 0;
}
