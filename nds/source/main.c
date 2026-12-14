// Spike Manager (가제) — NDS
// 위 화면: TV 중계 (3D 하드웨어 + HUD 비트맵 + 관중 비트맵) / 아래 화면: 감독 태블릿
#include <nds.h>
#include <stdio.h>
#include <time.h>
#include "gfx.h"
#include "r3d.h"
#include "ui.h"
#include "view.h"
#include "story.h"
#include "game.h"
#include "spr_store.h"

static uint8_t buf_hud[256 * 192], buf_crowd[256 * 192], buf_sub[256 * 192];
static volatile uint32_t vblanks;
static void on_vblank(void) { vblanks++; }

int main(void) {
    videoSetMode(MODE_5_3D);
    videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    r3_init();
    int bg2 = bgInit(2, BgType_Bmp8, BgSize_B8_256x256, 0, 0);   // HUD (3D 앞)
    int bg3 = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 4, 0);   // 관중 (3D 뒤)
    bgSetPriority(bg2, 0);
    bgSetPriority(bg3, 3);
    REG_BG0CNT = BG_PRIORITY(1);                                 // 3D 레이어
    int sbg = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);

    // 선수 그림은 롬 파일 시스템에서 읽는다 (spr_store.c). 못 열면 경기 화면이 비므로 이유를 띄우고 멈춘다
    if (!spr_store_init()) {
        consoleDemoInit();
        printf("Spike Manager\n\nsprite data load failed:\n%s\n\nPlease run with a launcher\nthat passes argv (TWiLight,\nnds-bootstrap) or use the\nSPR_IN_RAM build.", spr_store_error());
        while (1) swiWaitForVBlank();
    }

    game_init((uint32_t)time(NULL) ^ 0x5EED);

    Canvas hud = {buf_hud, 256, 192}, crowd = {buf_crowd, 256, 192}, sub = {buf_sub, 256, 192};
    irqSet(IRQ_VBLANK, on_vblank);
    irqEnable(IRQ_VBLANK);
    uint32_t last = vblanks, fps_mark = vblanks;
    int loops = 0, fps = 60;
    while (1) {
        static int dbg_vc, dbg_late, dbg_top, dbg_w;
        dbg_top = REG_VCOUNT;
        scanKeys();
        uint32_t down = keysDown(), held = keysHeld();
        // 터치: 누르는 첫 프레임은 좌표가 (0,0)으로 오는 기기·에뮬이 있다.
        // 누르고 있는 동안 처음 들어온 유효 좌표로 한 번만 처리한다.
        static bool touch_used;
        touchPosition tp = {0};
        bool touched = false;
        if (held & KEY_TOUCH) {
            touchRead(&tp);
            if (!touch_used && (tp.px || tp.py) && tp.px < 256 && tp.py < 192) { touched = true; touch_used = true; }
        } else touch_used = false;
        // 실제 흐른 vblank 수로 게임 시간 진행 (프레임이 떨어져도 속도는 유지)
        uint32_t now = vblanks;
        int el = (int)(now - last);
        last = now;
        if (el < 1) el = 1;
        if (el > 4) el = 4;
        bool was_match = story_match_mode();
        GameFrame gf = game_frame(&hud, &crowd, &sub, down, held, tp.px, tp.py, touched, el);
        if (gf.in_match != was_match) touch_used = true;   // 화면이 바뀐 터치는 한 번만
        loops++;
        // 1초 동안 가장 무거웠던 프레임 (L 표시용): 평균 fps가 떨어질 때 범인 찾기
        static uint32_t mx_u, mx_d, mx_ui, sh_u, sh_d, sh_ui, sh_fl, sh_fn;
        static int miss, sh_miss;
        if (game_t_upd > mx_u) mx_u = game_t_upd;
        if (game_t_draw > mx_d) mx_d = game_t_draw;
        if (gf.sub_dirty && game_t_ui > mx_ui) mx_ui = game_t_ui;
        if (el >= 2) miss++;
        if (now - fps_mark >= 60) {
            fps = loops * 60 / (int)(now - fps_mark); loops = 0; fps_mark = now;
            sh_u = mx_u; sh_d = mx_d; sh_ui = mx_ui; sh_miss = miss; mx_u = mx_d = mx_ui = 0; miss = 0;
            extern uint32_t r3_flush_dbg[2]; sh_fl = r3_flush_dbg[0]; sh_fn = r3_flush_dbg[1]; r3_flush_dbg[0] = r3_flush_dbg[1] = 0;
        }
        if (gf.in_match && (held & KEY_L) && (down & KEY_SELECT)) view_debug_cut();
        if (held & KEY_L) {   // L: 성능 표시
            char b[64];
            snprintf(b, sizeof(b), "%d fps u%lu d%lu ui%lu t%d e%d+%d w%d", fps, game_t_upd / 34, game_t_draw / 34, game_t_ui / 34, dbg_top, dbg_vc, dbg_late, dbg_w);
            cv_rect(&hud, 0, 60, 200, 13, C_HUD);
            cv_text(&hud, &FONT_COND, 2, 61, b, C_GOLD, 0);
            cv_rect(&hud, 0, 74, 200, 13, C_HUD);
            cv_text(&hud, &FONT_COND, 2, 75, view_debug(), C_GOLD, 0);
            { char b2[64]; snprintf(b2, sizeof(b2), "max u%lu d%lu ui%lu miss%d fl%lu/%lu", sh_u / 34, sh_d / 34, sh_ui / 34, sh_miss, sh_fl, sh_fn); cv_rect(&hud, 0, 88, 200, 13, C_HUD); cv_text(&hud, &FONT_COND, 2, 89, b2, C_GOLD, 0); }
        }

        // 관중 배경(BG3)을 카메라 줌에 맞춰 확대
        float cz, ctx, cty;
        view_cam(&cz, &ctx, &cty);
        if (cz < 1.0f) cz = 1.0f;
        int inv = (int)(256.0f / cz);
        dbg_vc = REG_VCOUNT; dbg_late = (int)(vblanks - now);   // 프레임 작업이 끝난 줄 (192 넘거나 vblank를 넘기면 30fps)
        { uint32_t vb0 = vblanks; swiWaitForVBlank(); dbg_w = (int)(vblanks - vb0); }
        r3_stream_flush();   // 바뀐 선수 프레임만 VRAM 칸에
        REG_BG3PA = inv; REG_BG3PB = 0; REG_BG3PC = 0; REG_BG3PD = inv;
        REG_BG3X = (int)(ctx * 256.0f);
        REG_BG3Y = (int)(cty * 256.0f);
        {   // HUD: 이번에 그린 줄 + 지난번에 그렸다 지운 줄만 이어진 덩어리로 보낸다
            uint32_t m[6];
            for (int i = 0; i < 6; i++) m[i] = hud.track ? (hud.cr[i] | hud.dr[i]) : 0xFFFFFFFFu;
            for (int y = 0; y < 192; y++)
                if (m[y >> 5] >> (y & 31) & 1) {
                    int y1 = y;
                    while (y1 < 192 && (m[y1 >> 5] >> (y1 & 31) & 1)) y1++;
                    DC_FlushRange(buf_hud + y * 256, (y1 - y) * 256);
                    dmaCopyWords(3, buf_hud + y * 256, (uint8_t *)bgGetGfxPtr(bg2) + y * 256, (y1 - y) * 256);
                    y = y1;
                }
        }
        if (gf.crowd_dirty) {
            DC_FlushRange(buf_crowd, sizeof(buf_crowd));
            dmaCopyWords(3, buf_crowd, bgGetGfxPtr(bg3), sizeof(buf_crowd));
        }
        if (gf.sub_dirty) {
            DC_FlushRange(buf_sub, sizeof(buf_sub));
            dmaCopyWords(3, buf_sub, bgGetGfxPtr(sbg), sizeof(buf_sub));
        }
    }
    return 0;
}

// 아래 화면을 다시 그릴 여유: 주사선이 화면 밖(수직 귀선)이거나 위쪽 70줄 안 (그리기 약 60줄)
bool plat_sub_room(void) {
    int vc = REG_VCOUNT;
    return vc >= 192 || vc < 192 - 70;
}
