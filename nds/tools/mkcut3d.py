#!/usr/bin/env python3
"""컷신 3D 재료 묶기: zsh tools/cut3d/build.sh 가 만든 것 → 게임 파일
  python3 tools/mkcut3d.py [작업 폴더]
→ nitrofs_3d/cut3d.bin (NDS: 가벼운 모델·16색 그림·뼈 행렬), ../assets/player3d/cut.bin (PC: 뼈 회전·카메라), source/cut3d_data.c/.h (공용 실루엣·NDS 손 그림)
"""
import json, re, struct, sys, io
from pathlib import Path
import numpy as np
from PIL import Image
import cv2
ROOT = Path(__file__).resolve().parents[1]; W = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT.parent / "work/cut3d_build"
HAIRS = re.findall(r'\("(\w+)", ', (ROOT / "tools/blender/hair.py").read_text().split("\nSTYLES = ")[1].split("\nSHAPE")[0]); SHOTS = ["full", "eye", "bust"]; TEX = {"body": {"full": (512, 256), "eye": (64, 64), "bust": (512, 256)}, "head": {"full": (128, 128), "eye": (256, 256), "bust": (256, 256)}, "tail": (64, 64), "hand": (128, 128)}
KINDS = ["spike", "serve", "dig", "block"]; frames = {f["n"]: f for k in KINDS for x in (k, k + "_card") for f in json.load(open(W / f"frames_{x}.json"))}
for i in range(1, 4): frames[i * 25 + 20] = frames[20]      # 눈 장면은 같이 쓴다
frames = [frames[i] for i in range(100)]
q12 = lambda v: max(-32768, min(32767, int(round(v * 4096))))
# 쓰는 뼈
models = {(h, s): json.load(open(W / f"{h}_{s}.json")) for h in HAIRS for s in SHOTS}
for (h, s), m in models.items(): models[h, s] = [next(p for p in models["bob", s] if p["name"] == q) for q in ("body", "hand") if any(p["name"] == q for p in models["bob", s])][:1] + [p for p in m if p["name"] not in ("body", "hand")] + [p for p in models["bob", s] if p["name"] == "hand"]      # 몸과 손은 머리와 상관없이 같다: 단발에서 한 번만 구웠다
bones = sorted({b for m in models.values() for p in m for w in p["w"] for b, _ in w}); bi = {b: i for i, b in enumerate(bones)}
assert len(bones) < 256
out = bytearray()
def put(b):
    while len(out) % 4: out.append(0)
    o = len(out); out.extend(b); return o
HEAD = 4 * 6 + 4 * 3 * len(HAIRS); out.extend(bytes(HEAD))
fr = bytearray()
for f in frames:
    fr += struct.pack("<4f", f["lens"] / 36 * 256, *f["ball"]); V = np.array(f["view"])
    for b in bones: m = V @ np.vstack([np.array(f["skin"][b]), [0, 0, 0, 1]]); fr += struct.pack("<12h", *(q12(x) for x in m[:3].ravel()))
foff = put(fr)
def band(p, tw, th, skin):
    """헤어밴드 자리: 머리 그림의 점마다 띠 가운데에서 떨어진 정도 1~3 (0 은 띠 아님), 점마다 2비트. 자리는 players3d.gd 의 headband 와 같은 식"""
    Z = np.zeros((th, tw), int); V = np.array(p["v"], float)
    for t in p["t"]:
        q = np.array([[u * tw - .5, (1 - y) * th - .5] for _, u, y in t]); w = V[[v for v, _, _ in t]]
        x0, y0 = np.maximum(np.floor(q.min(0)).astype(int), 0); x1, y1 = np.ceil(q.max(0)).astype(int); yy, xx = np.mgrid[y0:min(th, y1 + 1), x0:min(tw, x1 + 1)]
        a, b, c = q; e = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(e) < 1e-9: continue
        l1 = ((xx - a[0]) * (c[1] - a[1]) - (yy - a[1]) * (c[0] - a[0])) / e; l2 = ((b[0] - a[0]) * (yy - a[1]) - (b[1] - a[1]) * (xx - a[0])) / e; l0 = 1 - l1 - l2; m = (l0 > -.08) & (l1 > -.08) & (l2 > -.08)
        P = l0[m, None] * w[0] + l1[m, None] * w[1] + l2[m, None] * w[2] - [0, .022, 1.598]; d = abs(P[:, 2] - .042 + P[:, 1] * .16)
        Z[yy[m], xx[m]] = np.where((P ** 2).sum(1) < .135 ** 2, np.select([d < .007, d < .012, d < .018], [1, 2, 3], 0), 0)
    Z[skin] = 0; Z = Z.reshape(-1, 4); return (Z[:, 0] | Z[:, 1] << 2 | Z[:, 2] << 4 | Z[:, 3] << 6).astype(np.uint8).tobytes()
