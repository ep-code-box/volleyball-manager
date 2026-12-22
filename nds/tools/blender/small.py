#!/usr/bin/env python3
"""사소한 동작 시안(poses/s_*.json): python3 tools/blender/small.py   근거: docs/VOLLEYBALL_RESEARCH.md 5-4
서 있기·후위 대기·네트 앞 대기·공 들고 가기·서브 전(튕기기 → 머리 넘기기 → 튕기기 → 쥐기 → 숙였다 펴기 → 숨 고르기)"""
import math
import gait as G
from gait import TAU
S = lambda p, ph=0: math.sin(TAU * (p - ph))


def key(t, n, pel, che, head, aN, aF, feet, hip, up=(0, 0), roll=(0, 0), grip=16, fN=90, fF=90):
    return dict(t=round(t, 4), name=n, pel=list(pel), che=list(che), head=list(head), aN=aN, aF=aF, lN=[0, 0, fN, 5], lF=[0, 0, fF, 5], grip=[grip], feet=list(feet), hip=list(hip), up=list(up), roll=list(roll))


def loop(name, T, f, N=16):
    G.write("s_" + name, T, .2, [key(i * T / N, f"{name}{i}", **f(i / N)) for i in range(int(2.25 * N) + 1)])


step = lambda p, at, w=.12, h=.035: h * max(0.0, 1 - ((((p - at + .5) % 1) - .5) / w) ** 2)      # 발을 잠깐 든다
# 서 있기: 한쪽 다리에 무게, 숨 쉬고 고개로 둘러본다
loop("idle", 3.6, lambda p: dict(pel=(1, 6 + 2 * S(p)), che=(3 + 1.6 * S(2 * p), 2 - 4 * S(p, .1)), head=(4 + 3 * S(p, .3), 10 * S(p, .15)),
     aN=[-6 + 2 * S(p, .1), 14 + 3 * S(p, .2), 13, 6, 0, 0], aF=[4 - 2 * S(p, .1), 24 + 3 * S(p, .25), 12, 2, 0, 0],
     feet=(-.05, .11, .10, -.13), hip=(-.01, .045 + .018 * S(p), .992 + .004 * S(2 * p)), roll=(4 + 1.5 * S(p), -3), fF=90))
# 후위 대기: 발을 옆으로 넓게, 엉덩이는 무릎보다 높게, 손은 무릎 앞. 무게를 좌우로 옮기며 발을 잘게 디딘다
loop("wait", 1.5, lambda p: dict(pel=(38, 4 + 3 * S(p)), che=(36 + 2 * S(2 * p, .1), 4 + 5 * S(p, .08)), head=(-4, 3 * S(p, .2)),
     aN=[20 + 4 * S(p, .1), 58 + 5 * S(p, .15), 24, 4, 0, 4], aF=[24 - 4 * S(p, .1), 64 - 5 * S(p, .15), 24, 4, 0, 4],
     feet=(-.04, .33, .05, -.33), hip=(-.13, .075 * S(p), .775 + .018 * math.cos(2 * TAU * p)), roll=(-3 * S(p), 2 * S(p)), up=(step(p, .75), step(p, .25)), fN=86, fF=86))
# 네트 앞 대기: 상대가 때리기 전에는 무릎만 풀고 팔은 늘어뜨린 채 공을 본다
loop("net", 1.8, lambda p: dict(pel=(16, 6 + 3 * S(p)), che=(27 + 1.5 * S(2 * p), 3 + 4 * S(p, .1)), head=(-10, 5 * S(p, .2)),
     aN=[10 + 3 * S(p, .1), 34 + 4 * S(p, .2), 15, 4, 0, 4], aF=[16 - 3 * S(p, .1), 44 - 4 * S(p, .2), 15, 2, 0, 4],
     feet=(-.04, .17, .06, -.17), hip=(-.05, .045 * S(p), .935 + .008 * math.cos(2 * TAU * p)), roll=(-3 * S(p), 2 * S(p)), up=(step(p, .75, .1, .02), step(p, .25, .1, .02))))
# 공 들고 가기: 가까운 팔은 공을 허리에 끼고, 먼 팔만 흔든다
one = lambda p, far: G.arms(p, far) if far else [-16 + 2 * S(p), 66 + 2 * S(p, .1), 20, -22, 0, 0]
G.walk("s_carry", 1.0, .9, 4, 5, 7, 4, 2.5, .022, one, 3)

# 서브 전
F = (.02, .13, -.02, -.13); rest = [4, 26, 12, 4, 0, 0]; K = []
def at(t, n, lean, aN, aF, head=12, z=.985, yaw=0, grip=14, hipf=-.02): K.append(key(t, n, (lean * .8, 4), (lean, 2), (head, yaw), aN, aF, F, (hipf - lean * .0022, .01, z - lean * .0012), grip=grip))
def bounce(t, lean, aF, head, f2=None):                                     # 한 번 튕김 0.62초: 누르고 → 따라 내려갔다 → 손이 올라와 맞는다
    at(t, "B0", lean, [10, 62 - lean * .2, 14, -4, 78, -6], aF, head); at(t + .10, "B1", lean + 4, [17, 40, 14, -4, 78, 14], aF, head + 5, .978)
    at(t + .34, "B2", lean + 2, [13, 50, 14, -4, 78, 10], f2 or aF, head + 2)
hairU = [112, 206, 24, -14, 0, 10]; hairD = [96, 214, 26, -10, 0, 10]
bounce(0, 8, rest, 14); bounce(.62, 8, rest, 14, [60, 120, 20, 0, 0, 0]); bounce(1.24, 5, hairU, 6, hairD); bounce(1.86, 10, [40, 90, 18, 2, 0, 0], 10, rest)
bounce(2.48, 20, rest, 14); bounce(3.10, 26, rest, 16)
two = lambda a=0: ([2 + a, 72 + a, 12, -20, 0, 0], [6 + a, 74 + a, 12, -20, 0, 0])
at(3.72, "CATCH", 18, [12, 64, 13, -14, 40, 0], [12, 62, 13, -14, 0, 0], 8); at(3.95, "HOLD", 5, *two(), 0); at(4.25, "HOLD2", 4, *two(), -2)
at(4.60, "BOW", 34, *two(4), 34, .975); at(4.80, "BOW2", 33, *two(4), 32, .975); at(5.15, "UP", 4, *two(), -3); at(5.6, "BREATH", 1, *two(-3), -5, .992); at(6.1, "OUT", 5, *two(), 0); at(6.5, "END", 4, *two(), -1)
# 게임에는 두 묶음으로 넣는다 (view.c serve_pre): 튕기기 = 0.62초짜리 여섯 번(A 선 채, B 손 올리기, C 머리 넘기기, D·E·F 점점 숙이기) + 4.00초부터 G(선 채 → 숙이기, 머리를 안 만지는 선수용),
# 쥐기 = 받아 쥠 0 → 숙임 0.53~1.43 → 숨 고르기 2.78
READY0 = 52 / 14; ready = [dict(k, t=round(max(0, k["t"] - READY0), 4)) for k in K if k["t"] >= 3.72]; bnc = [k for k in K if k["t"] < 3.7]
K = []; bounce(4.0, 8, rest, 14); bounce(4.62, 20, rest, 14)
G.write("s_bounce", 0, .2, bnc + K); G.write("s_ready", 0, .2, ready); print("사소한 동작", len(bnc), len(ready))
