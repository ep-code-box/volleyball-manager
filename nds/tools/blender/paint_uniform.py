"""VRoid 에서 내보낸 VRM0(glb) 에 원화 유니폼을 칠한다.

python3 tools/blender/paint_uniform.py 입력.glb 출력.glb [--team d8392f] [--number 4]

텍스처의 각 픽셀이 몸의 어느 3D 위치인지 계산해서 그 위치로 색을 정한다(손으로 UV 에 맞출 필요가 없다).
모델은 180도 돌려 +Z 를 보게 한다(동작 glb 와 같은 방향). 치수는 player_v02 (키 1.70m, T 자세) 기준.
"""
import argparse, io, json, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

CT = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
ap = argparse.ArgumentParser()
ap.add_argument("src"); ap.add_argument("dst")
ap.add_argument("--team", default="d8392f"); ap.add_argument("--number", default="4")
a = ap.parse_args()
hexc = lambda s: np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], float)
TEAM, DARK, SHORTS, WHITE, BLACK = hexc(a.team), hexc("20223a"), hexc("23232b"), hexc("f6f5f2"), hexc("1d1d26")

b = open(a.src, "rb").read()
n = struct.unpack("<I", b[12:16])[0]
J, B = json.loads(b[20:20 + n]), bytearray(b[20 + n + 8:])


def view(i):
    """accessor 를 버퍼에 바로 쓰는 배열로"""
    c = J["accessors"][i]; v = J["bufferViews"][c["bufferView"]]
    t = np.dtype(CT[c["componentType"]]); k = NC[c["type"]]
    st = v.get("byteStride", 0) or t.itemsize * k
    return np.ndarray((c["count"], k), t, buffer=B, strides=(st, t.itemsize),
                      offset=v.get("byteOffset", 0) + c.get("byteOffset", 0))


# ── 180도 돌리기 (노드에 회전이 없으므로 x, z 부호만 바꾼다)
vec = set()
for m in J["meshes"]:
    for p in m["primitives"]:
        vec |= {p["attributes"]["POSITION"], p["attributes"]["NORMAL"]}
        for t in p.get("targets", []):
            vec |= {t[k] for k in ("POSITION", "NORMAL") if k in t}
for i in vec:
    v = view(i); v[:, 0] *= -1; v[:, 2] *= -1
    if "min" in J["accessors"][i]:
        J["accessors"][i]["min"], J["accessors"][i]["max"] = v.min(0).tolist(), v.max(0).tolist()
for nd in J["nodes"]:
    assert np.allclose(nd.get("rotation", [0, 0, 0, 1]), [0, 0, 0, 1], atol=1e-3)
    if "translation" in nd:
        x, y, z = nd["translation"]; nd["translation"] = [-x, y, -z]
done = set()
for s in J["skins"]:
    if s["inverseBindMatrices"] not in done:
        done.add(s["inverseBindMatrices"]); v = view(s["inverseBindMatrices"]); v[:, 12] *= -1; v[:, 14] *= -1


def prim(name):
    for m in J["meshes"]:
        for p in m["primitives"]:
            if name in J["materials"][p["material"]]["name"]:
                A = p["attributes"]
                return view(A["POSITION"]), view(A["TEXCOORD_0"]), view(p["indices"]).reshape(-1, 3).astype(int), view(A["NORMAL"]), p["material"]


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t)


HEM, LEG = 1.03, 0.905  # 저지 밑단, 반바지 밑단 높이
ARMY = 1.324  # 겨드랑이 높이. 이 아래 옆구리는 자르지 않는다
HS, NECK = np.array([0.85, 0.755, 0.875]), 0.038  # 머리 배율(폭·높이·앞뒤), 목 늘임
SHOULDER = 0.022  # 어깨를 올리는 높이
AL = 0.08  # 팔 늘임
ARM, LONG, BANG = 0.112, 2.25, 1.64  # 민소매 끝 |x|, 포니테일 늘임, 앞머리를 올릴 기준 높이


def drop(name, fn):
    """fn(삼각형 꼭짓점 위치 Nx3x3) 이 참인 삼각형을 없앤다.
    투명하게만 하면 외곽선(Freestyle)이 안 보이는 조각의 선까지 그린다."""
    for m in J["meshes"]:
        for p in m["primitives"]:
            if name in J["materials"][p["material"]]["name"]:
                P = view(p["attributes"]["POSITION"]); I = view(p["indices"]); T = I.reshape(-1, 3).astype(int)
                K = T[~fn(P[T])]; I[:K.size, 0] = K.ravel(); J["accessors"][p["indices"]]["count"] = int(K.size)
                print("지움", name, len(T) - len(K), "/", len(T))


def floor(name, y0):
    """y0 아래 점을 y0 로 올려 밑단을 반듯하게 자른다"""
    P, U, T, N, _ = prim(name); i = np.unique(T); q = P[i]; q[:, 1] = np.maximum(q[:, 1], y0); P[i] = q


# ── 무릎 보호대는 살짝 부풀려 두께를 준다
P, U, T, N, _ = prim("Body_00_SKIN")
KNEE, KH = 0.568, 0.085
leg = (np.abs(P[:, 0]) < 0.2)
w = leg * (1 - smooth(KH - 0.012, KH + 0.004, np.abs(P[:, 1] - KNEE)))
P += (N * (w * 0.007)[:, None]).astype(np.float32)


# ── 허벅지·엉덩이를 원화만큼 굵게 (맨살·반바지·저지가 같은 식을 쓰므로 서로 어긋나지 않는다)
def thicken(q):
    y = q[:, 1]; w = np.interp(y, [0.61, 0.70, 0.80, 0.90, 1.0, 1.09], [0, 0.6, 1, 1, 0.6, 0])
    c = 0.074 * np.sign(q[:, 0]); d = q[:, 0] - c; out = d * np.sign(q[:, 0]) > 0
    inner = np.interp(y, [0.80, 0.88], [0.12, 0])
    q[:, 0] = c + d * (1 + w * np.where(out, 0.2, inner))
    q[:, 2] *= 1 + w * np.where(q[:, 2] > 0, np.interp(y, [0.85, 0.95], [0.2, 0.02]), 0.2)
    # 무릎 아래와 허벅지 아래쪽은 원화가 더 가늘다
    k = np.interp(y, [0.10, 0.17, 0.35, 0.55, 0.70, 0.86], [1, 0.85, 0.89, 0.89, 0.92, 1]); zc = np.interp(y, [0.1, 0.35, 0.568, 0.9], [-0.037, -0.03, -0.01, 0.0])
    c = 0.074 * np.sign(q[:, 0]); q[:, 0] = c + (q[:, 0] - c) * k; q[:, 2] = zc + (q[:, 2] - zc) * k
    return q


# ── 반바지는 허벅지에 붙게 줄인다 (원화는 짧고 붙는 배구 반바지)
P, U, T, N, _ = prim("Bottoms_01_CLOTH")
i = np.unique(T); q = P[i].astype(float); w = 1 - smooth(0.88, 1.0, q[:, 1])
q[:, 2] *= 1 - w * (1 - np.where(q[:, 2] > 0, 0.88, 0.79)); q[:, 0] *= 1 - w * 0.05
P[i] = q.astype(np.float32)


def attr(name, sem):
    for m in J["meshes"]:
        for p in m["primitives"]:
            if name in J["materials"][p["material"]]["name"]: return view(p["attributes"][sem])


# 반바지 아랫자락은 바로 밑 허벅지와 똑같이 움직이게 (안 그러면 다리를 들 때 치마처럼 벌어진다)
SP, _, ST, _, _ = prim("Body_00_SKIN"); si = np.unique(ST); si = si[(SP[si, 1] > 0.7) & (SP[si, 1] < 1.1) & (np.abs(SP[si, 0]) < 0.25)]
for k in i[P[i, 1] < 0.95]:
    d = SP[si] - P[k]; d = (d ** 2).sum(1) + (SP[si, 0] * P[k, 0] < 0) * 1.0; n = si[d.argmin()]
    for sem in ("JOINTS_0", "WEIGHTS_0"): v = attr("Body_00_SKIN", sem); v[k] = v[n]
