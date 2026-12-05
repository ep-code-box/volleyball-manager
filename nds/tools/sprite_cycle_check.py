#!/usr/bin/env python3
"""스프라이트 검사: 이어지는 동작 안에서 프레임마다 몸 크기가 튀는지, 서 있는 자세 머리 비율.
  python3 tools/sprite_cycle_check.py [세트 번호 0~3]
몸 크기 = 게임 화면 기준 상의(빨강) 면적의 제곱근 × 표시 배율 (자세가 바뀌어도 거의 같은 값).
키 = (바닥선 - 맨 위) × 표시 배율. 머리 = 정수리~턱(머리카락·얼굴 덩어리 높이) ÷ 키.
같은 동작 안에서 몸 크기가 중앙값에서 8% 넘게 벗어나면 '튐'."""
import re, sys
from pathlib import Path
import numpy as np
from scipy import ndimage
sys.path.insert(0, str(Path(__file__).parent))
from preview_sprite_color import array, unpack
import mksprite_color as M

ROOT = Path(__file__).resolve().parents[1]
src = (ROOT / 'source/sprite_data.c').read_text()
names = re.findall(r'^\s+FR_(\w+),', (ROOT / 'source/sprite_data.h').read_text(), re.M)
pal = np.array(list(map(int, re.findall(r'\d+', re.search(r'const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};', src, re.S)[1])))).reshape(32, 3)
G = M.palette_groups(pal.astype(np.uint8))
body = re.search(r'const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};', src, re.S)[1]
metas = [list(map(int, re.findall(r'-?\d+', r.split('//')[0]))) for r in re.findall(r'\{[^{}]+\}[^\n]*', body)]
data, off = bytes(array(src, 'SPR_LZ')), array(src, 'SPR_LZ_OFF')
k = int(sys.argv[1]) if len(sys.argv) > 1 else 0

def frame(n):
    i = k * len(names) + names.index(n)
    m = metas[i]; w, h, g = m[7], m[8], m[9]
    return unpack(data, off[i], w, h).reshape(h, w), m[6] / 4096, g

def measure(n):
    p, sc, g = frame(n)
    a, ix = p >> 5, p & 31
    solid = a >= 4
    red = solid & (G[ix] == 6)
    top = np.nonzero(solid.any(1))[0].min()
    height = (g - top) * sc
    torso = np.sqrt(red.sum()) * sc
    # 머리: 맨 위에서 이어진 머리카락(4)·살색(2) 덩어리 (상의 위쪽까지만)
    head_h = None
    rr = np.nonzero(red.any(1))[0]
    if len(rr):
        cut = rr.min()
        hm = solid & ((G[ix] == 4) | (G[ix] == 2))
        hm[cut:] = False
        lab, nl = ndimage.label(hm)
        if nl:
            big = np.bincount(lab.ravel())[1:].argmax() + 1
            ys = np.nonzero(lab == big)[0]
            head_h = (ys.max() - ys.min() + 1) * sc
    return height, torso, head_h

CYC = {'대기': ['IDLE0', 'IDLE1'], '준비': ['READY0', 'READY1'], '걷기': [f'WALK{i}' for i in range(8)],
       '달리기': ['RUN0', 'RUN4', 'RUN1', 'RUN2', 'RUN5', 'RUN3'], '옆걸음': ['SIDE0', 'SIDE2', 'SIDE1', 'SIDE3'],
       '공 들고 걷기': [f'CARRY{i}' for i in range(8)], '블로킹': ['BLOCKREADY', 'BLOCK0', 'BLOCK1', 'BLOCK_LAND'],
       '디그': ['DIG0', 'DIG_MID1', 'DIG_MID2', 'DIG_FOLLOW', 'DIG_RECOVER'], '토스': ['SET_RAISE', 'SET_CATCH', 'SET0', 'SET1', 'SET_FOLLOW']}
bad = 0
for cn, fl in CYC.items():
    fl = [f for f in fl if f in names]
    v = {f: measure(f) for f in fl}
    t = np.array([v[f][1] for f in fl]); med = np.median(t)
    dev = {f: v[f][1] / med - 1 for f in fl}
    worst = max(dev, key=lambda f: abs(dev[f]))
    flag = '튐' if abs(dev[worst]) > 0.08 else '통과'
    bad += flag != '통과'
    print(f'{cn:8s} 몸 크기 흔들림 최대 {dev[worst]*100:+5.1f}% ({worst})  키 {min(v[f][0] for f in fl):.0f}~{max(v[f][0] for f in fl):.0f}  {flag}')
print('---- 서 있는 자세 머리 비율 (정수리~턱 ÷ 키, 8.5등신 ≈ 0.118)')
for n in ['IDLE0', 'IDLE1', 'WALK0', 'WALK4', 'SIDE0']:
    if n in names:
        h, t, hh = measure(n)
        print(f'{n:8s} 키 {h:5.1f}  머리 {hh if hh is None else round(hh, 1)}  비율 {None if hh is None else round(hh / h, 3)}  ({None if hh is None else round(h / hh, 1)}등신)')
print('튄 동작', bad)
