#!/usr/bin/env python3
"""3D 선수의 앞얼굴을 컨셉아트(nds/art/ref/style_ok_sheet.png 의 4번 선수)에 맞춘다.
  python3 tools/blender/face.py 입력.glb 출력.glb 턱이매끈한첫모델.glb
턱: 양옆 볼살을 줄여 귀에서 턱 끝까지 갸름하게. 눈·눈썹: 피부와 눈알 판에 나뉘어 각도마다 어긋나던 것을, 얼굴 곡면을 따라가는 판 한 장에 새로 그린다."""
import io, json, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
d = open(sys.argv[1], "rb").read(); n = struct.unpack("<I", d[12:16])[0]; g = json.loads(d[20:20 + n]); B = bytearray(d[28 + n:])
CT = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}; NC = dict(SCALAR=1, VEC2=2, VEC3=3, VEC4=4, MAT4=16)


def view(i):
    c = g["accessors"][i]; v = g["bufferViews"][c["bufferView"]]; t = np.dtype(CT[c["componentType"]]); k = NC[c["type"]]
    return np.ndarray((c["count"], k), t, buffer=B, strides=(v.get("byteStride", 0) or t.itemsize * k, t.itemsize), offset=v.get("byteOffset", 0) + c.get("byteOffset", 0))


def push(b, **k):
    B.extend(bytes(-len(B) % 4)); g["bufferViews"].append(dict(buffer=0, byteOffset=len(B), byteLength=len(b), **k)); B.extend(b); return len(g["bufferViews"]) - 1


def accessor(a, ty, ct):
    a = np.ascontiguousarray(a.astype(CT[ct])); c = dict(bufferView=push(a.tobytes()), componentType=ct, count=len(a), type=ty)
    if ty == "VEC3": c.update(min=a.min(0).tolist(), max=a.max(0).tolist())
    g["accessors"].append(c); return len(g["accessors"]) - 1


