#!/usr/bin/env python3
"""입체 렌더 스프라이트 (Blender 없이): 몸을 캡슐·구 거리장(SDF)으로 만들고 조명을 비춰 4배로 렌더한 뒤
48x56 팔레트 인덱스 프레임으로 줄인다. 포즈는 mksprite.py 의 뼈대(관절 각도)를 그대로 쓴다.

재질 → 팔레트: 피부 2/3, 머리 4/5, 유니폼 6/7, 트림 8, 반바지 9/10, 무릎보호대 11, 신발 12/13, 눈 14
"""
import math
import numpy as np
from PIL import Image

SS = 4                      # 슈퍼샘플링
YAW = math.radians(28)      # 3/4 각도: 가슴이 카메라 쪽으로 조금 보이게
HALF = 2.5                  # 어깨·골반 반폭 (텍셀)
LIGHT = np.array([-0.45, 0.75, 0.5])
LIGHT = LIGHT / np.linalg.norm(LIGHT)

M_SKIN, M_HAIR, M_JERSEY, M_TRIM, M_SHORTS, M_KNEE, M_SHOE, M_EYE, M_HL = range(9)
BASE_IDX = {M_SKIN: (2, 3), M_HAIR: (4, 5), M_JERSEY: (6, 7), M_TRIM: (8, 8), M_SHORTS: (9, 10),
            M_KNEE: (11, 11), M_SHOE: (12, 13), M_EYE: (14, 14), M_HL: (15, 15)}


def v(x, y, z=0.0):
    return np.array([x, y, z], dtype=np.float64)


def build(j, p):
    """2D 뼈대(아래가 +y) → 3D 부품 목록 [(종류, 데이터, 재질)]
    운동선수 체형: 잘록한 허리·골반, 긴 다리, 허벅지→종아리 곡선, 짧은 반바지·소매, 큰 눈"""
    P = lambda q, z=0.0: v(q[0], -q[1], z)
    parts = []
    cap = lambda a, b, r1, r2, m: parts.append(("cap", (a, b, r1, r2), m))
    sph = lambda c, r, m: parts.append(("sph", (c, r), m))
    hip, sh = P(j["hip"]), P(j["sh"])
    up = sh - hip
    waist = hip + up * 0.4
    chest = hip + up * 0.8
    side = v(0, 0, 1)
    # 골반(반바지) → 허리(잘록) → 가슴 (유니폼)
    cap(hip + side * 2.0, hip - side * 2.0, 2.6, 2.6, M_SHORTS)
    cap(hip + up * 0.12, waist, 2.7, 2.05, M_JERSEY)
    cap(waist, chest, 2.05, 2.75, M_JERSEY)
    fwd = v(up[1], -up[0], 0)
    fwd = fwd / (np.linalg.norm(fwd) + 1e-9)
    sph(chest + fwd * 1.1 - up * 0.05, 2.35, M_JERSEY)          # 가슴 볼륨
    cap(sh + side * (HALF + 0.2), sh - side * (HALF + 0.2), 1.6, 1.6, M_JERSEY)
    sph(sh + fwd * 0.9 + up * 0.02, 1.0, M_TRIM)                # 칼라
    # 머리: 머리카락 · 앞머리 · 얼굴 · 큰 눈 + 하이라이트
    hc = P(j["head"])
    cap(sh, hc + v(0, -2.6, 0), 1.0, 1.0, M_SKIN)              # 목
    sph(hc + v(-0.8, 1.1, 0), 5.0, M_HAIR)
    sph(hc + v(2.2, 2.4, 0), 2.7, M_HAIR)                      # 앞머리
    sph(hc + v(1.0, -0.7, 0), 4.0, M_SKIN)
    for z, r in ((1.35, 1.05), (-1.25, 0.95)):
        sph(hc + v(4.35, -0.3, z), r, M_EYE)
        sph(hc + v(4.95, 0.15, z + 0.3), 0.38, M_HL)
    # 다리: 짧은 반바지 → 허벅지 → 무릎보호대 → 종아리 곡선 → 양말 → 신발
    for sd, z in (("f", -2.0), ("n", 2.0)):
        hp = P(j["hip"], z)
        kn, an = P(j["kn" + sd], z), P(j["an" + sd], z)
        t1 = hp * 0.72 + kn * 0.28
        cap(hp, t1, 2.45, 2.35, M_SHORTS)
        cap(t1, kn, 2.3, 1.55, M_SKIN)
        sph(kn, 1.75, M_KNEE)
        calf = kn * 0.62 + an * 0.38
        cap(kn, calf, 1.5, 1.7, M_SKIN)
        cap(calf, an, 1.7, 1.0, M_SKIN)
        cap(an + v(0, 0.9, 0), an, 1.1, 1.1, M_SHOE)           # 짧은 양말
        cap(an + v(-0.4, -0.7, 0), an + v(2.5, -0.9, 0), 1.25, 1.15, M_SHOE)
    # 팔: 짧은 소매 → 가는 팔
    for sd, z in (("f", -HALF - 0.3), ("n", HALF + 0.3)):
        s3, el, hd = P(j["sh"], z), P(j["el" + sd], z), P(j["ha" + sd], z)
        sl = s3 * 0.68 + el * 0.32
        cap(s3, sl, 1.55, 1.45, M_JERSEY)
        cap(sl, el, 1.15, 1.05, M_SKIN)
        cap(el, hd, 1.05, 0.9, M_SKIN)
        sph(hd, 1.2, M_SKIN)
    return parts


