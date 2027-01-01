// 한 프레임의 게임 흐름: 입력 → 스토리/경기 갱신 → 위 화면 그리기 → 아래 화면 (필요할 때만)
// NDS(main.c)와 Godot 판(native/host.c)이 같이 쓴다 — 하드웨어 일은 각자 바깥에서
#include <nds.h>
#include "game.h"
#include "ui.h"
#include "view.h"
#include "story.h"
#include "portrait.h"
#include "sound.h"
#include "voice.h"
#include "music.h"
#include "net.h"

uint32_t game_t_upd, game_t_draw, game_t_ui;
static int loops;
int ui_draw_part(Canvas *c, int part), ui_kind(void);      // ui.c

void game_init(uint32_t seed) {
    ui_init();
    rng_seed(seed);
    story_init();   // 타이틀 화면부터
}

GameFrame game_frame(Canvas *hud, Canvas *crowd, Canvas *sub, uint32_t down, uint32_t held, int tx, int ty, bool touched, int el) {
    GameFrame f = {0};
    // 경기 화면이면 중계 + 감독 태블릿, 아니면 스토리(장면·허브·훈련)
    bool was_match = story_match_mode();
#ifdef SPIKE_NET
    net_tick();
#endif
    if (was_match && !hud->track) for (int i = 0; i < 6; i++) hud->dr[i] = 0xFFFFFFFFu;   // 추적을 켜는 첫 프레임은 전체를 지운다
    hud->track = was_match;   // 경기 중에만 HUD 줄 추적 (스토리 화면은 매번 전체)
    snd_tick(el / 60.0f);
    if (!was_match || (down & (KEY_SELECT | KEY_START | KEY_X | KEY_Y)) || touched) {      // 화면 조작
        if (touched || (down & (KEY_A | KEY_START | KEY_X | KEY_Y | KEY_SELECT))) snd(story_talking() ? SND_MOVE : SND_OK, 0.8f, 0);
        else if (down & KEY_B) snd(SND_BACK, 0.8f, 0);
        else if (down & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) snd(SND_MOVE, 0.8f, 0);
    }
    story_update(down, held, tx, ty, touched, el / 60.0f);
    bool in_match = story_match_mode();
    if (in_match && was_match) {
#ifdef SPIKE_HOST
        ui_update(down, held, tx, ty, touched);
#else      // 다음 랠리를 나눠 계산하는 두세 화면 동안은 작전·교체가 끼어들지 않게 조작을 붙들었다가 넘긴다
        static uint32_t kept; static int kx, ky; static bool kt;
        if (view_rally_busy()) { kept |= down; if (touched) { kt = true; kx = tx; ky = ty; } ui_update(0, held, tx, ty, false); }
        else { const bool t = touched || kt; ui_update(down | kept, held, touched ? tx : kx, touched ? ty : ky, t); kept = 0; kt = false; }
#endif
    }
    cpuStartTiming(0);
    if (in_match) view_update(el / 60.0f);
    else view_stage_tick(el / 60.0f);
    game_t_upd = cpuGetTiming();
#ifndef SPIKE_HOST
    plat_frame_gate();
#endif
    const uint32_t t_draw = cpuGetTiming();
    view_draw(hud, crowd, &f.crowd_dirty);
    if (!in_match) story_draw_top(hud);
    game_t_draw = cpuGetTiming() - t_draw;
    loops++;
    // 하단 화면 다시 그리기(약 3.8ms = 60줄)는 이번 프레임에 남은 시간이 있을 때만. 없으면 다음 프레임으로 미룬다
    // (매초 한 번 다시 그리던 게 매번 프레임을 하나씩 떨어뜨렸다). 너무 오래 밀리면 그냥 그린다
    static bool last_match = true, sub_pend;
    static int sub_wait;
    bool switched = last_match != in_match;
    const bool sub_new = (in_match ? ui_take_dirty() : story_take_dirty()) || switched;
    sub_pend |= sub_new || (loops % 60) == 0;
    (void)sub_new;
    last_match = in_match;
#ifndef SPIKE_HOST
    // DS 경기: 한 번에 그리면 6~8ms 라 30장을 깨므로 남는 시간에 한 토막씩 그리고, 다 된 장에만 내보낸다
    static int part, cost[3][3] = {{60, 60, 60}, {180, 60, 60}, {180, 60, 60}};      // 다음 토막, 화면 종류(중계·판단·작전판)와 토막마다 지난번에 든 주사선
    if (sub_new) part = 0;
    if (in_match && !switched) {
        bool now = down || touched;      // 입력 반응은 첫 토막을 바로
        game_t_ui = 0;
        while (sub_pend) {
            if (!now && !plat_room(cost[ui_kind()][part]) && ++sub_wait <= 12) break;
            const int k = part, kind = ui_kind(), l0 = plat_lines(); now = false; sub_wait = 0;
            cpuStartTiming(0);
            part = ui_draw_part(sub, k);
            game_t_ui += cpuEndTiming();
            cost[kind][k] = plat_lines() - l0 + 4;
            if (!part) { sub_pend = false; f.sub_dirty = true; }
        }
    } else
#endif
    {
    f.sub_dirty = sub_pend && (plat_sub_room() || switched || down || touched || ++sub_wait > 12 || !in_match);   // 입력 반응은 바로
    if (f.sub_dirty) {
        sub_pend = false; sub_wait = 0;
        cpuStartTiming(0);
        if (in_match) ui_draw(sub); else story_draw_sub(sub);
        game_t_ui = cpuEndTiming();
    }
    }
    if (in_match) vo_tick(el / 60.0f); else vo_reset();
    {   // 배경 음악: 경기에서는 중계 밑에 깔고, 말할 때 더 물러난다
        int mu = in_match ? view_music() : story_music();
        mus_play(mu, !in_match ? 0.62f : mu == MU_WIN || mu == MU_LOSE ? 0.75f : vo_talking() ? 0.15f : 0.25f);
        mus_tick(el / 60.0f);
    }
    snd_crowd(in_match ? view_crowd_level() * (vo_talking() ? 0.65f : 1) : 0);   // 말할 때는 관중이 물러난다
    portrait_pal_commit();
    f.in_match = in_match;
    return f;
}
