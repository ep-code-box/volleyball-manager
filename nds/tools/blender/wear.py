"""새 유니폼 상의: 몸 표면을 따라가는 천을 새로 만들어 옛 원피스 조각과 바꾼다.

python3 tools/blender/wear.py 원본_v02.glb 얼굴까지_끝난_모델.glb 출력.glb [--team d8392f] [--number 4]

VRoid 원피스를 잘라 쓰던 옷은 목 앞·소매 끝·밑단이 너덜거렸다 (2026-12-22 사용자 "옷도 이상한거 정리").
  1. 몸통 삼각형(원본 v02 의 이음)을 잘게 나누고, 높이마다 몸을 감싸는 볼록한 둘레로 옮긴다 → 가슴 밑이 파이지 않는 천
  2. 목선·진동·밑단을 식으로 정한 곡선을 따라 삼각형째 정확히 자른다 → 톱니가 생기지 않는다
  3. 옆판·흰 선·등번호는 몸 둘레를 편 옷감 그림 한 장(앞판·뒤판)에 그린다. 뼈 비중은 몸에서 그대로 잇는다
치수는 키 1.70m, T 자세, +Z 가 앞.
"""
import argparse, io, json, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont
CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}; NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
ap = argparse.ArgumentParser(); ap.add_argument("base"); ap.add_argument("src"); ap.add_argument("dst"); ap.add_argument("--team", default="d8392f"); ap.add_argument("--number", default="", help="비우면 번호 없음: PC 판은 선수마다 진짜 등번호를 셰이더로 그린다 (scripts/players3d.gd NUM_*)"); a = ap.parse_args()
hexc = lambda s: tuple(int(s[i:i + 2], 16) for i in (0, 2, 4)); TEAM, DARK, WHITE = hexc(a.team), hexc("20223a"), hexc("f6f5f2")
HEM = 1.0                                                                           # 밑단 높이: 골반


def load(f):
    b = open(f, "rb").read(); n = struct.unpack("<I", b[12:16])[0]; return json.loads(b[20:20 + n]), bytearray(b[20 + n + 8:])


J, B = load(a.src); J0, B0 = load(a.base)


def view(i, J=J, B=B):
    c = J["accessors"][i]; v = J["bufferViews"][c["bufferView"]]; t = np.dtype(CT[c["componentType"]]); k = NC[c["type"]]
    return np.ndarray((c["count"], k), t, buffer=B, strides=(v.get("byteStride", 0) or t.itemsize * k, t.itemsize), offset=v.get("byteOffset", 0) + c.get("byteOffset", 0))


def prim(name, J=J): return next((m, p) for m in J["meshes"] for p in m["primitives"] if name in J["materials"][p["material"]]["name"])


def add(arr, kind, comp, target):
    while len(B) % 4: B.append(0)
    raw = np.ascontiguousarray(arr).tobytes(); J["bufferViews"].append({"buffer": 0, "byteOffset": len(B), "byteLength": len(raw), "target": target}); B.extend(raw)
    d = {"bufferView": len(J["bufferViews"]) - 1, "byteOffset": 0, "componentType": comp, "count": len(arr), "type": kind}
    if kind == "VEC3": d["min"], d["max"] = arr.min(0).tolist(), arr.max(0).tolist()
    J["accessors"].append(d); return len(J["accessors"]) - 1


smooth = lambda e0, e1, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - e0) / (e1 - e0), 0, 1))

# ── 1. 몸통 조각
_, body = prim("Body_00_SKIN"); A = body["attributes"]; P0 = view(A["POSITION"]).astype(float); JN, WT = view(A["JOINTS_0"]).astype(int), view(A["WEIGHTS_0"]).astype(float)
T = view(prim("Body_00_SKIN", J0)[1]["indices"], J0, B0).reshape(-1, 3).astype(int)
q = P0[T]; T = T[((q[..., 1] > .93) & (q[..., 1] < 1.50) & (np.abs(q[..., 0]) < .23)).all(1)]
key, back = np.unique(np.round(P0[T.ravel()], 5), axis=0, return_inverse=True); first = np.zeros(len(key), int); first[back.ravel()] = T.ravel(); T = back.reshape(-1, 3); T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]
NJ = JN.max() + 1; W = np.zeros((len(key), NJ)); np.add.at(W, (np.arange(len(key))[:, None], JN[first]), WT[first]); W /= W.sum(1, keepdims=True); V = P0[first]


