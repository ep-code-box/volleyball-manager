#!/usr/bin/env python3
"""PC 판 선수의 팀 옷 무늬와 표정 그림: /usr/bin/python3 nds/tools/mkkit_pc.py
무늬 식(motif·shorts)은 mkds3d.py 한 곳에만 있고 여기서 읽어 쓴다. 색은 nds/art/kits.json, 표정은 nds/art/model3d/face (faces.py)
→ assets/player3d/kits.bin      팀 색 (kits.json 순서 = live3d_data.h L3_KIT 순서)
  assets/player3d/kit_top.bin   상의 무늬 일곱 장을 세로로. 빨강 둘째 색, 초록 셋째 색, 파랑 옆판
  assets/player3d/kit_bot.bin   몸 그림에서 반바지 자리. 빨강 띠1, 초록 띠2, 파랑 반바지
  assets/player3d/gear.bin      보조 장비를 칠할 자리 (다리 높이·팔 거리)
  assets/player3d/face_eye.bin  눈 여섯 표정 (가로 셋, 세로 둘), face_mouth.bin 입 자리만 잘라 여섯"""
import io, json, struct
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
N = Path(__file__).resolve().parents[1]; OUT = N.parent / 'assets/player3d'; KITS = json.load(open(N / 'art/kits.json'))
s = (N / 'tools/mkds3d.py').read_text(); ns = {'np': np}
exec(s[s.index('band=lambda'):s.index('# 몸 색:')], ns); motif, shorts = ns['motif'], ns['shorts']
d = open(OUT / 'model_0.bin', 'rb').read(); n = struct.unpack('<I', d[12:16])[0]; g = json.loads(d[20:20 + n]); B = d[28 + n:]
def acc(i):
    a = g['accessors'][i]; v = g['bufferViews'][a['bufferView']]; t = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}[a['componentType']]; k = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}[a['type']]
    return np.frombuffer(B, t, a['count'] * k, v.get('byteOffset', 0)).reshape(-1, k)
def tex(key):
    m = next(m for m in g['materials'] if key in m['name']); v = g['bufferViews'][g['images'][g['textures'][m['pbrMetallicRoughness']['baseColorTexture']['index']]['source']]['bufferView']]; o = v.get('byteOffset', 0)
    return Image.open(io.BytesIO(B[o:o + v['byteLength']])).convert('RGB')
