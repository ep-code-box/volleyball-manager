#!/usr/bin/env python3
"""DS 하이라이트 주인공 모델: /usr/bin/python3 nds/tools/mkhero.py  → nds/nitrofs_3d/hero3d.bin, nds/source/hero3d_data.h
컷신용 좋은 모델(work/cut3d_build, cut3d/build.sh 가 만든다)을 경기 동작의 뼈 스무 개에 다시 묶는다 (2026-12-24 사용자 "하이라이트 주인공 고화질").
- 형태(몸·손·머리)는 좋은 모델, 얼굴과 머릿결 그림은 경기용으로 손질해 둔 것(ds_head.py)을 방위·높이로 맞춰 입힌다: 큰 그림은 DS 가 점을 건너뛰며 줄여 눈이 깨진다
- 몸 그림은 경기용 몸과 같은 32색 색표(ds_body.py PAL)를 쓰고, 옷 무늬 자리는 mkcut3d.py 가 구운 것에서 가져온다 (그것을 먼저 돌린다)
- 관절은 두 뼈를 반씩 섞은 행렬 열 개(PAIR)로 부드럽게 굽힌다"""
import sys, json, re, struct
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.spatial import cKDTree
sys.path.insert(0, str(Path(__file__).resolve().parent)); import mkds3d as K, ds_body, ds_head
N = K.N; W = N.parent / 'work/cut3d_build'; HAIRS = re.findall(r'\("(\w+)", ', (Path(__file__).resolve().parent / 'blender/hair.py').read_text().split('\nSTYLES = ')[1].split('\nSHAPE')[0]); NH = len(HAIRS); BN = K.BN; B_ = {b: i for i, b in enumerate(BN)}; HAND_S = 128; S_ = 256
PAIR = [('C_Hips', 'L_UpperLeg'), ('C_Hips', 'R_UpperLeg'), ('L_UpperLeg', 'L_LowerLeg'), ('R_UpperLeg', 'R_LowerLeg'), ('C_UpperChest', 'L_UpperArm'), ('C_UpperChest', 'R_UpperArm'), ('L_UpperArm', 'L_LowerArm'), ('R_UpperArm', 'R_LowerArm'), ('C_Hips', 'C_Spine'), ('C_Spine', 'C_UpperChest')]
CAND = np.zeros((30, 20)); CAND[range(20), range(20)] = 1
for i, (a, b) in enumerate(PAIR): CAND[20 + i, B_[a]] = CAND[20 + i, B_[b]] = .5
def slot(w):
    v = np.zeros(20)
    for g, x in w:
        b = 2 if 'Bust' in g else K.bone(g); v[4 if b is None else b] += x
    return int(((CAND - v / max(1e-9, v.sum())) ** 2).sum(1).argmin())
gl = lambda p: np.array([p[0], p[2], -p[1]])
def raw(f, name): return next((p for p in json.load(open(W / f'{f}.json')) if p['name'] == name), None)
def part(f, name):
    p = raw(f, name); V = [gl(v) for v in p['v']]; M = [gl(n) for n in p['n']]; S = [slot(w) for w in p['w']]
    return [[(S[v], V[v], M[v], u, 1 - y) for v, u, y in t] for t in p['t']]