# 허벅지 둘레에 5mm 만 띄워 붙인다 (다리 축 둘레로 같은 각도의 살 반지름에 맞춘다)
SQ = SP[si].astype(float)
for k in i[P[i, 1] < 0.99]:
    q = P[k].astype(float); sg = 1 if q[0] >= 0 else -1; c = np.array([0.074 * sg, 0.0]); d = q[[0, 2]] - c; R = np.hypot(*d)
    near = SQ[(np.abs(SQ[:, 1] - q[1]) < 0.03) & (SQ[:, 0] * sg > 0)]; e = near[:, [0, 2]] - c; er = np.hypot(e[:, 0], e[:, 1])
    g = np.exp(-((1 - (e @ d) / (er * R)) / 0.03)) + 1e-9
    t = min(1, ((er * g).sum() / g.sum() + 0.005) / R); w = 1 - smooth(0.91, 0.99, q[1])
    P[k, [0, 2]] = c + d * (1 - w * (1 - t))
k = i[P[i, 1] > HEM]; P[k] *= np.array([0.95, 1, 0.95], np.float32)  # 저지 안으로 넣기
P = prim("Body_00_SKIN")[0]; k = np.abs(P[:, 0]) < 0.25; P[k] = thicken(P[k].astype(float)).astype(np.float32)

# ── 어깨: 캡 소매를 잘라 민소매로
# (자른 선은 텍스처 투명도로 반듯하게 내고, 완전히 안 보이는 삼각형만 지운다)
drop("Onepiece_00_CLOTH_01", lambda q: ((np.abs(q[..., 0]) > ARM + 0.002) & (q[..., 1] > ARMY)).all(1))


# ── 머리: 옆얼굴을 가리는 긴 옆머리는 빼고, 앞머리는 이마 쪽으로 올리고, 포니테일은 길고 물결지게
def strands():
    P, U, T, N, _ = prim("Hair_00_HAIR")
    key = np.unique(np.round(P, 5), axis=0, return_inverse=True)[1].ravel(); par = list(range(key.max() + 1))

    def find(x):
        while par[x] != x: par[x] = par[par[x]]; x = par[x]
        return x
    for t in key[T]:
        for v in t[1:]: par[find(v)] = find(t[0])
    root = np.array([find(t[0]) for t in key[T]])
    return P, T, [np.unique(T[root == c]) for c in np.unique(root)]


def tail(q, ph=0.0):
    """묶은 곳(y 1.62) 아래를 늘이고 S 자로 물결지게. 흔들림 뼈도 같은 식으로 옮긴다"""
    s = np.clip(1.62 - q[:, 1], 0, None) * LONG; u = s / 0.6; q = q.copy()
    q[:, 0] *= 1 + 0.25 * np.sin(np.clip(u, 0, 1) * np.pi)
    q[:, 2] -= 0.05 * u * np.sin(2 * np.pi * (s / 0.52 + ph)) + 0.07 * u ** 3
    q[:, 1] = np.where(q[:, 1] < 1.62, 1.62 - s, q[:, 1])
    return q


FP, _, FT, _, _ = prim("Face_00_SKIN"); fi = FP[np.unique(FT)]; fi = fi[fi[:, 1] > 1.5].astype(float)


def sweep(q):
    """앞머리를 이마 선까지 걷어 올리고 이마에 붙인다 (원화는 이마·귀가 드러나게 빗어 넘긴 머리)"""
    line = np.interp(np.abs(q[:, 0]), [0, 0.03, 0.06, 0.08], [BANG, BANG - 0.003, BANG - 0.022, BANG - 0.05])
    w = 1 - smooth(0.0, 0.05, q[:, 1] - line); o = q.copy()
    o[:, 1] = np.where(q[:, 1] < line, line - (line - q[:, 1]) * 0.12, q[:, 1])
    near = fi[((o[:, None] - fi[None]) ** 2).sum(2).argmin(1)]
    d = o - near; o[:, [0, 2]] -= (d * (w * 0.75)[:, None])[:, [0, 2]]
    return o


def arm(q):
    """팔을 원화 비율로 늘인다 (어깨~손목 0.25H → 0.29H). 손은 조금만 키우고 굵기도 함께 올린다"""
    q = q.copy(); x = np.abs(q[:, 0]); sg = np.sign(q[:, 0]); w = smooth(0.115, 0.2, x); h = np.clip(x - 0.522, 0, None)
    q[:, 0] = sg * (x + (np.clip(x, 0.115, 0.522) - 0.115) * AL + h * 0.02)
    q[:, 1] = (1.387 + SHOULDER) + (q[:, 1] - (1.387 + SHOULDER)) * (1 + 0.12 * w); q[:, 2] = -0.025 + (q[:, 2] + 0.025) * (1 + 0.12 * w)
    return q


def shrug(q):
    q = q.copy(); q[:, 1] += SHOULDER * smooth(0.03, 0.11, np.abs(q[:, 0])) * smooth(1.2, 1.34, q[:, 1]); return q


for nm in ("Body_00_SKIN", "Onepiece_00_CLOTH_01"):
    V = prim(nm)[0]; k = np.unique(prim(nm)[2]); V[k] = shrug(V[k].astype(float)).astype(np.float32)
P = prim("Body_00_SKIN")[0]; k = (np.abs(P[:, 0]) > 0.115) & (P[:, 1] > 1.25); P[k] = arm(P[k].astype(float)).astype(np.float32)

ELBOW = arm(np.array([[0.315, 1.385, -0.025]]))[0, 0]
P, U, T, N, _ = prim("Body_00_SKIN"); w = (P[:, 1] > 1.25) * (1 - smooth(0.046, 0.054, np.abs(np.abs(P[:, 0]) - ELBOW))); P += (N * (w * 0.006)[:, None]).astype(np.float32)

BANGS = []      # VRoid 앞머리 가닥. 치수를 재는 데만 쓰고 bangs() 가 새 앞머리로 바꾼다
P, T, comps = strands(); cut = np.zeros(len(P), bool); ph = 0
for i in comps:
    q = P[i].astype(float); lo, zmax = q[:, 1].min(), q[:, 2].max()
    if zmax < -0.06 and lo < 1.4:
        v = (q[:, 1].max() - q[:, 1]) / np.ptp(q[:, 1]); b = np.linspace(0, 1, 16)        # 가닥마다 끝을 뾰족하게
        mid = np.stack([np.interp(v, b, [q[np.argsort(np.abs(v - e))[:10], k].mean() for e in b]) for k in (0, 2)], 1)
        t = 1 + 0.9 * smooth(0.1, 0.6, v); t *= 1 - 0.95 * smooth(0.7, 1.0, v)
        q[:, [0, 2]] = mid + (q[:, [0, 2]] - mid) * t[:, None]
        P[i] = tail(q, ph * 0.07); ph += 1
    elif zmax > 0.005 and lo < 1.53:
        cut[i] = True
    elif zmax > 0.02 and lo < 1.6:
        P[i] = sweep(q); BANGS.append(i)
for m in J["meshes"]:
    for p in m["primitives"]:
        if "Hair_00_HAIR" in J["materials"][p["material"]]["name"]:
            I = view(p["indices"]); K = T[~cut[T].any(1)]; I[:K.size, 0] = K.ravel(); J["accessors"][p["indices"]]["count"] = int(K.size)
            print("옆머리 지움", len(T) - len(K))


def head(q, w=None):
    """머리를 원화 비율로 줄이고 목을 조금 늘인다. 목에서는 서서히 섞는다"""
    c = np.array([0, 1.475, -0.03]); w = (smooth(1.425, 1.49, q[:, 1]) if w is None else np.ones(len(q)))[:, None]
    o = c + (q - c) * (1 - (1 - HS)[None] * w); o[:, 1] += NECK * w[:, 0]; return o


for nm in ("Face_00_SKIN", "HairBack_00_HAIR", "Hair_00_HAIR", "Body_00_SKIN"):
    for m in J["meshes"]:
        for p in m["primitives"]:
            if nm not in J["materials"][p["material"]]["name"]: continue
            V = view(p["attributes"]["POSITION"])
            if nm == "Face_00_SKIN":
                k = np.arange(len(V))                       # 얼굴의 눈·입 조각은 같은 점 묶음을 함께 쓴다
                for t in p.get("targets", []): tv = view(t["POSITION"]); tv *= HS
            else:
                k = np.unique(view(p["indices"]).astype(int))
                if nm == "Body_00_SKIN": k = k[(np.abs(V[k, 0]) < 0.115) & (V[k, 1] > 1.42)]
            V[k] = head(V[k].astype(float), True if nm == "Hair_00_HAIR" else None).astype(np.float32)

