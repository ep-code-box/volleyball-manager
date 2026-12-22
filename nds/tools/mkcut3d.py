#!/usr/bin/env python3
"""컷신 3D 재료 묶기: zsh tools/cut3d/build.sh 가 만든 것 → 게임 파일
  python3 tools/mkcut3d.py [작업 폴더]
→ nitrofs_3d/cut3d.bin (NDS: 가벼운 모델·16색 그림·뼈 행렬), ../assets/player3d/cut.bin (PC: 뼈 회전·카메라), source/cut3d_data.c/.h (공용 실루엣·NDS 손 그림)
"""
import json, struct, sys, io
from pathlib import Path
import numpy as np
from PIL import Image
import cv2
ROOT = Path(__file__).resolve().parents[1]; W = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT.parent / "work/cut3d_build"
HAIRS = ["bob", "short", "bun", "long", "braid"]; SHOTS = ["full", "eye", "bust"]; TEX = {"body": {"full": (512, 256), "eye": (64, 64), "bust": (512, 256)}, "head": {"full": (128, 128), "eye": (256, 256), "bust": (256, 256)}, "tail": (64, 64), "hand": (128, 128)}
KINDS = ["spike", "serve", "dig", "block"]; frames = {f["n"]: f for k in KINDS for x in (k, k + "_card") for f in json.load(open(W / f"frames_{x}.json"))}
for i in range(1, 4): frames[i * 25 + 20] = frames[20]      # 눈 장면은 같이 쓴다
frames = [frames[i] for i in range(100)]
q12 = lambda v: max(-32768, min(32767, int(round(v * 4096))))
# 쓰는 뼈
models = {(h, s): json.load(open(W / f"{h}_{s}.json")) for h in HAIRS for s in SHOTS}
bones = sorted({b for m in models.values() for p in m for w in p["w"] for b, _ in w}); bi = {b: i for i, b in enumerate(bones)}
assert len(bones) < 256
out = bytearray()
def put(b):
    while len(out) % 4: out.append(0)
    o = len(out); out.extend(b); return o
HEAD = 4 * 4 + 4 * 15; out.extend(bytes(HEAD))
fr = bytearray()
for f in frames:
    fr += struct.pack("<4f", f["lens"] / 36 * 256, *f["ball"]); V = np.array(f["view"])
    for b in bones: m = V @ np.vstack([np.array(f["skin"][b]), [0, 0, 0, 1]]); fr += struct.pack("<12h", *(q12(x) for x in m[:3].ravel()))