def divide(V, W, T):
    e = np.sort(np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1); u, k = np.unique(e, axis=0, return_inverse=True); k = k.ravel() + len(V); n = len(T); x, y, z = k[:n], k[n:2 * n], k[2 * n:]
    return np.r_[V, V[u].mean(1)], np.r_[W, W[u].mean(1)], np.concatenate([np.stack([T[:, 0], x, z], 1), np.stack([x, T[:, 1], y], 1), np.stack([z, y, T[:, 2]], 1), np.stack([x, y, z], 1)])


def normals(V, T):
    f = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]); n = np.zeros_like(V)
    for k in range(3): np.add.at(n, T[:, k], f)
    return n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-12)


def relax(X, T, n, k=.5, w=None):
    e = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]); e = np.r_[e, e[:, ::-1]]; c = np.bincount(e[:, 0], minlength=len(X))[:, None]
    for _ in range(n):
        s = np.zeros_like(X); np.add.at(s, e[:, 0], X[e[:, 1]]); X = X + (s / np.maximum(c, 1) - X) * k * (1 if w is None else w[:, None])
    return X


for _ in range(1): V, W, T = divide(V, W, T)
W = relax(W, T, 10)                                                                 # 나눈 자리의 뼈 비중이 각지지 않게

# ── 2. 몸통 둘레: 높이마다 볼록하게 감싼 반지름 (가로 각도 × 높이)
_, old = prim("Onepiece_00_CLOTH_01"); OV = view(old["attributes"]["POSITION"]).astype(float)[np.unique(view(old["indices"]))]
SK = P0[np.unique(view(body["indices"]))]
pts = np.r_[OV[(OV[:, 1] > 1.07) & (OV[:, 1] < 1.40) & (np.abs(OV[:, 0]) < .135)], SK[(SK[:, 1] > .94) & (SK[:, 1] < 1.09) & (np.abs(SK[:, 0]) < .2)] * [1.035, 1, 1.05]]
YS = np.linspace(.96, 1.40, 45); TH = np.linspace(0, 2 * np.pi, 73)[:-1]; D = np.stack([np.sin(TH), np.cos(TH)], 1)      # 각도 0 = 앞
ZC = np.interp(YS, [.96, 1.05, 1.15, 1.25, 1.35, 1.40], [-.012, .0, .018, .02, .008, -.005]); R = np.zeros((len(YS), len(TH)))
for i, y in enumerate(YS):
    s = pts[np.abs(pts[:, 1] - y) < .016]; s = np.r_[s, s * [-1, 1, 1]]; c = s[:, [0, 2]] - [0, ZC[i]]; h = (c @ D.T).max(0)      # 받침 함수 → 볼록 껍질
    dd = np.stack([np.cos(TH[:, None] - TH[None])], 0)[0]; R[i] = np.where(dd > .05, h[None] / np.maximum(dd, .05), 9).min(1)
hang = R.copy()                                                                      # 천은 가슴 끝에서 골반으로 곧게 떨어지려 한다: 위아래로 볼록한 겉선과 섞는다
for j in range(len(TH)):
    r = R[:, j]; hang[:, j] = [max([r[i]] + [r[a_] + (r[b_] - r[a_]) * (i - a_) / (b_ - a_) for a_ in range(0, i, 3) for b_ in range(i + 1, len(r), 3)]) for i in range(len(r))]
R = R + (hang - R) * (.42 * (1 - smooth(1.30, 1.36, YS)) * smooth(.97, 1.02, YS))[:, None]
g = np.exp(-.5 * ((YS[:, None] - YS[None]) / .018) ** 2); R = (g / g.sum(1, keepdims=True)) @ R; R = (np.roll(R, 1, 1) + 2 * R + np.roll(R, -1, 1)) / 4 + .003


