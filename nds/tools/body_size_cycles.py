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
GROUPS = [(r'IDLE\d', height), (r'READY\d', upper), (r'WALK\d(_WALK\d)?', height), (r'RUN\d(_RUN\d)?', upper), (r'SIDE\d', height), (r'CARRY\d(_CARRY\d)?', height)]
for g, meas in GROUPS:
    names = sorted(n for n in d['raw'] if re.fullmatch(g, n) and n in s)
    if len(names) < 2: continue
    M = float(np.median([s[n] for n in names]))
    R = {n: meas(n) for n in names}; mr = float(np.median(list(R.values())))
    for n in names: s[n] = M * R[n] / mr
    print(f'{g:9s} ' + ' '.join(f'{n}:{s[n]:.3f}' for n in names))
# 묶음 전체 크기를 대기(IDLE0)에 맞춘다: 관절 측정은 달리기·옆걸음 그림의 몸을 짧게 재서(다리 굽힘·기울기)
# 화면에선 오히려 크게 그려졌다(2026-12-06 사용자 "뛸 때 커진다": 상의 +16%·+26%, 얼굴도 같은 쪽).
# 화면 상의 크기 ∝ sqrt(원화 빨강 면적) ÷ size 를 묶음 중앙값으로 대기와 같게
def red(n):
    a = np.asarray(Image.open(os.path.join(D, n + '.png')).convert('RGB')).astype(int)
    return float(((a[..., 0] > 150) & (a[..., 1] < 90) & (a[..., 2] < 90)).sum()) ** 0.5
ref = red('IDLE0') / s['IDLE0']
for g in (r'RUN\d(_RUN\d)?', r'SIDE\d'):
    names = sorted(n for n in s if re.fullmatch(g, n))
    k = float(np.median([red(n) / s[n] for n in names])) / ref
    for n in names: s[n] *= k
    print(f'{g:9s} 묶음 크기 보정 ×{k:.3f} (1보다 크면 작게 그림)')
json.dump(d, open(p, 'w'), ensure_ascii=False, indent=1)
