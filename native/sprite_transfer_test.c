// 자세별 영역을 복사할 때 원본 행 간격과 이웃 칸을 보존하는지 검사한다.
#include <assert.h>
#include <stdio.h>
#include "r3d_host.c"

int main(void) {
    static uint8_t pixels[SLOT_W * SLOT_H];
    static uint8_t expected[2][512 * 256];
    memset(bank, 0x5a, sizeof(bank));
    memset(expected, 0x5a, sizeof(expected));
    const int widths[] = {160, 40, 112, 4};
    const int heights[] = {48, 128, 72, 8};
    for (int pass = 0; pass < 4; pass++) {
        int w = widths[pass], h = heights[pass];
        for (int slot = 0; slot < SLOT_TOTAL; slot++) {
            for (int y = 0; y < SLOT_H; y++)
                for (int x = 0; x < SLOT_W; x++) pixels[y * SLOT_W + x] = (uint8_t)(slot * 17 + y * 7 + x * 3);
            // 이전 자세 영역에서 새 자세 밖으로 남는 픽셀은 투명해야 한다.
            if (pass > 0) {
                for (int y = 0; y < heights[pass-1]; y++)
                    for (int x = 0; x < widths[pass-1]; x++)
                        if (x >= w || y >= h) expected[slot_bank(slot)][((int)slot_v(slot)+y)*512+(int)slot_u(slot)+x] = 0;
            }
            r3_slot_set(slot, pixels, w, h);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    expected[slot_bank(slot)][((int)slot_v(slot) + y) * 512 + (int)slot_u(slot) + x] = (uint8_t)(slot * 17 + y * 7 + x * 3);
            assert(memcmp(bank, expected, sizeof(bank)) == 0);
        }
    }
    puts("자세별 영역 전송: 두 뱅크 12칸, 4개 가로세로 조합, 원본 행 간격·이웃 칸 보존 통과");
    return 0;
}
