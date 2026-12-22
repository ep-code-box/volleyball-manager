// 텍스처 자리 배정 검사: ① 이번 화면에 쓰는 그림이 모두 온전한지 ② 화면에 나가는 뱅크를 건드리지 않는지 ③ 투명 띠
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "r3d_host.c"
#include "texpack.c"
static uint8_t px(int f, int x, int y) { return (uint8_t)(1 + (f * 37 + y * 7 + x * 3) % 250); }
int main(void) {
    static uint8_t p[160 * 128], shown[512 * 256];
    int puts_ = 0, all = 0;
    srand(1); r3_init(); r3_tex_init(0);
    int fr[12]; for (int i = 0; i < 12; i++) fr[i] = rand() % 600;
    for (int n = 0; n < 20000; n++) {
        memcpy(shown, bank[back], sizeof(shown)); int front = back;
        r3_begin(); assert(back != front);
        int U[12], V[12];
        for (int i = 0; i < 12; i++) {
            if (rand() % 3 == 0) fr[i] = rand() % 600;
            int w = 24 + fr[i] % 14 * 4, h = fr[i] % 5 ? 70 + fr[i] % 50 : 40 + fr[i] % 20;
            int r = r3_tex_place(fr[i], w, h, &U[i], &V[i]); assert(r >= 0); all++;
            if (r) { puts_++; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) p[y * w + x] = px(fr[i], x, y); r3_tex_put(p, w, h, U[i], V[i]); }
        }
        for (int i = 0; i < 12; i++) {
            int w = 24 + fr[i] % 14 * 4, h = fr[i] % 5 ? 70 + fr[i] % 50 : 40 + fr[i] % 20;
            for (int y = 0; y <= h; y++) for (int x = 0; x < w + 4; x++) {
                if (U[i] + x >= 512 || V[i] + y >= 256) continue;
                assert(bank[back][(V[i] + y) * 512 + U[i] + x] == (x < w && y < h ? px(fr[i], x, y) : 0));
            }
        }
        assert(!memcmp(shown, bank[front], sizeof(shown)));
    }
    printf("텍스처 뱅크 번갈아 쓰기: 20000 화면 × 12장 온전, 나가는 화면 안 건드림 통과 (올린 비율 %d%%)\n", puts_ * 100 / all);
    return 0;
}
