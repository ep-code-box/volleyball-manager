#!/usr/bin/env python3
"""v0.3.0 0단계: 기준 옆모습 한 장(art/rig/parts/base_side_2.png)을 관절에서 잘라 조각 PNG 로.
- 픽셀마다 가장 가까운 뼈에 배정 (머리카락 색은 머리, 상의·하의 색은 몸통으로 우선)
- 관절 둘레 원 안은 양쪽 조각에 모두 넣어 돌려도 틈이 안 생기게 겹침
- 팔에 가려진 몸통 부분은 주변 색으로 메움
결과: art/rig/parts/cut/<조각>.png (RGBA, 원본 좌표 그대로) + parts.json (관절 좌표) + 확인용 cut_view.png
"""
import json, sys
from pathlib import Path
import numpy as np, cv2
from scipy import ndimage
from PIL import Image

root = Path(__file__).resolve().parents[1]
src = root / 'art/rig/parts/base_side_2.png'
kp = json.load(open(root / 'art/rig/parts/base_side_2_kp.json'))
P = lambda i: np.array(kp[i], float)
out = root / 'art/rig/parts/cut'; out.mkdir(parents=True, exist_ok=True)

rgb = np.asarray(Image.open(src).convert('RGB')).astype(int)
H, W, _ = rgb.shape
lum = rgb @ np.array([0.299, 0.587, 0.114])
fg = lum < 245
# 배경 = 테두리에서 이어진 밝은 영역 (선을 1px 굵혀 막음 → 흰 보호대·양말 속은 몸으로 남음)
light = (lum > 238) & ~ndimage.binary_dilation(lum < 200, iterations=1)
lab, n = ndimage.label(light)
edge_ids = np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))
bgm = np.isin(lab, edge_ids[edge_ids > 0])
fg = ndimage.binary_fill_holes(~bgm & ndimage.binary_closing(fg | ~bgm, iterations=1))
lab, n = ndimage.label(fg)
fg = lab == (np.bincount(lab.ravel())[1:].argmax() + 1)
# 알파: 흰 배경과 섞인 가장자리는 밝기로 부드럽게
alpha = np.clip((255 - lum) / 30.0, 0, 1) * 255
alpha[ndimage.binary_erosion(fg, iterations=2)] = 255
alpha[~ndimage.binary_dilation(fg, iterations=1)] = 0

r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
hair = (lum < 130) & (b - g > 9) & (r >= g)            # 보라빛 검정 (하의·무릎 보호대 검정은 b-g 가 작음)
hair = ndimage.binary_closing(hair, iterations=2)
red = (r > 150) & (g < 90) & (b < 90)
dark = lum < 60

# 관절 (기준 그림: 오른쪽을 봄, 팔은 하나만 보임)
neck, nose = P(1), P(0)
sho = (P(2) + P(5)) / 2
elb = (P(3) + P(6)) / 2
wri = P(4)
hipB, kneeB, ankB = P(8), P(9), P(10)      # 뒤로 간 다리
hipF, kneeF, ankF = P(11), P(12), P(13)    # 앞으로 간 다리
hip = (hipB + hipF) / 2
hand = wri + (wri - elb) * 0.45             # 주먹 끝까지
footB = ankB + np.array([90, 40.0])         # 발끝 방향 (오른쪽)
footF = ankF + np.array([90, 40.0])

bones = {
    'head': (neck, nose + (nose - neck) * 0.3),
    'torso': (neck + (hip - neck) * 0.05, hip),
    'uarm': (sho, elb),
    'farm': (elb, hand),
    'thighB': (hipB, kneeB), 'shinB': (kneeB, footB),
    'thighF': (hipF, kneeF), 'shinF': (kneeF, footF),
}
yy, xx = np.mgrid[0:H, 0:W]
def segdist(a, b):
    d = b - a; t = np.clip(((xx - a[0]) * d[0] + (yy - a[1]) * d[1]) / (d @ d), 0, 1)
    return np.hypot(xx - a[0] - t * d[0], yy - a[1] - t * d[1])
names = list(bones)
D = np.stack([segdist(*bones[k]) for k in names])
own = D.argmin(0)
I = {k: i for i, k in enumerate(names)}
# 머리카락은 머리 (포니테일이 몸통 쪽으로 내려와도)
own[hair & fg & (yy < hip[1])] = I['head']
# 상의(빨강) 은 몸통. 어깨 아래 팔 쪽은 피부·흰 보호대라 그대로 팔
own[red & fg] = I['torso']
# 하의(검정)는 엉덩이 높이 근처면 몸통 (무릎 보호대는 다리)
own[dark & fg & ~hair & (yy < hip[1] + 60) & (yy > neck[1] + 80)] = I['torso']
# 목 피부: 깃 위쪽은 머리
own[fg & (yy < neck[1] + 5) & (own == I['torso']) & ~red & ~dark] = I['head']

