#!/usr/bin/env python3
"""다시 그린 그림 검사: 원본 자세와 관절 각도 차이, 머리 비율, 게임 크기 비교 줄모음. sd15-test venv 로 실행
  python3 tools/redraw_check.py <세트> <원본관절.json> <다시그린폴더> <출력png>
각도 차이는 좌우 표시가 바뀐 경우까지 맞춰 더 작은 쪽. 25° 넘으면 '다시', 머리 비율이 기준보다 15% 넘게 크면 '머리'."""
import sys, os, json, math
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from controlnet_aux import OpenposeDetector

st, kpf, rdir, outp = sys.argv[1:5]
SRC = json.load(open(kpf))
BASE = json.load(open('art/rig/parts/base_side_2_kp.json'))
det = OpenposeDetector.from_pretrained('lllyasviel/Annotators')

def kp(im):
    W, H = im.size
    ps = det.detect_poses(np.asarray(im.resize((W * 2, H * 2), Image.LANCZOS)))
    if not ps: return None
    p = max(ps, key=lambda p: sum(k is not None for k in p.body.keypoints))
    return [None if k is None else [k.x * W, k.y * H] for k in p.body.keypoints]

P = lambda K, i: None if (K is None or K[i] is None) else np.array(K[i], float)
def hip(K):
    a, b = P(K, 8), P(K, 11)
    return (a + b) / 2 if a is not None and b is not None else (a if a is not None else b)
def ang(a, b): return None if a is None or b is None else math.atan2(b[1] - a[1], b[0] - a[0])
SEG_A = [((2, 3), (5, 6)), ((3, 4), (6, 7))]      # 위팔, 아래팔 (오른, 왼)
SEG_L = [((8, 9), (11, 12)), ((9, 10), (12, 13))]  # 허벅지, 정강이
def limb_angles(K, segs, swap):
    out = []
    for r, l in segs:
        a, b = (l, r) if swap else (r, l)
        out.append(ang(P(K, a[0]), P(K, a[1]))); out.append(ang(P(K, b[0]), P(K, b[1])))
    return out
def adiff(x, y): return abs((x - y + math.pi) % (2 * math.pi) - math.pi)
def pose_diff(A, B):
    """A,B: 관절. 몸통·팔·다리 각도 차이 평균(도). 팔·다리는 좌우 바뀜 허용"""
    ds = []
    ta, tb = ang(P(A, 1), hip(A)), ang(P(B, 1), hip(B))
    if ta is not None and tb is not None: ds.append(adiff(ta, tb))
    for segs in (SEG_A, SEG_L):
        best = None
        for sw in (False, True):
            xa, xb = limb_angles(A, segs, False), limb_angles(B, segs, sw)
            d = [adiff(p, q) for p, q in zip(xa, xb) if p is not None and q is not None]
            if d and (best is None or np.mean(d) < np.mean(best)): best = d
        if best: ds += best
    return math.degrees(np.mean(ds)) if ds else None, (math.degrees(max(ds)) if ds else None)
def head_ratio(K):
    n, h = P(K, 1), hip(K)
    pts = [P(K, i) for i in (0, 16, 17) if P(K, i) is not None]
    if n is None or h is None or not pts: return None
    return np.linalg.norm(np.mean(pts, 0) - n) / max(1, np.linalg.norm(h - n))

base_hr = head_ratio(BASE)
names = sorted(f[:-4] for f in os.listdir(rdir) if f.endswith('.png'))
rows = []
for n in names:
    im = Image.open(f'{rdir}/{n}.png').convert('RGB')
    K = kp(im)
    md, mx = pose_diff(SRC.get(n), K) if K else (None, None)
    hr = head_ratio(K) if K else None
    flag = []
    if md is None: flag.append('관절?')
    elif md > 25 or (mx is not None and mx > 60): flag.append('자세')
    if hr is not None and base_hr and hr > base_hr * 1.15: flag.append('머리')
    rows.append((n, md, mx, hr, flag, K, im))
    print(f'{n:12s} 자세차 평균 {md if md is None else round(md):>4}° 최대 {mx if mx is None else round(mx):>4}°  머리비 {hr if hr is None else round(hr / base_hr, 2)}  {" ".join(flag) or "통과"}', flush=True)

# 게임 크기 비교: 몸통(목-골반)을 16px 로 맞춰 원본/새 그림을 한 칸에
def small(im, K, torso_px=16, box=(56, 76)):
    t = np.linalg.norm(P(K, 1) - hip(K)) if K and P(K, 1) is not None and hip(K) is not None else im.height / 4
    s = torso_px / max(1, t)
    sm = im.resize((max(1, round(im.width * s)), max(1, round(im.height * s))), Image.LANCZOS)
    tile = Image.new('RGB', box, 'white')
    hp = hip(K) * s if K and hip(K) is not None else np.array([sm.width / 2, sm.height * 0.55])
    tile.paste(sm, (round(box[0] / 2 - hp[0]), round(box[1] * 0.55 - hp[1])))
    return tile
cols = 6
cell = (2 * 56 * 3, 76 * 3 + 16)
sheet = Image.new('RGB', (cols * cell[0], ((len(rows) + cols - 1) // cols) * cell[1]), (235, 235, 235))
dr = ImageDraw.Draw(sheet)
try: font = ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc', 13)
except Exception: font = None
for i, (n, md, mx, hr, flag, K, im) in enumerate(rows):
    x0, y0 = (i % cols) * cell[0], (i // cols) * cell[1]
    src = Image.open(f'art/{st}/{n}.png').convert('RGB')
    a = small(src, SRC.get(n)).resize((56 * 3, 76 * 3), Image.NEAREST)
    b = small(im, K).resize((56 * 3, 76 * 3), Image.NEAREST)
    sheet.paste(a, (x0, y0 + 16)); sheet.paste(b, (x0 + 56 * 3, y0 + 16))
    dr.text((x0 + 3, y0 + 1), f'{n}  {"/".join(flag) or "통과"}', fill=(200, 0, 0) if flag else (0, 110, 0), font=font)
sheet.save(outp)
print('줄모음', outp, len(rows))