def sdf(parts, pts):
    """pts (N,3) → 거리 (N,), 재질 (N,)"""
    best = np.full(len(pts), 1e9)
    mat = np.zeros(len(pts), dtype=np.int8)
    for kind, d, m in parts:
        if kind == "sph":
            c, r = d
            dist = np.linalg.norm(pts - c, axis=1) - r
        else:
            a, b, r1, r2 = d
            ab = b - a
            L2 = max(float(ab @ ab), 1e-6)
            t = np.clip(((pts - a) @ ab) / L2, 0, 1)
            dist = np.linalg.norm(pts - (a + t[:, None] * ab), axis=1) - (r1 + (r2 - r1) * t)
        upd = dist < best
        best = np.where(upd, dist, best)
        mat = np.where(upd, m, mat)
    return best, mat


def render(j, p, w, h, ox, oy):
    """뼈대 → (h,w) 팔레트 인덱스 이미지. ox, oy: 엉덩이의 프레임 좌표"""
    parts = build(j, p)
    W, H = w * SS, h * SS
    xs = (np.arange(W) + 0.5) / SS - ox
    ys = -((np.arange(H) + 0.5) / SS - oy)
    gx, gy = np.meshgrid(xs, ys)
    N = gx.size
    # 카메라: 직교, 몸을 YAW 만큼 돌려 본다 → 광선 방향을 몸 좌표로 역회전
    c, s = math.cos(YAW), math.sin(YAW)
    dirv = np.array([-s, 0.0, -c])                 # 카메라 앞(+z 쪽)에서 몸 쪽으로
    org = np.stack([gx.ravel() * c + 20 * s, gy.ravel(), -gx.ravel() * s + 20 * c], axis=1)
    t = np.zeros(N)
    hit = np.zeros(N, dtype=bool)
    alive = np.ones(N, dtype=bool)
    mat = np.zeros(N, dtype=np.int8)
    for _ in range(48):
        idx = np.nonzero(alive)[0]
        if len(idx) == 0:
            break
        pts = org[idx] + t[idx, None] * dirv
        d, m = sdf(parts, pts)
        h_ = d < 0.03
        hit[idx[h_]] = True
        mat[idx[h_]] = m[h_]
        alive[idx[h_]] = False
        t[idx] += np.maximum(d, 0.04)
        far = t[idx] > 40
        alive[idx[far]] = False
    # 법선·조명
    idx = np.nonzero(hit)[0]
    pts = org[idx] + t[idx, None] * dirv
    e = 0.08
    nrm = np.zeros((len(idx), 3))
    for k in range(3):
        o = np.zeros(3); o[k] = e
        nrm[:, k] = sdf(parts, pts + o)[0] - sdf(parts, pts - o)[0]
    nrm /= np.linalg.norm(nrm, axis=1, keepdims=True) + 1e-9
    lam = nrm @ LIGHT
    shade = lam < 0.25
    out = np.zeros(N, dtype=np.int16)
    for m, (b, sh) in BASE_IDX.items():
        sel = mat[idx] == m
        out[idx[sel & ~shade]] = b
        out[idx[sel & shade]] = sh
    big = out.reshape(H, W)
    # 다운샘플: 4x4 블록에서 가장 많은 색 (투명이 절반 넘으면 투명)
    blk = big.reshape(h, SS, w, SS).transpose(0, 2, 1, 3).reshape(h, w, SS * SS)
    res = np.zeros((h, w), dtype=np.uint8)
    for yy in range(h):
        for xx in range(w):
            vals = blk[yy, xx]
            nz = vals[vals > 0]
            if len(nz) * 2 < len(vals) - 2:
                continue
            res[yy, xx] = np.bincount(nz).argmax()
    im = Image.new("P", (w, h), 0)
    im.putdata(res.ravel().tolist())
    px = im.load()
    outl = []
    for yy in range(h):
        for xx in range(w):
            if px[xx, yy] == 0:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    a, b = xx + dx, yy + dy
                    if 0 <= a < w and 0 <= b < h and px[a, b] not in (0, 1):
                        outl.append((xx, yy)); break
    for q in outl:
        px[q] = 1
    return im
