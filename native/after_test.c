// 검사: 득점 뒤 연출 (make -C native after-check). 화면에 그려진 결과를 잰다
//  A1 같은 자세(실망·환호·서 있기)가 한 화면에 두 명을 넘지 않는다  A2 이긴 팀이 모여 어깨를 겯거나 둘씩 손을 마주친다 (손바닥 사이 12cm 안)
//  A3 4초 안에 끝나고, 어깨를 겯은 채 다음 랠리로 넘어가지 않는다.  장면 번호를 보려면 spike_after 씨앗 -v
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "../nds/source/view.c"
static bool counted(int c) {
    return c == M3_SAD || c == M3_SAD2 || c == M3_SAD3 || c == M3_SAD4 || c == M3_CHEER || c == M3_CHEER2 || c == M3_CHEER3 || c == M3_IDLE || c == M3_FOCUS || c == M3_FOCUS2 || (c == M3_NETWAIT && phase_t > AFTER_GO);
}
int main(int argc, char **argv) {
    r3_gpu = r3_models = 1; view_drawn_on = true;
    int len = argc > 3 ? atoi(argv[3]) : 40000, f0 = 0, ph0 = -1, w = 0; bool talk = argc > 2 && !strcmp(argv[2], "-v");
    int points = 0, bad = 0, over = 0, frames = 0, ring_n = 0, ring_ok = 0, pair_n = 0, pair_ok = 0, stuck = 0, hug = 0, clap = 0, lies = 0; float gap = 0, hugs = 0, first = 0;
    bool lie = false;
    host_init(1, argc > 1 ? atoi(argv[1]) : 17);
    for (int f = 0; f < len; f++) {
        unsigned d = f == 10 ? 128 : f == 20 ? 1 : f == 120 ? 8 : 0;
        if (phase == PH_DECIDE && f % 30 == 0) d = 1;
        if (f > 200 && phase == PH_END && f % 120 == 0) d = 8;
        memset(view_drawn, 0, sizeof view_drawn);
        host_frame(d, d, -1, -1, 0);
        if (phase == PH_AFTER && ph0 != PH_AFTER && phase_t < 1) { f0 = f; w = after_w; points++; hug = clap = 0; first = 0; lie = false; if (talk) printf("득점 %d: 장면 %d, 이긴 팀 %d, %s\n", points, f, w, after_ring ? "모이기" : "하이파이브"); }
        if (phase != PH_AFTER && ph0 == PH_AFTER && f - f0 > 200) {
            if (after_ring) { ring_n++; ring_ok += hug >= 5; hugs += first > 0 ? AFTER_LIVE_TIME - first : 0; } else { pair_n++; pair_ok += clap >= 2; }
            if (talk && !after_ring && clap < 3) for (int i = 0; i < MAX_ROSTER; i++) if (ps[w][i].on && ps[w][i].react == 1) printf("   못 마주침 %d(짝 %d) 동작 %d %.2f 남은 거리 %.2f %.2f\n", i, after_mate[i], ps[w][i].an, ps[w][i].at, ps[w][i].ap.x - ps[w][i].pos.x, ps[w][i].ap.z - ps[w][i].pos.z);
            if (talk) printf("   끝 %d장: 겯은 사람 %d, 마주친 쌍 %d\n", f - f0, hug, clap);
            lies += lie;
        }
        if (phase != PH_AFTER && phase != PH_CUT && !replay_on) for (int t = 0; t < 2; t++) for (int i = 0; i < MAX_ROSTER; i++) if (ps[t][i].on && ps[t][i].an == AN_HUDDLE) stuck++;
        if (phase == PH_AFTER && !replay_on) {
            int n[M3_COUNT] = {0}, h = 0; bool two = false; frames++;
            for (int t = 0; t < 2; t++) for (int i = 0; i < MAX_ROSTER; i++) {
                Drawn *b = &view_drawn[t][i]; const PState *st = &ps[t][i];
                if (!b->on || !body_seen(v3(b->x, 0, b->z))) continue;
                if (counted(b->clip) && ++n[b->clip] > 2) two = true;
                h += b->clip == M3_HUDDLE; lie |= after_lies(t, st);
                if (st->an == AN_HIGH2 && st->at >= 0 && st->at < 0.0155f && after_mate[i] > i) {
                    const PState *o = &ps[t][after_mate[i]]; float g = absf(o->pos.x - st->pos.x) - 0.43f / 1.70f * (BODY_M(&M.teams[t].roster[i]) + BODY_M(&M.teams[t].roster[after_mate[i]]));
                    if (o->an != AN_HIGH2 || absf(o->at - st->at) > 0.001f) bad++;
                    gap = maxf(gap, absf(g)); clap++;
                }
            }
            if (h > hug) hug = h; if (h >= 5 && first == 0) first = phase_t;
            over += two; if (two && talk) { printf("   장면 %d (%.2f초) 셋 이상:", f, phase_t); for (int c = 0; c < M3_COUNT; c++) if (n[c] > 2) printf(" 동작%d×%d", c, n[c]); printf("\n"); }
        }
        ph0 = phase;
    }
    printf("득점 %d번 %d장: 같은 자세 셋 이상 %d장 | 모이기 %d번 가운데 다섯 넘게 겯은 것 %d번, 겯고 있는 시간 평균 %.1f초 | 하이파이브 %d번 가운데 두 쌍 넘게 마주친 것 %d번, 손바닥 어긋남 최대 %.0fcm | 엎드려 머문 것 %d번 | 겯은 채 넘어감 %d\n",
           points, frames, over, ring_n, ring_ok, ring_ok ? hugs / ring_ok : 0, pair_n, pair_ok, gap * 100, lies, stuck);
    return points < 20 || over || bad || stuck || gap > 0.12f || ring_ok * 10 < ring_n * 8 || pair_ok * 10 < pair_n * 8;
}
