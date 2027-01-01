#!/usr/bin/env python3
"""네트 앞 손 동작의 주요 자세: 두 손 밀어 넣기(push)·세터 2단 공격(dump)을 만들고, 빠른 토스 둘(set_fast·jset_fast)의 토스 뒤를 고친다: python3 nds/tools/blender/overs.py → 이어서 mkmoves.py
밀어 넣기는 페인트(tip.json)의 도움닫기를, 2단 공격은 높은 점프 토스(jset_high.json)의 앞부분을 그대로 써서 상대가 닿기 직전까지 구별하지 못하게 한다. 시각은 그 파일들의 렌더 시각이고 mkmoves.py 가 게임 시각으로 맞춘다."""
import json
from pathlib import Path
P = Path(__file__).with_name("poses"); load = lambda n: json.load(open(P / f"{n}.json"))
T, J = load("tip"), load("jset_high"); A = {("T", k["name"]): k for k in T["keys"]} | {("J", k["name"]): k for k in J["keys"]}


def k(src, t, name, **f): q = json.loads(json.dumps(A[src])); q.update(t=t, name=name, **f); return q
def out(n, base, keys, **kw): json.dump({**{a: b for a, b in base.items() if a != "keys"}, **kw, "keys": keys}, open(P / f"{n}.json", "w"), ensure_ascii=False)
def two(a, b, o, w): return dict(aN=[a, b, o, -o * .4, 0, w], aF=[a - 3, b - 3, o, -o * .4, 0, w])


# 두 손 밀어 넣기: 뜨면서 두 손을 이마 앞에 세우고, 손바닥으로 밀어 낸 뒤 손목이 따라 나간다
out("push", T, [q for q in T["keys"] if q["t"] <= -.42] + [
    k(("T", "JUMPUP"), -.32, "PU_RISE", che=[-4, 2], head=[-16, 0], **two(128, 156, 22, -8), grip=[8]), k(("T", "BACKSWING"), -.17, "PU_LOAD", pel=[8, 0], che=[-8, 0], head=[-18, 0], **two(112, 182, 26, -38), grip=[7]),
    k(("T", "TIP_REACH"), -.06, "PU_GO", pel=[8, 0], che=[-4, 0], head=[-14, 0], **two(122, 168, 22, -34), grip=[6]), k(("T", "TIP"), 0, "PUSH", pel=[9, 0], che=[2, 0], head=[-10, 0], **two(128, 146, 17, -20), grip=[4]),
    k(("T", "TIP_PUSH"), .08, "PU_SNAP", pel=[11, 0], che=[8, 0], head=[-4, 0], **two(122, 124, 14, 22), grip=[6]), k(("T", "TIP_DOWN"), .17, "PU_DOWN", che=[14, 0], **two(72, 96, 14, 14))] + [q for q in T["keys"] if q["t"] > .2])
# 2단 공격: 두 손 토스 자세로 뜬 뒤, 닿기 0.1초 전에 먼 팔을 내리고 가까운 한 손으로 넘긴다
out("dump", J, [q for q in J["keys"] if q["t"] <= -.18] + [
    k(("J", "SET_GIVE"), -.09, "DU_TURN", pel=[8, 10], che=[-4, 2], head=[-50, 0], aN=[140, 178, 30, -12, -24, -26], aF=[104, 160, 36, -18, 26, -16], grip=[10]), k(("J", "SET1"), 0, "DUMP", pel=[8, 6], che=[0, -4], head=[-24, 0], aN=[146, 146, 12, 0, -14, 18], aF=[70, 124, 22, -8, 8, 0], grip=[9]),
    k(("J", "SET_FOLLOW"), .06, "DU_SNAP", pel=[9, 4], che=[6, -6], head=[-12, 0], aN=[134, 126, 9, 0, -14, 44], aF=[50, 114, 18, -4, 4, 0], grip=[11]), k(("J", "SET_HOLD"), .13, "DU_DOWN", pel=[10, 6], che=[10, -2], head=[-6, 0], aN=[86, 100, 10, 0, -6, 24], aF=[34, 104, 16, -4, 0, 0], grip=[9]),
    k(("J", "TOUCH"), .21, "TOUCH", head=[-8, 0], aN=[40, 94, 14, -2, 0, 8], aF=[26, 100, 16, -6, 0, 0], grip=[9]), k(("J", "LAND"), .32, "LAND", head=[-8, 0])] + [q for q in J["keys"] if q["t"] > .4])
# 빠른 토스: 팔을 앞으로 뻗은 채 멈추지 않는다. 손목으로 끊고 곧바로 팔꿈치를 접어 내린다 (0.2초에 손이 어깨 앞 30cm 안)
def drop(n, keys):
    d = load(n); names = [x[1] for x in keys]; hold = next(q for q in d["keys"] if q["name"] == "SET_HOLD"); new = []
    for t, name, a, w in keys: q = json.loads(json.dumps(hold)); q.update(t=t, name=name, aN=[*a, -14, w], aF=[a[0] - 5, a[1] - 5, *a[2:], 14, w]); new.append(q)
    d["keys"] = sorted([q for q in d["keys"] if q["name"] not in names and q["name"] != "SET_HOLD"] + new, key=lambda q: q["t"]); json.dump(d, open(P / f"{n}.json", "w"), ensure_ascii=False)
drop("set_fast", [(.1, "SET_HOLD", [90, 99, 16, -6], 38), (.2, "SET_DROP", [44, 98, 18, -9], 14)])
d = load("jset_fast"); [q.update(aN=[24, 102, 18, -10, -10, 5], aF=[22, 100, 18, -10, 10, 5]) for q in d["keys"] if q["name"] == "TOUCH"]; json.dump(d, open(P / "jset_fast.json", "w"), ensure_ascii=False)
drop("jset_fast", [(.065, "SET_HOLD", [92, 99, 16, -6], 38), (.13, "SET_DROP", [44, 98, 18, -9], 14)])
print("밀어 넣기·2단 공격·빠른 토스 자세를 썼다")