def palette(im, head=False):
    """16색으로 줄이고 색마다 무엇인지 적는다: 0 그대로, 1 유니폼, 2 머리, 3 피부 (밝기는 기준색 대비 배율 ×128)"""
    q = im.quantize(14 if head else 16, method=Image.Quantize.MEDIANCUT, kmeans=6, dither=Image.Dither.NONE); pal = (q.getpalette() or [])[:48]; pal += [0] * (48 - len(pal)); P = []
    for i in range(16):
        r, g, b = pal[i * 3:i * 3 + 3]; mx = max(r, g, b)
        if r > g * 1.9 and r > b * 1.7 and r > 90: P.append((1, min(255, r * 128 // 214), 0, 0))
        elif (b > r + 6 and r > g - 1 and b > g + 8 and mx < 135) or (head and b > r + 1 and r >= g - 1 and mx < 150 and mx > 45): P.append((2, min(255, b * 128 // 88), 0, 0))
        elif r > 170 and r > b + 8 and r > g + 5: P.append((3, r, g, b))
        else: P.append((0, r, g, b))
    if head: P[14:] = [(12, 128, 0, 0), (12, 94, 0, 0)]      # 헤어밴드 색 두 칸 (r3d.c)
    return np.asarray(q), P
moff = {}; stat = []; same = {}      # 같은 그림은 한 번만 담는다
for (h, s), m in models.items():
    nv = sum(len(p["v"]) for p in m); nt = sum(len(p["t"]) for p in m); vb = bytearray(); tb = bytearray(); parts = []; base = 0; tot = 0
    for p in m:
        tw, th = TEX[p["name"]][s] if isinstance(TEX[p["name"]], dict) else TEX[p["name"]]
        if s == "eye" and p["name"] == "tail": tw = th = 32
        im = Image.open(W / f"{'bob' if p['name'] in ('body', 'hand') else h}_{s}_{p['name']}.png").convert("RGB").resize((tw, th), Image.LANCZOS); ix, P = palette(im, p["name"] in ("head", "tail"))
        for v, n, w in zip(p["v"], p["n"], p["w"]):
            w = sorted(w, key=lambda a: -a[1])[:3]; t = sum(x for _, x in w) or 1; w = [(bi[b], int(round(x / t * 128))) for b, x in w] or [(0, 128)]; w[0] = (w[0][0], w[0][1] + 128 - sum(x for _, x in w)); w += [(0, 0)] * (3 - len(w))
            vb += struct.pack("<3h3bB", *(q12(x) for x in v), *(max(-127, min(127, int(round(x * 127)))) for x in n), 0) + bytes(b for b, _ in w) + bytes(x for _, x in w)
        for t in p["t"]:
            for v, u, y in t: tb += struct.pack("<H2h", v + base, int(round(u * tw * 16)), int(round((1 - y) * th * 16)))
        pix = (ix[:, 0::2] | (ix[:, 1::2] << 4)).astype(np.uint8).tobytes(); tot += len(pix)
        if p["name"] in ("head", "tail"): pix += band(p, tw, th, np.array([c[0] == 3 for c in P])[ix]) if p["name"] == "head" else bytes(tw * th // 4)
        same[pix] = same.get(pix) or put(pix); parts.append((len(p["t"]), tw, th, same[pix], P)); base += len(p["v"])
    vo = put(vb); to = put(tb); hd = struct.pack("<4I", nv, nt, vo, to) + struct.pack("<I", len(parts))
    for n, tw, th, o, P in parts: hd += struct.pack("<I2HI", n, tw, th, o) + b"".join(bytes(c) for c in P)
    moff[h, s] = put(hd); stat.append((h, s, nv, nt, tot // 1024))
# 팀 옷: 몸 그림은 머리 모양이 달라도 같으므로 무늬 일곱 × (전신·상반신) 만 더 둔다. 원래 모델의 어느 천·어느 자리인지 찾아 무늬 식(mkds3d.py)으로 다시 칠한다
def kits():
    from scipy.spatial import cKDTree
    from scipy.ndimage import distance_transform_edt
    K = json.load(open(ROOT / "art/kits.json")); src = (ROOT / "tools/mkds3d.py").read_text(); ns = {"np": np}; exec(src[src.index("band=lambda"):src.index("# 몸 색:")], ns)
    d = open(ROOT.parent / "assets/player3d/model_0.bin", "rb").read(); n = struct.unpack("<I", d[12:16])[0]; g = json.loads(d[20:20 + n]); B = d[28 + n:]
    def acc(i): a = g["accessors"][i]; k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]; return np.frombuffer(B, {5123: np.uint16, 5125: np.uint32, 5126: np.float32}[a["componentType"]], a["count"] * k, g["bufferViews"][a["bufferView"]].get("byteOffset", 0)).reshape(-1, k)
    def tex(key): m = next(m for m in g["materials"] if key in m["name"]); v = g["bufferViews"][g["images"][g["textures"][m["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]]["bufferView"]]; o = v["byteOffset"]; return np.asarray(Image.open(io.BytesIO(B[o:o + v["byteLength"]])).convert("RGB")).astype(int)
    T = {1: tex("CLOTH_01"), 0: tex("Body_00")}; P, U, L = [], [], []; rng = np.random.default_rng(1)
    for me in g["meshes"]:      # 원래 겉면에 점을 촘촘히 뿌린다
        for p in me["primitives"]:
            nm = g["materials"][p["material"]]["name"]
            if "CLOTH_01_Shell" not in nm and "Body_00_SKIN" not in nm: continue
            q = acc(p["attributes"]["POSITION"])[acc(p["indices"]).ravel()].reshape(-1, 3, 3).astype(float); u = acc(p["attributes"]["TEXCOORD_0"])[acc(p["indices"]).ravel()].reshape(-1, 3, 2).astype(float)
            ar = np.linalg.norm(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]), axis=1) / 2; ix = np.repeat(np.arange(len(q)), np.ceil(ar * 1.2e6).astype(int) + 1); w = rng.dirichlet((1, 1, 1), len(ix))
            P.append((q[ix] * w[..., None]).sum(1)); U.append((u[ix] * w[..., None]).sum(1)); L.append(np.full(len(ix), int("CLOTH" in nm)))
    P, U, L = np.concatenate(P), np.concatenate(U) % 1, np.concatenate(L); tree = cKDTree(P); row = []; zone = []; sys.path.insert(0, str(ROOT / "tools")); import ds_body
    for shot in ("full", "bust"):
        m = next(p for p in models["bob", shot] if p["name"] == "body"); S = 1024; pos = np.zeros((S, S, 3)); hit = np.zeros((S, S), bool); V = np.array(m["v"])
        for t in m["t"]:
            q = np.array([(u * S - .5, (1 - y) * S - .5) for _, u, y in t]); w = V[[v for v, _, _ in t]]; x0, y0 = np.floor(q.min(0)).astype(int); x1, y1 = np.ceil(q.max(0)).astype(int); yy, xx = np.mgrid[max(0, y0):min(S, y1 + 1), max(0, x0):min(S, x1 + 1)]; a, b, c = q; e = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if abs(e) < 1e-9: continue
            l1 = ((xx - a[0]) * (c[1] - a[1]) - (yy - a[1]) * (c[0] - a[0])) / e; l2 = ((b[0] - a[0]) * (yy - a[1]) - (b[1] - a[1]) * (xx - a[0])) / e; l0 = 1 - l1 - l2; k = (l0 > -.05) & (l1 > -.05) & (l2 > -.05); pos[yy[k], xx[k]] = l0[k, None] * w[0] + l1[k, None] * w[1] + l2[k, None] * w[2]; hit[yy[k], xx[k]] = True
        ix = distance_transform_edt(~hit, return_distances=False, return_indices=True); pos = pos[ix[0], ix[1]].reshape(-1, 3); pos = np.stack([pos[:, 0], pos[:, 2], -pos[:, 1]], 1); _, j = tree.query(pos, workers=-1); u, cl = U[j], L[j] == 1
        def look(t, k): h, w_ = t.shape[:2]; return t[(u[k, 1] * h).astype(int) % h, (u[k, 0] * w_).astype(int) % w_]
        C = np.zeros((S * S, 3), int); C[cl] = look(T[1], cl); C[~cl] = look(T[0], ~cl); dark = C.max(1) < 110; red = cl & (C[:, 0] - C[:, 1:].max(1) > 60); panel = cl & dark & (C[:, 2] > C[:, 0]); pant = ~cl & dark & (pos[:, 1] > .74) & (pos[:, 1] < 1.12) & (abs(pos[:, 0]) < .30)
        Z = np.zeros(S * S, int); skin = ~cl & (C.max(1) >= 110) & ~pant; arm = pos[:, 1] > 1.2; ds_body.zones(pos[:, 1], ds_body.LEGZ, 1, Z, skin & ~arm); ds_body.zones(abs(pos[:, 0]), ds_body.ARMZ, 9, Z, skin & arm)      # 장비 구역 1~12 (r3d.c r3_cut_load 가 천을 입힌다)
        tw, th = TEX["body"][shot]; Z = Z.reshape(S, S)[S // th // 2::S // th, S // tw // 2::S // tw]; zone.append((Z[:, 0::2] | Z[:, 1::2] << 4).astype(np.uint8).tobytes()); bx, by = S // tw, S // th; im = Image.open(W / f"bob_{shot}_body.png").convert("RGB").resize((tw, th), Image.LANCZOS); raw = np.asarray(im)
        for k in K:
            M = np.zeros(S * S, int); I = ns["motif"](k["pat"], u[:, 0], u[:, 1]); M[red] = I[red] + 1; M[panel] = 4; I = ns["shorts"](k["pat"], pos); M[pant] = I[pant] + 5; sh = red & (C[:, 0] < 195)
            blk = M.reshape(th, by, tw, bx).transpose(0, 2, 1, 3).reshape(th, tw, -1); cnt = np.stack([(blk == q).sum(2) for q in range(8)]); mt = cnt.argmax(0); dk = sh.reshape(th, by, tw, bx).mean((1, 3)) > .5; ids = [(1, 0), (1, 1)] + [(q, 0) for q in range(2, 8)]; ids = [i for i in ids if ((mt == i[0]) & (dk if i == (1, 1) else ~dk if i == (1, 0) else True)).any()]
            rest = mt == 0; r_ = Image.fromarray(raw[rest][None]); q_ = r_.quantize(16 - len(ids), method=Image.Quantize.MEDIANCUT, kmeans=6, dither=Image.Dither.NONE); pl = (q_.getpalette() or [])[:48]; pl += [0] * (48 - len(pl)); ix_ = np.zeros((th, tw), np.uint8); ix_[rest] = np.asarray(q_)[0] + len(ids); PL = []
            for n_, (q, d_) in enumerate(ids): ix_[(mt == q) & ((dk == bool(d_)) if q == 1 else True)] = n_; PL.append((3 + q, 108 if d_ else 128, 0, 0))
            for n_ in range(16 - len(ids)): r0, g0, b0 = pl[n_ * 3:n_ * 3 + 3]; PL.append((3 if r0 > 170 and r0 > b0 + 8 and r0 > g0 + 5 else 0, r0, g0, b0))
            row.append((k["pat"], shot, put((ix_[:, 0::2] | (ix_[:, 1::2] << 4)).astype(np.uint8).tobytes()), PL))
    row = [r for p in range(len(K)) for r in (row[p], row[len(K) + p])]; print("팀 옷", len(row), "장"); return put(b"".join(zone)), put(b"".join(struct.pack("<I", o) + b"".join(bytes(c) for c in PL) for _, _, o, PL in row))
zone_at, kit_at = kits()
struct.pack_into("<2I", out, 16, kit_at, zone_at)
struct.pack_into("<4I", out, 0, 0x44335443, len(frames), len(bones), foff)
for i, h in enumerate(HAIRS):
    for k, s in enumerate(SHOTS): struct.pack_into("<I", out, 24 + (i * 3 + k) * 4, moff[h, s])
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
