"""Blender 원본 렌더(render.py) → 96x112 팔레트 인덱스 프레임 + 메타

부위 ID 렌더와 명암 렌더를 합쳐 팔레트 번호(밝은 면/그늘)로 바꾸고, 4배 → 1배로 줄인 뒤 외곽선을 두른다.
바닥(가장 낮은 점)은 GROUND 줄, 엉덩이는 FOOT_X 근처에 오도록 프레임마다 옮긴다 (fx 에 기록).
"""
import json, math, os
import numpy as np
from PIL import Image

FW, FH, FOOT_X, GROUND = 96, 112, 40, 108

# render.py 의 부위 번호 → (밝은 면, 그늘)
SKIN, HAIR, JERSEY, TRIM, SHORTS, KNEE, SHOE, EYE, BROW, SOCK, WHITE = range(11)
ID_RGB = [(1, 0, 0), (0, 1, 0), (0, 0, 1), (1, 1, 0), (1, 0, 1), (0, 1, 1),
          (0.5, 0, 0), (0, 0.5, 0), (0, 0, 0.5), (0.5, 0.5, 0), (0.5, 0, 0.5)]
PAL_IDX = {SKIN: (2, 3), HAIR: (4, 5), JERSEY: (6, 7), TRIM: (8, 8), SHORTS: (9, 10), KNEE: (11, 11),
           SHOE: (12, 13), EYE: (14, 14), BROW: (5, 5), SOCK: (8, 8), WHITE: (15, 15)}
SHADE_LUM = 0.52          # 명암 렌더 밝기가 이보다 낮으면 그늘


def srgb(c):
    return 255 * (12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055)


ID_SRGB = np.array([[srgb(c) for c in rgb] for rgb in ID_RGB])


def decode(out, name):
    idim = np.asarray(Image.open(os.path.join(out, name + "_id.png")).convert("RGBA")).astype(np.float32)
    shim = np.asarray(Image.open(os.path.join(out, name + "_sh.png")).convert("L")).astype(np.float32) / 255
    alpha = idim[..., 3] > 127
    d = ((idim[..., None, :3] - ID_SRGB[None, None]) ** 2).sum(-1)
    reg = d.argmin(-1)
    lum = shim
    pal = np.zeros(reg.shape, np.uint8)
    for r, (b, s) in PAL_IDX.items():
        sel = alpha & (reg == r)
        pal[sel & (lum >= SHADE_LUM)] = b
        pal[sel & (lum < SHADE_LUM)] = s
    return pal


def downsample(big, ss):
    h, w = big.shape[0] // ss, big.shape[1] // ss
    blk = big[:h * ss, :w * ss].reshape(h, ss, w, ss).transpose(0, 2, 1, 3).reshape(h, w, ss * ss)
    res = np.zeros((h, w), np.uint8)
    n = ss * ss
    for y in range(h):
        for x in range(w):
            v = blk[y, x]
            nz = v[v > 0]
            if len(nz) * 2 < n - 2:
                continue
            if (nz == 14).sum() >= 2:          # 눈은 작아도 살린다
                res[y, x] = 14
                continue
            res[y, x] = np.bincount(nz).argmax()
    return res


def outline(a):
    o = a.copy()
    h, w = a.shape
    solid = (a != 0)
    nb = np.zeros_like(solid)
    nb[1:, :] |= solid[:-1, :]
    nb[:-1, :] |= solid[1:, :]
    nb[:, 1:] |= solid[:, :-1]
    nb[:, :-1] |= solid[:, 1:]
    o[(~solid) & nb] = 1
    return o


def frames(out):
    """render.py 출력 폴더 → [(이름, 96x112 uint8 배열, (hx, hy, ha, fx, nx, ny), 잘림 여부)]"""
    meta = json.load(open(os.path.join(out, "meta.json")))
    ss = meta["ss"]
    res = []
    for name, m in meta["frames"].items():
        can = downsample(decode(out, name), ss)
        ys, xs = np.nonzero(can)
        if len(ys) == 0:
            continue
        low = ys.max()
        oy = GROUND - low
        ox = round(FOOT_X - m["hips"][0])
        lo, hi = xs.min() + ox, xs.max() + ox
        if hi > FW - 2:
            ox -= hi - (FW - 2)
        if xs.min() + ox < 1:
            ox = 1 - xs.min()
        fr = np.zeros((FH, FW), np.uint8)
        clipped = False
        for y, x in zip(ys, xs):
            X, Y = x + ox, y + oy
            if 0 <= X < FW and 0 <= Y < FH:
                fr[Y, X] = can[y, x]
            else:
                clipped = True
        fr = outline(fr)
        T = lambda p: (p[0] + ox, p[1] + oy)
        hx, hy = T(m["head"])
        nx, ny = T(m.get("hand", m["near_hand"]))   # 공을 만지는 손
        nk, ht = m["neck"], m["headtop"]
        ha = math.degrees(math.atan2(ht[0] - nk[0], -(ht[1] - nk[1])))
        fx = round(m["hips"][0] + ox)        # 엉덩이(몸 기준점)의 프레임 x
        res.append((name, fr, (hx, hy, ha, fx, nx, ny), clipped))
    return res
