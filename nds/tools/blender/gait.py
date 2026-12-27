#!/usr/bin/env python3
"""걷기·공 들고 걷기·가볍게 뛰기·달리기의 주요 자세 파일(poses/*.json)을 만든다: python3 tools/blender/gait.py
걷기·달리기·옆걸음을 만든다. 걷기와 달리기의 다리는 사람을 잰 평균 곡선 그대로다. Mixamo 기록은 2026-12-27 사용자 결정으로 버렸다:
 - 골반: 뒤꿈치가 닿을 때 그쪽이 앞으로 돌고, 디딘 발 쪽으로 옮겨 가며, 든 발 쪽이 살짝 처진다. 어깨는 반대로 돈다
 - 팔: 어깨가 먼저 흔들리고 팔꿈치·손목이 늦게 따라온다. 앞으로 갈 때 더 굽고 뒤로 갈 때 펴진다. 좌우가 조금 다르다
 - 발: 뒤꿈치부터 닿고 발끝으로 민다. 든 발은 빨리 들려 무릎 아래를 지나 앞에서 펴진다
 - 상체: 앞으로 숙이고, 디딜 때마다 앞뒤로 출렁이며, 어깨가 골반과 크게 엇갈려 돈다 (2026-12-20 "상체 기울기나 움직임도 너무 적어서"). 작은 그림에서도 보이게 실제보다 조금 크게
 - 몸 높이: 걷기는 디딘 다리가 설 때 가장 높고, 달리기는 거꾸로 디딘 가운데에서 가장 낮고 떠 있을 때 높다
"""
import json, math
from pathlib import Path
P = Path(__file__).with_name("poses")
TAU = 2 * math.pi


def curve(tb, p):
    """주기 1의 부드러운 곡선 (단조 구간을 넘치지 않는다)"""
    tb = sorted(tb); n = len(tb); p %= 1.0
    if p < tb[0][0]: p += 1
    ts = [a for a, _ in tb] + [tb[0][0] + 1]; vs = [b for _, b in tb] + [tb[0][1]]
    h = [ts[i + 1] - ts[i] for i in range(n)]; d = [(vs[i + 1] - vs[i]) / h[i] for i in range(n)]
    m = [2 * d[i - 1] * d[i] / (d[i - 1] + d[i]) if d[i - 1] * d[i] > 0 else 0 for i in range(n)]; m.append(m[0])
    i = max(k for k in range(n) if ts[k] <= p + 1e-9); s = (p - ts[i]) / h[i]
    return (1 + 2 * s) * (1 - s) ** 2 * vs[i] + s * (1 - s) ** 2 * h[i] * m[i] + s * s * (3 - 2 * s) * vs[i + 1] + s * s * (s - 1) * h[i] * m[i + 1]


def write(name, T, wind, keys, **more):
    json.dump({"fps": 30, "jump": [99, 100, 0], "run": [[-1, wind], [9, wind]], "track": True, "clasp": False, "from": T, **more, "keys": keys}, open(P / f"{name}.json", "w"), ensure_ascii=False, indent=1)


# 사람 보행 측정값 (보행 분석 교과서의 정상 보행 평균 곡선): 한 바퀴 동안의 엉덩이·무릎 굽힘, 발목 (발등 쪽 +)
HIP = [(0, 30), (.05, 29), (.10, 25), (.20, 16), (.30, 7), (.40, -2), (.50, -9), (.55, -10), (.60, -5), (.70, 11), (.80, 25), (.88, 31), (.95, 31)]
KNEE = [(0, 4), (.05, 9), (.10, 15), (.15, 18), (.20, 17), (.30, 10), (.40, 5), (.45, 6), (.50, 11), (.55, 21), (.60, 37), (.65, 51), (.72, 61), (.80, 51), (.85, 35), (.90, 17), (.95, 5)]
ANK = [(0, 0), (.06, -6), (.12, -3), (.20, 3), (.30, 6), (.40, 9), (.47, 10), (.55, 1), (.62, -18), (.70, -9), (.80, 0), (.90, 1)]