# 목과 귀 (2026-12-27 사용자 "목은 하나의 자연스러운 구조로"): 겉면을 뜬 모델의 목은 크기가 제각각인 조각이라 그늘이 얼룩지고 귀는 뾰족한 세모였다.
# 목은 관 하나로 새로 짜고, 귀는 원본 모델의 귀 치수로 둥글게 붙인다. 살색 단계 그림(SKIN_S)을 써서 턱 밑 그늘을 넣는다
SKIN_S = (32, 8); NECK = [(1.412, .052, .036, -.037), (1.434, .0415, .033, -.038), (1.452, .038, .032, -.037), (1.470, .037, .032, -.035), (1.500, .037, .031, -.032)]      # 높이, 좌우·앞뒤 반지름, 앞뒤 자리
step = lambda a, b, v: (lambda t: t * t * (3 - 2 * t))(np.clip((v - a) / (b - a), 0, 1))
tone = lambda d: float(.02 + .96 * np.clip(d, 0, 2.4) / 2.4)      # 그늘 깊이 → 살색 단계 그림의 가로 자리
def skin_tex(): return np.tile(np.array([4, 3, 2, 1, 1], np.uint8)[np.clip((np.arange(32) + .5) / 32 * 2.4 + .5, 0, 4).astype(int)], (8, 1))
def sink(p, skin):
    """머리를 8mm 내려 긴 목을 줄인다. 피부는 목 아래쪽을 조금 넓히고 뾰족한 귀를 눕힌다 (새 귀가 덮는다)"""
    p = p.copy(); y = p[1]
    if skin and abs(p[0]) < .055 and p[2] > -.09 and 1.41 < y < 1.50: k = .16 * step(1.41, 1.44, y) * (1 - step(1.475, 1.50, y)); p[0] *= 1 + k; p[2] = -.036 + (p[2] + .036) * (1 + k * .6)
    if skin and abs(p[0]) > .070 and 1.50 < y < 1.63: p[0] = np.sign(p[0]) * .0695
    p[1] -= .008 * step(1.43, 1.485, y); return p
def on_neck(X): m = X.mean(0); c = np.interp(m[1], [q[0] for q in NECK], [q[3] for q in NECK]); return abs(X[:, 0]).max() < .056 and 1.430 < m[1] < 1.486 and np.hypot(m[0] / .041, (m[2] - c) / .034) < 1.25
def tube(n=12):
    R, T = [], []
    for y, a, b, c in NECK:
        for i in range(n): t = 2 * np.pi * i / n; f = np.clip((np.cos(t) + .75) / .9, 0, 1); R.append((B_['C_UpperChest'] if y < 1.42 else B_['C_Head'] if y > 1.48 else B_['C_Neck'], np.array([a * np.sin(t), y, c + b * np.cos(t)]), np.array([np.sin(t) * .75, .42, np.cos(t) * .75 + .12]), tone(2.1 * np.clip((y - 1.440) / .024, 0, 1) * f), .5))
    for k in range(len(NECK) - 1):
        for i in range(n): a, b, c, d = R[k * n + i], R[k * n + (i + 1) % n], R[k * n + n + (i + 1) % n], R[k * n + n + i]; T += [[a, b, c], [a, c, d]]
    return T
def ears():
    T = []
    for g in (1, -1):
        t = 2 * np.pi * np.arange(8) / 8; rim = [np.array([g * (.069 + .005 * (1 + np.cos(a))), 1.5615 + .0225 * np.sin(a) * (1 if np.sin(a) > 0 else .92), -.020 - .015 * np.cos(a)]) for a in t]; c = np.array([g * .0745, 1.5615, -.017]); nm = np.array([g * .45, .42, .55])
        for i in range(8):
            for o in ((c, rim[i], rim[(i + 1) % 8]), (c, rim[(i + 1) % 8], rim[i])): T.append([(B_['C_Head'], v, nm, tone(.9 if v is c else .1), .5) for v in o])
    return T
def parts(style, h):
    """머리(경기용 머리 그림을 쓰는 면)와 피부(살색 단계 그림을 쓰는 목·귀·뺨 옆면)로 나눈다"""
    old = head(style, h); src = part(f'{h}_bust', 'head'); at = np.asarray(Image.open(W / f'{h}_bust_head.png').convert('RGB')).astype(int); H = len(at); I = K.HT['l'][ds_head.STYLE[style][0]][0]; o, sk = [], []; WS = np.array([(a / 4, b / 4, 1 - a / 4 - b / 4) for a in range(5) for b in range(5 - a)])
    pick = lambda im, t: (lambda q: im[(q[:, 1] * im.shape[0]).astype(int) % im.shape[0], (q[:, 0] * im.shape[1]).astype(int) % im.shape[1]])(WS @ np.array([v[3:5] for v in t]))
    for q, s in zip(old, src):
        c = pick(at, s); f = ((c[:, 0] > 170) & (c[:, 0] > c[:, 2] + 5)).mean(); X = np.array([v[1] for v in s]); m = X.mean(0); n = np.cross(X[1] - X[0], X[2] - X[0]); n /= max(1e-12, np.linalg.norm(n)); up = np.array([0, 1., 0]); skin = f >= .12
        if skin and on_neck(X): continue
        P = [sink(x, skin) for x in X]; hair = np.isin(pick(I, q), (*range(7, 15), *range(25, len(ds_head.COL)))).mean() > .6 and abs(m[0]) > .050      # 경기용 그림에서 머리카락이 덮는 자리 (단발의 귀)
        if skin and not hair and n[2] > -.2 and m[1] > 1.488 and abs(m[0]) < .066: o.append([(v[0], x, up, v[3], v[4]) for v, x in zip(q, P)])
        elif f > .5 and not hair: sk.append([(v[0], x, up, tone(2 * np.clip((v[1][1] - 1.440 - .10 * abs(v[1][0])) / .018, 0, 1) * np.clip((v[1][2] + .075) / .03, 0, 1) if 1.40 < v[1][1] < 1.497 else 0), .5) for v, x in zip(s, P)])
        else: o.append([(v[0], x, v[2], v[3], v[4]) for v, x in zip(q, P)])
    o += [[(v[0], sink(v[1], False), *v[2:]) for v in t] for t in old[len(src):]]
    return o, sk + tube() + (ears() if style not in ds_head.LOW_ else [])