# ── 얼굴: 원화 옆얼굴에서 잰 자리로 옮긴다. 자리 표기는 (정수리에서 아래로, 코끝에서 뒤로) 1 = 0.3mm
PXM = 0.0003
hv = prim("Hair_00_HAIR"); TOP = hv[0][np.unique(hv[2]), 1].max(); fv = prim("Face_00_SKIN"); NOSE = fv[0][np.unique(fv[2]), 2].max()
FACE = fv[0]; q = FACE.astype(float); dn, bk = (TOP - q[:, 1]) / PXM, (NOSE - q[:, 2]) / PXM; ax = np.abs(q[:, 0])
jaw = smooth(525, 640, dn) * (1 - smooth(230, 330, bk)); bk2 = bk + 28 * jaw                        # 턱을 뒤로
lip = np.exp(-((dn - 535) / 38) ** 2) * (1 - smooth(130, 220, bk)); dn2 = dn + 24 * lip + 8 * smooth(600, 650, dn) * (1 - smooth(230, 330, bk))   # 입을 아래로
ear = smooth(0.0665, 0.074, ax) * smooth(280, 340, bk);          # 귀는 작게, 앞으로
bk2 = np.where(ear > 0, bk + ear * (315 + (bk - 345) * 0.68 - bk), bk2)
q[:, 1], q[:, 2] = TOP - dn2 * PXM, NOSE - bk2 * PXM; FACE[:] = q.astype(np.float32)

# 이마·앞머리 옆선: 높이 20칸마다 잰 '코끝에서 뒤로' 값. 원화는 눈썹 위가 볼록하고 위로 갈수록 뒤로 넘어간다
BROW_ART = [300, 215, 170, 136, 108, 80, 61, 46, 36, 31, 28, 24, 21, 19.5, 19, 19.5, 21, 25, 31, 39, 46, 49, 42, 24, 0]
BROW_NOW = [175, 115, 80, 53, 32, 23, 14, 11, 8, 8, 12, 14, 18, 19, 20, 23, 27, 33, 39, 44, 47, 44, 39, 21, 0]


def brow(q):
    dn, bk = (TOP - q[:, 1]) / PXM, (NOSE - q[:, 2]) / PXM; g = np.arange(25) * 20
    now, art = np.interp(dn, g, BROW_NOW), np.interp(dn, g, BROW_ART); far = 150 + 330 * (1 - smooth(140, 300, dn))      # 위쪽일수록 깊은 데까지 부드럽게
    q[:, 2] -= (art - now) * (1 - smooth(0, 1, (bk - now) / far)) * PXM; return q


for nm in ("Face_00_SKIN", "HairBack_00_HAIR", "Hair_00_HAIR"):
    V, _, T, _, _ = prim(nm); k = np.arange(len(V)) if nm == "Face_00_SKIN" else np.unique(T); V[k] = brow(V[k].astype(float)).astype(np.float32)

# 코 밑~턱: 앞선은 [높이, 뒤로 옮길 양], 밑선은 [뒤로, 내릴 양]. 원화는 턱 앞이 곧고 밑선이 완만해 턱 끝이 둥글다
CHIN = np.array([[480, 0], [500, 2], [510, 6], [530, 12], [550, 15], [575, 17], [600, 11], [620, 5], [640, 0]], float)
JAW = np.array([[80, -2], [100, -5], [113, -4], [130, -1], [147, 3], [170, 8], [191, 17], [218, 17], [260, 9], [320, 0]], float)


def chin(q):
    dn, bk = (TOP - q[:, 1]) / PXM, (NOSE - q[:, 2]) / PXM; front = np.interp(dn, [480, 510, 550, 600, 660], [0, 16, 25, 67, 99])
    bk = bk + np.interp(dn, *CHIN.T) * (1 - smooth(0, 130, bk - front)); dn = dn + 9 * np.exp(-((dn - 564) / 24) ** 2) * (1 - smooth(60, 160, bk - front))      # 입은 조금 아래로
    dn = dn + np.interp(bk, *JAW.T) * smooth(560, 640, dn); q[:, 1], q[:, 2] = TOP - dn * PXM, NOSE - bk * PXM; return q


FACE[:] = chin(FACE.astype(float)).astype(np.float32)

# 턱 모서리: 귀 밑에서 둥글게 돌아 턱 끝으로 간다. [카메라에서 본 뒤로, 지금 턱 밑 높이] — 얼굴과 목이 만나는 점이 벌어지지 않게 둘 다 같은 식으로 옮긴다
JAWSEAM = np.array([[184, 596], [212, 573], [240, 552], [270, 532], [302, 514], [318, 500], [332, 490], [350, 478]], float)
_t = np.linspace(0, 1, 60)[:, None]; JAWLINE = (1 - _t) ** 3 * [186, 640] + 3 * (1 - _t) ** 2 * _t * [238, 614] + 3 * (1 - _t) * _t ** 2 * [306, 556] + _t ** 3 * [338, 484]      # 다 옮긴 뒤의 턱선: 거의 곧은 곡선 (불룩하면 두 턱으로 보인다)
JAWAT = lambda sb: np.interp(sb, *JAWLINE.T)


def angle(q):
    dn = (TOP - q[:, 1]) / PXM; sb = (NOSE - q[:, 2]) / PXM * 0.966 + np.abs(q[:, 0]) / PXM * 0.259
    seam = np.interp(sb, JAWSEAM[:, 0], JAWSEAM[:, 1]); low = np.clip(JAWAT(sb) - seam - 4, 0, 60) * smooth(184, 225, sb) * (1 - smooth(318, 352, sb))
    q[:, 1] -= low * smooth(-120, -15, dn - seam) * (1 - smooth(5, 150, dn - seam)) * PXM; return q


FACE[:] = angle(FACE.astype(float)).astype(np.float32)
V = prim("Body_00_SKIN")[0]; k = (V[:, 1] > TOP - 760 * PXM) & (np.abs(V[:, 0]) < 0.075); V[k] = angle(V[k].astype(float)).astype(np.float32)

# 목: 원화는 아래로 갈수록 뒤로 기운다. VRoid 는 앞으로 나와 곧게 서 있어 턱 밑이 짧고 두 턱처럼 보인다. 깃 밑에서 원래 자리로 돌아온다
def neck(q):
    dn, bk = (TOP - q[:, 1]) / PXM, (NOSE - q[:, 2]) / PXM
    fr, ba = np.interp(dn, [560, 632, 680, 760, 800, 920], [0, 23, 36, 53, 48, 0]), np.interp(dn, [540, 620, 760, 800, 920], [0, 13, 32, 30, 0])
    t = np.clip((430 - bk) / 230, 0, 1); q[:, 2] -= (ba + (fr - ba) * t) * smooth(140, 190, bk) * (1 - smooth(0.06, 0.1, np.abs(q[:, 0]))) * PXM; return q


for nm in ("Face_00_SKIN", "Body_00_SKIN", "HairBack_00_HAIR", "Onepiece_00_CLOTH_01", "Onepiece_00_CLOTH_02"):
    V, _, T, _, _ = prim(nm); k = np.arange(len(V)) if nm == "Face_00_SKIN" else np.unique(T); k = k[V[k, 1] > TOP - 920 * PXM]; V[k] = neck(V[k].astype(float)).astype(np.float32)
for nm in ("HairBack_00_HAIR", "Hair_00_HAIR"):                                    # 귓불 밑으로 삐져나온 머리 끝은 뒤로 당긴다
    V, _, T, _, _ = prim(nm); k = np.unique(T); dn, sb = (TOP - V[k, 1]) / PXM, (NOSE - V[k, 2]) / PXM * 0.966 + np.abs(V[k, 0]) / PXM * 0.259
    V[k, 2] -= (np.clip(392 - sb, 0, None) * smooth(440, 480, dn) * PXM).astype(np.float32)
V = prim("Face_00_SKIN")[0]; k = (np.abs(V[:, 0]) > 190 * PXM) & ((NOSE - V[:, 2]) / PXM > 268) & (V[:, 1] > TOP - 520 * PXM); far = smooth(290, 350, (NOSE - V[k, 2]) / PXM); V[k, 0] = np.sign(V[k, 0]) * (190 - 60 * far) * PXM; V[k, 2] += far * 45 * PXM      # 귀는 ear() 판으로 바꾼다

