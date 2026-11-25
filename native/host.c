// PC(Godot) 판 본체: NDS main.c 가 하던 하드웨어 일을 대신한다 (게임 흐름은 nds/source/game.c 를 그대로)
// 위 화면 = 관중 비트맵(카메라 줌) → 3D(소프트웨어, r3_scale 배) → HUD 비트맵 순으로 합성, 아래 화면 = 비트맵 하나
#include <math.h>
#include <string.h>
#include <nds.h>
#include "host.h"
#include "game.h"
#include "gfx.h"
#include "r3d.h"
#include "view.h"
#include "story.h"

uint16_t host_pal_main[256], host_pal_sub[256];
int host_vcount;
extern int r3_scale;
float *r3_host_fb(int *w, int *h);

static uint8_t buf_hud[256 * 192], buf_crowd[256 * 192], buf_sub[256 * 192];
static Canvas hud = {buf_hud, 256, 192}, crowd = {buf_crowd, 256, 192}, sub = {buf_sub, 256, 192};
static bool touch_used;

bool plat_sub_room(void) { return true; }

void host_init(int scale, uint32_t seed) {
    r3_scale = scale < 1 ? 1 : (scale > 4 ? 4 : scale);
    r3_init();
    game_init(seed);
}

int host_scale(void) { return r3_scale; }

int host_frame(uint32_t down, uint32_t held, int tx, int ty, bool touching) {
    // 터치는 누르는 동안 한 번만 (NDS main.c 와 같게)
    bool touched = false;
    if (touching) {
        held |= KEY_TOUCH;
        if (!touch_used && tx >= 0 && ty >= 0 && tx < 256 && ty < 192) { touched = true; touch_used = true; }
    } else touch_used = false;
    bool was_match = story_match_mode();
    GameFrame gf = game_frame(&hud, &crowd, &sub, down, held, tx, ty, touched, 1);   // 3D 시작·끝은 view.c 가 부른다
    if (gf.in_match != was_match) touch_used = true;
    return (gf.in_match ? 1 : 0) | (gf.sub_dirty ? 2 : 0);
}

static inline void c15(uint16_t c, uint8_t *o) {
    o[0] = (uint8_t)(((c & 31) * 255) / 31);
    o[1] = (uint8_t)((((c >> 5) & 31) * 255) / 31);
    o[2] = (uint8_t)((((c >> 10) & 31) * 255) / 31);
    o[3] = 255;
}

// 위 화면 RGBA (256*S x 192*S)
void host_top(uint8_t *out) {
    int W, H;
    float *fb = r3_host_fb(&W, &H);
    int S = r3_scale;
    float cz, ctx, cty;
    view_cam(&cz, &ctx, &cty);
    if (cz < 1.0f) cz = 1.0f;
    float inv = 1.0f / cz;
    uint8_t back[4];
    c15(host_pal_main[0], back);
    for (int y = 0; y < H; y++) {
        float sy = (y + 0.5f) / S;
        int hy = (int)sy;
        int cy = (int)floorf(cty + sy * inv);
        for (int x = 0; x < W; x++) {
            float sx = (x + 0.5f) / S;
            uint8_t *o = out + ((size_t)y * W + x) * 4;
            uint8_t h = buf_hud[hy * 256 + (int)sx];
            if (h) { c15(host_pal_main[h], o); continue; }
            uint8_t px[4];
            memcpy(px, back, 4);
            int cx = (int)floorf(ctx + sx * inv);
            if (cx >= 0 && cx < 256 && cy >= 0 && cy < 192) {
                uint8_t c = buf_crowd[cy * 256 + cx];
                if (c) c15(host_pal_main[c], px);
            }
            const float *f = fb + ((size_t)y * W + x) * 4;
            float k = 1 - f[3];
            o[0] = (uint8_t)fminf(255, f[0] * 255 + px[0] * k);
            o[1] = (uint8_t)fminf(255, f[1] * 255 + px[1] * k);
            o[2] = (uint8_t)fminf(255, f[2] * 255 + px[2] * k);
            o[3] = 255;
        }
    }
}

// 아래 화면 RGBA (256 x 192)
void host_bottom(uint8_t *out) {
    for (int i = 0; i < 256 * 192; i++) c15(host_pal_sub[buf_sub[i]], out + i * 4);
}