def head(style, h):
    """좋은 모델의 머리에 경기용 머리 그림의 자리를 준다: 원본 가운데(ds_head.O)에서 본 방위와 높이"""
    o = []; up = np.array([0, 1., 0]); skin_im = np.asarray(Image.open(W / f'{h}_bust_head.png').convert('RGB')).astype(int); H = skin_im.shape[0]
    for name in ('head', 'tail'):
        p = raw(f'{h}_bust', name)
        if not p: continue
        V = np.array([gl(v) for v in p['v']]); M = [gl(n) for n in p['n']]; S = [slot(w) for w in p['w']]; y0, y1 = V[:, 1].min(), V[:, 1].max()
        for t in p['t']:
            ids = [v for v, _, _ in t]
            if name == 'tail': o.append([(S[v], V[v], M[v], .03 + .09 * (k % 2), .16 + .18 * (y1 - V[v][1]) / (y1 - y0)) for k, v in enumerate(ids)]); continue
            d = V[ids] - ds_head.O; a = np.degrees(np.arctan2(d[:, 0], d[:, 2])); e = np.degrees(np.arctan2(d[:, 1], np.hypot(d[:, 0], d[:, 2])))
            if a.max() - a.min() > 180: a = np.where(a < 0, a + 360, a) if (a % 360).mean() < 180 else np.where(a > 0, a - 360, a)      # 뒤통수 이음매
            c = np.mean([(u, 1 - y) for _, u, y in t], 0); rgb = skin_im[int(c[1] * H) % H, int(c[0] * H) % H]; skin = rgb[0] > 170 and rgb[0] > rgb[2] + 5
            U = [float(np.interp(x, [-200, -180, -60, 60, 180, 200], [0, .004, .18, .82, .996, 1.])) for x in a]; T = [float(np.clip((90 - x) / 151, .002, .99)) for x in e]
            if skin and e.mean() < -46: U, T = [.687] * 3, [.874] * 3      # 턱 밑과 목은 고른 살색
            lit = skin or (abs(a.mean()) < 80 and e.mean() < 30)
            o.append([(S[v], V[v], up if lit else M[v], U[k], T[k]) for k, v in enumerate(ids)])
    return o
def texels(T, S):      # 그림의 점마다 몸 위 자리와 법선
    X = np.zeros((S, S, 3)); Q = np.zeros((S, S, 3)); H = np.zeros((S, S), bool)
    for t in T:
        q = np.array([(v[3] * S - .5, v[4] * S - .5) for v in t]); p = np.array([v[1] for v in t]); n = np.array([v[2] for v in t]); x0, y0 = np.floor(q.min(0)).astype(int); x1, y1 = np.ceil(q.max(0)).astype(int); yy, xx = np.mgrid[max(0, y0):min(S, y1 + 1), max(0, x0):min(S, x1 + 1)]; a, b, c = q; e = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(e) < 1e-9: continue
        l1 = ((xx - a[0]) * (c[1] - a[1]) - (yy - a[1]) * (c[0] - a[0])) / e; l2 = ((b[0] - a[0]) * (yy - a[1]) - (b[1] - a[1]) * (xx - a[0])) / e; l0 = 1 - l1 - l2; k = (l0 > -.15) & (l1 > -.15) & (l2 > -.15); L = np.stack([l0[k], l1[k], l2[k]], 1); X[yy[k], xx[k]] = L @ p; m = L @ n; Q[yy[k], xx[k]] = m / (np.linalg.norm(m, axis=1)[:, None] + 1e-9); H[yy[k], xx[k]] = True
    return X, Q, H