def save(a, name): Image.fromarray(a.astype(np.uint8)).save(OUT / name, 'PNG', optimize=True)
def shrink(m, k): return m.reshape(m.shape[0] // k, k, m.shape[1] // k, k, -1).mean((1, 3))
# 상의: 원본 그림(2048x1600) 자리 그대로 계산해 반으로 줄인다. 남색 옆판과 밑단은 원본 그림에서 찾는다
C = np.asarray(tex('CLOTH_01')).astype(int); H, W = C.shape[:2]; v, u = np.mgrid[0:H, 0:W]; U, V = (u.ravel() + .5) / W, (v.ravel() + .5) / H
panel = (C[..., 2] > C[..., 0]) & (C.max(2) < 110); top = []
for k in KITS:
    I = motif(k['pat'], U, V).reshape(H, W); top.append(shrink(np.stack([(I == 1), (I == 2), panel], -1) * 255., 2))
save(np.concatenate(top), 'kit_top.bin')
# 반바지: 몸 그림의 점마다 선 자세의 몸 위 자리를 구해 무늬를 정한다
S = 1024; pos = np.zeros((S, S, 3)); hit = np.zeros((S, S), bool)
for me in g['meshes']:
    for p in me['primitives']:
        if 'Body_00_SKIN' not in g['materials'][p['material']]['name']: continue
        P, T, X = acc(p['attributes']['POSITION']), acc(p['attributes']['TEXCOORD_0']), acc(p['indices']).reshape(-1, 3)
        for t in X:
            q = T[t] % 1.0001 * S - .5; w = P[t]
            if w[:, 1].min() < .74 or w[:, 1].max() > 1.12 or abs(w[:, 0]).max() > .30: continue
            x0, y0 = np.floor(q.min(0)).astype(int); x1, y1 = np.ceil(q.max(0)).astype(int); yy, xx = np.mgrid[max(0, y0):min(S, y1 + 1), max(0, x0):min(S, x1 + 1)]
            a, b, c = q; e = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if abs(e) < 1e-9: continue
            l1 = ((xx - a[0]) * (c[1] - a[1]) - (yy - a[1]) * (c[0] - a[0])) / e; l2 = ((b[0] - a[0]) * (yy - a[1]) - (b[1] - a[1]) * (xx - a[0])) / e; l0 = 1 - l1 - l2; m = (l0 > -.02) & (l1 > -.02) & (l2 > -.02)
            pos[yy[m], xx[m]] = l0[m, None] * w[0] + l1[m, None] * w[1] + l2[m, None] * w[2]; hit[yy[m], xx[m]] = True
D = np.asarray(tex('Body_00').resize((S, S), Image.LANCZOS)).astype(int); near = distance_transform_edt(~hit, return_indices=True); idx = near[1]; pos = pos[idx[0], idx[1]]
pant = (D.max(2) < 110) & (near[0] < 5); print('반바지 점', pant.sum(), '몸 높이', pos[pant][:, 1].min().round(3), pos[pant][:, 1].max().round(3)); bot = []
for k in KITS:
    I = shorts(k['pat'], pos.reshape(-1, 3)).reshape(S, S); soft = np.clip((130 - D.max(2)) / 60., 0, 1) * (near[0] < 5); bot.append(np.stack([(I == 1) * 255., (I == 2) * 255., soft * 255], -1))
save(np.concatenate(bot), 'kit_bot.bin')
# 보조 장비: 몸 그림의 점마다 다리는 높이(빨강), 팔은 몸 가운데에서 거리(초록)를 적어 두면 셰이더가 그 구간에 천을 칠한다 (players3d.gd LEG·ARM)
gp = np.zeros((S, S, 3)); gh = np.zeros((S, S), bool)
for me in g['meshes']:
    for p in me['primitives']:
        if 'Body_00_SKIN' not in g['materials'][p['material']]['name']: continue
        P, T, X = acc(p['attributes']['POSITION']), acc(p['attributes']['TEXCOORD_0']), acc(p['indices']).reshape(-1, 3)
        for t in X:
            q = T[t] % 1.0001 * S - .5; w = P[t]; x0, y0 = np.floor(q.min(0)).astype(int); x1, y1 = np.ceil(q.max(0)).astype(int); yy, xx = np.mgrid[max(0, y0):min(S, y1 + 1), max(0, x0):min(S, x1 + 1)]
            a, b, c = q; e = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if abs(e) < 1e-9: continue
            l1 = ((xx - a[0]) * (c[1] - a[1]) - (yy - a[1]) * (c[0] - a[0])) / e; l2 = ((b[0] - a[0]) * (yy - a[1]) - (b[1] - a[1]) * (xx - a[0])) / e; l0 = 1 - l1 - l2; m = (l0 > -.02) & (l1 > -.02) & (l2 > -.02)
            gp[yy[m], xx[m]] = l0[m, None] * w[0] + l1[m, None] * w[1] + l2[m, None] * w[2]; gh[yy[m], xx[m]] = True
ix = distance_transform_edt(~gh, return_distances=False, return_indices=True); gp = gp[ix[0], ix[1]]; save(np.stack([np.where(gp[..., 1] < .95, gp[..., 1], 0), np.where((abs(gp[..., 0]) > .15) & (gp[..., 1] > 1.2), abs(gp[..., 0]), 0), gp[..., 0] * 0], -1).clip(0, 1) * 255, 'gear.bin')
# 표정
def trim(im):      # 눈 판 가장자리의 어두운 번짐을 안쪽 색으로 덮는다
    a = np.asarray(im).copy(); ok = distance_transform_edt(np.pad(a[..., 3] > 250, 1))[1:-1, 1:-1] > 6; ix = distance_transform_edt(~ok, return_distances=False, return_indices=True)
    a[..., :3] = a[ix[0], ix[1], :3]; return Image.fromarray(a)
E = ['focus', 'shout', 'grit', 'oh', 'smile', 'sad']; F = N / 'art/model3d/face'; ew, eh = 768, 600; eye = np.zeros((eh * 2, ew * 3, 4)); mw, mh = 700, 460; mou = np.zeros((mh * 2, mw * 3, 3))
for i, e in enumerate(E):
    r, c = i // 3, i % 3; q = trim(Image.open(F / f'e_{e}.png').convert('RGBA')); eye[r * eh:(r + 1) * eh, c * ew:(c + 1) * ew] = np.dstack([np.asarray(q.convert('RGB').resize((ew, eh), Image.LANCZOS)), np.asarray(q.getchannel('A').resize((ew, eh), Image.LANCZOS))])      # 색과 투명도를 따로 줄인다: 같이 줄이면 눈 둘레가 검게 번진다
    mou[r * mh:(r + 1) * mh, c * mw:(c + 1) * mw] = np.asarray(Image.open(F / f'f_{e}.png').convert('RGB').crop((674, 1421, 674 + mw, 1421 + mh)))
save(eye, 'face_eye.bin'); save(mou, 'face_mouth.bin')
json.dump([dict(sn=k['sn'], main=k['main'], libero=k['libero'], ink=k['ink'], ink_libero=k['ink_libero']) for k in KITS], open(OUT / 'kits.bin', 'w'))
for f in ('kits', 'gear', 'kit_top', 'kit_bot', 'face_eye', 'face_mouth'): print(f, (OUT / f'{f}.bin').stat().st_size // 1024, 'KB')