def walk(name, T, wind, lean, pelyaw, cheyaw, pelroll, cheroll, sway, arm, head, grip=26, N=20):
    """p = 0: 가까운(오른) 발 뒤꿈치가 닿는 순간, 먼 발은 반 바퀴 뒤. 다리는 측정 각도 그대로, 몸 높이는 디딘 발이 정한다"""
    keys = []
    def leg(p):
        th = curve(HIP, p) - 8; sh = th - curve(KNEE, p); return [th, sh, sh + 90 + curve(ANK, p), 2]
    for i in range(int(2.25 * N) + 1):
        t = i * T / N; p = t / T; c1 = lambda a, ph: a * math.cos(TAU * (p - ph)); c2 = lambda a, ph: a * math.cos(2 * TAU * (p - ph))
        keys.append(dict(t=round(t, 5), name=f"{name}{i}", pel=[lean * .5 + c2(1.0, .05), c1(-pelyaw, .02)], che=[lean + c2(1.6, .10), c1(cheyaw, .05)],
                         head=[head + c2(-.8, .10), c1(cheyaw * .1, .05)], roll=[c1(pelroll, .16), c1(-cheroll, .18)],
                         aN=arm(p, 0), aF=arm(p + .5, 1), lN=leg(p), lF=leg(p + .5), grip=[grip], sway=[c1(sway, .30)]))
    write(name, T, wind, keys)


def swing(shoulder, elbow, lag, hand, out=10, across=4):
    """shoulder·elbow: 위팔 각도·팔꿈치 굽힘의 한 바퀴 곡선 (0 = 같은 쪽 뒤꿈치가 닿는 순간 = 팔이 가장 뒤)"""
    def f(p, far):
        k = .93 if far else 1.0                                          # 좌우가 똑같으면 기계처럼 보인다
        u = curve(shoulder, p) * k + far; e = curve(elbow, p - lag) * (1.04 if far else 1)
        return [u, u + e, out, 2 - across * curve(shoulder, p) / 20, 0, hand * math.sin(TAU * (p - lag - .05))]
    return f


arms = swing([(0, -22), (.08, -22), (.50, 13), (.58, 14)], [(0, 12), (.15, 9), (.55, 34), (.72, 28)], .07, 4)

# 사람 달리기 (달리기 역학 문헌의 평균 곡선 모양, 0 = 발이 닿는 순간): 땅에 수직인 선에서 잰 허벅지, 무릎 굽힘, 발목 (발등 쪽 +), 발이 떨어지는 때
JOGC = ([(0, 29), (.08, 25), (.18, 11), (.28, -5), (.36, -15), (.42, -18), (.50, -11), (.60, 10), (.70, 32), (.80, 43), (.88, 42), (.95, 34)],      # 초속 3m 쯤
        [(0, 17), (.07, 31), (.15, 42), (.22, 39), (.30, 27), (.38, 18), (.46, 36), (.56, 74), (.65, 95), (.74, 90), (.84, 56), (.92, 22), (.97, 14)],
        [(0, 4), (.06, 6), (.18, 22), (.26, 14), (.36, -17), (.42, -21), (.52, -8), (.68, 4), (.85, 6)], .37)
RUNC = ([(0, 32), (.06, 27), (.14, 8), (.22, -12), (.28, -24), (.34, -27), (.42, -16), (.52, 12), (.62, 42), (.72, 60), (.80, 62), (.88, 52), (.95, 39)],      # 초속 6m 쯤
        [(0, 20), (.07, 30), (.14, 34), (.22, 24), (.28, 14), (.34, 22), (.42, 62), (.52, 108), (.60, 118), (.70, 98), (.80, 60), (.88, 26), (.95, 16)],
        [(0, -4), (.05, 0), (.14, 18), (.22, 4), (.28, -20), (.34, -24), (.44, -10), (.60, 4), (.85, 4)], .28)


