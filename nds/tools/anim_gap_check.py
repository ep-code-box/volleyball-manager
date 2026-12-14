#!/usr/bin/env python3
"""동작 표(view.c 의 k_*)에서 이어지는 두 프레임의 자세 차이가 큰 곳(프레임 사이 간격이 넓은 곳)을 찾는다.
자세 차이 = 몸통·팔·다리 각도 차이 중 가장 큰 값(도). 좌우 팔·다리 바뀜은 작은 쪽. 시간 간격으로 나눈 각속도도 같이.
  python3 tools/anim_gap_check.py art/headfix/kp_r0.json [기준도=45]
걷기·달리기 주기(walk_frame_at, RUN[])도 같이 본다."""
import re, sys, json, math
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
KP = json.load(open(sys.argv[1])); LIM = float(sys.argv[2]) if len(sys.argv) > 2 else 45
src = (ROOT / 'source/view.c').read_text()
P = lambda K, i: None if (K is None or K[i] is None) else K[i]
def ang(a, b): return None if a is None or b is None else math.atan2(b[1] - a[1], b[0] - a[0])
def hip(K):
    a, b = P(K, 8), P(K, 11)
    if a and b: return [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2]
    return a or b
def adiff(x, y): return abs((x - y + math.pi) % (2 * math.pi) - math.pi)
SEG = [((2, 3), (5, 6)), ((3, 4), (6, 7)), ((8, 9), (11, 12)), ((9, 10), (12, 13))]
def diff(A, B):
    if A is None or B is None: return None
    ds = []
    ta, tb = ang(P(A, 1), hip(A)), ang(P(B, 1), hip(B))
    if ta is not None and tb is not None: ds.append(('몸통', adiff(ta, tb)))
    for name, (r, l) in zip(['위팔', '아래팔', '허벅지', '정강이'], SEG):
        best = None
        for sw in (False, True):
            d = []
            for x, y in ((r, l if sw else r), (l, r if sw else l)):
                a, b = ang(P(A, x[0]), P(A, x[1])), ang(P(B, y[0]), P(B, y[1]))
                if a is not None and b is not None: d.append(adiff(a, b))
            if d and (best is None or max(d) < max(best)): best = d
        if best: ds.append((name, max(best)))
    if not ds: return None
    n, v = max(ds, key=lambda x: x[1])
    return math.degrees(v), n
rows = []
for name, body in re.findall(r'static const KF (k_\w+)\[\] = \{(.*?)\};', src, re.S):
    ks = [(float(t), f) for t, f in re.findall(r'\{(-?[\d.]+)f?, FR_(\w+)\}', body)]
    for (t0, a), (t1, b) in zip(ks, ks[1:]):
        r = diff(KP.get(a), KP.get(b))
        if r: rows.append((name, a, b, t1 - t0, r[0], r[1]))
RUN = re.search(r'static const int RUN\[\d+\]=\{(.*?)\}', src)[1].replace('FR_', '').split(',')
for a, b in zip(RUN, RUN[1:] + RUN[:1]):
    r = diff(KP.get(a), KP.get(b)); rows.append(('달리기 주기', a, b, 0, r[0], r[1])) if r else None
W = [f'WALK{i}' for i in range(8)]
for a, b in zip(W, W[1:] + W[:1]):
    r = diff(KP.get(a), KP.get(b)); rows.append(('걷기 주기', a, b, 0, r[0], r[1])) if r else None
rows.sort(key=lambda r: -r[4])
print(f'자세 차이 {LIM:.0f}° 넘는 곳 (큰 순)')
for nm, a, b, dt, d, part in rows:
    if d >= LIM: print(f'{nm:16s} {a:>13s} → {b:<13s} {d:5.0f}° ({part})' + (f'  {dt:.2f}초  {d/dt:5.0f}°/초' if dt > 0 else ''))

# v0.3 4단계 (PLAN 축 C2·A-4): 사이 그림 작업 목록. 같은 두 프레임 쌍은 여러 동작 표가 같이 쓰므로 쌍 단위로 묶는다.
# 사이 그림 수 = 자세 차이를 STEP 도 이하로 나누는 데 필요한 장수. 한 그림이 0.1초 넘게 머물다 45° 넘게 바뀌면 "끊김"
STEP = 35.0
pairs = {}
for nm, a, b, dt, d, part in rows:
    if dt <= 0 or d < LIM: continue
    p = pairs.setdefault((a, b), {'d': d, 'part': part, 'dt': [], 'tables': []})
    p['dt'].append(dt); p['tables'].append(nm)
print(f'\n사이 그림 작업 목록 (자세 차이 {LIM:.0f}° 이상, 한 장당 {STEP:.0f}° 이하로)')
need = 0
for (a, b), p in sorted(pairs.items(), key=lambda kv: -kv[1]['d']):
    n = max(1, math.ceil(p['d'] / STEP) - 1); need += n
    hold = max(p['dt'])
    tag = '끊김' if hold > 0.1 else ''
    print(f'{a:>13s} → {b:<13s} {p["d"]:4.0f}° ({p["part"]})  사이 {n}장  최대 머묾 {hold:.2f}초 {tag:2s}  {", ".join(sorted(set(p["tables"])))}')
print(f'합계: 쌍 {len(pairs)}개, 사이 그림 {need}장 (머리 1세트 기준)')
