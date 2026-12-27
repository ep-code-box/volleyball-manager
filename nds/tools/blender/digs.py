#!/usr/bin/env python3
"""디그 세 가지의 주요 자세(poses/dig_lunge·dig_pancake·dig_roll.json)를 만든다: python3 nds/tools/blender/digs.py
기준은 docs/VOLLEYBALL_RESEARCH.md 5-1 의 중계 장면(정지 화면으로 본 순서와 시각)과 원화 DIGSIDE·PANCAKE·ROLL1 이다."""
import json
from pathlib import Path
P = Path(__file__).with_name("poses"); D = json.load(open(P / "dive.json")); R = json.load(open(P / "rcv_low.json")); A = {k["name"]: k for k in R["keys"] + D["keys"]}


def k(src, t, name, **f): q = json.loads(json.dumps(A[src])); q.update(t=t, name=name, **f); return q
def out(n, base, keys, **kw): json.dump({**{a: b for a, b in base.items() if a != "keys"}, **kw, "keys": keys}, open(P / f"{n}.json", "w"), ensure_ascii=False)


run_in = [q for q in D["keys"] if q["t"] <= -.16]
# 팬케이크: 손바닥을 바닥에 깔고 그 위에 공이 떨어진다. 가슴을 바닥에 붙이고, 한 다리는 뒤로 뻗고 한 무릎은 옆으로 당긴다
flat = dict(aF=[76, 88, 6, 0, 0, 0], aN=[64, 82, 22, 4, 0, 0], lN=[-90, -98, -48, 8], lF=[-72, -104, -60, 34], head=[24, 0], grip=[1])
out("dig_pancake", D, run_in + [k("DIVE_FLIGHT", -.08, "PK0", pel=[92, 0], che=[84, 0], aF=[76, 84, 8, 0, 0, 0], lF=[-88, -112, -64, 20], hip=[1.72, 0, .2], grip=[4]), k("DIVE1", 0, "PANCAKE", pel=[91, 0], che=[88, 0], hip=[1.98, 0, .1], **flat),
    k("DIVE1", .12, "PK_HOLD", pel=[91, 0], che=[86, 0], hip=[2.2, 0, .1], **flat), k("SLIDE", .3, "PK_SLIDE", aF=[78, 84, 8, 0, 0, 0], lF=[-74, -98, -50, 24], grip=[4])] + [q for q in D["keys"] if q["t"] > .5])
# 한 팔 뻗어 받기 (96.7~97.5초, 짚고 일어나기는 57.1초): 앞무릎을 깊이 굽히고 뒷다리를 끝까지 뻗은 채 한 팔로 받고 다른 손은 바닥을 짚는다. 배는 닿지 않는다
f1 = [-.42, .2, .5, -.2]; arm = dict(aF=[72, 78, 8, 0, 0, -8], aN=[14, 26, 22, 4, 0, -50], grip=[14])
out("dig_lunge", R, [k("READY", -.5, "READY"), k("LOW0", -.34, "LG0", hip=[-.06, 0, .6]), k("LOW1", -.18, "DIGSIDE0", pel=[58, 6], che=[54, 2], aN=[20, 34, 18, 2, 0, -20], aF=[52, 62, 8, 0, 0, 0], lN=[0, 0, 36, 5], feet=[-.13, .27, .5, -.2], hip=[.12, 0, .46], grip=[14]),
    k("RCVLOW", 0, "DIGSIDE1", pel=[76, 4], che=[68, 0], head=[-4, 0], lN=[0, 0, 16, 5], feet=f1, hip=[.24, 0, .33], **arm), k("LOW_UP", .1, "LG_UP", pel=[76, 4], che=[64, 0], head=[-8, 0], lN=[0, 0, 16, 5], feet=f1, hip=[.27, 0, .33], **{**arm, "aF": [92, 98, 8, 0, 0, 0]}),
    k("LOW_HOLD", .28, "LG_PLANT", pel=[70, 6], che=[58, 2], aN=[16, 24, 18, 2, 0, -56], aF=[36, 44, 12, 0, 0, -30], lN=[0, 0, 26, 5], feet=f1, hip=[.22, 0, .38], grip=[10]), k("LOW_BACK", .55, "LG_BACK", feet=[-.13, .27, .5, -.2], hip=[.08, 0, .55]), k("READY2", .85, "READY2")])
# 구르기 (158.5~160.3초): 낮게 받고 → 옆구리로 앉으며 돌아 → 등으로 누워 한 다리가 하늘로 → 어깨를 넘어 → 손·무릎을 짚고 → 일어난다. 각도는 윗몸을 세운 몸 기준, 도는 것은 spin·slew
dx = .8; tail = [k(n, t, n + "_R", hip=[A[n]["hip"][0] - dx, 0, A[n]["hip"][2]], feet=[A[n]["feet"][0] - dx, A[n]["feet"][1], A[n]["feet"][2] - dx, A[n]["feet"][3]]) for n, t in (("KNEEL", 1.16), ("TUCK", 1.3), ("CROUCH", 1.46), ("READY2x", 1.68)) if n in A or A.setdefault(n, D["keys"][-1])]
r = lambda t, name, pel, che, head, aN, aF, lN, lF: k("CHEST", t, name, pel=[pel, 0], che=[che, 0], head=[head, 0], aN=aN, aF=aF, lN=lN, lF=lF, grip=[16], hip=[1.6, 0, .05], feet=[1.42, .2, 1.6, -.2], fk=[1])
out("dig_roll", D, [q for q in D["keys"] if q["t"] < -.3] + [
    k("DIVE0", -.16, "RG0", pel=[60, 0], che=[56, -4], aN=[24, 44, 18, 0, 0, 0], aF=[60, 70, 10, 0, 0, 0], lN=[0, 0, 90, 5], lF=[0, 0, 30, 5], feet=[1.3, .2, .52, -.17], hip=[.88, 0, .46]),
    k("DIVE0", 0, "RG_HIT", pel=[66, 0], che=[60, -4], aN=[10, 40, 24, 0, 0, -10], aF=[78, 84, 8, 0, 0, -6], lN=[0, 0, 90, 5], lF=[0, 0, 20, 5], feet=[1.42, .2, .6, -.17], hip=[1.1, 0, .33], grip=[14]),
    r(.2, "RG_SIT", 26, 40, 30, [10, 30, 30, 8, 0, -30], [60, 80, 20, 4, 0, 0], [106, 62, 100, 10], [98, 74, 100, 12]), r(.42, "RG_BACK", 14, 34, 50, [20, 70, 34, 6, 0, 0], [30, 90, 30, 4, 0, 0], [92, 84, 130, 12], [66, 40, 90, 14]),
    r(.62, "RG_UP", 20, 44, 62, [30, 120, 30, 0, 0, 0], [40, 130, 28, 0, 0, 0], [132, 128, 170, 12], [92, 78, 120, 14]), r(.82, "RG_OVER", 40, 54, 66, [60, 130, 24, 0, 0, 0], [66, 130, 24, 0, 0, 0], [112, 4, 60, 10], [104, 10, 60, 12]),
    r(.98, "RG_DOWN", 66, 58, 30, [44, 50, 16, 0, 0, -50], [50, 54, 16, 0, 0, -48], [44, -72, 0, 8], [50, -66, 0, 8])] + tail,
    spin=[[.04, 0], [.12, -22], [.2, -40], [.42, -84], [.62, -150], [.82, -236], [.98, -322], [1.1, -360]], slew=[[.03, 0], [.36, 180], [1.1, 180], [1.56, 360]])
print("디그 세 가지 자세를 썼다")