def prim(name): return [p for m in g["meshes"] for p in m["primitives"] if name in g["materials"][p["material"]]["name"]]
def image_of(p): return g["images"][g["textures"][g["materials"][p["material"]]["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]]
def load(im): v = g["bufferViews"][im["bufferView"]]; o = v.get("byteOffset", 0); return Image.open(io.BytesIO(bytes(B[o:o + v["byteLength"]]))).convert("RGBA")
def store(im, p): f = io.BytesIO(); p.save(f, "PNG"); im["bufferView"] = push(f.getvalue()); im["mimeType"] = "image/png"


SKIN, EYE, NECK = prim("_Face_00_SKIN")[0], prim("EyeWhite")[0], prim("NeckFace")[0]
SKINC = (252, 237, 231)
P0 = view(SKIN["attributes"]["POSITION"]).copy(); I = view(SKIN["indices"])[:, 0].astype(int); used = np.unique(I)
DC, RR = .019, .073                                              # 눈 둘레 얼굴을 원통으로 본 축(뒤로 19mm)과 반지름
ang = lambda p: np.degrees(np.arctan2(np.abs(p[:, 0]), p[:, 2] + DC))

# ── 피부 그림에서 옛 눈·눈썹·입 지우기: 텍스처 점마다 얼굴의 어느 자리인지 구해서 자리로 고른다
im = image_of(SKIN); T = np.asarray(load(im)).copy(); H, W = T.shape[:2]; UV = view(SKIN["attributes"]["TEXCOORD_0"]); pos = np.full((H, W, 3), np.nan)
for t in I.reshape(-1, 3):
    u = UV[t] * (W, H); q = P0[t]; x0, y0 = np.maximum(0, np.floor(u.min(0) - 1)).astype(int); x1, y1 = np.ceil(u.max(0) + 1).astype(int)
    X, Y = np.meshgrid(np.arange(x0, min(x1, W)) + .5, np.arange(y0, min(y1, H)) + .5); a, b, c = u; D = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
    if abs(D) < 1e-9 or not X.size: continue
    l1 = ((X - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (Y - a[1])) / D; l2 = ((b[0] - a[0]) * (Y - a[1]) - (X - a[0]) * (b[1] - a[1])) / D; m = (l1 >= -.03) & (l2 >= -.03) & (l1 + l2 <= 1.03)
    pos[Y.astype(int)[m], X.astype(int)[m]] = q[0] + l1[m][:, None] * (q[1] - q[0]) + l2[m][:, None] * (q[2] - q[0])
x, y, z = np.abs(pos[..., 0]), pos[..., 1], pos[..., 2]; navy = np.abs(T[..., :3].astype(int) - (64, 54, 90)).sum(-1) < 60
navy = np.asarray(Image.fromarray(navy).convert("L").filter(ImageFilter.MinFilter(9)).filter(ImageFilter.MaxFilter(13))) > 0      # 머리카락 구역만 (눈썹 가장자리의 비슷한 색은 지운다)
old = np.asarray(Image.fromarray(np.abs(T[..., :3].astype(int) - SKINC).sum(-1) > 45).convert("L").filter(ImageFilter.MaxFilter(9))) > 0      # 살색과 다른 자리만 지워 볼의 옅은 색 변화를 남긴다
old2 = np.asarray(Image.fromarray(np.abs(T[..., :3].astype(int) - SKINC).sum(-1) > 22).convert("L").filter(ImageFilter.MaxFilter(9))) > 0
with np.errstate(invalid="ignore"):
    T[(y > 1.545) & (y < 1.618) & (z > -.005) & ~navy & old2] = (*SKINC, 255)
    T[(y > 1.500) & (y < 1.532) & (z > .02) & (x < .034) & old2] = (*SKINC, 255)
    T[(np.abs(y - (1.5203 + 5.0 * x ** 2)) < .00085 * np.clip(1.25 - x / .0135, 0, 1)) & (z > .03)] = (96, 56, 62, 255)      # 짧고 가는 입 선
with np.errstate(invalid="ignore"):                             # 코 밑 그늘과 아랫입술 밑 그늘
    T[(y > 1.5325) & (y < 1.5450) & (x < .009) & (z > .035)] = (*SKINC, 255)
    T[(((x / .0048) ** 2 + ((y - 1.5352 - 18 * x ** 2) / .0012) ** 2) < 1) & (z > .03)] = (226, 180, 172, 255)
    T[(((x / .0075) ** 2 + ((y - 1.5128) / .0011) ** 2) < 1) & (z > .03)] = (243, 216, 207, 255)
store(im, Image.fromarray(T))

# ── 눈 판: 얼굴 곡면에 매끈하게 맞춘 격자 (눈구멍은 둘레 높이로 메운다)
A0, A1, Z0, Z1 = 8.0, 64.0, 1.540, 1.602
q = P0[used]; a = ang(q); sel = (a > 4) & (a < 70) & (q[:, 1] > 1.535) & (q[:, 1] < 1.612) & (q[:, 2] > -.01); q, a = q[sel], a[sel]; r = np.hypot(q[:, 0], q[:, 2] + DC)
keep = np.ones(len(q), bool); basis = lambda a, h: np.stack([((a - 36) / 30) ** i * ((h - 1.574) / .03) ** j for i in range(5) for j in range(4) if i + j < 6], -1)
for _ in range(6):                                               # 눈구멍 안쪽으로 꺼진 점은 빼고 맞춘다
    co = np.linalg.lstsq(basis(a[keep], q[keep, 1]), r[keep], rcond=None)[0]; e = r - basis(a, q[:, 1]) @ co; keep = e > -.0007
print("눈 판 맞춤: 쓴 점", keep.sum(), "/", len(q), "오차(mm)", (np.abs(e[keep]).max() * 1000).round(2))
nu, nv = 30, 18; V, N, U, F = [], [], [], []
for s in (1, -1):
    b = len(V)
    for j in range(nv + 1):
        for i in range(nu + 1):
            aa = A0 + (A1 - A0) * i / nu; h = Z0 + (Z1 - Z0) * j / nv; rr = (basis(np.array([aa]), np.array([h])) @ co).item() + .0007; w = np.radians(aa)
            V.append((s * rr * np.sin(w), h, rr * np.cos(w) - DC)); N.append((s * np.sin(w), 0, np.cos(w))); U.append((i / nu, 1 - j / nv))
    for j in range(nv):
        for i in range(nu):
            k = b + j * (nu + 1) + i; t = [(k, k + 1, k + nu + 2), (k, k + nu + 2, k + nu + 1)]; F += t if s > 0 else [x_[::-1] for x_ in t]
at = EYE["attributes"]; J, Wt = view(at["JOINTS_0"]), view(at["WEIGHTS_0"]); k = int(view(EYE["indices"])[0, 0]); m = len(V)
print("눈 판 뼈", J[k], Wt[k])
EYE["attributes"] = dict(POSITION=accessor(np.array(V), "VEC3", 5126), NORMAL=accessor(np.array(N), "VEC3", 5126), TEXCOORD_0=accessor(np.array(U), "VEC2", 5126),
    JOINTS_0=accessor(np.repeat(J[k:k + 1], m, 0), "VEC4", g["accessors"][at["JOINTS_0"]]["componentType"]), WEIGHTS_0=accessor(np.repeat(Wt[k:k + 1], m, 0), "VEC4", g["accessors"][at["WEIGHTS_0"]]["componentType"]))
EYE["indices"] = accessor(np.array(F).reshape(-1, 1), "SCALAR", 5123)
for me in g["meshes"]:
    if "Face" in me["name"]:
        me.pop("weights", None)
        for p in me["primitives"]: p.pop("targets", None)

# ── 눈 그리기: e = 0 안쪽 눈꼬리 ~ 1 바깥 눈꼬리, h = 높이(mm, 1.550m 기준)
TW, TH, SS = 1536, 1200, 2; cv = Image.new("RGBA", (TW * SS, TH * SS), (*SKINC, 0)); dr = ImageDraw.Draw(cv); IN, OUT = 14.3, 43.0
px = lambda e, h: ((IN + (OUT - IN) * e - A0) / (A1 - A0) * TW * SS, (1 - (1.550 + h / 1000 - Z0) / (Z1 - Z0)) * TH * SS)
def curve(pts, k=60):                                            # 점들을 부드럽게 잇는다 (Catmull-Rom)
    p = np.array([pts[0]] + list(pts) + [pts[-1]], float); o = []
    for i in range(1, len(p) - 2):
        for t in np.linspace(0, 1, k, endpoint=i == len(p) - 3): o.append(.5 * (2 * p[i] + (p[i + 1] - p[i - 1]) * t + (2 * p[i - 1] - 5 * p[i] + 4 * p[i + 1] - p[i + 2]) * t * t + (3 * p[i] - p[i - 1] - 3 * p[i + 1] + p[i + 2]) * t ** 3))
    return np.array(o)
def stroke(pts, width, col):                                     # 굵기가 변하는 선. width: [(위치 0~1, mm)…]
    c = curve(pts); t = np.linspace(0, 1, len(c)); w = np.interp(t, *zip(*width)) / 1000 / (Z1 - Z0) * TH * SS
    for (e, h), r_ in zip(c, w): X, Y = px(e, h); dr.ellipse((X - r_ / 2, Y - r_ / 2, X + r_ / 2, Y + r_ / 2), fill=(*col, 255))
    for i in range(len(c) - 1): dr.line([px(*c[i]), px(*c[i + 1])], fill=(*col, 255), width=max(1, int(w[i])))
LID = [(-.10, 12.4), (.16, 14.6), (.48, 16.2), (.78, 17.8), (1.02, 20.4), (1.24, 23.8), (1.46, 27.2)]      # 눈꺼풀은 거의 수평, 바깥 속눈썹만 올라간다
hole = curve([(-.12, 4), (-.10, 33), (.5, 43), (1.2, 46), (1.6, 34), (1.5, 6), (.9, -4), (.3, -4), (-.12, 4)]); dr.polygon([px(*p) for p in hole], fill=(*SKINC, 255))
white = np.vstack([curve(LID[:5]), curve([(1.02, 20.4), (.99, 13), (.88, 6.2), (.64, 2.9), (.34, 2.6), (.10, 5.0), (-.10, 12.4)])]); dr.polygon([px(*p) for p in white], fill=(255, 253, 250, 255))
mask = Image.new("L", cv.size); ImageDraw.Draw(mask).polygon([px(*p) for p in white], fill=255); iris = Image.new("RGBA", cv.size); di = ImageDraw.Draw(iris)
def oval(c, rx, ry, col): a_, b_ = px(c[0] - rx, c[1] + ry), px(c[0] + rx, c[1] - ry); di.ellipse((*a_, *b_), fill=(*col, 255))
C = (.47, 9.7); oval(C, .232, 9.0, (62, 40, 46)); oval((C[0], C[1] - .2), .198, 8.0, (150, 102, 72)); oval((C[0], C[1] - 2.6), .150, 4.6, (190, 138, 92)); oval((C[0], C[1] + .8), .088, 4.6, (46, 30, 38)); oval((C[0] - .070, C[1] + 3.2), .036, 1.5, (255, 253, 250))      # 초상처럼 작고 진한 호박색
sh = Image.new("L", cv.size); ImageDraw.Draw(sh).polygon([px(*p) for p in np.vstack([curve(LID[:5]), curve(LID[:5])[::-1] - (0, 3.4)])], fill=60)      # 윗눈꺼풀 그늘
cv.paste(iris, (0, 0), Image.fromarray(np.minimum(np.asarray(mask), np.asarray(iris)[..., 3]))); cv.paste(Image.new("RGBA", cv.size, (112, 84, 92, 255)), (0, 0), Image.fromarray(np.minimum(np.asarray(sh), np.asarray(mask)))); dr = ImageDraw.Draw(cv)
stroke([(1.02, 19.6), (.99, 13), (.90, 6.6)], [(0, .75), (.6, .6), (1, .15)], (128, 104, 108))                                           # 바깥 눈꼬리에서 내려오는 가는 선
stroke([(.20, 2.4), (.47, 1.7), (.78, 2.9)], [(0, .1), (.5, .55), (1, .1)], (190, 150, 140))                                             # 아래 눈꺼풀
stroke([(p[0], p[1] + .4) for p in LID], [(0, 1.0), (.15, 3.2), (.5, 4.4), (.75, 4.2), (1, .3)], (30, 22, 34))                               # 윗선: 안쪽이 굵고 바깥이 가늘다
stroke([(.10, 20.6), (.48, 23.8), (.92, 26.6)], [(0, .1), (.5, .5), (1, .1)], (206, 160, 152))                                             # 쌍꺼풀
stroke([(-.12, 27.4), (.32, 30.8), (.82, 34.0), (1.32, 35.2)], [(0, 1.3), (.25, 3.0), (.65, 2.5), (1, .3)], (52, 38, 50))                    # 눈썹: 눈 가까이 곧고 진하게 (2026-12-22 새 초상 기준)
cv = cv.resize((TW, TH), Image.LANCZOS); a_ = cv.getchannel("A"); bg = Image.new("RGBA", cv.size, (*SKINC, 255)); bg.alpha_composite(cv); bg.putalpha(a_); cv = bg; store(image_of(EYE), cv); M = g["materials"][EYE["material"]]; M["alphaMode"] = "MASK"; M["alphaCutoff"] = .5; M["doubleSided"] = True
cv.save(sys.argv[2] + ".eye.png")
# 판에서 아무것도 안 그려진 칸은 잘라낸다 (투명해도 볼 살과 엇갈리면 외곽선 껍데기가 비친다)
al = np.asarray(cv.getchannel("A")); keepF = []
for t in F:
    q_ = np.array([U[k_] for k_ in t]); c0, c1 = (q_[:, 0].min() * TW, q_[:, 0].max() * TW); r0, r1 = (q_[:, 1].min() * TH, q_[:, 1].max() * TH)
    if al[max(0, int(r0)):int(r1) + 1, max(0, int(c0)):int(c1) + 1].max() > 8: keepF.append(t)
print("눈 판 칸", len(F), "→", len(keepF)); EYE["indices"] = accessor(np.array(keepF).reshape(-1, 1), "SCALAR", 5123)

# ── 턱: 앞에서 본 옆너비를 높이마다 정한 폭에 맞추고, 볼살과 턱 끝 사이 골을 편다. 옆너비(x)만 바꾸므로 옆모습 윤곽은 그대로다
ZS = [1.475, 1.489, 1.492, 1.4975, 1.505, 1.5125, 1.520, 1.535, 1.550, 1.565, 1.580]; HALF = [.0, .0080, .0128, .0222, .0338, .0418, .0486, .0550, .0592, .0616, .0648]      # 참고 모양(Tripo 정면)에 겹쳐 잰 폭
parts = prim("_Face_00_SKIN") + [NECK]; ids = [np.unique(view(p["indices"])[:, 0]).astype(int) for p in parts]; pts = [view(p["attributes"]["POSITION"])[i].copy() for p, i in zip(parts, ids)]; Q = np.vstack(pts)
key = {}; at_ = np.array([key.setdefault(tuple(np.round(q_, 4)), len(key)) for q_ in Q]); m_ = len(key); X = np.zeros((m_, 3)); X[at_] = Q       # 이음매에서 갈라진 점은 하나로
E_ = set(); off = 0
for p, i in zip(parts, ids):
    back = np.full(i.max() + 1, -1); back[i] = at_[off:off + len(i)]; off += len(i)
    for t in back[view(p["indices"])[:, 0].astype(int)].reshape(-1, 3): E_ |= {(t[0], t[1]), (t[1], t[2]), (t[2], t[0]), (t[1], t[0]), (t[2], t[1]), (t[0], t[2])}
E_ = np.array([e_ for e_ in E_ if e_[0] != e_[1]]); deg = np.maximum(1, np.bincount(E_[:, 0], minlength=m_))
# 옆모습을 다듬을 때 가운데 줄만 당겨져 턱이 배 앞머리처럼 날이 섰다. 처음 모델의 매끈한 턱에서 시작해,
# 가운데 줄(옆모습)·윗얼굴·목 아래는 다듬은 자리에 묶고 나머지 살은 그 차이를 부드럽게 나눠 따라가게 한다 (두 번 라플라시안)
import os; sys.path[:] = [p for p in sys.path if os.path.abspath(p or ".") != os.path.dirname(os.path.abspath(__file__))]      # 이 폴더의 inspect.py 가 파이썬 기본 모듈을 가린다
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import spsolve
d0 = open(sys.argv[3], "rb").read(); n0 = struct.unpack("<I", d0[12:16])[0]; g0 = json.loads(d0[20:20 + n0]); keep_ = (g, B); g, B = g0, bytearray(d0[28 + n0:])
BASE = np.zeros((m_, 3)); BASE[at_] = np.vstack([view(prim(k)[0]["attributes"]["POSITION"])[i].copy() for k, i in zip(("_Face_00_SKIN", "Body_00_SKIN"), ids)]); g, B = keep_      # 첫 모델은 목이 몸통 살에 붙어 있다 (점 번호는 같다)
top, bot = 1.546, 1.462; free = (X[:, 1] < top) & (X[:, 1] > bot) & (np.abs(BASE[:, 0]) > 3e-4) & (X[:, 2] > -.045) & ~((X[:, 1] > 1.509) & (np.abs(X[:, 0]) < .021) & (X[:, 2] > .01))      # 입 둘레는 다듬은 그대로
from collections import Counter
cnt = Counter(); o_ = 0                                          # 살이 끝나는 가장자리는 목 안에 숨은 원래 자리에 묶는다 (밖으로 나오면 외곽선이 끊긴다)
for p, i in zip(parts, ids):
    bk = np.full(i.max() + 1, -1); bk[i] = at_[o_:o_ + len(i)]; o_ += len(i)
    for t in bk[view(p["indices"])[:, 0].astype(int)].reshape(-1, 3): cnt.update(tuple(sorted((int(t[a]), int(t[b])))) for a, b in ((0, 1), (1, 2), (2, 0)) if t[a] != t[b])
rim = np.zeros(m_, bool); rim[[v_ for e_, c_ in cnt.items() if c_ == 1 for v_ in e_]] = True; print("가장자리 점", rim.sum(), "그중 묶은 점", (rim & free).sum()); free &= ~rim & ~((X[:, 1] > 1.536) & (X[:, 2] > -.012))      # 눈 판이 덮는 볼 윗부분도 그대로 (들어가면 판이 비친다)
Lp = diags(np.ones(m_)) - coo_matrix((1 / deg[E_[:, 0]], (E_[:, 0], E_[:, 1])), (m_, m_)).tocsr(); K = (Lp.T @ Lp).tocsr(); disp = X - BASE; fr, fx = np.where(free)[0], np.where(~free)[0]
A_ = K[fr][:, fr].tocsc(); R_ = K[fr][:, fx]
for c_ in range(3): disp[fr, c_] = spsolve(A_, -(R_ @ disp[fx, c_]))
X = BASE + disp
front = np.clip((X[:, 2] + .030) / .035, 0, 1); front = front * front * (3 - 2 * front); w = front * np.clip((1.565 - X[:, 1]) / .020, 0, 1) * np.clip((X[:, 1] - 1.470) / .014, 0, 1) * np.where(X[:, 1] > 1.526, np.clip((np.abs(X[:, 0]) - .016) / .014, 0, 1), 1)      # 코와 콧방울은 건드리지 않는다
skin_ = np.zeros(m_, bool); skin_[at_[:len(ids[0])]] = True; HS = np.arange(1.492, 1.5701, .002)
cur = np.array([np.abs(X[skin_ & (np.abs(X[:, 1] - h) < .003) & (X[:, 2] > -.02), 0]).max() for h in HS]); fac = np.clip(np.interp(HS, ZS, HALF) / cur, .6, 1.5); fac = np.convolve(np.pad(fac, 3, "edge"), np.array([1, 2, 3, 4, 3, 2, 1]) / 16, "valid")
print("높이별 폭 배율", fac[::4].round(2)); x = X[:, 0] * (1 + (np.interp(X[:, 1], HS, fac) - 1) * w)
# 귀 밑까지 포함해 정면에서 본 폭이 정한 값을 넘지 않게 부드럽게 누른다
cap = np.maximum(np.interp(X[:, 1], ZS, HALF), np.where(X[:, 2] < .0, .0315, 0)); a_ = np.abs(x); soft = np.where(a_ > .88 * cap, cap * (.88 + .12 * (1 - np.exp(-(a_ - .88 * cap) / (.12 * cap + 1e-9)))), a_)
wc = skin_ * np.clip((1.556 - X[:, 1]) / .014, 0, 1) * np.clip((X[:, 1] - 1.487) / .006, 0, 1) * np.clip((X[:, 2] + .060) / .015, 0, 1); x = np.sign(x) * (a_ + (soft - a_) * wc)
# 턱 끝: 가운데가 V 로 꺾이지 않게, 아래 윤곽을 둥근 곡선으로 옮긴다 (가운데 점의 높이는 그대로)
fr_ = skin_ & (X[:, 2] > .005); xs_ = np.arange(0, .0421, .002); lo = np.array([X[fr_ & (np.abs(np.abs(x) - h) < .0016), 1].min() for h in xs_]); lo = np.convolve(np.pad(lo, 1, "edge"), [.25, .5, .25], "valid"); y0 = X[fr_, 1].min(); lo[0] = y0
goal = y0 + np.interp(xs_, [0, .004, .008, .015, .022, .030, .040], [0, .0004, .0019, .0055, .0092, .0132, .0195]); ax_ = np.abs(x); now = np.interp(ax_, xs_, lo)
wy = np.clip(1 - (X[:, 1] - now) / .020, 0, 1) * np.clip((.042 - ax_) / .012, 0, 1) * np.clip((X[:, 2] + .002) / .014, 0, 1); wy = wy * wy * (3 - 2 * wy); X[:, 1] += (np.interp(ax_, xs_, goal) - now) * wy
print("턱 아래 윤곽 옮긴 양(mm)", ((goal - lo) * 1000).round(1)[::2])
off = 0
for p, i in zip(parts, ids):
    k_ = p["attributes"]["POSITION"]; v = view(k_); X[:, 0] = x; v[i] = X[at_[off:off + len(i)]]; off += len(i); g["accessors"][k_].update(min=v.min(0).tolist(), max=v.max(0).tolist())
# 턱 밑 그늘: 턱 끝에서 귀로 올라가는 곡선 바로 아래를 같은 그늘색으로 얇게 칠해 턱선이 귀 쪽까지 이어져 보이게 한다
X[:, 0] = x; tris = []; off = 0
for p, i in zip(parts, ids):
    back = np.full(i.max() + 1, -1); back[i] = at_[off:off + len(i)]; off += len(i); tris.append((view(p["indices"])[:, 0].astype(int).reshape(-1, 3), back))
for p, (t, back) in zip(parts, tris):
    im = image_of(p); T = np.asarray(load(im)).copy(); H, W = T.shape[:2]; UV = view(p["attributes"]["TEXCOORD_0"])
    for t_ in t:
        k_ = back[t_]; P_ = X[k_]
        if P_[:, 1].max() > 1.535 or P_[:, 1].min() < 1.462 or P_[:, 2].max() < -.030: continue
        u = UV[t_] * (W, H); lo = np.maximum(0, np.floor(u.min(0) - 1)).astype(int); hi = np.ceil(u.max(0) + 1).astype(int); X_, Y_ = np.meshgrid(np.arange(lo[0], min(hi[0], W)) + .5, np.arange(lo[1], min(hi[1], H)) + .5); a, b, c = u; D = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(D) < 1e-9 or not X_.size: continue
        l1 = ((X_ - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (Y_ - a[1])) / D; l2 = ((b[0] - a[0]) * (Y_ - a[1]) - (X_ - a[0]) * (b[1] - a[1])) / D; m = (l1 >= -.05) & (l2 >= -.05) & (l1 + l2 <= 1.05)
        mix = lambda q: q[0] + l1 * (q[1] - q[0]) + l2 * (q[2] - q[0]); y_, z_ = mix(P_[:, 1]), mix(P_[:, 2])
        jaw = np.interp(z_, [-.022, -.012, .0, .012, .025, .040], [1.5200, 1.5110, 1.5045, 1.5000, 1.4950, 1.4880]); thick = np.interp(z_, [-.022, .0, .012], [0, .009, .016]); m &= (y_ < jaw) & (y_ > jaw - thick)
        T[Y_[m].astype(int), X_[m].astype(int)] = (231, 187, 180, 255)
    store(im, Image.fromarray(T))
mo = prim("FaceMouth")[0]; mo["indices"] = accessor(np.zeros((3, 1)), "SCALAR", 5123)                                                     # 입 안은 안 쓴다

# ── 볼 바깥쪽에서 살이 눈 판보다 앞으로 나온 점은 판 바로 뒤(0.5mm)로 눌러, 둘이 엇갈려 눈구멍 테두리가 비치지 않게 한다
k_ = prim("_Face_00_SKIN")[0]["attributes"]["POSITION"]; v = view(k_); i = used[np.argsort(used)] if used.dtype != bool else np.where(used)[0]; q_ = v[i].copy(); aq = ang(q_); rq = np.hypot(q_[:, 0], q_[:, 2] + DC)
lim = basis(np.clip(aq, A0, A1), np.clip(q_[:, 1], Z0, Z1)) @ co + .0002; wq = np.clip((aq - 34) / 6, 0, 1) * np.clip((66 - aq) / 4, 0, 1) * np.clip((q_[:, 1] - 1.5405) / .003, 0, 1) * np.clip((1.604 - q_[:, 1]) / .004, 0, 1)
new = rq - np.clip(rq - lim, 0, .003) * wq; print("판 뒤로 누른 점", int((rq - new > 1e-5).sum()), "가장 많이(mm)", ((rq - new).max() * 1000).round(2))
q_[:, 0] *= new / rq; q_[:, 2] = (q_[:, 2] + DC) * new / rq - DC; v[i] = q_; g["accessors"][k_].update(min=v.min(0).tolist(), max=v.max(0).tolist())
# ── 목덜미 머리 경계: 그림의 남색·살색 경계가 계단이라 톱니처럼 보였다. 경계를 매끈하게 펴고 부드럽게 섞는다
im = image_of(NECK); T = np.asarray(load(im)).copy(); rgb = T[..., :3].astype(int); hair_ = (rgb[..., 2] > rgb[..., 1] + 18) & (rgb[..., 2] > rgb[..., 0] + 6) & (rgb.sum(-1) < 330); flesh = rgb[..., 0] > 200
f_ = lambda m_, r_: np.asarray(Image.fromarray(m_.astype(np.uint8) * 255).filter(r_)) > 0
h1 = Image.fromarray(hair_.astype(np.uint8) * 255); a_ = np.asarray(h1.filter(ImageFilter.GaussianBlur(7))).astype(float) / 255; a_ = np.clip((a_ - .5) / .16 + .5, 0, 1)
band = f_(hair_, ImageFilter.MaxFilter(17)) & f_(flesh, ImageFilter.MaxFilter(17)) & (hair_ | flesh); hc = np.median(rgb[hair_ & band], 0)
ok = (rgb[..., 0] > 244) & (rgb[..., 2] > 212); from scipy.ndimage import uniform_filter; bl = lambda a: uniform_filter(a.astype(float), 49); den = bl(ok * 1.0); fc = np.stack([bl(rgb[..., k] * ok) / np.maximum(den, 1e-4) for k in range(3)], -1); band &= den > .01      # 바로 옆 피부색 (쓰이지 않는 빈 곳의 주황색은 뺀다)
T[band, :3] = (hc * a_[..., None] + fc * (1 - a_[..., None]))[band].round().astype(np.uint8); store(im, Image.fromarray(T)); print("목덜미 경계 편 점", int(band.sum()))

# ── 귀: 얇은 판에 그림을 붙인 것이라 앞에서 보면 종잇장이었다. 귓바퀴가 도톰하고 안이 파인 입체로 새로 만든다 (치수는 Tripo 정면에 겹쳐 잰 값)
EAR = np.array([(-2, 1567), (-2, 1577), (-6, 1587), (-14, 1592.5), (-24, 1592.5), (-32, 1587), (-35.5, 1578), (-33.5, 1567), (-27, 1557), (-19, 1549.5), (-11.5, 1546), (-5.5, 1548.5), (-3, 1556)], float) / 1000      # (앞뒤 z, 높이 y). 위가 넓고 귓불로 갈수록 좁아진다
c_ = np.vstack([EAR[-1:], EAR, EAR[:2]]); NT, EC = 48, np.array([-.0170, 1.5710]); o_ = []
for i in range(1, len(c_) - 2):
    for t in np.linspace(0, 1, 12, endpoint=False): o_.append(.5 * (2 * c_[i] + (c_[i + 1] - c_[i - 1]) * t + (2 * c_[i - 1] - 5 * c_[i] + 4 * c_[i + 1] - c_[i + 2]) * t * t + (3 * c_[i] - c_[i - 1] - 3 * c_[i + 1] + c_[i + 2]) * t ** 3))
o_ = np.array(o_); th = np.unwrap(np.arctan2(o_[:, 1] - EC[1], o_[:, 0] - EC[0])); k_ = np.argsort(th % (2 * np.pi)); TT = np.arange(NT) * 2 * np.pi / NT; RT = np.interp(TT, (th % (2 * np.pi))[k_], np.hypot(*(o_ - EC).T)[k_], period=2 * np.pi)
back_ = np.clip((.35 - np.cos(TT)) / .6, 0, 1) * np.clip((np.sin(TT) + .95) / .5, 0, 1); back_ = back_ * back_ * (3 - 2 * back_)      # 귓바퀴 말림은 위와 뒤에만, 귓불과 앞쪽은 밋밋하게
RHO = np.array([0, .16, .30, .42, .52, .62, .71, .79, .86, .93, .98, 1.0]); UP = np.interp(RHO, [0, .30, .44, .58, .74, .86, .95, 1.0], [-1.2, -1.0, .1, .7, -.3, 1.9, 1.8, .5]) / 1000; LOW = np.interp(RHO, [0, .30, .46, .8, 1.0], [-1.2, -.9, .1, .6, -.2]) / 1000
def ear_x(z, y): b_ = np.clip(-.004 - z, 0, None); h_ = np.clip((y - 1.545) / .032, 0, 1); h_ = h_ * h_ * (3 - 2 * h_); return .0655 - .0020 * (1 - h_) + (.22 + .50 * h_) * b_ - 4.5 * h_ * b_ ** 2 - .0040 * np.clip((z + .0065) / .0045, 0, 1)      # 뒤로 갈수록 바깥으로 벌어지되 귓불은 턱 쪽으로 붙고, 앞 가장자리는 얼굴 안으로 묻는다
V_, U_, F_ = [], [], []
for side in (0, 1):                                              # 앞면과 뒷면
    for j, r in enumerate(RHO):
        for i in range(NT):
            z = EC[0] + r * RT[i] * np.cos(TT[i]); y = EC[1] + r * RT[i] * np.sin(TT[i]); dx = back_[i] * UP[j] + (1 - back_[i]) * LOW[j]
            V_.append((ear_x(z, y) + (dx if side == 0 else -.0046 * np.sqrt(max(0, 1 - r * r)) - .0008), y, z)); U_.append(((z + .045) / .050, (1.600 - y) / .060))
    for j in range(len(RHO) - 1):
        for i in range(NT):
            a0 = side * len(RHO) * NT + j * NT + i; a1 = side * len(RHO) * NT + j * NT + (i + 1) % NT; q4 = [(a0, a1, a1 + NT), (a0, a1 + NT, a0 + NT)]; F_ += q4 if side == 0 else [t[::-1] for t in q4]
e0, e1 = (len(RHO) - 1) * NT, (2 * len(RHO) - 1) * NT; F_ += [t for i in range(NT) for t in ((e0 + i, e0 + (i + 1) % NT, e1 + (i + 1) % NT), (e0 + i, e1 + (i + 1) % NT, e1 + i))]
F_ = [tuple(int(v_) - int(v_) % NT if int(v_) // NT in (0, len(RHO)) else int(v_) for v_ in t) for t in F_]; F_ = [t for t in F_ if len(set(t)) == 3]      # 한가운데 겹친 점은 하나로 (외곽선 껍데기가 꼬여 검은 얼룩이 됐다)
V_, U_, F_ = np.array(V_), np.array(U_), np.array(F_); n_ = np.cross(V_[F_[:, 1]] - V_[F_[:, 0]], V_[F_[:, 2]] - V_[F_[:, 0]]); mid = V_[F_].mean(1); sgn = np.sign((n_[:, 0])[: (len(RHO) - 1) * NT].sum())
if sgn < 0: F_ = F_[:, ::-1]; n_ = -n_
N_ = np.zeros_like(V_); [np.add.at(N_, F_[:, k], n_) for k in range(3)]; N_ /= np.linalg.norm(N_, axis=1, keepdims=True) + 1e-12
VV = np.vstack([V_, V_ * (-1, 1, 1)]); NN = np.vstack([N_, N_ * (-1, 1, 1)]); UU = np.vstack([U_, U_]); FF = np.vstack([F_, F_[:, ::-1] + len(V_)])
ES = 1000; ei = Image.new("RGBA", (ES, int(ES * 1.2)), (*SKINC, 255)); de = ImageDraw.Draw(ei); ep = lambda z, y: ((z + .045) / .050 * ES, (1.600 - y) / .060 * ES * 1.2)
ring = lambda r, t0, t1: [ep(EC[0] + r_ * np.interp(t, TT, RT, period=2 * np.pi) * np.cos(t), EC[1] + r_ * np.interp(t, TT, RT, period=2 * np.pi) * np.sin(t)) for t, r_ in zip(np.linspace(t0, t1, 60), np.broadcast_to(r, 60))]
def blob(p_):                                                     # 점들을 부드럽게 잇는 닫힌 곡선
    p_ = np.array(p_) / 1000; n0 = len(p_); return [ep(*(EC + .5 * (2 * p_[i] + (p_[(i + 1) % n0] - p_[i - 1]) * t + (2 * p_[i - 1] - 5 * p_[i] + 4 * p_[(i + 1) % n0] - p_[(i + 2) % n0]) * t * t + (3 * p_[i] - p_[i - 1] - 3 * p_[(i + 1) % n0] + p_[(i + 2) % n0]) * t ** 3))) for i in range(n0) for t in np.linspace(0, 1, 10, endpoint=False)]
w_ = np.sin(np.linspace(0, np.pi, 60)) ** .7                      # 귓바퀴 밑 그늘: 가운데가 도톰하고 양 끝이 뾰족한 초승달
de.polygon(ring(.77, .70, 3.95) + ring((.77 - .25 * w_)[::-1], 3.95, .70), fill=(244, 206, 199))
de.polygon(blob([(7.5, 5.2), (2.5, 7.6), (-4.0, 6.0), (-7.4, .2), (-7.0, -6.6), (-3.4, -12.2), (1.4, -13.0), (4.4, -9.6), (3.8, -5.2), (6.0, -.8)]), fill=(236, 190, 182))      # 귓구멍 둘레. 앞쪽 오목한 데가 귀구슬
de.polygon(blob([(4.6, 1.4), (1.0, 3.0), (-2.8, .6), (-4.0, -4.0), (-1.8, -9.0), (1.6, -9.4), (2.2, -5.0)]), fill=(222, 170, 164))
ei = ei.filter(ImageFilter.GaussianBlur(4)); de = ImageDraw.Draw(ei)
for q_, (r_, t0, t1) in enumerate([(.77, .70, 3.95)]):            # 귓바퀴 안쪽 선: 양 끝으로 갈수록 가늘게
    pts = ring(r_, t0, t1); [de.ellipse((x_ - h_, y_ - h_, x_ + h_, y_ + h_), fill=(120, 78, 84)) for a_, b_, k_ in zip(pts, pts[1:], range(59)) for u_ in np.linspace(0, 1, 12) for x_, y_, h_ in [(a_[0] + (b_[0] - a_[0]) * u_, a_[1] + (b_[1] - a_[1]) * u_, .8 + 3.6 * np.sin((k_ + u_) / 59 * np.pi))]]
# 귀 뒤 머리: 귀와 뒷머리 사이가 비어 목 살과 검은 가시가 비쳤다. 귀 밑에서 뒷머리 속까지 덮는 머리카락 면을 잇는다
hb = prim("HairBack")[0]; ha = hb["attributes"]; HP = view(ha["POSITION"]).astype(float); YR, ZR = np.linspace(0, 1, 9), np.linspace(0, 1, 9); hp_ = []
for v_ in YR:
    for u_ in ZR:
        z = -.0160 - .0260 * u_; y = 1.5840 + (1.5470 - .0030 * u_ - 1.5840) * v_
        x0 = np.interp(y, [1.546, 1.549, 1.556, 1.565, 1.580], [.0555, .0570, .0590, .0610, .0630]); x1 = np.interp(y, [1.543, 1.547, 1.553, 1.563, 1.572, 1.582], [.0500, .0530, .0580, .0635, .0675, .0690]); hp_.append((x0 + (x1 - x0) * u_ + .0030 * np.sin(np.pi * min(1, u_ + .12)) * min(1, v_ * 1.6), y, z))
hp_ = np.array(hp_); n9 = 9; hf = np.array([t for a_ in range(8) for b_ in range(8) for t in ((a_ * n9 + b_, a_ * n9 + b_ + 1, (a_ + 1) * n9 + b_ + 1), (a_ * n9 + b_, (a_ + 1) * n9 + b_ + 1, (a_ + 1) * n9 + b_))])
nf = np.cross(hp_[hf[:, 1]] - hp_[hf[:, 0]], hp_[hf[:, 2]] - hp_[hf[:, 0]])
if nf[:, 0].sum() < 0: hf = hf[:, ::-1]; nf = -nf
hn = np.zeros_like(hp_); [np.add.at(hn, hf[:, k], nf) for k in range(3)]; hn /= np.linalg.norm(hn, axis=1, keepdims=True); n0_ = len(HP); I0 = view(hb["indices"]).reshape(-1, 3).astype(int); new_ = {}
him = np.asarray(load(image_of(hb))); uv_ = view(ha["TEXCOORD_0"]) % 1; ALF = him[(uv_[:, 1] * him.shape[0]).astype(int) % him.shape[0], (uv_[:, 0] * him.shape[1]).astype(int) % him.shape[1], 3]; k = int(np.argmin(np.linalg.norm(HP - np.array([.0676, 1.5669, -.0390]), axis=1))); print("빌리던 자리 투명도", ALF[k], "불투명 점", int((ALF >= 250).sum()), "/", len(ALF))
for an_, ai_ in ha.items():
    A_ = view(ai_); c_ = g["accessors"][ai_]; add = []
    for sx in (1, -1):
        k = int(np.argmin(np.linalg.norm(HP - np.array([.0676 * sx, 1.5669, -.0390]), axis=1) + (ALF < 250)))      # 색을 빌려 올 점: 그림이 불투명한 곳만 (반투명이면 살이 점점이 비친다)
        add.append(hp_ * (sx, 1, 1) if an_ == "POSITION" else hn * (sx, 1, 1) if an_ == "NORMAL" else np.repeat(A_[k:k + 1], len(hp_), 0))
    new_[an_] = accessor(np.vstack([A_] + add), c_["type"], c_["componentType"])
hb["attributes"] = new_; hb["indices"] = accessor(np.vstack([I0, hf + n0_, hf[:, ::-1] + n0_ + len(hp_)]).reshape(-1, 1), "SCALAR", 5125); hb.pop("targets", None); print("귀 뒤 머리 점", 2 * len(hp_))
ear = prim("EarFace")[0]; at = ear["attributes"]; J, Wt = view(at["JOINTS_0"]), view(at["WEIGHTS_0"]); k = int(view(ear["indices"])[0, 0]); m = len(VV); cj, cw = (g["accessors"][at[n_]]["componentType"] for n_ in ("JOINTS_0", "WEIGHTS_0")); J, Wt = np.repeat(J[k:k + 1], m, 0), np.repeat(Wt[k:k + 1], m, 0)
ear["attributes"] = dict(POSITION=accessor(VV, "VEC3", 5126), NORMAL=accessor(NN, "VEC3", 5126), TEXCOORD_0=accessor(UU, "VEC2", 5126), JOINTS_0=accessor(J, "VEC4", cj), WEIGHTS_0=accessor(Wt, "VEC4", cw)); ear["indices"] = accessor(FF.reshape(-1, 1), "SCALAR", 5123)
store(image_of(ear), ei); M = g["materials"][ear["material"]]; M["name"] = "EarSolidFace_00_SKIN"; M["alphaMode"] = "OPAQUE"; M.pop("alphaCutoff", None); print("귀", m, "점", len(FF), "면, 바깥 폭(mm)", (VV[:, 0].max() * 1000).round(1))

g["buffers"][0]["byteLength"] = len(B); j = json.dumps(g, separators=(",", ":"), ensure_ascii=False).encode(); j += b" " * (-len(j) % 4); B.extend(bytes(-len(B) % 4))
open(sys.argv[2], "wb").write(struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(B)) + struct.pack("<II", len(j), 0x4E4F534A) + j + struct.pack("<II", len(B), 0x004E4942) + B); print("저장", sys.argv[2])