def ring(y, th):
    fy = np.clip((y - YS[0]) / (YS[1] - YS[0]), 0, len(YS) - 1.001); i = fy.astype(int); u = fy - i; ft = (th % (2 * np.pi)) / (TH[1] - TH[0]); j = ft.astype(int) % len(TH); v = ft - np.floor(ft); k = (j + 1) % len(TH)
    return (R[i, j] * (1 - v) + R[i, k] * v) * (1 - u) + (R[i + 1, j] * (1 - v) + R[i + 1, k] * v) * u


S = relax(V, T, 7); S = S + relax(normals(S, T), T, 4) * .0115                                    # 어깨·목 둘레: 몸을 매끈하게 하고 7.5mm 띄운다
zc = np.interp(V[:, 1], YS, ZC); th = np.arctan2(V[:, 0], V[:, 2] - zc); r = ring(V[:, 1], th); C = np.stack([np.sin(th) * r, V[:, 1], zc + np.cos(th) * r], 1)
w = (1 - smooth(1.315, 1.395, V[:, 1])) * (1 - smooth(.118, .150, np.abs(V[:, 0])) * smooth(1.27, 1.33, V[:, 1])); X = S + (C - S) * w[:, None]
X = relax(X, T, 4); N = relax(normals(X, T), T, 12); N /= np.linalg.norm(N, axis=1, keepdims=True)

# ── 3. 재단선 (식 > 0 이 남는 쪽)
def fneck(p):                                                                        # V 넥: 앞은 한 점으로 모이고 뒤는 목 뒤를 따라 둥글다
    x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]; front = smooth(-.035, .012, z); vee = 1.391 + 1.18 * np.sqrt(x ** 2 + .006 ** 2) - .007; rear = 1.455 - .10 * x + 1.2 * np.clip(x - .055, 0, None)
    return (vee * front + rear * (1 - front)) - y


def farm(p):                                                                         # 진동: 살짝 기운 평면. 어깨 끝에서 겨드랑이까지 민소매. 겨드랑이 밑(1.322)은 자르지 않는다
    x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]; a_, b_, k = .130 - .31 * (y - 1.335) - x, 1.318 - y, .010; m = np.maximum(a_, b_); return m + k * np.log(np.exp((a_ - m) / k) + np.exp((b_ - m) / k)) - k * .5


SY = np.linspace(.94, 1.42, 97); _k = np.exp(-.5 * ((SY[:, None] - SY[None]) / .022) ** 2); _k /= _k.sum(1, keepdims=True)      # 꺾이는 곳이 둥글게
SH, SM = _k @ np.interp(SY, [.98, 1.10, 1.25, 1.31, 1.335, 1.36], [.040, .030, .027, .026, .012, -.03]), _k @ np.interp(SY, [1.0, 1.1, 1.2, 1.32], [-.012, .006, .016, -.004])


def fside(p):                                                                        # 옆판: 겨드랑이에서 밑단까지. 뒤로 살짝 기운 곧은 띠
    y = p[:, 1]; return np.where(np.abs(p[:, 0]) > .03, np.interp(y, SY, SH) - np.abs(p[:, 2] - np.interp(y, SY, SM)), -.1)


def cut(M, f):
    """삼각형 묶음 M=(꼭짓점 칸들, 삼각형)을 f=0 에서 갈라 (f>0 쪽, f<0 쪽)"""
    F, T = M; v = f(F[:, :3]); v = np.where(np.abs(v) < 1e-7, 1e-7, v); sg = v[T] > 0; n = sg.sum(1); pos, neg = [T[n == 3]], [T[n == 0]]; new, at = [], len(F)
    for cnt, one, two in ((1, pos, neg), (2, neg, pos)):
        t = T[n == cnt]
        if not len(t): continue
        k = (sg[n == cnt] if cnt == 1 else ~sg[n == cnt]).argmax(1); i = np.arange(len(t)); a_, b_, c_ = t[i, k], t[i, (k + 1) % 3], t[i, (k + 2) % 3]
        mid = lambda p, q: F[p] + (F[q] - F[p]) * (v[p] / (v[p] - v[q]))[:, None]
        new += [mid(a_, b_), mid(a_, c_)]; ab, ac = at + i, at + len(t) + i; at += 2 * len(t)
        one.append(np.stack([a_, ab, ac], 1)); two += [np.stack([ab, b_, c_], 1), np.stack([ab, c_, ac], 1)]
    F = np.concatenate([F] + new); return (F, np.concatenate(pos)), (F, np.concatenate(neg))