def run(name, T, wind, lean, k, C, N=20):
    """k: 팔·몸통이 흔들리는 세기. 골반은 디딘 가운데에서 가장 낮고 떠 있을 때 가장 높다"""
    keys, bob = [], []; hip, knee, ank, off = C
    def leg(p):
        th = curve(hip, p); sh = th - curve(knee, p); return [th, sh, sh + 90 + curve(ank, p), 2]
    def arm(p, far):                                                     # 팔은 같은 쪽 다리와 반대로: 발이 닿을 때 가장 뒤
        u = -8 - 34 * k * math.cos(TAU * (p - .02)); e = 84 + 14 * math.cos(TAU * (p - .60)); return [u + 2 * far, u + e, 13, -10 - 6 * math.sin(math.radians(u)), 0, 3]
    for i in range(int(2.25 * N) + 1):
        t = i * T / N; p = t / T; c1 = lambda a, ph: a * math.cos(TAU * (p - ph)); c2 = lambda a, ph: a * math.cos(2 * TAU * (p - ph))
        keys.append(dict(t=round(t, 5), name=f"{name}{i}", pel=[lean * .8 + c2(1.5, .05), c1(-8 * k, .02)], che=[lean * 1.25 + c2(2.2, .12), c1(15 * k, .05)], head=[lean * .2 + c2(-1, .12), c1(1.5, .05)], roll=[c1(5 * k, .16), c1(-3 * k, .18)],
                         aN=arm(p, 0), aF=arm(p + .5, 1), lN=leg(p), lF=leg(p + .5), grip=[34], sway=[c1(.012, .20)])); bob.append(round(-.036 * math.cos(2 * TAU * (p - off / 2)), 5))
    write(name, T, wind, keys, bob=bob)


def shuffle(name, d, T=.46, N=16):
    """옆걸음 (긴 랠리 181.8~183.4초의 네트 앞 블로커): 가는 쪽 발이 벌리고 다른 발이 따라붙는다. 다리는 엇갈리지 않고 윗몸은 네트를 본다. d: 1 = 가까운 쪽, -1 = 먼 쪽으로. 한 바퀴 0.84m"""
    keys = []
    def foot(p, land, off):                                              # 디딘 동안은 몸이 지나간 만큼 뒤로, 든 동안은 다시 앞으로
        p %= 1; return (land + (off - land) * p / .5, 0) if p < .5 else (off + (land - off) * (1 - math.cos(math.pi * (p - .5) / .5)) / 2, .055 * math.sin(math.pi * (p - .5) / .5))
    for i in range(int(2.25 * N) + 1):
        t = i * T / N; p = t / T; a, au = foot(p, .50, .08); b, bu = foot(p + .5, -.10, -.52); n, f = ((a, au), (b, bu)) if d > 0 else ((-b, bu), (-a, au)); s = math.cos(2 * TAU * (p - .1))
        keys.append(dict(t=round(t, 5), name=f"{name}{i}", pel=[20 + s, 0], che=[17 + s, 3 * d * math.cos(TAU * p)], head=[0, 0], roll=[3 * d, 2 * d], aN=[22, 78 + 5 * s, 24, 4, 0, 0], aF=[24, 80 - 5 * s, 24, 4, 0, 0],
                         lN=[0, 0, 90, 5], lF=[0, 0, 90, 5], grip=[10], feet=[.02, round(n[0], 4), .02, round(f[0], 4)], hip=[-.12, 0, .80 + .012 * s], up=[round(n[1], 4), round(f[1], 4)]))
    write(name, T, .4, keys)


if __name__ == "__main__":
    walk("walk", 1.0, .9, 6, 5, 10, 4, 2.5, .022, arms, 3)
    hold = lambda p, far: [16 + 1.5 * math.cos(TAU * p), 84 + 2 * math.cos(TAU * (p - .08)), 10, -14, 0, 0]
    walk("carry", 1.0, .9, 5, 5, 4, 4, 2, .022, hold, 3, grip=16)
    run("run", .60, 3.0, 11, 1.0, RUNC); run("jog", .70, 1.8, 7, .7, JOGC)
    shuffle("side_near", 1); shuffle("side_far", -1)
    print("걷기·공 들고 걷기·가볍게 뛰기·달리기·옆걸음 자세를 새로 썼다")
