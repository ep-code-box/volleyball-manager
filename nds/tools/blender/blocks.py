#!/usr/bin/env python3
"""블로킹 세 가지의 주요 자세(poses/block_main·block_near·block_far.json)를 만든다: python3 nds/tools/blender/blocks.py  (이어서 mkmoves.py)
기준은 docs/VOLLEYBALL_RESEARCH.md 6-5 의 중계 장면. main = 공을 막는 사람, near·far = 카메라 쪽·먼 쪽에서 붙어 돕는 사람(막는 사람 쪽으로 기울고 바깥 다리가 벌어진다)
뛰는 높이는 게임이 정하므로 여기서는 0 (몸은 선 높이 그대로). 뜨는 때 -0.31, 닿는 때 +0.31 은 view.c 의 점프와 같다"""
import json
from pathlib import Path
P = Path(__file__).with_name("poses")


def k(t, name, pel, che, head, aN, aF, lN, lF, grip=9, roll=0): return dict(t=t, name=name, pel=[pel, 0], che=[che, 0], head=[head, 0], aN=aN, aF=aF, lN=lN, lF=lF, grip=[grip], roll=[roll, roll * 1.5])


def make(name, w):
    """w: 0 막는 사람, 1 카메라 쪽에서 돕는 사람(먼 쪽으로 기운다), -1 먼 쪽에서 돕는 사람"""
    h = abs(w); o = (lambda a, b: (a, b)) if w >= 0 else (lambda a, b: (b, a)); r = lambda v: v * w      # o(바깥쪽, 막는 사람 쪽) → (가까운, 먼)
    legs = lambda out, inn: dict(zip(("lN", "lF"), o(out, inn))); arms = lambda out, inn: dict(zip(("aN", "aF"), o(out, inn)))
    keys = [k(-.49, "BLOCKREADY", 22, 24, 0, [20, 138, 10, 0, 0, -8], [26, 134, 10, 0, 0, -8], [38, -30, 90, 4], [44, -22, 90, 4]),
            k(-.39, "BLOCK_CROUCH", 38, 40, -2, [10, 126, 10, 0, 0, -8], [16, 122, 10, 0, 0, -8], [60, -42, 90, 4], [66, -34, 90, 4]),
            k(-.31, "TAKEOFF", 8, 6, -8, [96, 152, 12, 0, 0, -10], [88, 148, 12, 0, 0, -10], [8, -8, 40, 4], [12, -2, 40, 4]),
            k(-.2, "BLOCK0", 2, -6, -12, roll=r(5), **arms([134, 160, 8 - 8 * h, -2 - 8 * h, 0, -6], [142, 162, 10 + 6 * h, -2 + 6 * h, 0, -6]), **legs([-4 - 8 * h, -16 - 20 * h, 24, 1 + 14 * h], [6, -8, 30, 1])),
            k(-.05, "BLOCK1", 4, 6, 0, grip=4, roll=r(8), **arms([148, 152, 5 - 14 * h, -3 - 12 * h, 0, 14], [156, 157, 5 + 10 * h, -3 + 12 * h, 0, 12]), **legs([-2 - 12 * h, -12 - 22 * h, 28, 0 + 18 * h], [7, -4, 34, 0])),
            k(.05, "PRESS", 10, 15, 4, grip=5, roll=r(8), **arms([140, 138, 4 - 14 * h, -4 - 12 * h, 0, 28], [149, 144, 4 + 10 * h, -4 + 12 * h, 0, 26]), **legs([8 - 16 * h, -4 - 20 * h, 34, 0 + 19 * h], [16, 4, 40, 0])),
            k(.17, "BLOCK_HANG", 9, 12, 5, grip=7, roll=r(6), **arms([138, 146, 8 - 10 * h, 0 - 8 * h, 0, 14], [146, 150, 8 + 6 * h, 8 * h, 0, 12]), **legs([8 - 10 * h, -6 - 14 * h, 40, 1 + 13 * h], [14, 2, 46, 1])),
            k(.31, "TOUCH", 14, 14, 4, roll=r(2), **arms([112, 146, 12, 2, 0, 0], [120, 148, 12, 2, 0, 0]), **legs([18 - 6 * h, -12 - 6 * h, 62, 5 + 5 * h], [24, -6, 62, 5])),
            k(.42, "BLOCK_LAND", 36, 34, 2, [52, 132, 12, 0, 0, 0], [58, 128, 12, 0, 0, 0], [56, -40, 90, 4], [62, -32, 90, 4]),
            k(.58, "RISE", 22, 24, 0, [20, 138, 10, 0, 0, -8], [26, 134, 10, 0, 0, -8], [38, -30, 90, 4], [44, -22, 90, 4])]
    json.dump({"fps": 30, "plant": True, "jump": [-.31, .31, 0], "run": [[-1, .8], [1, .8]], "keys": keys}, open(P / f"{name}.json", "w"), ensure_ascii=False)


make("block_main", 0); make("block_near", 1); make("block_far", -1); print("블로킹 세 가지 자세를 썼다")
