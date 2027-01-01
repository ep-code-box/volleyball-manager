// 낮은 공과 빠른 좌우 이동을 실제 투영으로 검사한다.
// 실제 경기에서는 서브 토스 공이 화면 밖으로 나가지 않는지(규격 C4), 공이 윗줄 표시 뒤로 지나갈 때 그 표시가 옅어지는지(C5),
// 서브 카메라가 서버 자리마다 다르고 준비부터 받을 때까지 끊기지 않는지(C6)를 잰다.
#include <assert.h>
#include <stdio.h>
#include "host.h"
#include "../nds/source/view.c"
#ifndef FRAMES
#define FRAMES 30000
#endif
int host_layers(uint8_t *out, int cap);
// 규격 C6. 카메라 빠르기 = 네트 가운데 1m 점이 화면에서 밀린 점 수 (배율이 바뀐 몫까지 든다). 토스 0.7초 전부터 받은 뒤 0.1초까지 앞뒤 장의 차이를 본다
typedef struct { int n; float zoom, slant, x, pan; } Look6;
static struct { int n, got, jerks, back, cut, late, lost; float worst, worst_y, slow_ball, seen_min; Look6 look[2][3], kind[4]; } s6 = {.slow_ball = 99, .seen_min = 99};
static void serve_look(bool in) {
    static bool have, have_v; static float cx, cy, v, vy, bx, zoom_hit; static int after = -1, ph = -1, seen, play;
    if (!in || phase != PH_SETUP && phase != PH_PLAY) { have = have_v = false; after = -1; ph = -1; return; }
    const float d = side(R.serving) == 0 ? 1 : -1; const PState *sv = &ps[R.serving][R.server];
    float bt_, rt = serve_prep(&M.teams[R.serving].roster[R.server], &bt_);
    bool prep = phase == PH_SETUP && toss_t >= rt - 0.7f, fly = phase == PH_PLAY && bi == 0;
    if (phase == PH_SETUP && !prep || phase == PH_PLAY && bi > 0 && (after < 0 || ++after > 6)) { have = have_v = false; if (phase == PH_SETUP) after = -1; ph = phase; return; }
    V2 c = p2(v3(0, 1, 4.5f)), b = p2(ball);
    bool rc_ = R.nbeats > 1 && R.beats[1].pi >= 0 && R.beats[1].team == !R.serving;
    if (have && hitstop <= 0) {
        float w = (cx - c.x) * d;
        if (have_v) { float j = absf(w - v); s6.worst = maxf(s6.worst, j); s6.jerks += j > 1.5f; }
        float wy = c.y - cy; if (have_v) s6.worst_y = maxf(s6.worst_y, absf(wy - vy));
        v = w; vy = wy; have_v = true;
    }
    if (fly && ph == PH_SETUP) {      // 때린 장
        V3 s = sv->pos; V2 kn = p2(v3(s.x, 0.5f + (sv->jt >= 0 ? jump_curve(sv->jt / JUMP_DUR) * sv->jh : 0), s.z)), hd = p2(v3(s.x, 1.8f + (sv->jt >= 0 ? jump_curve(sv->jt / JUMP_DUR) * sv->jh : 0), s.z));
        s6.n++; s6.cut += kn.x < 12 || kn.x > 244 || kn.y > 192 || hd.y < 0;
        const float z = R.serve_contact.z; Look6 *l[2] = {&s6.look[d < 0][z < 3.4f ? 0 : z > 5.6f ? 2 : 1], &s6.kind[R.serve_style]};
        for (int k = 0; k < 2; k++) { l[k]->n++; l[k]->zoom += zoom; l[k]->slant += absf(p2(v3(0, 0, 0)).x - p2(v3(0, 0, 9)).x); l[k]->x += d > 0 ? p2(v3(s.x, 0, s.z)).x : 256 - p2(v3(s.x, 0, s.z)).x; l[k]->pan += v; }
        seen = play = 0; after = 0;
    }
    if (fly && after == 0) {
        if (++play > 1 && play <= 13 && hitstop <= 0) { float go = (b.x - bx) * d; s6.back += go < 0; s6.slow_ball = minf(s6.slow_ball, go); }      // 때린 뒤 0.2초: 공이 가는 쪽으로 나아가는가 (카메라가 공보다 앞서 가면 뒤로 물러나 보인다)
        if (b.x < 0 || b.x > 256 || b.y < 0 || b.y > 192) s6.lost++;
        if (rc_) { V2 r = p2(v3(ps[!R.serving][R.beats[1].pi].pos.x, 1, ps[!R.serving][R.beats[1].pi].pos.z)); seen = r.x >= 8 && r.x <= 248 && r.y > 0 && r.y < 192 ? seen + 1 : 0; }
    }
    if (phase == PH_PLAY && bi == 1 && after == 1 && rc_) { s6.got++; s6.seen_min = minf(s6.seen_min, seen / 60.0f); s6.late += seen < 12; }      // 받기 전에 0.2초 넘게 이어서 보였나
    cx = c.x; cy = c.y; bx = b.x; have = true; ph = phase;
}
static bool serve_report(void) {
    bool ok = s6.n >= 30 && s6.got >= 20 && s6.worst_y < 3.5f && !s6.jerks && !s6.back && !s6.cut && !s6.late && !s6.lost;
    printf("서브 카메라 %d번: 준비~받음에서 한 장 사이 빠르기 변화 최대 %.2f점 (1.5점 넘은 장 %d), 때린 뒤 0.2초에 공이 화면에서 뒤로 간 장 %d (가장 적게 나아간 것 %.1f점), 서버가 잘린 서브 %d, 공이 화면 밖인 장 %d, 받는 선수가 받기 전에 보인 시간 가장 짧은 것 %.2f초 (0.2초가 안 되는 서브 %d/%d)\n", s6.n, s6.worst, s6.jerks, s6.back, s6.slow_ball, s6.cut, s6.lost, s6.seen_min, s6.late, s6.got);
    printf("  세로: 한 장 사이 빠르기 변화 최대 %.2f점\n", s6.worst_y);
    for (int q = 0; q < 2; q++) {
        Look6 *a = &s6.look[q][0], *f = &s6.look[q][2]; float an = maxf(a->n, 1), fn = maxf(f->n, 1), dz = a->zoom / an - f->zoom / fn, ds = a->slant / an - f->slant / fn, dx = f->x / fn - a->x / an;
        printf("  %s 코트, 가까운 쪽 %d번 → 먼 쪽 %d번: 배율 %.2f → %.2f, 네트가 비스듬히 벌어진 폭 %.0f → %.0f점, 서버 자리(화면 끝에서) %.0f → %.0f점\n", q ? "오른쪽" : "왼쪽", a->n, f->n, a->zoom / an, f->zoom / fn, a->slant / an, f->slant / fn, a->x / an, f->x / fn);
        ok = ok && a->n >= 3 && f->n >= 3 && dz > 0.10f && ds > 40 && dx > 8;      // 깊이에 따라 구도가 눈에 띄게 다르다
    }
    Look6 *k = &s6.kind[SV_SPIKE], *g = &s6.kind[SV_FLOAT]; float kp = k->pan / maxf(k->n, 1), gp = g->pan / maxf(g->n, 1);
    printf("  때릴 때 도는 빠르기: 스파이크 서브 %d번 %.1f점/장, 플로터 %d번 %.1f점/장\n", k->n, kp, g->n, gp);
    return ok && k->n >= 3 && g->n >= 3 && kp > gp + 0.5f;
}
// 서브 토스~접촉 구간에 공이 화면 밖인 장, 공이 윗줄 표시(점수판·세트 표시·LIVE) 밑에 깔렸는데 그 표시가 옅어지지 않은 장을 센다
static int match_checks(void) {
    static uint8_t lay[(256 + 456) * 192 * 4 + 20];
    int serves = 0, toss_n = 0, toss_out = 0, serves_out = 0, knee_cut = 0, live = 0, behind = 0, not_dim = 0, slow = 0, stuck = 0; float worst = 0;
    for (int seed = 1; seed <= 3; seed++) {
        host_init(1, 777 * seed); bool was_toss = false, this_out = false; int in_run = 0, far_run = 0;
        for (int f = 0; f < FRAMES; f++) {
            unsigned down = f == 10 ? 128 : f == 20 ? 1 : f == 30 ? 8 : phase == PH_DECIDE && f % 30 == 0 ? 1 : 0;      // 일반 대전 → 팀 고르기에서 START, 지시 창은 골라서 넘긴다
            bool in_match = host_frame(down, down, -1, -1, 0) & 1;      // 타이틀·팀 고르기 화면은 세지 않는다
            serve_look(in_match && !replay_on);
            if (!in_match || replay_on || (phase != PH_PLAY && phase != PH_SETUP)) { in_run = far_run = 0; was_toss = false; continue; }
            V3 b = proj(ball); float r = ball_radius(ball);
            const PState *sv = &ps[R.serving][R.server];
            bool toss = phase == PH_SETUP && toss_t >= 0 && sv->an != AN_NONE;      // 토스가 손을 떠난 뒤부터 접촉까지
            if (toss) {
                if (!was_toss) { serves++; this_out = false; }
                toss_n++;
                float over = maxf(maxf(r - b.y, b.y + r - 192), maxf(VX0 + r - b.x, b.x + r - VX1));
                if (over > 0.01f) { toss_out++; worst = maxf(worst, over); if (!this_out) { serves_out++; this_out = true; } }
                if (proj(v3(sv->pos.x, 0.5f, sv->pos.z)).y > 192) knee_cut++;
            }
            was_toss = toss;
            live++;
            float reach = r + 4, hx = b.x - VX0; bool hidden = false; int amax = 0;
            if (b.y - reach < VIEW_HUD_ROWS && host_layers(lay, sizeof(lay))) {
                int hw; memcpy(&hw, lay + 256 * 192 * 4 + 16, 4);
                const uint8_t *h = lay + 256 * 192 * 4 + 20;
                for (int y = (int)maxf(b.y - reach, 0); y < VIEW_HUD_ROWS && y <= b.y + reach; y++)
                    for (int x = (int)maxf(hx - reach, 0); x < hw && x <= hx + reach; x++) {
                        float dx = x + 0.5f - hx, dy = y + 0.5f - b.y; int a = h[(y * hw + x) * 4 + 3];
                        if (a && dx * dx + dy * dy <= reach * reach) { hidden = true; if (a > amax) amax = a; }
                    }
            }
            if (hidden) {
                behind++; in_run++;
                if (view_hud_fade() == 0) not_dim++;                          // 옅어지기 시작도 안 했다
                else if (in_run >= 10 && amax > 255 * 6 / 16 + 1) slow++;     // 0.15초가 지났는데 다 옅어지지 않았다
            } else in_run = 0;
            far_run = b.y - reach > VIEW_HUD_ROWS + 4 ? far_run + 1 : 0;
            if (far_run >= 20 && view_hud_fade() != 0) stuck++;               // 공이 나간 지 0.3초가 지났는데 돌아오지 않았다
        }
    }
    printf("실제 경기 %d장 (서브 %d번): 서브 토스~접촉 %d장 가운데 공이 화면 밖 %d장 (서브 %d번, 가장 멀리 %.1f점), 서버 무릎이 잘린 장 %d\n", live, serves, toss_n, toss_out, serves_out, worst, knee_cut);
    printf("  공이 윗줄 표시 밑에 깔린 장 %d (%.1f%%): 표시가 옅어지지 않은 장 %d, 0.15초 뒤에도 덜 옅은 장 %d, 공이 나간 뒤 0.3초에 안 돌아온 장 %d\n", behind, 100.0f * behind / maxf(live, 1), not_dim, slow, stuck);
    return serves >= 30 && toss_out == 0 && knee_cut == 0 && behind > 0 && not_dim == 0 && slow == 0 && stuck == 0;
}
int main(void) {
    float th=CAM_DEG*3.14159265f/180.0f;cos_t=cosf(th);sin_t=sinf(th);
    phase=PH_PLAY;camera_frame_dt=1.0f/60;shake_off=v2(0,0);int n=0;
    for(int zi=0;zi<=9;zi++) for(int yi=0;yi<=5;yi++) for(int q=0;q<3;q++) {
        zoom=1.35f+q;focus=v3(0,2.2f,4.5f);cam_x=0;ball=v3(0,yi,zi);
        V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_guard_y=0;camera_keep_ball();
        V3 b=proj(ball);assert(b.y>=CAM_TOP_MIN-.01f && b.y<=CAM_BOTTOM_MAX+.01f);n++;
    }
    // 공이 아래로 빠르게 이동해도 여러 프레임에 걸쳐 여백을 유지한다.
    for(int i=0;i<120;i++) {
        zoom=2.6f;focus=v3(0,1.8f,6);ball=v3(0,2.5f*(1-i/119.0f),8-8*i/119.0f);
        V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_keep_ball();
        V3 b=proj(ball);assert(b.y>=CAM_TOP_MIN-.01f && b.y<=CAM_BOTTOM_MAX+.01f);n++;
    }
    // 추적 초점이 반대쪽에 남은 상태에서 속공·강타·배속을 양방향으로 재생한다.
    for(int dir=-1;dir<=1;dir+=2) for(int rate=1;rate<=4;rate*=2)
    for(int q=0;q<3;q++) {
        zoom=1.35f+q;speed=rate;cam_x=0;focus=v3(-dir*4,1.8f,4.5f);
        camera_guard_x=camera_guard_y=0;
        for(int i=0;i<60;i++) {
            ball=v3(dir*(-7+14*i/59.0f),4.5f*(1-i/59.0f),2+5*i/59.0f);
            ball_v=v3(dir*30,-8,12);
            V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_keep_ball();
            V3 b=proj(ball);
            assert(b.x>=23.99f && b.x<=232.01f);
            assert(b.y>=CAM_TOP_MIN-.01f && b.y<=CAM_BOTTOM_MAX+.01f);n++;
        }
    }
    // 중앙의 느린 공에서는 선읽기 때문에 불필요하게 화면을 흔들지 않는다.
    camera_guard_x=camera_guard_y=0;ball=v3(0,2,4.5f);focus=ball;ball_v=v3(1,0,0);speed=1;
    V3 f=proj_base(focus);pf=v2(f.x,f.y);camera_keep_ball();
    assert(camera_guard_x==0);
    // 서브 이동·드리블에서는 손 프레임이나 공 높이가 바뀌어도 카메라가 따라 떨지 않는다.
    phase=PH_SETUP;R.serving=0;R.server=0;ps[0][0].an=AN_NONE;
    for(int routine=0;routine<2;routine++) {
        toss_t=routine?0.2f:-1;zoom=2.8f;focus=v3(-7,1,1);cam_x=-3;
        cam_cut=true;      // 화면을 새로 놓는다 (camera_glide 가 이어 붙이지 않게)
        V3 f=proj_base(focus);V2 expected=v2(0,0);
        for(int i=0;i<20;i++) {
            pf=v2(f.x,f.y);camera_guard_x=14;camera_guard_y=-9;
            ball=v3(-9+i*0.2f,i*0.25f,1);ball_v=v3(30,-20,0);
            camera_keep_ball();
            if(!i)expected=pf;
            assert(absf(pf.x-expected.x)<0.00001f && absf(pf.y-expected.y)<0.00001f);
            V3 low=proj(v3(ps[0][0].pos.x,0.11f,ps[0][0].pos.z));assert(low.y<=156.01f);
        }
    }
    printf("카메라 공의 가로·세로 여백 %d조건 통과: x=24~232, y=6~166\n",n);
    bool ok=match_checks(), ok6=serve_report();
    assert(ok); assert(ok6);
    return 0;
}