# 눈·눈썹: VRoid 눈 부품은 동그래서 쓰지 않는다. 지우고 얼굴 피부에 원화 눈을 바로 그린다 (face)
EB, ED = (40, 190), (285, 445)                  # 눈 그림의 범위 (코끝에서 뒤로, 정수리에서 아래로)
C15, S15 = np.cos(np.radians(15)), np.sin(np.radians(15))
SB = lambda p: (NOSE * C15 - (p[..., 2] * C15 - np.abs(p[..., 0]) * S15)) / PXM      # 카메라(앞쪽 15도)에서 본 '코끝에서 뒤로'
# 눈이 있던 구멍은 흰자 조각의 점으로 만든 판으로 막는다. 판에도 같은 그림을 같은 자리로 입힌다
P, U, T, NR, EYEMAT = prim("EyeWhite"); vi = np.unique(T); FN = prim("Face_00_SKIN"); fi = np.unique(FN[2]); fp, fn = P[fi].astype(float), FN[3][fi]
db, dd = (NOSE - fp[:, 2]) / PXM, (TOP - fp[:, 1]) / PXM
k = (fp[:, 0] > 0.004) & (db > 45) & (db < 215) & (dd > 290) & (dd < 450) & (fn[:, 0] > 0.15)
gw, gh = 12, 10; RB, RD = (66, 192), (322, 420); assert len(vi) >= 2 * (gw + 1) * (gh + 1) and len(T) >= 4 * gw * gh
IDX = next(view(p["indices"]) for m in J["meshes"] for p in m["primitives"] if "EyeWhite" in J["materials"][p["material"]]["name"]); tri = []
gb, gd = [v.ravel() for v in np.meshgrid(np.linspace(*RB, gw + 1), np.linspace(*RD, gh + 1))]
w_ = np.exp(-((gb[:, None] - db[k][None]) ** 2 + (gd[:, None] - dd[k][None]) ** 2) / (2 * 14 ** 2)); gx = (w_ @ fp[k, 0]) / w_.sum(1) - 0.0006
for e, sg in enumerate((1, -1)):
    o = vi[e * len(gb):(e + 1) * len(gb)]; P[o] = np.stack([sg * gx, TOP - gd * PXM, NOSE - gb * PXM], 1).astype(np.float32)
    U[o] = np.stack([np.clip((EB[1] - SB(P[o])) / (EB[1] - EB[0]), 0.002, 0.998), (gd - ED[0]) / (ED[1] - ED[0])], 1).astype(np.float32); NR[o] = np.array([sg * 0.9, 0.1, 0.42], np.float32)
    for y_ in range(gh):
        for x_ in range(gw):
            a_ = y_ * (gw + 1) + x_; b_, c_, d_ = a_ + 1, a_ + gw + 1, a_ + gw + 2; tri += [[o[a_], o[b_], o[c_]], [o[b_], o[d_], o[c_]]]
tri = np.array(tri); IDX[:tri.size, 0] = tri.ravel(); J["materials"][EYEMAT]["doubleSided"] = True
for m in J["meshes"]:
    for p in m["primitives"]:
        nm = J["materials"][p["material"]]["name"]
        if "EyeWhite" in nm: J["accessors"][p["indices"]]["count"] = int(tri.size)
        elif any(x in nm for x in ("EyeIris", "EyeHighlight", "FaceBrow", "FaceEyeline")): J["accessors"][p["indices"]]["count"] = 0
world = {}


def walk(i, o, n):
    nd = J["nodes"][i]; w = o + np.array(nd.get("translation", [0, 0, 0]), float); nw = w
    if nd.get("name", "").startswith("J_Sec_Hair") and w[2] < -0.1: nw = tail(w[None])[0]
    elif nd.get("name", "").startswith("J_Bip") and abs(w[0]) > 0.05 and w[1] > 1.25:
        nw = shrug(w[None])[0]
        if abs(w[0]) > 0.115: nw = arm(nw[None])[0]
    elif "translation" in nd or i: nw = w
    if nd.get("name", "").startswith(("J_Sec_Hair", "J_Adj", "J_Bip_C_Head")): nw = head(nw[None], True)[0]
    if "translation" in nd: nd["translation"] = (nw - n).tolist()
    world[i] = nw
    for c in nd.get("children", []): walk(c, w, nw)


for i in J["scenes"][0]["nodes"]: walk(i, np.zeros(3), np.zeros(3))
done = set()
for s in J["skins"]:
    if s["inverseBindMatrices"] in done: continue
    done.add(s["inverseBindMatrices"]); v = view(s["inverseBindMatrices"])
    for k, i in enumerate(s["joints"]):
        if J["nodes"][i]["name"].startswith(("J_Sec_Hair", "J_Bip", "J_Adj")): v[k, 12:15] = -world[i]

# ── 옷에 가려지는 피부와 안 쓰는 옷 조각을 없애고 밑단을 자른다
drop("Body_00_SKIN", lambda q: ((q[..., 1] > 1.09) & (q[..., 1] < 1.33) & (np.abs(q[..., 0]) < np.where(q[..., 1] > 1.265, 0.09, 0.175))).all(1)
     | ((q[..., 1] > 1.33 - 0.04) & (q[..., 1] < 1.37) & (np.abs(q[..., 0]) < 0.085)).all(1))
drop("Bottoms_01_CLOTH", lambda q: np.ones(len(q), bool))   # 하의는 몸 표면에 바로 칠한다 (몸에 붙는 스판)
drop("Onepiece_00_CLOTH_01", lambda q: (q[..., 1] < HEM).all(1))
drop("Onepiece_00_CLOTH_02", lambda q: (q[..., 1] < 1.385).any(1))
floor("Onepiece_00_CLOTH_01", HEM)
for nm in ("Onepiece_00_CLOTH_01",):
    P, U, T, N, _ = prim(nm); i = np.unique(T); P[i] = thicken(P[i].astype(float)).astype(np.float32)

# ── 가슴~골반 옆선을 원화 치수로: 높이마다 [등 쪽, 배 쪽] 끝을 정해 두고 그 사이로 옮긴다
#    (허리는 잘록하게, 저지 밑단은 허리에 붙고, 엉덩이는 그 아래에서 둥글게 나온다)
LINE = np.array([[0.78, -0.088, 0.078], [0.86, -0.104, 0.085], [0.905, -0.113, 0.088], [0.94, -0.120, 0.091], [0.985, -0.123, 0.093], [1.02, -0.105, 0.091],
                 [1.05, -0.086, 0.088], [1.09, -0.068, 0.088], [1.14, -0.055, 0.091], [1.19, -0.054, 0.097], [1.25, -0.066, 0.110],
                 [1.31, -0.082, 0.118], [1.37, -0.09, 0.095]])
SKI = np.unique(prim("Body_00_SKIN")[2]); GARM = [np.unique(prim(n)[2]) for n in ("Onepiece_00_CLOTH_01",)]
V = prim("Body_00_SKIN")[0]; every = np.unique(np.concatenate([SKI, si, *GARM])); Q = V[every].astype(float)
in_ = (np.abs(Q[:, 0]) < 0.15) & (Q[:, 1] > 0.74) & (Q[:, 1] < 1.42); every, Q = every[in_], Q[in_]
ys = np.arange(0.74, 1.40, 0.02); lohi = []
for y in ys:
    z = Q[np.abs(Q[:, 1] - y) < 0.022, 2]; lohi.append((z.min(), z.max()))
lohi = np.array(lohi); lohi = np.stack([np.convolve(np.pad(lohi[:, k], 1, "edge"), [0.25, 0.5, 0.25], "valid") for k in (0, 1)], 1)
y = Q[:, 1]; a0, a1 = np.interp(y, ys, lohi[:, 0]), np.interp(y, ys, lohi[:, 1]); b0, b1 = np.interp(y, LINE[:, 0], LINE[:, 1]), np.interp(y, LINE[:, 0], LINE[:, 2])
w = smooth(0.76, 0.88, y) * (1 - smooth(1.27, 1.37, y)); V[every, 2] = (Q[:, 2] * (1 - w) + (b0 + (Q[:, 2] - a0) / (a1 - a0) * (b1 - b0)) * w).astype(np.float32)
V[every, 0] *= (1 - 0.14 * np.interp(y, [1.0, 1.09, 1.18, 1.31], [0, 1, 1, 0])).astype(np.float32)      # 앞에서 본 허리도 잘록하게
print("옆선", [(round(p, 2), *np.round(q, 3)) for p, q in zip(ys[::3], lohi[::3])])

