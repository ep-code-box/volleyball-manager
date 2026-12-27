// 검사: 이름이 긴 선수가 나와도 중계 문구가 잘리거나 한글이 깨지지 않는지, 자막이 화면(256) 안에 드는지 (make -C native text-check)
#include <stdio.h>
#include <string.h>
#include "../nds/source/ui.c"
#define m M
static Rally r; static Event ev[16]; static Decision d;
static int bad; static char longest[6][160]; static const char *KIND[6] = {"중계", "득점 요약", "알림", "카드 제목", "카드 설명", "카드 위험"};
static bool utf8(const char *s) {
    for (const unsigned char *p = (const unsigned char *)s; *p;) { int k = *p < 0x80 ? 1 : *p >> 5 == 6 ? 2 : *p >> 4 == 14 ? 3 : 0; if (!k) return false; for (int i = 1; i < k; i++) if (p[i] >> 6 != 2) return false; p += k; }
    return true;
}
static int wide, over; static char ws[200];
static void caption(const char *s) {      // 화면 아래 자막: 넓으면 좁은 글꼴로 그린다 (view.c)
    int w = text_w(&FONT_REG, s) + 22; if (w > 256) w = text_w(&FONT_COND, s) + 22;
    if (w > 256 && over++ < 10) printf("화면을 넘음 %d픽셀: %s\n", w, s);
    if (w > wide) { wide = w; snprintf(ws, sizeof(ws), "%s", s); }
}
// 아래 화면: 문자중계의 강조 줄과 지난 줄, 지시 카드 (ui.c 의 자리 계산을 그대로 쓴다)
static int cut; static char seen[400][150]; static int nseen;
static void report(const char *k, const char *s, int over_) { cut++; for (int i = 0; i < nseen; i++) if (!strcmp(seen[i], s)) return; if (nseen < 400) snprintf(seen[nseen++], 150, "%s", s); if (nseen < 25) printf("%s 에서 잘림 (%d): %s\n", k, over_, s); }
static void logline(const char *raw) {
    int a, b, t, tx; const Font *f; const char *s = log_split(raw, &a, &b, &t), *h = log_head(s, a, b, &tx, &f);
    int w = text_w(f, h) - (252 - tx); if (w > 0) report("강조 줄", raw, w);
    w = text_w(&FONT_COND, s) - (250 - (a >= 0 ? 47 : 6)); if (w > 0) report("지난 줄", raw, w);
}
static void cardlook(const Card *cd) {
    int th, n = card_title(NULL, 0, 0, cd, &th); if (n > 3) report("카드 제목", cd->title, n);
    int r = cv_text_wrap(NULL, &FONT_COND, 0, 0, CARD_TW, 12, 9, cd->desc, 0); if (r > CARD_ROOM(th)) report("카드 설명", cd->desc, r - CARD_ROOM(th));
    r = cv_text_wrap(NULL, &FONT_COND, 0, 0, CARD_TW, 12, 9, cd->risk, 0); if (r > 3) report("카드 위험", cd->risk, r - 3);
}
static void look(int k, const char *s, size_t cap) {
    if (strlen(s) > strlen(longest[k])) snprintf(longest[k], sizeof(longest[k]), "%s", s);
    if (!utf8(s) || strlen(s) + 3 >= cap) { if (bad++ < 10) printf("잘림: [%s] %s\n", KIND[k], s); }      // 꽉 찼으면 잘렸을 수 있다
}
int main(void) {
    static Team tm[OPP_COUNT + 1]; long n = 0; char q[300];
    for (int i = 0; i < OPP_COUNT; i++) build_story_opp(&tm[i], i);
    build_story_team(&tm[OPP_COUNT]);
    for (int a = 0; a <= OPP_COUNT; a++) for (int b = 0; b <= OPP_COUNT; b++) for (int g = 0; g < 6; g++) {
        if (a == b) continue;
        match_init_teams(&m, &tm[a], &tm[b], 77u + (uint32_t)(a * 1000 + b * 50 + g)); m.human_mask = 3;
        while (!m.finished) {
            match_sim_rally(&m, &r);
            for (int i = 0; i < r.nbeats; i++) { const char *s = r.beats[i].txt; look(0, s, TXT_LEN); n++; caption(s); }
            look(1, r.summary, TXT_LEN); snprintf(q, sizeof(q), "%s 득점 · %s", m.teams[r.winner].short_name, r.summary); caption(q); match_apply_point(&m, r.winner);
            { int l = (int)strlen(r.summary); bool e = l >= 6 && !strcmp(r.summary + l - 6, "범실"); snprintf(q, sizeof(q), e ? "28:26 %s 득점 (상대 %s)" : "28:26 %s %s", m.teams[r.winner].short_name, r.summary); logline(q); }
            int k = match_coach_decisions(&m, ev, 16); for (int i = 0; i < k; i++) {
                look(2, ev[i].text, TXT_LEN); const char *x = ev[i].text; snprintf(q, sizeof(q), " ▷ %s %s", m.teams[ev[i].team].short_name, x); logline(q); size_t a = strlen("분석 · ");
                if (ev[i].type == EV_ORDER) caption(x); else { snprintf(q, sizeof(q), "%s %s", m.teams[ev[i].team].short_name, x); caption(q); }
                if (ev[i].type == EV_SCOUT && !strncmp(x, "분석 · ", a)) { snprintf(q, sizeof(q), "읽혔다! %s", x + a); caption(q); snprintf(q, sizeof(q), " ▷ 읽혔다! %s", x + a); logline(q); }
            }
            for (int t = 0; t < 2; t++) if (match_check_decision(&m, t, &d)) { for (int i = 0; i < d.ncards; i++) { cardlook(&d.cards[i]); look(3, d.cards[i].title, sizeof(d.cards[i].title)); snprintf(q, sizeof(q), "지시 · %s", d.cards[i].title); caption(q); snprintf(q, sizeof(q), " ▶ 지시 · %s", d.cards[i].title); logline(q); look(4, d.cards[i].desc, sizeof(d.cards[i].desc)); look(5, d.cards[i].risk, sizeof(d.cards[i].risk)); } match_apply_order(&m, t, &d.cards[m.rally_no % d.ncards]); }
        }
    }
    printf("문구 %ld개, 잘리거나 깨진 것 %d개\n", n, bad);
    for (int k = 0; k < 6; k++) printf("가장 긴 %s %d바이트: %s\n", KIND[k], (int)strlen(longest[k]), longest[k]);
    printf("가장 넓은 자막 %d픽셀, 화면을 넘는 것 %d개: %s\n", wide, over, ws);
    printf("아래 화면에서 잘리는 것 %d번 (%d가지)\n", cut, nseen);
    return bad || over || cut;
}
