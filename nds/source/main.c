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

    ui_init();
    rng_seed((uint32_t)time(NULL) ^ 0x5EED);
    story_init();   // 타이틀 화면부터

    Canvas hud = {buf_hud, 256, 192}, crowd = {buf_crowd, 256, 192}, sub = {buf_sub, 256, 192};
    irqSet(IRQ_VBLANK, on_vblank);
    irqEnable(IRQ_VBLANK);
    uint32_t last = vblanks, fps_mark = vblanks;
    int loops = 0, fps = 60;
    uint32_t t_ui = 0;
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
        // 경기 화면이면 중계 + 감독 태블릿, 아니면 스토리(장면·허브·훈련)
        bool was_match = story_match_mode();
        if (was_match && !hud.track) for (int i = 0; i < 6; i++) hud.dr[i] = 0xFFFFFFFFu;   // 추적을 켜는 첫 프레임은 전체를 지운다
        hud.track = was_match;   // 경기 중에만 HUD 줄 추적 (스토리 화면은 매번 전체)
        story_update(down, held, tp.px, tp.py, touched, el / 60.0f);
        bool in_match = story_match_mode();
        if (in_match && was_match) ui_update(down, held, tp.px, tp.py, touched);
        if (in_match != was_match) touch_used = true;   // 화면이 바뀐 터치는 한 번만
        cpuStartTiming(0);
        if (in_match) view_update(el / 60.0f);
        else view_stage_tick(el / 60.0f);
        uint32_t t_upd = cpuGetTiming();
        bool crowd_dirty = false;
        view_draw(&hud, &crowd, &crowd_dirty);
        if (!in_match) story_draw_top(&hud);
        uint32_t t_draw = cpuGetTiming() - t_upd;
        loops++;
        // 1초 동안 가장 무거웠던 프레임 (L 표시용): 평균 fps가 떨어질 때 범인 찾기
        static uint32_t mx_u, mx_d, mx_ui, sh_u, sh_d, sh_ui, sh_fl, sh_fn;
        static int miss, sh_miss;
        if (t_upd > mx_u) mx_u = t_upd;
        if (t_draw > mx_d) mx_d = t_draw;
        if (el >= 2) miss++;
        if (now - fps_mark >= 60) {
            fps = loops * 60 / (int)(now - fps_mark); loops = 0; fps_mark = now;
            sh_u = mx_u; sh_d = mx_d; sh_ui = mx_ui; sh_miss = miss; mx_u = mx_d = mx_ui = 0; miss = 0;
            extern uint32_t r3_flush_dbg[2]; sh_fl = r3_flush_dbg[0]; sh_fn = r3_flush_dbg[1]; r3_flush_dbg[0] = r3_flush_dbg[1] = 0;
        }
        if (in_match && (held & KEY_L) && (down & KEY_SELECT)) view_debug_cut();
        if (held & KEY_L) {   // L: 성능 표시
            char b[64];
            snprintf(b, sizeof(b), "%d fps u%lu d%lu ui%lu t%d e%d+%d w%d", fps, t_upd / 34, t_draw / 34, t_ui / 34, dbg_top, dbg_vc, dbg_late, dbg_w);
            cv_rect(&hud, 0, 60, 200, 13, C_HUD);
            cv_text(&hud, &FONT_COND, 2, 61, b, C_GOLD, 0);
            cv_rect(&hud, 0, 74, 200, 13, C_HUD);
            cv_text(&hud, &FONT_COND, 2, 75, view_debug(), C_GOLD, 0);
            { extern uint32_t ui_dbg[3]; char b2[64]; snprintf(b2, sizeof(b2), "max u%lu d%lu ui%lu miss%d fl%lu/%lu", sh_u / 34, sh_d / 34, sh_ui / 34, sh_miss, sh_fl, sh_fn); (void)ui_dbg; cv_rect(&hud, 0, 88, 200, 13, C_HUD); cv_text(&hud, &FONT_COND, 2, 89, b2, C_GOLD, 0); }
        }
        static bool last_match = true;
        // 하단 화면 다시 그리기(약 3.8ms = 60줄)는 이번 프레임에 남은 시간이 있을 때만. 없으면 다음 프레임으로 미룬다
        // (매초 한 번 다시 그리던 게 매번 프레임을 하나씩 떨어뜨렸다). 너무 오래 밀리면 그냥 그린다
        static bool sub_pend;
        static int sub_wait;
        bool switched = last_match != in_match;
        sub_pend |= (in_match ? ui_take_dirty() : story_take_dirty()) || (loops % 60) == 0 || switched;
        last_match = in_match;
        int vc_now = REG_VCOUNT;
        bool room = vc_now >= 192 || vc_now < 192 - 70;
        bool sub_dirty = sub_pend && (room || switched || down || touched || ++sub_wait > 12 || !in_match);   // 입력 반응은 바로
        if (sub_dirty) { sub_pend = false; sub_wait = 0; }
        cpuStartTiming(0);
        if (sub_dirty) { if (in_match) ui_draw(&sub); else story_draw_sub(&sub); t_ui = cpuEndTiming(); if (t_ui > mx_ui) mx_ui = t_ui; }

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
        if (crowd_dirty) {
            DC_FlushRange(buf_crowd, sizeof(buf_crowd));
            dmaCopyWords(3, buf_crowd, bgGetGfxPtr(bg3), sizeof(buf_crowd));
        }
        if (sub_dirty) {
            DC_FlushRange(buf_sub, sizeof(buf_sub));
            dmaCopyWords(3, buf_sub, bgGetGfxPtr(sbg), sizeof(buf_sub));
        }
    }
    return 0;
}