# 허벅지: 가까운 다리(뒤로 간 다리 B)가 앞 다리 허벅지를 가린다 → 거리 대신 윤곽선으로 나눈다
tz = fg & (own != I['torso']) & (own != I['head']) & (yy > hip[1] - 40) & (yy < kneeB[1] - 75)
lab_t, _ = ndimage.label(tz & (lum >= 150))
seed = (hipB + (kneeB - hipB) * 0.4).astype(int)
nearT = lab_t == lab_t[seed[1], seed[0]]
nearT = ndimage.binary_dilation(nearT, iterations=4) & tz
own[tz & nearT] = I['thighB']
own[tz & ~nearT & ((own == I['thighB']) | (own == I['thighF']))] = I['thighF']

def keep_main(m):
    lab, n = ndimage.label(m)
    if n <= 1: return m
    return lab == (np.bincount(lab.ravel())[1:].argmax() + 1)

joints = {'neck': neck, 'sho': sho, 'elb': elb, 'wri': wri, 'hip': hip,
          'hipB': hipB, 'kneeB': kneeB, 'ankB': ankB, 'hipF': hipF, 'kneeF': kneeF, 'ankF': ankF, 'nose': nose}
# 관절 겹침 원 (반지름 px): 자식 조각이 부모 쪽으로 이만큼 더 가져간다
overlap = {'farm': ('elb', 38), 'shinB': ('kneeB', 45), 'shinF': ('kneeF', 45), 'uarm': ('sho', 40)}
parts = {}
for k in names:
    m = keep_main((own == I[k]) & fg)
    if k in overlap:
        j, rr = overlap[k]; c = joints[j]
        m |= fg & (np.hypot(xx - c[0], yy - c[1]) < rr) & (own != I['torso']) & (own != I['head'])
    parts[k] = m

# 허벅지 윗부분은 하의 속으로 숨겨진 살을 이어 그린다 (돌려도 엉덩이에 틈이 없게): 엉덩이 관절까지 캡슐
skin_col = np.median(rgb[(own == I['thighF']) & fg & (lum > 200)], 0)
line_col = np.array([40, 30, 40])
img = rgb.copy()
for k, hj in (('thighB', hipB), ('thighF', hipF)):
    kn = joints['knee' + k[-1]]
    m = parts[k]
    width = np.percentile(ndimage.distance_transform_edt(m)[m], 95)
    cap = segdist(hj, hj + (kn - hj) * 0.35) < width * 1.05
    add = cap & ~m
    parts[k] = m | cap
    parts[k + '_fill'] = add

# 팔·머리에 가려진 몸통 메우기 (팔을 뒤로 돌리면 보이는 자리)
tor = parts['torso']
hull = cv2.convexHull(np.argwhere(tor)[:, ::-1].astype(np.int32))
hm = np.zeros((H, W), np.uint8); cv2.fillConvexPoly(hm, hull, 1)
miss = hm.astype(bool) & ~tor & (yy > neck[1] + 20) & (yy < hip[1] + 40)
miss &= np.hypot(xx - sho[0], yy - sho[1]) < 200
src8 = rgb.astype(np.uint8)[..., ::-1].copy()
inp = cv2.inpaint(src8, (miss | (fg & ~tor & miss)).astype(np.uint8), 9, cv2.INPAINT_TELEA)[..., ::-1]

meta = {'size': [W, H], 'joints': {k: [float(v[0]), float(v[1])] for k, v in joints.items()}, 'parts': {}}
view = np.full((H, W * 2 + 40, 3), 255, np.uint8)
cols = {'head': (230, 80, 80), 'torso': (80, 160, 80), 'uarm': (80, 80, 230), 'farm': (200, 120, 240),
        'thighB': (240, 170, 40), 'shinB': (160, 110, 30), 'thighF': (40, 200, 220), 'shinF': (20, 120, 140)}
for k in names:
    m = parts[k].copy()
    rgba = np.zeros((H, W, 4), np.uint8)
    base = img.copy()
    if k == 'torso':
        m = m | miss; base = inp
    if k.startswith('thigh'):
        f = parts[k + '_fill']
        base = base.copy(); base[f] = skin_col
        edge = f & ~ndimage.binary_erosion(m, iterations=3)
        base[edge] = line_col
    rgba[..., :3] = np.clip(base, 0, 255)
    a = alpha.copy()
    if k == 'torso': a[miss] = 255
    if k.startswith('thigh'): a[parts[k + '_fill']] = 255
    rgba[..., 3] = (a * m).astype(np.uint8)
    ys, xs = np.nonzero(m)
    box = [int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1]
    Image.fromarray(rgba[box[1]:box[3], box[0]:box[2]]).save(out / f'{k}.png')
    meta['parts'][k] = {'box': box}

json.dump(meta, open(out / 'parts.json', 'w'), indent=1, ensure_ascii=False)
# 확인 그림: 왼쪽 원본, 오른쪽 조각 색칠
view[:, :W][fg] = (rgb[fg] * 0.5 + 127).astype(np.uint8)
for k in names:
    view[:, W + 40:][parts[k]] = cols[k]
for c in joints.values():
    cv2.circle(view, (int(c[0]) + W + 40, int(c[1])), 9, (0, 0, 0), -1)
Image.fromarray(view).resize(((W * 2 + 40) // 2, H // 2)).save(out / 'cut_view.png')
print('조각', {k: meta['parts'][k]['box'] for k in names})