foff = put(fr)
def palette(im, head=False):
    """16색으로 줄이고 색마다 무엇인지 적는다: 0 그대로, 1 유니폼, 2 머리, 3 피부 (밝기는 기준색 대비 배율 ×128)"""
    q = im.quantize(16, method=Image.Quantize.MEDIANCUT, kmeans=6, dither=Image.Dither.NONE); pal = (q.getpalette() or [])[:48]; pal += [0] * (48 - len(pal)); P = []
    for i in range(16):
        r, g, b = pal[i * 3:i * 3 + 3]; mx = max(r, g, b)
        if r > g * 1.9 and r > b * 1.7 and r > 90: P.append((1, min(255, r * 128 // 214), 0, 0))
        elif (b > r + 6 and r > g - 1 and b > g + 8 and mx < 135) or (head and b > r + 1 and r >= g - 1 and mx < 150 and mx > 45): P.append((2, min(255, b * 128 // 88), 0, 0))
        elif r > 170 and r > b + 8 and r > g + 5: P.append((3, r, g, b))
        else: P.append((0, r, g, b))
    return np.asarray(q), P
moff = {}; stat = []
for (h, s), m in models.items():
    nv = sum(len(p["v"]) for p in m); nt = sum(len(p["t"]) for p in m); vb = bytearray(); tb = bytearray(); parts = []; base = 0; tot = 0
    for p in m:
        tw, th = TEX[p["name"]][s] if isinstance(TEX[p["name"]], dict) else TEX[p["name"]]
        if s == "eye" and p["name"] == "tail": tw = th = 32
        im = Image.open(W / f"{h}_{s}_{p['name']}.png").convert("RGB").resize((tw, th), Image.LANCZOS); ix, P = palette(im, p["name"] in ("head", "tail"))
        for v, n, w in zip(p["v"], p["n"], p["w"]):
            w = sorted(w, key=lambda a: -a[1])[:3]; t = sum(x for _, x in w) or 1; w = [(bi[b], int(round(x / t * 128))) for b, x in w] or [(0, 128)]; w[0] = (w[0][0], w[0][1] + 128 - sum(x for _, x in w)); w += [(0, 0)] * (3 - len(w))
            vb += struct.pack("<3h3bB", *(q12(x) for x in v), *(max(-127, min(127, int(round(x * 127)))) for x in n), 0) + bytes(b for b, _ in w) + bytes(x for _, x in w)
        for t in p["t"]:
            for v, u, y in t: tb += struct.pack("<H2h", v + base, int(round(u * tw * 16)), int(round((1 - y) * th * 16)))
        pix = (ix[:, 0::2] | (ix[:, 1::2] << 4)).astype(np.uint8).tobytes(); parts.append((len(p["t"]), tw, th, put(pix), P)); base += len(p["v"]); tot += len(pix)
    vo = put(vb); to = put(tb); hd = struct.pack("<4I", nv, nt, vo, to) + struct.pack("<I", len(parts))
    for n, tw, th, o, P in parts: hd += struct.pack("<I2HI", n, tw, th, o) + b"".join(bytes(c) for c in P)
    moff[h, s] = put(hd); stat.append((h, s, nv, nt, tot // 1024))
struct.pack_into("<4I", out, 0, 0x44335443, len(frames), len(bones), foff)
for i, h in enumerate(HAIRS):
    for k, s in enumerate(SHOTS): struct.pack_into("<I", out, 16 + (i * 3 + k) * 4, moff[h, s])
(ROOT / "nitrofs_3d/cut3d.bin").write_bytes(out); print("NDS", len(out) // 1024, "KB, 뼈", len(bones), "장", len(frames), "행렬", len(fr) // 1024, "KB"); [print("  ", *x, "KB 그림") for x in stat if x[0] in ("long", "bob")]
# PC
nm = sorted(frames[0]["local"]); o = bytearray(struct.pack("<2I", len(frames), len(nm)))
for n in nm: o += n.encode().ljust(32, b"\0")
cv = lambda v: (v[0], v[2], -v[1])
for f in frames:
    C = np.array(f["cam"]); o += struct.pack("<3f", *cv(f["hips"])) + b"".join(struct.pack("<3f", *cv(C[:3, k])) for k in (0, 1, 2, 3)) + struct.pack("<4f", f["lens"] / 36 * 256, *f["ball"])
    for n in nm: w, x, y, z = f["local"][n]; o += struct.pack("<4f", x, z, -y, w)
(ROOT.parent / "assets/player3d/cut.bin").write_bytes(o); print("PC", len(o) // 1024, "KB, 뼈", len(nm))
# 실루엣(마무리 컷의 작은 조각): 앞 동작 14번째 자세를 가벼운 모델로 비춰 윤곽을 딴다
def sil(f, m):
    M = np.zeros((540, 960), np.uint8); V = np.array(f["view"]); fo = f["lens"] / 36 * 960
    for p in m:
        P = []
        for v, w in zip(p["v"], p["w"]):
            q = np.zeros(3); t = sum(x for _, x in w) or 1
            for b, x in w: q += (np.array(f["skin"][b]) @ np.append(v, 1)) * (x / t)
            c = V @ np.append(q, 1); P.append((480 - c[0] / c[2] * fo, 270 + c[1] / c[2] * fo))
        for t in p["t"]: cv2.fillConvexPoly(M, np.array([P[a[0]] for a in t]).round().astype(np.int32), 255)
    cs, _ = cv2.findContours(M, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE); c = max(cs, key=cv2.contourArea); return cv2.approxPolyDP(c, 4.0, True)[:, 0].astype(float)
S = ROOT / "tools/cut3d"
def ears(p):
    ix = list(range(len(p))); T = []; cr = lambda a, b, c: (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); sg = 1 if sum(p[i][0] * p[(i + 1) % len(p)][1] - p[(i + 1) % len(p)][0] * p[i][1] for i in range(len(p))) > 0 else -1
    while len(ix) > 3:
        for k in range(len(ix)):
            i, j, l = ix[k - 1], ix[k], ix[(k + 1) % len(ix)]; A, B, C_ = p[i], p[j], p[l]
            if cr(A, B, C_) * sg <= 0: continue
            if any(cr(A, B, p[m]) * sg >= 0 and cr(B, C_, p[m]) * sg >= 0 and cr(C_, A, p[m]) * sg >= 0 for m in ix if m not in (i, j, l)): continue
            T.append((i, j, l)); ix.pop(k); break
        else: break
    return T + [tuple(ix[:3])]
hand = Image.open(S / "hand.png").convert("RGBA"); h = 84; w = hand.width * h // hand.height; hd = np.asarray(hand.resize((w, h), Image.LANCZOS)); lum = hd[..., :3].astype(int).sum(2) // 3
px = np.where(hd[..., 3] < 110, 0, np.where(lum < 110, 1, np.where(lum < 190, 2, np.where(lum < 222, 3, 4)))).astype(np.uint8); SV, ST, SN = [], [], [0]
for i in range(4):
    c = sil(frames[i * 25 + 14], models["long", "full"]); x0, y0 = c.min(0); x1, y1 = c.max(0); k = min(230 / (x1 - x0), 250 / (y1 - y0)); c = (c - [(x0 + x1) / 2, (y0 + y1) / 2]) * k      # 조각 가운데 기준, 230x250 안에
    b = len(SV); SV += [(int(x), int(y)) for x, y in c]; ST += [tuple(a + b for a in t) for t in ears(c)]; SN.append(len(ST))
L = ["// 자동 생성: tools/mkcut3d.py", '#include "cut3d_data.h"', f"const int16_t CUT_SIL_V[{len(SV)}][2] = {{" + ",".join("{%d,%d}" % t for t in SV) + "};", f"const uint16_t CUT_SIL_T[{len(ST)}][3] = {{" + ",".join("{%d,%d,%d}" % t for t in ST) + "};", "const uint16_t CUT_SIL_N[5] = {" + ",".join(map(str, SN)) + "};",
     f"const uint8_t CUT_HAND[{w * h}] = {{" + ",".join(map(str, px.ravel())) + "};"]
(ROOT / "source/cut3d_data.c").write_text("\n".join(L) + "\n")
(ROOT / "source/cut3d_data.h").write_text(f"// 자동 생성: tools/mkcut3d.py\n#pragma once\n#include <stdint.h>\nextern const int16_t CUT_SIL_V[{len(SV)}][2];\nextern const uint16_t CUT_SIL_T[{len(ST)}][3], CUT_SIL_N[5];      // 종류마다 삼각형 구간\n#define CUT_HAND_W {w}\n#define CUT_HAND_H {h}\nextern const uint8_t CUT_HAND[CUT_HAND_W * CUT_HAND_H];   // 0 없음 1 선 2~4 피부 밝기\n")
print("실루엣", len(SV), "점", len(ST), "면, 손", w, h)
