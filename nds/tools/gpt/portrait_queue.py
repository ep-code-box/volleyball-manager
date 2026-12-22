#!/usr/bin/env python3
"""초상을 기준 화풍으로 뽑는다 (Safari 의 ChatGPT). 한 장에 여섯 명 또는 한 사람의 여섯 표정.

  python3 nds/tools/gpt/portrait_queue.py 출력폴더 시트이름 [시트이름 …]      시트: cast_팀번호, mix_번호(출력폴더/mix.json 의 여섯 명), emo_인물이름
출력폴더/face_이름.png 이 있으면(먼저 고른 얼굴) 표정 시트에 같은 사람으로 붙인다.

머리 모양·머리색·피부는 게임 데이터(출력폴더/roster.txt, work 의 dump 로 뽑는다)를 따라 경기 속 선수와 맞춘다.
한도에 걸리면 10분마다 다시 묻는다. 다른 도구로 대신하지 않는다 (AGENTS.md 2번).
"""
import json, os, subprocess, sys, time
from pathlib import Path
R = Path(__file__).resolve().parents[3]; OUT = Path(sys.argv[1]).resolve()
HAIR = ["턱선 길이 단발", "짧게 높이 묶은 포니테일", "뒤로 높이 올린 똥머리", "허리까지 오는 긴 포니테일", "길게 땋아 내린 한 갈래 머리"]
SKIN = ["거의 흰 밝은 피부", "살짝 그을린 피부", "짙은 갈색 피부"]
COL = {"1c1412": "검정", "24181f": "보랏빛 검정", "241824": "보랏빛 검정", "241a18": "검정", "2a1d1a": "아주 짙은 갈색", "2e1e16": "짙은 갈색", "2a1810": "짙은 갈색", "4a3020": "갈색",
       "6b442a": "밝은 갈색", "8a5a38": "밤색", "c9a06a": "금발", "3a2418": "짙은 갈색", "3a2618": "짙은 갈색"}
TEAM = {"rbt": "주황색(#f08a24)", "new": "주황색(#f08a24)", "pnk": "분홍색(#e64a83)", "grn": "초록색(#1f9e6e)", "hbu": "하늘색(#3a8fd8)", "hge": "남색(#3a5aa8)", "stw": "회색(#7a8596)"}
# 얼굴이 서로 달라 보이게: 성격과 인상 (이름은 그림에 넣지 않는다)
LOOK = {"노은비": "31세, 침착하고 책임감 있는 주장, 눈매가 차분함", "차민서": "22세, 밝고 들뜬 신인, 눈이 크고 입꼬리가 올라감", "오다연": "24세, 키 크고 담백한 농구 출신, 무심한 눈",
        "박세아": "27세, 냉소적이고 나른한 눈, 한쪽 입꼬리", "윤채원": "25세, 성실하고 말수 적음, 처진 순한 눈", "강보람": "23세, 장난기 많은 웃는 상", "서하늘": "29세, 조용하고 소심함, 눈을 살짝 내리깜, 머리를 묶지 않은 턱선 길이의 짧은 단발(포니테일이 아님)",
        "권도경": "31세, 엄격하고 묵직한 주장, 눈썹이 곧음", "이다온": "25세, 똑똑하고 침착한 세터, 예리한 눈빛", "김서진": "34세, 세계적인 에이스, 여유와 위엄이 있는 눈",
        "모니카 로하스": "25세 중남미 선수, 자신감 있는 미소", "엘레나 보리소바": "25세 동유럽 선수, 푸른 눈, 차가운 인상", "이레나 노박": "24세 동유럽 선수, 날카로운 인상", "양효주": "35세, 노련하고 무덤덤함",
        "임가온": "25세, 끈질긴 리베로, 동그란 눈", "류지안": "20세, 긴장한 신인", "윤가람": "22세, 야무진 주장", "국보람": "26세, 덩치 크고 무뚝뚝함", "서지원": "37세, 백전노장, 부드러운 눈가",
        "감독": "38세 여자, 은퇴한 레전드 감독, 턱선 길이 검은 단발, 남색 트레이닝복 상의(지퍼 올림), 침착한 눈", "단장": "45세 남자, 짧은 검은 머리, 둥근 안경, 회색 정장과 남색 넥타이, 사무적인 표정",
        "백하윤": "21세, 자신만만한 대학 에이스, 또렷한 눈", "차서연": "27세, 온화한 엄마 선수, 부드러운 눈", "문지아": "22세, 말수 적은 무표정", "강해솔": "22세, 쿨하고 건방진 눈"}