M = (np.c_[X, N, W], T); keep = lambda f: cut(M, f)[0]
for f in (lambda p: p[:, 1] - HEM, fneck, farm): M = keep(f)
parts = []                                                                           # (색 칸, 조각)
rest, band = cut(M, lambda p: fneck(p) - .0125); parts.append(("dark", band)); rest, band = cut(rest, lambda p: farm(p) - .0065); parts.append(("dark", band))
parts.append(("cloth", rest))
FN, BN = (1.262, .080), (1.235, .135)                                               # 번호: 가운데 높이, 글자 높이

# ── 4. 옷감 그림과 붙이기: 왼쪽 반은 앞판, 오른쪽 반은 뒤판 (가로 = 몸 둘레 각도, 세로 = 높이). 옆판·흰 선·번호는 여기에 그린다
#      (삼각형 경계로 나누면 렌더할 때 면을 부드럽게 나누면서 경계가 계단처럼 흔들린다)
ZW, ZH, SPAN, Y0, Y1 = 1024, 1536, np.radians(105), .985, 1.42; ss = 2; SHADE = .85; font = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 500)
b = font.getbbox(a.number or "0"); digit = Image.new("L", (b[2] - b[0] + 8, b[3] - b[1] + 8)); ImageDraw.Draw(digit).text((4 - b[0], 4 - b[1]), a.number, font=font, fill=255); digit = np.asarray(digit) / 255.


def panel(rear):
    u, v = np.meshgrid((np.arange(ZW * ss) + .5) / (ZW * ss), (np.arange(ZH * ss) + .5) / (ZH * ss)); t_ = ((u - .5) * 2 * SPAN + (np.pi if rear else 0)).ravel(); y = (Y1 - v * (Y1 - Y0)).ravel(); r = ring(y, t_); p = np.stack([np.sin(t_) * r, y, np.interp(y, YS, ZC) + np.cos(t_) * r], 1)
    c = np.tile(np.array(TEAM, float), (len(p), 1)); fs = fside(p)
    # 그늘: 옆판 앞뒤로 좁은 띠와, 가슴 아래에서 허리로 갈수록 넓어지는 완만한 곡선 하나. 매끈한 식이라 경계가 깨끗하다
    x = np.abs(p[:, 0]); edge = np.interp(y, SY, _k @ np.interp(SY, [.985, 1.06, 1.14, 1.20, 1.245, 1.29, 1.33, 1.42], [.118, .096, .073, .064, .072, .098, .110, .2] if not rear else [.118, .098, .080, .076, .084, .098, .110, .2]))
    c[x > edge] = np.array(TEAM, float) * SHADE; c[(fs > -.0065) & (np.abs(p[:, 0]) > .03)] = WHITE; c[fs > 0] = DARK
    if not a.number: return Image.fromarray(c.reshape(ZH * ss, ZW * ss, 3).astype(np.uint8)).resize((ZW, ZH), Image.BOX)
    cy, h = BN if rear else FN; k = digit.shape[0] / h; ix = (p[:, 0] * (-1 if rear else 1) * k + digit.shape[1] / 2).astype(int); iy = ((cy - y) * k + digit.shape[0] / 2).astype(int); ok = (ix >= 0) & (iy >= 0) & (ix < digit.shape[1]) & (iy < digit.shape[0]) & (np.abs(p[:, 0]) < h * .6)
    al = np.where(ok, digit[np.clip(iy, 0, digit.shape[0] - 1), np.clip(ix, 0, digit.shape[1] - 1)], 0)[:, None]; c = c * (1 - al) + np.array(WHITE) * al
    return Image.fromarray(c.reshape(ZH * ss, ZW * ss, 3).astype(np.uint8)).resize((ZW, ZH), Image.BOX)