def paint(name, fn):
    """fn(색 HxWx3, 위치 HxWx3, 칠할 칸) → (색, 불투명도)"""
    P, U, T, N, mi = prim(name)
    tex = J["materials"][mi]["pbrMetallicRoughness"]["baseColorTexture"]["index"]
    img = J["images"][J["textures"][tex]["source"]]; bv = J["bufferViews"][img["bufferView"]]
    o = bv.get("byteOffset", 0)
    im = Image.open(io.BytesIO(bytes(B[o:o + bv["byteLength"]]))).convert("RGBA")
    S = 2048 // max(im.size) if max(im.size) < 2048 else 1
    if S > 1: im = im.resize((im.width * S, im.height * S), Image.BICUBIC)
    rgba = np.asarray(im).astype(float).copy(); H, W = rgba.shape[:2]
    pos = np.full((H, W, 3), np.nan); uv = U * [W, H] - 0.5
    for t in T:
        q = uv[t]; x0, y0 = np.floor(q.min(0) - 1).astype(int); x1, y1 = np.ceil(q.max(0) + 1).astype(int)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, W - 1), min(y1, H - 1)
        if x1 < x0 or y1 < y0: continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
        d = (q[1, 0] - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (q[1, 1] - q[0, 1])
        if abs(d) < 1e-9: continue
        u = ((gx - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (gy - q[0, 1])) / d
        v = ((q[1, 0] - q[0, 0]) * (gy - q[0, 1]) - (gx - q[0, 0]) * (q[1, 1] - q[0, 1])) / d
        e = 1.0 / max(np.sqrt(abs(d)), 1) + 1e-6
        k = (u >= -e) & (v >= -e) & (u + v <= 1 + e)
        pos[gy[k], gx[k]] = P[t[0]] + u[k][:, None] * (P[t[1]] - P[t[0]]) + v[k][:, None] * (P[t[2]] - P[t[0]])
    ok = ~np.isnan(pos[..., 0])
    for _ in range(10):  # 이음매가 새지 않게 바깥으로 번지기
        for ax, s in ((0, 1), (0, -1), (1, 1), (1, -1)):
            r, ro = np.roll(pos, s, ax), np.roll(ok, s, ax); k = ~ok & ro
            pos[k] = r[k]; ok = ok | k
    col, al = fn(rgba[..., :3], np.nan_to_num(pos))
    rgba[..., :3] = np.where(ok[..., None], col, rgba[..., :3]); rgba[..., 3] = np.where(ok, al(rgba[..., 3]) if callable(al) else al, rgba[..., 3])
    f = io.BytesIO(); Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8)).save(f, "PNG")
    while len(B) % 4: B.append(0)
    J["bufferViews"].append({"buffer": 0, "byteOffset": len(B), "byteLength": f.tell()}); B.extend(f.getvalue())
    img["bufferView"] = len(J["bufferViews"]) - 1; img["mimeType"] = "image/png"


def mix(c, d, k): return c * (1 - k[..., None]) + d * k[..., None]




def digits(txt, p, cx, cy, h, flip):
    """번호를 앞(또는 뒤)에서 비춘 덮개 (0~1)"""
    f = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 400)
    x0, y0, x1, y1 = f.getbbox(txt); im = Image.new("L", (x1 - x0 + 8, y1 - y0 + 8))
    ImageDraw.Draw(im).text((4 - x0, 4 - y0), txt, font=f, fill=255); m = np.asarray(im) / 255.0
    s = m.shape[0] / h; sx = -1 if flip else 1
    ix = ((p[..., 0] - cx) * sx * s + m.shape[1] / 2).astype(int); iy = ((cy - p[..., 1]) * s + m.shape[0] / 2).astype(int)
    k = (ix >= 0) & (iy >= 0) & (ix < m.shape[1]) & (iy < m.shape[0])
    return np.where(k, m[np.clip(iy, 0, m.shape[0] - 1), np.clip(ix, 0, m.shape[1] - 1)], 0)


def jersey(c, p):
    x, y, z = np.abs(p[..., 0]), p[..., 1], p[..., 2]
    zc = np.interp(y, [1.0, 1.1, 1.2, 1.3, 1.4], [-0.012, 0.008, 0.022, 0.02, -0.004])
    half = np.interp(y, [0.98, 1.08, 1.18, 1.28, 1.36], [0.052, 0.036, 0.026, 0.034, 0.05])
    d = half - np.abs(z - zc); side = smooth(0.02, 0.04, x)
    out = np.broadcast_to(TEAM, c.shape)
    out = mix(out, WHITE, smooth(-0.0075, -0.0065, d) * side)
    out = mix(out, DARK, smooth(-0.0005, 0.0005, d) * side)
    out = mix(out, WHITE, digits(a.number, p, 0, 1.275, 0.075, False) * (z > 0.03))
    out = mix(out, WHITE, digits(a.number, p, 0, 1.25, 0.13, True) * (z < -0.02))
    e = (ARM - x) * (y > ARMY) + (y <= ARMY)          # 민소매 끝까지 남은 거리. 끝 4mm 는 어두운 테두리
    out = mix(out, DARK, (1 - smooth(0.0035, 0.0045, e)) * smooth(1.347, 1.357, y))
    return out, 255 * smooth(-0.0003, 0.0003, e)


def collar(c, p):
    y, z = p[..., 1], p[..., 2]
    out = mix(np.broadcast_to(DARK, c.shape), WHITE, smooth(1.4525, 1.4535, y) * (1 - smooth(1.4585, 1.4595, y)))
    return out, lambda al: al


def skin(c, p):
    x, y = np.abs(p[..., 0]), p[..., 1]; leg = x < 0.2
    out = c * np.array([1.01, 1.02, 1.03])
    out = mix(out, BLACK, leg * (1 - smooth(KH - 0.0005, KH + 0.0005, np.abs(y - KNEE))))
    out = mix(out, hexc("3a3a48"), leg * (1 - smooth(0.0015, 0.0025, np.abs(np.abs(y - KNEE) - 0.04))))
    out = mix(out, WHITE, (y > 1.25) * (1 - smooth(0.0475, 0.0485, np.abs(x - ELBOW))))          # 흰 팔꿈치 보호대
    out = mix(out, hexc("c9c9cf"), (y > 1.25) * (1 - smooth(0.0012, 0.002, np.abs(np.abs(x - ELBOW) - 0.03))))
    hem = LEG + 0.10 * np.clip(0.05 - x, 0, 0.05) - 0.06 * np.clip(-p[..., 2], 0, 0.1)      # 짧은 스판: 안쪽은 올라가고 엉덩이 쪽은 내려온다
    up = leg * (y < 1.25)
    out = mix(out, SHORTS, up * smooth(hem - 0.0005, hem + 0.0005, y))
    out = mix(out, hexc("3d3d49"), up * (1 - smooth(0.001, 0.0018, np.abs(y - hem - 0.008))))
    out = mix(out, WHITE, leg * (1 - smooth(0.1645, 0.1655, y)))
    return out, lambda al: al


def scalp(c, p):
    dn, sb = (TOP - p[..., 1]) / PXM, SB(p); keep = ~((sb < 350) & (dn > 350))      # 귀 앞과 귓불 밑으로 삐져나온 조각은 지운다
    return c, lambda al: keep * 255 * smooth(0.45, 0.55, np.asarray(Image.fromarray(al.astype(np.uint8)).filter(ImageFilter.GaussianBlur(al.shape[0] / 60))) / 255.0)


HAIRLINE = lambda sb: np.interp(sb, [-60, 0, 32, 59, 106, 153, 205, 241, 264, 293, 330], [150, 172, 188, 216, 252, 279, 300, 312, 331, 344, 346])      # 원화의 이마 머리 선 (SB, 정수리에서 아래로)
EYEPIC, CHEEK = [], []


def put(mi, im):
    tex = J["materials"][mi]["pbrMetallicRoughness"]["baseColorTexture"]["index"]; img = J["images"][J["textures"][tex]["source"]]
    f = io.BytesIO(); im.save(f, "PNG")
    while len(B) % 4: B.append(0)
    J["bufferViews"].append({"buffer": 0, "byteOffset": len(B), "byteLength": f.tell()}); B.extend(f.getvalue()); img["bufferView"] = len(J["bufferViews"]) - 1; img["mimeType"] = "image/png"