BASE = """첨부한 두 그림이 화풍의 기준이야. 두 번째는 얼굴을 확대한 거야. 그 화풍 그대로 게임 초상을 그려 줘.
화풍: 굵기가 고른 진한 외곽선, 두 단계뿐인 평평한 셀 채색, 번짐이나 부드러운 그러데이션 없음, 분홍빛 옅은 그늘, 가늘고 날카로운 눈(호박색이나 갈색 눈동자, 짙은 위 속눈썹 선), 작은 코와 입, 뾰족하지 않은 갸름한 턱. 볼 홍조와 반짝이는 큰 눈은 넣지 마. 반실사나 웹툰풍은 안 돼.
배치: 가로 3칸, 세로 2칸의 같은 크기 여섯 칸. 칸마다 한 명, 가슴 위 상반신, 살짝 비스듬한 정면, 얼굴이 칸의 위쪽 가운데, 여섯 칸 모두 얼굴 크기와 눈높이가 같게. 머리 꼭대기가 칸 밖으로 잘리지 않게. 칸 배경은 모두 똑같은 한 가지 색 옅은 회분홍(#d8c4c8), 칸 사이에 선이나 틈 없음.
옷: 검은 깃과 검은 옆선이 있는 민소매 배구 유니폼, 바탕은 {team}. 글자, 숫자, 로고 없음. 모두 성인 운동선수의 어깨와 목.
"""


def roster():
    d = {}
    for l in (OUT / "roster.txt").read_text().splitlines():
        t, n, i, h, c, s, age, tall, tag = l.split("|"); d.setdefault(t, []).append((n, int(h), c, int(s), int(age), tag)); d.setdefault(n, (t, int(h), c, int(s), int(age), tag))
    return d


def person(n, h, c, s, age): return f"{LOOK.get(n, str(age) + '세')}. 머리: {COL.get(c, '짙은 갈색')} {HAIR[h]}. {SKIN[s]}."


def prompt(name):
    D = roster(); kind, key = name.split("_", 1)
    if kind == "cast":
        t, k = key[:-1], int(key[-1]); six = D[t][k * 6:k * 6 + 6]; p = BASE.format(team=TEAM[t])
        if t == "rbt" and k == 0: pass
        return p + "여섯 명은 서로 다른 사람이라 얼굴형, 눈매, 앞머리가 달라야 해. 모두 기본 표정(차분하게 앞을 봄).\n" + "\n".join(f"{i + 1}번 칸: {person(n, h, c, s, a)}" for i, (n, h, c, s, a, _) in enumerate(six))
    if kind == "mix":
        rows = []
        for i, n in enumerate(json.loads((OUT / "mix.json").read_text())[int(key)]):
            if n == "강철민": rows.append(f"{i + 1}번 칸: 남자 감독, 50대 초반, 짧은 갈색 머리, 각진 턱과 짙은 눈썹, 무뚝뚝한 표정. 이 칸만 옷은 짙은 회색 트레이닝복 상의(지퍼 올림)."); continue
            t, h, c, s, a, tag = D[n]; rows.append(f"{i + 1}번 칸: {person(n, h, c, s, a)} 유니폼 바탕 {TEAM[t]}.")
        return BASE.format(team="칸마다 아래에 적은 색") + "여섯 명은 서로 다른 사람이라 얼굴형, 눈매, 앞머리가 달라야 해. 모두 기본 표정(차분하게 앞을 봄).\n" + "\n".join(rows)
    n = key
    if n in ("감독", "단장"): who, team = LOOK[n], ""; p = BASE.split("옷:")[0]
    else: t, h, c, s, a, _ = D[n]; who = person(n, h, c, s, a); p = BASE.format(team=TEAM[t])
    return p + f"여섯 칸 모두 같은 한 사람이야: {who}\n" + ("세 번째 첨부 그림이 바로 이 사람이야. 얼굴, 머리, 옷을 그대로 따라 그려.\n" if (OUT / f"face_{n}.png").exists() else "") + f"얼굴형, 머리, 옷은 여섯 칸이 완전히 같고 표정만 달라.\n1번 칸: 기본. 2번 칸: 웃음(눈이 가늘게 휘고 입을 벌려 웃음). 3번 칸: 슬픔(눈썹 끝이 내려가고 시선을 떨굼). 4번 칸: 결의(눈썹을 내리고 앞을 똑바로 노려봄). 5번 칸: 놀람(눈이 커지고 입이 조금 벌어짐). 6번 칸: 화남(이를 악물고 눈썹을 찌푸림)."


if __name__ == "__main__":
    refs = f"{R}/nds/art/ref/style_ok_sheet.png,{OUT}/ref_face4.png"
    for name in sys.argv[2:]:
        dst = OUT / f"{name}.png"
        face = OUT / f"face_{name[4:]}.png"; use = refs + (f",{face}" if name.startswith("emo_") and face.exists() else "")
        ok = lambda: dst.exists() and dst.stat().st_size > 10000
        while not ok():
            r = subprocess.run([sys.executable, R / "nds/tools/gpt/gpt_edit.py", use, prompt(name), dst], env={**os.environ, "NEWCHAT": "1"}, capture_output=True, text=True)
            print(time.strftime("%H:%M"), name, r.returncode, (r.stdout.strip().splitlines() or [r.stderr[-200:]])[-1], flush=True)
            if ok(): break
            time.sleep(600)
    print("모두 받음", flush=True)