def shade(T, S):
    """점마다 음영 단계(실수): 오목한 곳은 어둡고 위와 앞을 보는 곳은 밝다"""
    V = np.array([v[1] for t in T for v in t]).reshape(-1, 3, 3); A = np.linalg.norm(np.cross(V[:, 1] - V[:, 0], V[:, 2] - V[:, 0]), axis=1); rng = np.random.default_rng(3); ix = rng.choice(len(T), 9000, p=A / A.sum()); P = (V[ix] * rng.dirichlet((1, 1, 1), 9000)[..., None]).sum(1); X, Q, H = texels(T, S); s = np.zeros((S, S)); d, j = cKDTree(P).query(X[H], 24, workers=-1); D = P[j] - X[H][:, None]; D /= np.linalg.norm(D, axis=2)[..., None] + 1e-6; n = Q[H]
    s[H] = -7 * np.maximum(0, (D * n[:, None]).sum(2).mean(1) + .02) + .8 * n[:, 1] + .45 * n[:, 2] - .5 * abs(n[:, 0]); return s, H
F = np.array([ds_body.FIRST[i] for i in range(ds_body.NM)])
def ramp(mat, s): f = F[mat]; return (f[..., 0] + np.clip(np.round(f[..., 2] + s), 0, f[..., 1] - 1)).astype(np.uint8)
def body_tex(T):
    c = (N / 'nitrofs_3d/cut3d.bin').read_bytes(); kt = struct.unpack_from('<I', c, 16)[0]; s, H = shade(T, S_); o = []; X = texels(T, S_)[0]; Z = np.zeros((S_, S_), int)      # 장비 구역 (ds_body.py LEGZ·ARMZ)
    arm = X[..., 1] > 1.2; ds_body.zones(X[..., 1], ds_body.LEGZ, 10, Z, ~arm); ds_body.zones(abs(X[..., 0]), ds_body.ARMZ, 18, Z, arm)
    for k in range(len(json.loads((N / 'art/kits.json').read_text()))):
        at = struct.unpack_from('<I', c, kt + k * 136)[0]; P = np.frombuffer(c, np.uint8, 64, kt + k * 136 + 4).reshape(16, 4).astype(int); ix = np.frombuffer(c, np.uint8, 512 * 128, at); ix = np.stack([ix & 15, ix >> 4], 1).reshape(256, 512)[:, ::2]
        m = np.array([t - 3 if t >= 4 else 0 if t == 3 or (r > 170 and r > b + 10) else 8 if r + g + b > 330 else 9 for t, r, g, b in P]); M = m[ix]; M = np.where((Z > 0) & ((M == 0) | (Z >= 18) & (M == 8)), Z, M); o.append(ramp(M, s * np.where((M == 0) | (M >= 10), 1.0, 1.35)))
    return o
