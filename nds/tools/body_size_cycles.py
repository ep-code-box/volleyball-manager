#!/usr/bin/env python3
"""이어지는 동작(걷기·달리기 등)의 장별 크기를 한 묶음 안에서 고르게 맞춘다.
ChatGPT 가 장마다 사람을 조금씩 다른 크기로 그리고, 관절 측정도 장마다 ±8% 흔들려서
같은 동작인데 프레임마다 커졌다 작아지는(튀는) 것을 막는다.
- 서서 움직이는 동작(대기·걷기·공 들고 걷기·옆걸음): 그림 속 키(정수리~발끝). 걸을 때 키 변화는 2~3% 뿐
- 달리기·준비: 다리 굽힘·공중 자세로 키가 크게 변하므로 관절 측정의 몸통·머리 길이 평균
  (상의 면적은 몸을 돌린 정도에 따라 달라져서 쓰지 않는다)
size(장) = 묶음 측정 중앙값 × (그 장 값 ÷ 묶음 값 중앙값)  (size 가 크면 작게 그린다)
  python3 tools/body_size_cycles.py art/<세트폴더>   (bodylen.py 다음, mksprite_color.py 전에)"""
import json, sys, os, re
import numpy as np
from PIL import Image
D = sys.argv[1]
p = os.path.join(D, 'body_size.json')
d = json.load(open(p, encoding='utf-8')); s = d['size']
def height(n):
    a = np.asarray(Image.open(os.path.join(D, n + '.png')).convert('RGB')).min(2)
    ys = np.nonzero((a < 230).any(1))[0]
    return float(ys.max() - ys.min())
def upper(n):
    r = d['raw'][n]
    return (r['torso'] + r['head'] * 2.5) / 2   # 머리는 몸통의 약 0.4 배라 비슷한 무게로
GROUPS = [(r'IDLE\d', height), (r'READY\d', upper), (r'WALK\d', height), (r'RUN\d', upper), (r'SIDE\d', height), (r'CARRY\d', height)]
for g, meas in GROUPS:
    names = sorted(n for n in d['raw'] if re.fullmatch(g, n) and n in s)
    if len(names) < 2: continue
    M = float(np.median([s[n] for n in names]))
    R = {n: meas(n) for n in names}; mr = float(np.median(list(R.values())))
    for n in names: s[n] = M * R[n] / mr
    print(f'{g:9s} ' + ' '.join(f'{n}:{s[n]:.3f}' for n in names))
json.dump(d, open(p, 'w'), ensure_ascii=False, indent=1)