pic = Image.new("RGB", (ZW * 2, ZH + 64), DARK); pic.paste(panel(False), (0, 0)); pic.paste(panel(True), (ZW, 0)); FV, UV, TR, at = [], [], [], 0


def put(f, t, uv):
    global at
    FV.append(f); UV.append(uv); TR.append(t + at); at += len(f)


for nm, (F, t) in parts:
    if nm == "dark": u, k = np.unique(t, return_inverse=True); put(F[u], k.reshape(-1, 3), np.tile([.5, (ZH + 40) / (ZH + 64)], (len(u), 1))); continue
    ang = np.arctan2(F[:, 0], F[:, 2] - np.interp(F[:, 1], YS, ZC)); c_ = F[t].mean(1); mid = np.abs(np.arctan2(c_[:, 0], c_[:, 2] - np.interp(c_[:, 1], YS, ZC))) < np.pi / 2
    for rear, tt in ((0, t[mid]), (1, t[~mid])):
        u, k = np.unique(tt, return_inverse=True); g = ang[u] - (np.pi if rear else 0); g = (g + np.pi) % (2 * np.pi) - np.pi; g = np.clip(g / (2 * SPAN), -.498, .498) + .5
        put(F[u], k.reshape(-1, 3), np.stack([(g + rear) / 2, np.clip((Y1 - F[u, 1]) / (Y1 - Y0), .002, .998) * ZH / (ZH + 64)], 1))
F, UV, TR = np.concatenate(FV), np.concatenate(UV), np.concatenate(TR); p_, n_, w_ = F[:, :3], F[:, 3:6], F[:, 6:]
ar = np.linalg.norm(np.cross(p_[TR[:, 1]] - p_[TR[:, 0]], p_[TR[:, 2]] - p_[TR[:, 0]]), axis=1); TR = TR[ar > 1e-10]
n_ = n_ / np.linalg.norm(n_, axis=1, keepdims=True); jj = np.argsort(-w_, 1)[:, :4]; ww = np.take_along_axis(w_, jj, 1) - np.sort(w_, 1)[:, -5:-4];      # 다섯째 비중을 빼서, 뼈 네 개로 줄여도 이웃한 점끼리 튀지 않게
ww = np.maximum(ww, 0) + 1e-6; ww /= ww.sum(1, keepdims=True)
for m in J["meshes"]:
    for p in m["primitives"]:
        if "Onepiece_00_CLOTH_02" in J["materials"][p["material"]]["name"]: J["accessors"][p["indices"]]["count"] = 0
old["attributes"] = {"POSITION": add(p_.astype(np.float32), "VEC3", 5126, 34962), "NORMAL": add(n_.astype(np.float32), "VEC3", 5126, 34962), "TEXCOORD_0": add(UV.astype(np.float32), "VEC2", 5126, 34962),
                     "JOINTS_0": add(jj.astype(np.uint16), "VEC4", 5123, 34962), "WEIGHTS_0": add(ww.astype(np.float32), "VEC4", 5126, 34962)}
old.pop("targets", None); old["indices"] = add(TR.reshape(-1, 1).astype(np.uint32), "SCALAR", 5125, 34963); mt = J["materials"][old["material"]]; mt["name"] = "N00_010_01_Onepiece_00_CLOTH_01_Shell"; mt["alphaMode"] = "MASK"; mt["doubleSided"] = True; mt.pop("normalTexture", None)
img = J["images"][J["textures"][mt["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]]; f = io.BytesIO(); pic.save(f, "PNG")
while len(B) % 4: B.append(0)
J["bufferViews"].append({"buffer": 0, "byteOffset": len(B), "byteLength": f.tell()}); B.extend(f.getvalue()); img["bufferView"] = len(J["bufferViews"]) - 1; img["mimeType"] = "image/png"
B += b"\0" * (-len(B) % 4); J["buffers"][0]["byteLength"] = len(B); js = json.dumps(J, separators=(",", ":"), ensure_ascii=False).encode(); js += b" " * (-len(js) % 4)
open(a.dst, "wb").write(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(B)) + struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(B), 0x004E4942) + bytes(B)); print("상의", len(p_), "점", len(TR), "면")