def hand_tex(T): s, _ = shade(T, HAND_S); L = np.asarray(Image.open(W / 'bob_full_hand.png').convert('L').resize((HAND_S, HAND_S), Image.LANCZOS)).astype(float); return ramp(np.zeros((HAND_S, HAND_S), int), s * .8 + np.clip((L - 222) / 16, -2, .5))
def main():
    out = bytearray(4 + 4 * (2 * NH + 4))
    def put(b):
        while len(out) % 4: out.append(0)
        o = len(out); out.extend(b); return o
    fmt = lambda at, s, t=0: at >> 3 | (int(np.log2(s)) - 3) << 20 | (int(np.log2(t or s)) - 3) << 23 | 4 << 26
    # 그림 자리는 고정이라 명령 묶음 안에 넣는다: 몸 0x20000, 손 0x30000, 살색 단계 0x34000 (뱅크 D). 색표는 그 선수의 경기용 몸 색표를 그대로 쓴다
    def lst(T, size, tex=None, tail=False):
        b = K.dlist(T, size, tail=tail)
        if tex: b = struct.pack('<6I', struct.unpack_from('<I', b)[0] + 5, 0x2020202A, tex, 0x7FFF, 0x7FFF, 0x7FFF) + b[4:]
        return b
    body, hand = part('bob_full', 'body'), part('bob_full', 'hand'); hs = [parts(i, h) for i, h in enumerate(HAIRS)]; hd = [a for a, _ in hs]; sk = [b for _, b in hs]
    tab = [put(lst(t, ds_head.SIZE['l'])) for t in hd] + [put(lst(body, (S_, S_), fmt(0x20000, S_))), put(lst(hand, (HAND_S, HAND_S), fmt(0x30000, HAND_S), True)), put(K.pack8(hand_tex(hand)) + K.pack8(skin_tex()).ljust(8192, b'\0'))] + [put(b''.join(K.pack8(t) for t in body_tex(body)))] + [put(lst(t, SKIN_S, fmt(0x34000, *SKIN_S))) for t in sk]
    struct.pack_into(f'<I{2 * NH + 4}I', out, 0, 0x4F524548, *tab); (N / 'nitrofs_3d/hero3d.bin').write_bytes(out)
    def front(T, c, t):
        M, P = K.pose(c, t); m = list(M) + [(M[B_[a]] + M[B_[b]]) / 2 for a, b in PAIR]; o = [P[i] - M[i] @ K.RP[i] for i in range(20)]; o += [(o[B_[a]] + o[B_[b]]) / 2 for a, b in PAIR]; n = 0
        for kind, vs in T:
            X = [K.CAM @ (m[v[0]] @ (np.array([((x & 65535) ^ 32768) - 32768 for x in (v[1], v[1] >> 16, v[2])]) / 4096) + o[v[0]]) for v in vs]; cr = lambda a, b, c_: (b[0] - a[0]) * (c_[1] - a[1]) - (c_[0] - a[0]) * (b[1] - a[1])
            n += sum(cr(X[k], X[k + 1], X[k + 3]) + cr(X[k], X[k + 3], X[k + 2]) > 0 for k in range(0, len(vs) - 2, 2)) if kind == 3 else sum((cr(*X[k:k + 3]) > 0) != bool(k & 1) for k in range(len(vs) - 2))
        return n
    ST = [K.strips(body, (S_, S_)), K.strips(hand, (HAND_S, HAND_S)), None, None]; HS = [(K.strips(a, ds_head.SIZE['l']), K.strips(b, SKIN_S)) for a, b in hs]; big = max(HS, key=lambda t: sum(len(v) for T in t for _, v in T)); ST[2:] = big; FR = max(sum(front(T, c, 0) for T in ST) for c in range(0, len(K.clips), 4)); NV = sum(len(v) for T in ST for _, v in T)
    (N / 'source/hero3d_data.h').write_text(f'''// 자동 생성: tools/mkhero.py
#pragma once
#define HERO_FRONT {FR}      // 카메라를 보는 면 (사각형도 하나)
#define HERO_VERT {NV * 6 // 10}
#define HERO_PAIRS {len(PAIR)}
static const uint8_t HERO_PAIR[HERO_PAIRS][2] = {{{', '.join('{%d,%d}' % (B_[a], B_[b]) for a, b in PAIR)}}};      // 두 뼈를 반씩 섞는 행렬: 20번 자리부터
// 파일: 표지, 머리 목록, 몸 목록, 손 목록, 손 그림, 옷 그림 (팀마다 한 벌)
#define HERO_BODY {NH}
#define HERO_HAND {NH + 1}
#define HERO_HTEX {NH + 2}
#define HERO_KIT {NH + 3}
#define HERO_SKIN {NH + 4}      // 목·귀·뺨 옆 피부 목록
#define HERO_N {2 * NH + 4}
#define HERO_HTEX_BYTES {HAND_S * HAND_S + 8192}      // 손 그림 + 살색 단계 그림 (0x34000)
#define HERO_KIT_BYTES {S_ * S_}
''')
    print('hero3d.bin', len(out) // 1024, 'KB 앞면', FR, '꼭짓점', NV)
if __name__ == '__main__': main()