def face(c, p):
    """이마·관자놀이의 머리 선을 매끈하게 칠한다"""
    dn, bk = (TOP - p[..., 1]) / PXM, (NOSE - p[..., 2]) / PXM
    line = HAIRLINE(SB(p)) + 3
    ear_ = (np.abs(p[..., 0]) > 0.0745) & (dn > 310)
    skin_ = c * np.array([1.01, 1.02, 1.03]); sb = SB(p); near = (sb > EB[0]) & (sb < EB[1]) & (dn > ED[0]) & (dn < ED[1]) & (np.abs(p[..., 0]) > 0.004)
    ref = c[(np.abs(dn - 440) < 25) & (np.abs(bk - 150) < 30) & (np.abs(p[..., 0]) > 0.02)]; ref = np.sort(ref, 0)[len(ref) // 2] * np.array([1.01, 1.02, 1.03])
    pic = eye(np.clip(ref, 0, 255)); tone = np.clip(ref * np.array([1.0, 0.99, 1.012]), 0, 255); flat = Image.new("RGBA", pic.size, (*[int(v) for v in tone], 255)); flat.alpha_composite(eye(tone)); EYEPIC.append(flat)
    CHEEK.append(np.clip(ref * np.array([1.0, 0.99, 1.012]), 0, 255)); im = np.asarray(pic).astype(float); h_, w_ = im.shape[:2]
    e = im[np.clip(((dn - ED[0]) / (ED[1] - ED[0]) * h_).astype(int), 0, h_ - 1), np.clip(((EB[1] - sb) / (EB[1] - EB[0]) * w_).astype(int), 0, w_ - 1)]
    skin_ = mix(skin_, e[..., :3], e[..., 3] / 255 * near)
    return mix(skin_, hexc("40365a"), (1 - smooth(-1, 1, dn - line)) * (bk < 420) * ~(ear_ & (bk > 300))), lambda al: al


def eye(skin_rgb):
    """원화 IDLE0 의 눈을 같은 자리·각도로 그린다. 좌표는 원화를 1 = 0.3mm 로 본 (가로, 세로) — 코끝 가로 925, 정수리 세로 60"""
    Z = 12; W, H = (EB[1] - EB[0]) * Z, (ED[1] - ED[0]) * Z
    q = lambda pts: [((EB[1] - (929 - x)) * Z, (y - 74 - ED[0]) * Z) for x, y in pts]
    im = Image.new("RGBA", (W, H), (*[int(v) for v in skin_rgb], 0)); d = ImageDraw.Draw(im); INK = (22, 18, 26, 255)
    d.rounded_rectangle([*q([(737, 384)])[0], *q([(861, 476)])[0]], 30 * Z, fill=(*[int(v) for v in skin_rgb], 255))      # 눈구멍 덮개
    ball = [(789, 415), (815, 421), (845, 429), (858, 437), (849, 462), (833, 489), (818, 477), (801, 450)]
    d.polygon(q(ball), fill=(252, 252, 252, 255))
    m = Image.new("L", (W, H)); ImageDraw.Draw(m).polygon(q(ball), fill=255)
    ir = Image.new("RGBA", (W, H)); di = ImageDraw.Draw(ir)
    di.ellipse([*q([(825, 420)])[0], *q([(852, 490)])[0]], fill=(112, 108, 122, 255), outline=INK, width=4 * Z); di.ellipse([*q([(832, 426)])[0], *q([(846, 470)])[0]], fill=INK)
    im.paste(ir, (0, 0), Image.composite(ir.getchannel("A"), Image.new("L", (W, H)), m)); d = ImageDraw.Draw(im)
    d.polygon(q([(780, 411), (800, 413), (830, 420), (856, 428), (865, 446), (851, 438), (825, 430), (796, 422)]), fill=INK)      # 윗눈꺼풀
    d.line(q([(789, 418), (800, 450), (816, 476)]), fill=(70, 60, 72, 255), width=3 * Z, joint="curve")
    d.line(q([(798, 403), (828, 408), (857, 419)]), fill=(196, 150, 146, 255), width=2 * Z, joint="curve")
    d.polygon(q([(798, 352), (823, 359), (850, 374), (880, 404), (848, 380), (820, 364)]), fill=INK)                          # 눈썹
    return im.resize((W // 2, H // 2), Image.LANCZOS)


def add(arr, kind, comp, target):
    """배열을 버퍼 끝에 붙이고 accessor 번호를 돌려준다"""
    while len(B) % 4: B.append(0)
    raw = np.ascontiguousarray(arr).tobytes(); J["bufferViews"].append({"buffer": 0, "byteOffset": len(B), "byteLength": len(raw), "target": target}); B.extend(raw)
    d = {"bufferView": len(J["bufferViews"]) - 1, "byteOffset": 0, "componentType": comp, "count": len(arr), "type": kind}
    if kind == "VEC3": d["min"], d["max"] = arr.min(0).tolist(), arr.max(0).tolist()
    J["accessors"].append(d); return len(J["accessors"]) - 1


def hairpic():
    """빗어 넘긴 머리 결. 원화 IDLE0 의 선을 따라 그리되, 모델은 묶음이 더 높으므로 뒤로 갈수록 올린다"""
    Z = 5; im = Image.new("RGB", (760 * Z, 460 * Z), (63, 53, 88)); d = ImageDraw.Draw(im)

    def curve(pts, n=160):
        p = np.array([[925 - x, y - 60] for x, y in pts], float); s_ = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]; u = np.linspace(0, s_[-1], n)
        g = np.exp(-((u[:, None] - u[None]) / (s_[-1] * 0.06)) ** 2); g /= g.sum(1, keepdims=True); e = np.stack([np.interp(u, s_, p[:, k]) for k in (0, 1)], 1); q = g @ e; q[0], q[-1] = e[0], e[-1]
        b_, dn_ = q.T; dn_ = dn_ - 85 * smooth(180, 600, b_); b_ = b_ * (1 - 0.1 * smooth(300, 600, b_)); return np.stack([(b_ + 20) * Z, (dn_ + 20) * Z], 1)

    def stroke(pts, w, col):
        c = curve(pts); t = np.linspace(0, 1, len(c)); g = np.gradient(c, axis=0); g /= np.hypot(*g.T)[:, None] + 1e-9; h = (w * Z / 2 * np.clip(np.sin(np.pi * t) * 1.6, 0.15, 1))[:, None]; nrm = np.stack([-g[:, 1], g[:, 0]], 1)
        d.polygon([tuple(v) for v in np.r_[c + nrm * h, (c - nrm * h)[::-1]]], fill=col)
    DK, LT, SH = (30, 24, 40), (88, 76, 116), (52, 43, 73)
    for p_ in ([(330, 240), (430, 305), (560, 345), (680, 345), (780, 300), (870, 225)],): stroke(p_, 34, SH)
    for p_, w in (([(470, 135), (560, 115), (650, 120)], 12), ([(520, 205), (610, 190), (690, 170)], 9), ([(700, 265), (760, 235), (800, 205)], 13), ([(440, 265), (520, 285), (600, 285)], 8)): stroke(p_, w, LT)
    for p_, w in (([(322, 228), (420, 150), (540, 100), (650, 100), (735, 130)], 3),
                  ([(322, 238), (450, 215), (600, 180), (740, 148), (835, 148)], 4),
                  ([(322, 252), (400, 296), (520, 322), (620, 318), (710, 280), (790, 205)], 4),
                  ([(322, 262), (430, 330), (560, 362), (690, 345), (800, 280), (868, 190)], 5),
                  ([(340, 300), (420, 350), (520, 382), (600, 388)], 3), ([(600, 335), (690, 312), (760, 265)], 2.5)): stroke(p_, w, DK)
    return im.resize((760 * 3, 460 * 3), Image.LANCZOS)


def attach(X, NR_, uv, tri, name, pic):
    """새 조각을 머리 뼈에 붙여 머리 메시에 더한다"""
    mi, SRC = next((i, p) for i, m in enumerate(J["meshes"]) for p in m["primitives"] if "Hair_00_HAIR" in J["materials"][p["material"]]["name"])
    sk = next(nd["skin"] for nd in J["nodes"] if nd.get("mesh") == mi); hd = J["skins"][sk]["joints"].index(next(i for i, nd in enumerate(J["nodes"]) if nd.get("name") == "J_Bip_C_Head"))
    n_ = len(X); jn = np.zeros((n_, 4), np.uint16); jn[:, 0] = hd; wt = np.zeros((n_, 4), np.float32); wt[:, 0] = 1
    A = {"POSITION": add(X.astype(np.float32), "VEC3", 5126, 34962), "NORMAL": add(NR_.astype(np.float32), "VEC3", 5126, 34962), "TEXCOORD_0": add(np.clip(uv, 0.002, 0.998).astype(np.float32), "VEC2", 5126, 34962),
         "JOINTS_0": add(jn, "VEC4", 5123, 34962), "WEIGHTS_0": add(wt, "VEC4", 5126, 34962)}
    mat = json.loads(json.dumps(J["materials"][SRC["material"]])); mat["name"] = name; J["images"].append({"name": name, "mimeType": "image/png"}); tx = dict(J["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]]); tx["source"] = len(J["images"]) - 1
    J["textures"].append(tx); mat["pbrMetallicRoughness"]["baseColorTexture"]["index"] = len(J["textures"]) - 1; mat.pop("normalTexture", None); mat["alphaMode"] = "MASK"; mat["alphaCutoff"] = 0.5; J["materials"].append(mat); put(len(J["materials"]) - 1, pic)
    J["meshes"][mi]["primitives"].append({"attributes": A, "indices": add(tri.reshape(-1, 1).astype(np.uint32), "SCALAR", 5125, 34963), "material": len(J["materials"]) - 1, "mode": 4})


def ear(skin_rgb):
    """귀: 원화 귀를 그린 얇은 판을 양옆에 붙인다. 좌표는 (SB, 정수리에서 아래로)"""
    Z = 10; E0, E1, H0, H1 = 290, 400, 305, 405 + 100; im = Image.new("RGBA", ((E1 - E0) * Z, (H1 - H0) * Z), (*[int(v) for v in skin_rgb], 0)); d = ImageDraw.Draw(im)
    c = lambda pts: [((E1 - (800 - x) / 1.703) * Z, (192 + y * 0.5855 - H0) * Z) for x, y in pts]
    def soft(pts, shut=False, n=200):
        p = np.array(pts, float); p = np.r_[p, p[:1]] if shut else p; q = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]; u = np.linspace(0, q[-1], n); g = np.exp(-((u[:, None] - u[None]) / (q[-1] * 0.03)) ** 2); g /= g.sum(1, keepdims=True)
        e = np.stack([np.interp(u, q, p[:, k]) for k in (0, 1)], 1); o = g @ e
        if not shut: o[0], o[-1] = e[0], e[-1]
        return c(o)
    INK, SK = (30, 24, 32, 255), (*[int(v) for v in skin_rgb], 255); rim = [(290, 262), (262, 215), (215, 197), (172, 213), (145, 260), (138, 320), (155, 385), (185, 440), (232, 473), (262, 470)]
    ln = lambda pts, w, col: d.line(pts, fill=col, width=int(w * Z), joint="curve")
    d.polygon(soft([(195, 448), (235, 474), (262, 470), (284, 530), (245, 498), (205, 488), (180, 498)], True), fill=(238, 190, 180, 255))
    d.polygon(soft(rim) + c([(290, 440)]), fill=SK)
    d.polygon(soft([(166, 300), (178, 250), (210, 222), (238, 236), (252, 268), (238, 274), (222, 262), (205, 268), (185, 300)], True), fill=(243, 208, 200, 255))
    d.polygon(soft([(246, 294), (258, 302), (252, 340), (268, 375), (262, 415), (238, 405), (213, 385), (205, 350), (225, 318)], True), fill=(226, 180, 176, 255))
    ln(soft([(163, 305), (177, 250), (210, 221), (240, 236), (255, 272), (236, 276)]), 1.5, (110, 70, 76, 255)); ln(soft([(236, 296), (218, 322), (204, 350), (214, 386), (240, 406), (262, 416), (268, 375), (252, 340), (258, 302), (236, 296)]), 1.4, (110, 70, 76, 255))
    ln(soft(rim), 3.6, INK); ln(soft([(262, 470), (272, 492), (284, 530)]), 2.4, INK)
    g = np.stack(np.meshgrid(np.linspace(E0, E1, 9), np.linspace(H0, H1, 13)), -1).reshape(-1, 2); i = np.arange(117).reshape(13, 9); a_, b_, c_, d_ = i[:-1, :-1].ravel(), i[:-1, 1:].ravel(), i[1:, :-1].ravel(), i[1:, 1:].ravel(); T0 = np.concatenate([np.stack([a_, c_, b_], 1), np.stack([b_, c_, d_], 1)])
    uv = np.stack([(E1 - g[:, 0]) / (E1 - E0), (g[:, 1] - H0) / (H1 - H0)], 1); ex = 262 - 40 * smooth(430, 500, g[:, 1]); P_ = []
    for sg in (1, -1): P_.append(np.stack([sg * ex * PXM, TOP - g[:, 1] * PXM, NOSE - (g[:, 0] - ex * 0.259) / 0.966 * PXM], 1))
    up = np.cross(P_[0][T0[0, 1]] - P_[0][T0[0, 0]], P_[0][T0[0, 2]] - P_[0][T0[0, 0]])[0] > 0; T1 = T0 if up else T0[:, ::-1]
    attach(np.concatenate(P_), np.repeat([[1., 0, 0], [-1., 0, 0]], 117, 0), np.concatenate([uv, uv]), np.concatenate([T1, T1[:, ::-1] + 117]), "EarFace_00_SKIN", im.resize((im.width // 2, im.height // 2), Image.LANCZOS))


def neckmat():
    """목은 얼굴과 같은 밝기로 나오게 얼굴용 재질(이름에 Face)로 나눈다"""
    V = prim("Body_00_SKIN")[0]
    for m in J["meshes"]:
        for p in m["primitives"]:
            if "Body_00_SKIN" in J["materials"][p["material"]]["name"]:
                I = view(p["indices"]); T = I.reshape(-1, 3).astype(int); c = V[T].mean(1); k = (c[:, 1] > TOP - 1060 * PXM) & (np.abs(c[:, 0]) < 0.075) & ((c[:, 1] > TOP - 830 * PXM) | (c[:, 2] > -0.02)); A = T[k]; K = T[~k]; I[:K.size, 0] = K.ravel(); J["accessors"][p["indices"]]["count"] = int(K.size)
                mat = json.loads(json.dumps(J["materials"][p["material"]])); mat["name"] = "NeckFace_00_SKIN"; J["materials"].append(mat)
                m["primitives"].append({"attributes": dict(p["attributes"]), "indices": add(A.reshape(-1, 1).astype(np.uint32), "SCALAR", 5125, 34963), "material": len(J["materials"]) - 1, "mode": 4}); return


def bangs():
    """이마 선에서 묶음까지 한 번에 넘어가는 머리 겉면을 새로 만들어 VRoid 앞머리와 바꾼다.
    표: 가운데(0)에서 귀 위(1)까지 다섯 결, 결마다 이마 선 → 묶음 다섯 점 (옆, 정수리에서 아래로, 코끝에서 뒤로; 1 = 0.3mm)"""
    for m in J["meshes"]:
        for p in m["primitives"]:
            if "Hair_00_HAIR" in J["materials"][p["material"]]["name"]:
                MESH, SRC = m, p; I = view(p["indices"]); T = I.reshape(-1, 3).astype(int); bad = np.zeros(J["accessors"][p["attributes"]["POSITION"]]["count"], bool); bad[np.concatenate(BANGS)] = True
                K = T[~bad[T].any(1)]; I[:K.size, 0] = K.ravel(); J["accessors"][p["indices"]]["count"] = int(K.size)
    TAB = np.array([[(0, 209, 30), (0, 60, 136), (0, 0, 300), (0, 30, 460), (0, 100, 560)],
                    [(80, 222, 74), (110, 110, 150), (120, 60, 300), (90, 75, 450), (15, 105, 560)],
                    [(160, 284, 110), (190, 180, 180), (200, 140, 310), (140, 130, 450), (30, 115, 560)],
                    [(205, 320, 165), (230, 260, 230), (235, 225, 330), (170, 180, 450), (35, 128, 560)],
                    [(235, 344, 265), (245, 335, 310), (240, 305, 380), (180, 230, 470), (40, 145, 560)]], float)
    C = np.array([0, 230, 300.]); nv, nt = 25, 33

    def fine(a, n):                                        # 다섯 점을 지나는 매끈한 곡선 (4차식)
        x = np.linspace(0, 1, 5); t = np.linspace(0, 1, n); L = np.stack([np.prod([(t - x[j]) / (x[i] - x[j]) for j in range(5) if j != i], 0) for i in range(5)], 1); return np.tensordot(L, a, 1)
    D = fine(TAB, nv); D = np.moveaxis(fine(np.moveaxis(D, 1, 0), nt), 0, 1) - C; D /= np.linalg.norm(D, axis=-1, keepdims=True)
    pts = []
    for nm in ("HairBack_00_HAIR", "Face_00_SKIN"):
        V, _, T, _, _ = prim(nm); q = V[np.unique(T)].astype(float); pts.append(q[(np.abs(q[:, 0]) < 0.0745) | (nm[0] == "H")])
    q = np.concatenate(pts); q = np.stack([np.abs(q[:, 0]) / PXM, (TOP - q[:, 1]) / PXM, (NOSE - q[:, 2]) / PXM], 1) - C; q = q[(q[:, 1] < 180)]; R0 = np.linalg.norm(q, axis=1); u = q / R0[:, None]
    u2 = np.concatenate([u, u * [-1, 1, 1]]); R2 = np.r_[R0, R0]
    for turn in range(7):                                                          # 첫 줄이 원화 이마 선에 오도록 방향을 조금씩 고친다
        w = np.exp((D.reshape(-1, 3) @ u2.T - 1) / 0.006); base = ((w @ R2 ** 6) / w.sum(1)) ** (1 / 6); base = base.reshape(nv, nt)
        out = np.array([(209, 30), (200, 31), (180, 34), (160, 39), (140, 48), (120, 61), (100, 80), (80, 108), (60, 136), (40, 170), (20, 215), (6, 270), (0, 321), (3, 370), (15, 425), (48, 495), (75, 535), (100, 566)], float) - C[1:]
        ang = np.arctan2(-out[:, 0], -out[:, 1]); mid = np.interp(np.arctan2(-D[0, :, 1], -D[0, :, 2]), ang, np.hypot(*out.T))      # 가운데 결은 원화 옆선 그대로
        v_, t_ = np.linspace(0, 1, nv)[:, None], np.linspace(0, 1, nt)[None]
        lift = 4 + 6 * smooth(0, 0.25, t_) + 10 * np.sin(np.pi * np.clip(t_, 0, 1)) * (1 - 0.5 * v_); rad = base + lift; rad = rad + (mid[None] - rad[:1]) * (1 - smooth(0, 0.75, v_))
        k = np.array([1, 4, 6, 4, 1]) / 16
        for _ in range(3): rad[1:-1] = (rad[:-2] + 2 * rad[1:-1] + rad[2:]) / 4; rad[:, 1:-1] = (rad[:, :-2] + 2 * rad[:, 1:-1] + rad[:, 2:]) / 4
        e0 = C + D[:, 0] * rad[:, :1]; off = HAIRLINE(e0[:, 2] * 0.966 + e0[:, 0] * 0.259) - e0[:, 1]
        if turn < 6: D[..., 1] += 0.8 * (off / rad[:, 0])[:, None] * (1 - t_) ** 3; D /= np.linalg.norm(D, axis=-1, keepdims=True)
    print("이마 선 오차", np.abs(off).max().round(1))
    for nm in ("HairBack_00_HAIR", "Hair_00_HAIR"):                                # 새 머리 밑에 깔리는 예전 머리는 안으로 눌러 뚫고 나오지 않게
        V, _, T, _, _ = prim(nm); k = np.unique(T); q = V[k].astype(float); g = np.stack([np.abs(q[:, 0]) / PXM, (TOP - q[:, 1]) / PXM, (NOSE - q[:, 2]) / PXM], 1) - C; l = np.linalg.norm(g, axis=1)
        cs = (g / l[:, None]) @ D.reshape(-1, 3).T; j = cs.argmax(1); lim = rad.ravel()[j] - 16; tj = j % nt
        m_ = (cs.max(1) > np.cos(np.radians(5))) & (l > lim) & ((tj < nt - 3) if nm[4] == "B" else (tj < nt - 5)) & (l < lim + 110); h = g * np.where(m_, lim / l, 1)[:, None] + C
        q[:, 1], q[:, 2] = TOP - h[:, 1] * PXM, NOSE - h[:, 2] * PXM; q[:, 0] = np.sign(q[:, 0]) * h[:, 0] * PXM; V[k] = q.astype(np.float32); print("누름", nm, m_.sum())
    G = C + D * rad[..., None]
    lip = C + D[:, :1] * (rad[:, :1, None] - 9); G = np.concatenate([lip, G], 1); side = C + D[-1:] * (rad[-1:, :, None] - 16); side = np.concatenate([lip[-1:], side], 1); G = np.concatenate([G, side], 0)      # 이마 선과 아래쪽은 안으로 접는다
    G = np.concatenate([G[:0:-1] * [-1, 1, 1], G], 0); h_, w_ = G.shape[:2]; X = np.stack([G[..., 0] * PXM, TOP - G[..., 1] * PXM, NOSE - G[..., 2] * PXM], -1)
    ng = np.cross(np.gradient(X, axis=0), np.gradient(X, axis=1)); ng /= np.linalg.norm(ng, axis=-1, keepdims=True) + 1e-12; sgn = np.sign(ng[h_ // 2, w_ // 2, 1]); ng *= sgn
    i = np.arange(h_ * w_).reshape(h_, w_); a_, b_, c_, d_ = i[:-1, :-1].ravel(), i[1:, :-1].ravel(), i[:-1, 1:].ravel(), i[1:, 1:].ravel(); tri = np.concatenate([np.stack([a_, b_, c_], 1), np.stack([b_, d_, c_], 1)])
    if sgn < 0: tri = tri[:, ::-1]
    X = X.reshape(-1, 3); uv = np.stack([(SB(X) + 20) / 760, ((TOP - X[:, 1]) / PXM + 20) / 460], 1)
    attach(X, ng.reshape(-1, 3), uv, tri, "Bangs_00_HAIR", hairpic())


def jawline(fn):
    """턱 밑 목에 원화처럼 작은 그늘을 그린다"""
    def g(c, p):
        c, al = fn(c, p); dn, sb = (TOP - p[..., 1]) / PXM, SB(p); lit = (c.min(-1) > 150) & (c[..., 0] - c[..., 2] > 12); c = mix(c, c * np.array([1.0, 0.99, 1.012]), lit.astype(float)).clip(0, 255)
        top, left = np.interp(sb, [180, 217, 264], [650, 633, 598]), np.interp(dn, [598, 640, 684], [264, 259, 249])      # 원화의 세모 그늘
        k = smooth(-1.5, 1.5, dn - top) * smooth(-1.5, 1.5, left - sb) * (dn < 700) * (sb > 170) * lit; return mix(c, c * np.array([0.92, 0.82, 0.83]), k), al
    return g


def patch(fn):
    """머리카락 틈으로 비치는 정수리 살색을 머리색으로 덮는다"""
    def g(c, p):
        c, al = fn(c, p); dn, bk = (TOP - p[..., 1]) / PXM, (NOSE - p[..., 2]) / PXM
        back = (SB(p) > np.interp(dn, [330, 455, 480, 520, 560], [346, 350, 362, 388, 405])) & (dn > 300) & (dn < 560) & (c.min(-1) > 120); c = mix(c, hexc("2e2745"), back.astype(float))      # 귀 뒤
        return mix(c, hexc("40365a"), ((dn < 300) & (bk > 200) & (c.mean(-1) > 130)).astype(float)), al
    return g


paint("Face_00_SKIN", patch(jawline(face))); put(EYEMAT, EYEPIC[0])
paint("HairBack_00_HAIR", patch(scalp)); bangs()
paint("Onepiece_00_CLOTH_01", jersey); J["materials"][prim("Onepiece_00_CLOTH_01")[4]]["alphaMode"] = "MASK"
paint("Onepiece_00_CLOTH_02", collar)
paint("Body_00_SKIN", patch(jawline(skin))); ear(CHEEK[0]); neckmat()

J["buffers"][0]["byteLength"] = len(B)
js = json.dumps(J, separators=(",", ":"), ensure_ascii=False).encode(); js += b" " * (-len(js) % 4); B += b"\0" * (-len(B) % 4)
open(a.dst, "wb").write(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(B)) + struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(B), 0x004E4942) + bytes(B))
print("저장", a.dst, len(B))
