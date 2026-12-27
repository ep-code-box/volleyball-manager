"""3D 선수의 머리 모양 (toon.py 의 job "hair"). 기준 그림: nds/art/hair/hairparts.png
  bob 단발 · short 짧은 묶음 · bun 똥머리 · long 긴 묶음(원래 모델) · braid 땋은 머리
앞머리·얼굴 둘레는 그대로 두고, 묶은 다발(긴 조각 다섯)만 바꾼다. 가닥은 원래 모델처럼 납작한 다발을 겹쳐 만들어 같은 선이 그려진다."""
import math
import bmesh
from mathutils import Matrix, Vector
ROOT = Vector((0, .112, 1.655))                       # 묶은 자리
CHAIN = [("J_Bip_C_Head", 1.655), ("J_Sec_Hair2_03", 1.555), ("J_Sec_Hair3_03", 1.435), ("J_Sec_Hair4_03", 1.305), ("J_Sec_Hair5_03", 1.149)]


def islands(me):
    par = list(range(len(me.vertices)))
    def f(x):
        while par[x] != x: par[x] = par[par[x]]; x = par[x]
        return x
    key = {}
    for v in me.vertices:
        k = tuple(round(c, 5) for c in v.co)
        if k in key: par[f(v.index)] = f(key[k])
        else: key[k] = v.index
    for p in me.polygons:
        for v in p.vertices[1:]: par[f(v)] = f(p.vertices[0])
    g = {}
    for v in me.vertices: g.setdefault(f(v.index), []).append(v.index)
    return list(g.values())


def strand(path, width, thick, out, n=10, bend=0):
    """납작한 다발 하나: path(0~1)→자리, width·thick(0~1)→반너비·반두께, out(0~1)→바깥 방향, bend→두상에 감기는 정도(1/반지름). (점, 면)"""
    V, F = [], []; N = 22
    for i in range(N + 1):
        t = i / N; p = path(t); d = (path(min(1, t + .01)) - path(max(0, t - .01))).normalized(); o = out(t); o = (o - d * o.dot(d)).normalized(); s = d.cross(o)
        for k in range(n):
            a = 2 * math.pi * k / n; c_ = math.cos(a) * width(t); V.append(p + s * c_ + o * (math.sin(a) * thick(t) - bend * c_ * c_ / 2))
    for i in range(N):
        for k in range(n): F.append((i * n + k, i * n + (k + 1) % n, (i + 1) * n + (k + 1) % n, (i + 1) * n + k))
    F += [tuple(range(n))[::-1], tuple(range(N * n, N * n + n))]
    return V, F


def blob(c, r, stretch=(1, 1, 1), nu=20, nv=12):
    V, F = [], []
    for j in range(nv + 1):
        b = math.pi * j / nv
        for i in range(nu): a = 2 * math.pi * i / nu; V.append(c + Vector((r * math.sin(b) * math.cos(a) * stretch[0], r * math.sin(b) * math.sin(a) * stretch[1], r * math.cos(b) * stretch[2])))
    for j in range(nv):
        for i in range(nu): F.append((j * nu + i, j * nu + (i + 1) % nu, (j + 1) * nu + (i + 1) % nu, (j + 1) * nu + i))
    return V, F


def bob(end=(1.470, .005), top=(1.474, .007), curl_=1.0, ear=76):
    """end·top 안·바깥 가닥이 끝나는 높이와 들쭉날쭉한 폭, curl_ 끝이 안으로 말리는 정도(음수면 바깥으로 뻗는다), ear 귀 위 가닥이 내려오는 각도"""
    C = Vector((0, .022, 1.598)); R = (.083, .102, .0865); parts = []
    ease = lambda t: t * t * (3 - 2 * t)
    def one(phi, lift, end, w, curl):
        s, c = math.sin(phi), math.cos(phi)
        def path(t):
            T = .56                                   # 앞 절반은 머리통을 타고 내려오고 나머지는 곧게 떨어진다
            if t < T:
                a = math.radians(6 + 90 * t / T); return C + Vector(((R[0] + lift) * math.sin(a) * s, (R[1] + lift) * math.sin(a) * c, (R[2] + lift) * math.cos(a)))
            u = (t - T) / (1 - T); p = path(T - 1e-6); q = 1 + .06 * math.sin(math.pi * u * .8) - curl_ * curl * u * u
            return Vector((p.x * q, C.y + (p.y - C.y) * q, p.z + (end - p.z) * u))
        out = lambda t: Vector((s * .9, c, .25 if t < .4 else 0)) if t > .12 else Vector((s * .3, c * .3, 1))
        wid = lambda t: w * (.35 + .65 * ease(min(1, t / .45))) * (1 if t < .72 else max(.03, 1 - ((t - .72) / .28) ** 1.7))
        parts.append(strand(path, wid, lambda t: .0060 * min(1, .25 + t * 2.2) * (1 if t < .8 else max(.1, 1 - (t - .8) / .2)), out))
    for i in range(13): one(math.radians(-76 + 152 * i / 12), .000, end[0] + end[1] * (i % 2), .023, .10)
    for i in range(9): one(math.radians(-70 + 140 * i / 8), .0045, top[0] + top[1] * ((i * 7) % 3), .0165, .04)
    for q in (-1, 1):                                  # 귀 위: 앞머리와 사이가 비지 않게 짧은 가닥으로 잇는다
        for i, p in enumerate((86, 98, 110)):
            a0 = math.radians(q * p); path = lambda t, a0=a0, i=i: C + Vector(((R[0] + .001) * math.sin(math.radians(8 + (ear - 2 * i) * t)) * math.sin(a0), (R[1] - .012 * i) * math.sin(math.radians(8 + (ear - 2 * i) * t)) * math.cos(a0), (R[2] + .001) * math.cos(math.radians(8 + (ear - 2 * i) * t))))
            parts.append(strand(path, lambda t: .018 * (.35 + .65 * min(1, t * 2)) * (1 if t < .75 else max(.05, 1 - ((t - .75) / .25) ** 1.6)), lambda t: .0055 * min(1, .2 + 2 * t), lambda t, path=path: path(t) - C))
    return parts


def bun():
    ax = Vector((0, .88, .47)).normalized(); c = ROOT + ax * .034; R = .051; parts = [blob(c, R * .80)]
    e1 = Vector((1, 0, 0)); e2 = ax.cross(e1)
    for i in range(7):                                 # 귤 조각처럼 한쪽 끝에서 다른 끝으로 감긴 다발
        a0 = 2 * math.pi * i / 7
        def ray(t, a0=a0): b = math.pi * (.06 + .88 * t); a = a0 + 1.5 * t; return (e1 * math.cos(a) + e2 * math.sin(a)) * math.sin(b) - ax * math.cos(b)
        parts.append(strand(lambda t, r=ray: c + r(t) * R * .70, lambda t: .004 + .0215 * math.sin(math.pi * min(1, max(0, t))) ** .8, lambda t: .0185, ray))
    parts.append(strand(lambda t: ROOT + (e1 * math.cos(6.2 * t) + e2 * math.sin(6.2 * t)) * .021 + ax * .004, lambda t: .006, lambda t: .005, lambda t: ax))
    return parts


def braid(root=ROOT, L=.50, out=(.020, .055)):
    parts = []
    def axis(u): return root + Vector((0, out[0] + out[1] * math.sin(min(1, u * 2.2) * math.pi / 2) - .030 * u, .012 * math.sin(min(1, u * 8) * math.pi) - L * u ** 1.05))
    for k in range(3):                                 # 세 갈래를 번갈아 엮는다
        ph = 2 * math.pi * k / 3; fat = lambda u: .021 * (1 - .35 * u)
        path = lambda t, ph=ph: axis(t) + Vector((fat(t) * .95 * math.sin(9.5 * math.pi * t + ph), fat(t) * .62 * math.sin(19 * math.pi * t + 2 * ph), 0)) * min(1, t * 14 + .2)
        V, F = [], []
        n, N = 9, 110
        for i in range(N + 1):
            t = i / N; p = path(t); d = (path(min(1, t + .004)) - path(max(0, t - .004))).normalized(); o = Vector((1, 0, 0)); o = (o - d * o.dot(d)).normalized(); s = d.cross(o); r = .0135 * (1 - .35 * t) * min(1, .5 + t * 12)
            for j in range(n): a = 2 * math.pi * j / n; V.append(p + (s * math.cos(a) + o * math.sin(a)) * r)
        for i in range(N):
            for j in range(n): F.append((i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j))
        F += [tuple(range(n))[::-1], tuple(range(N * n, N * n + n))]; parts.append((V, F))
    e = axis(1.0)
    parts.append(blob(e, .0125, (1, 1, .8), 12, 8))
    for a in (-.5, 0, .5): parts.append(strand(lambda t, a=a: e + Vector((a * .022 * math.sin(t * 2.6), .004 + .006 * t, -.075 * t)), lambda t: max(.0008, .010 * math.sin(math.pi * min(1, .25 + .75 * t))), lambda t: max(.0008, .007 * (1 - t)), lambda t: Vector((0, 1, 0)), 8))
    return parts


def short(root=ROOT, drop=1.0, back=1.0):
    """짧은 묶음: 묶은 자리에서 뒤로 살짝 솟았다가 목덜미 높이로 떨어지는 다발 아홉"""
    parts = []
    for i, (x, far, end, w) in enumerate([(0, .098, -.205, .027), (-.5, .090, -.200, .025), (.5, .090, -.195, .025), (-1, .074, -.180, .021), (1, .074, -.185, .021), (-.35, .062, -.190, .022), (.35, .060, -.180, .022), (-.7, .108, -.165, .014), (.65, .110, -.175, .014)]):
        def path(t, x=x, far=far, end=end): return root + Vector((x * .030 * math.sin(math.pi * min(1, .12 + t * .75)), back * far * math.sin(min(1, t * 1.5) * math.pi / 2) - .014 * max(0, t - .6) / .4, .030 * math.sin(math.pi * min(1, t * 2.6)) + drop * end * t ** 1.7))
        def wid(t, w=w): return w * (.30 + .70 * min(1, t / .35)) * (1 if t < .55 else max(.02, 1 - ((t - .55) / .45) ** 1.35))
        parts.append(strand(path, wid, lambda t: .010 * (1 if t < .6 else max(.08, 1 - (t - .6) / .4)), lambda t, x=x: Vector((x * .5, .8, .5))))
    parts.append(tie(root)); return parts


def tie(root=ROOT):
    ax = Vector((0, .75, .35)).normalized(); e1 = Vector((1, 0, 0)); e2 = ax.cross(e1)
    return strand(lambda t: root + ax * .012 + (e1 * math.cos(6.2 * t) + e2 * math.sin(6.2 * t)) * .017, lambda t: .007, lambda t: .005, lambda t: e1 * math.cos(6.2 * t) + e2 * math.sin(6.2 * t), 8)


def spin(parts, root, deg):
    """묶은 자리를 중심으로 수평으로 돌린다 (양갈래)"""
    M = Matrix.Rotation(math.radians(deg), 3, "Z"); return [([root + M @ (p - root) for p in V], F) for V, F in parts]


def twin():
    o = []
    for q in (-1, 1): r = Vector((q * .066, .062, 1.640)); o += spin(short(r, 1.25), r, -q * 52)
    return o


CROP = dict(end=(1.552, .005), top=(1.560, .009), curl_=2.2, ear=58)      # 숏컷: 귀가 드러나고 목덜미가 짧다
# 머리 모양 (2026-12-27 사용자 "헤어스타일도 더 늘리고 / 숏컷도 필요하다"). 번호는 source/look.c 의 표와 같다: 이름, 묶은 모양, 앞머리, 흔들리는 다발인가
STYLES = [("bob", bob, "full", 0), ("short", short, "swept", 1), ("bun", bun, "curtain", 0), ("long", list, "part", 1), ("braid", braid, "curtain", 1),
          ("bobcenter", bob, "curtain", 0), ("bobswept", bob, "swept", 0), ("bunslick", bun, None, 0), ("bunlocks", bun, "locks", 0), ("ponybangs", short, "full", 1), ("longbangs", list, "full", 1), ("longsweep", list, "sweep", 1),
          ("crop", lambda: bob(**CROP), "swept", 0), ("spiky", lambda: bob((1.535, .007), (1.548, .014), -1.3, 62), "full", 0), ("cropback", lambda: bob(**CROP), None, 0),
          ("half", lambda: bob((1.405, .006), (1.412, .009)) + short(ROOT + Vector((0, .004, -.005)), .75), "curtain", 0), ("low", lambda: short(Vector((0, .098, 1.535)), 1.45, .62), "part", 1), ("twin", twin, "full", 1)]
SHAPE = {n: (f, w) for n, f, _, w in STYLES}; BANGS = {n: b for n, _, b, _ in STYLES}


def fringe(kind):
    """앞머리 (원래 올려 넘긴 머리 위에 덧댄다). full 일자 · swept 옆으로 넘김 · curtain 가운데 가르마 · locks 귀 앞 옆머리 · roll 말아 넘김 · sweep 옆 가르마 · part 가르마에서 양쪽 물결"""
    C = Vector((0, .022, 1.598)); R = (.0795, .0905, .0865); parts = []
    def on(phi, th, lift): a, p = math.radians(th), math.radians(phi); return C + Vector(((R[0] + lift) * math.sin(a) * math.sin(p), -(R[1] + lift) * math.sin(a) * math.cos(p), (R[2] + lift) * math.cos(a)))
    def one(phi, th, w, lift=.003, tip=.62, drop=0.0, st=.45, bend=0, fat=.0042, sink=0):
        def path(t): q = on(phi(t), th(t), lift * min(1, t * 4) if not sink else (lift + sink) * min(1, t * 14) - sink); return q - Vector((0, 0, drop * max(0, (t - .55) / .45) ** 1.2))
        wid = lambda t: w * (st + (1 - st) * min(1, t / .3)) * (1 if t < tip else max(.03, 1 - ((t - tip) / (1 - tip)) ** 1.5))
        parts.append(strand(path, wid, lambda t: fat * min(1, .2 + t * 3) * (1 if t < .8 else max(.1, 1 - (t - .8) / .2)), lambda t: path(t) - C, 10 if not bend else 18, bend))
    PART = -12.8                                       # 가르마는 한쪽으로 17mm 치우친다
    if kind == "full":
        for i in range(9):
            p = -62 + 124 * i / 8; one(lambda t, p=p: p * (.72 + .28 * t), lambda t, i=i: 12 + (78 + 1.5 * (i % 2) + (6 if i in (0, 8) else 0)) * t, .0165, .003 + .0012 * (i % 2), .87)
        for q in (-1, 1): one(lambda t, q=q: q * (62 + 14 * t), lambda t: 20 + 76 * t, .0105, .005, .6, .030)
    if kind == "swept":
        for i in range(6): one(lambda t, i=i: 34 - (30 + 13 * i) * t ** .9, lambda t, i=i: 9 + (93 - 4.5 * abs(i - 4)) * t ** 1.05, .0165, .003 + .0013 * i, .66, .006 * max(0, i - 2))
        for i in range(2): one(lambda t, i=i: 36 + (26 + 14 * i) * t, lambda t, i=i: 9 + (78 + 8 * i) * t, .0125, .004, .6, .012 * i)
    if kind == "curtain":
        for q in (-1, 1):
            for i in range(4): one(lambda t, i=i, q=q: q * (3 + (40 + 13 * i) * t ** 1.25), lambda t, i=i: 10 + (74 + 7 * i) * t, .0135, .0065 - .0012 * i, .55, .010 * i)
    if kind == "roll":                                 # 컨셉아트 4번: 이마 위에서 도톰하게 말려 귀 뒤로 넘어간다
        for q in (-1, 1):
            for i in range(2): one(lambda t, q=q: q * (-4 + 158 * t), lambda t, i=i: 60 - 13 * i + (22 - 2 * i) * math.sin(math.pi * t) ** .8, .0150, .0050 + .0012 * i, .45)
    if kind == "part":                                 # Tripo 로 뽑은 머리를 보고 맞춤: 가르마에서 양쪽으로 크게 물결치듯 귀 위를 지나 묶은 자리로 모인다
        import numpy as np                             # 앞머리 아랫선: 가르마에서 잰 각도 → 정수리에서 내려온 각도 (정면 사진에 겹쳐 잰 값)
        EDGE = {-1: ([0, 13, 28, 41, 67, 95, 130, 160], [71, 76, 84, 91, 95, 94, 82, 62]), 1: ([0, 13, 27, 44, 62, 84, 110, 140, 180], [71, 75, 83, 92.5, 98, 98, 93, 82, 60])}
        for q in (-1, 1):
            end = EDGE[q][0][-1]; co = np.polyfit(*EDGE[q], 5); edge = lambda d, co=co: float(np.polyval(co, d))
            one(lambda t, q=q, end=end: PART + q * (-2 + (end + 2) * t), lambda t, end=end, edge=edge: max(12, edge(end * t) - 17 * (1 - .55 * t ** 2)), .0265, .0012, .72, 0.0, .85, 12, .0024, .0022)      # 시작 부분은 두피 밑에 묻어 가르마에 판 끝이 보이지 않게
            # 윗머리는 두피에 붙인 넓은 판. 윗변이 두피 밑으로 묻혀야 정수리에 꺾인 선이 생기지 않는다
            one(lambda t, q=q, end=end: PART + q * (1 + (end - 1) * t), lambda t, end=end, edge=edge: 30 + (edge(end * t) - 48 * (1 - .55 * t ** 2) - 30) * min(1, t * 2.2), .0240, -.0010, .72, 0.0, .85, 15, .0024, .0040)
            # 머릿결: 가르마에서 옆으로 나와 둥글게 휘어 내려온다 (처음부터 비스듬하면 화살표처럼 꺾여 보인다)
            for a, b, off in ((11, 118, 12), (14, 104, 22), (26, 140, 30), (40, 132, 17)):
                def th(t, a=a, b=b, off=off, edge=edge, end=end):
                    d = a + (b - a) * t; full = edge(d) - off * (1 - .55 * (d / end) ** 2); top = edge(0) - off; return max(12, top + (full - top) * (d / (d + 14)) * 1.12)
                one(lambda t, q=q, a=a, b=b: PART + q * (a + (b - a) * t), th, .0006, .0018, .5, 0.0, .15, 0, .0022)
    if kind == "sweep":                                # 옆 가르마에서 이마를 비스듬히 가로질러 귀 뒤로 넘기고, 귀 앞에 가는 옆머리
        for i in range(4): one(lambda t, i=i: 28 - (142 - 6 * i) * t ** 1.3, lambda t, i=i: 18 + (70 - 12 * i) * t ** .40, .0135, .0062 - .0012 * i, .55)
        for i in range(3): one(lambda t, i=i: 27 + (90 - 4 * i) * t ** 1.4, lambda t, i=i: 18 + (70 - 13 * i) * t ** .42, .0130, .0056 - .0012 * i, .55)
        for q in (-1, 1): one(lambda t, q=q: q * (58 + 20 * t), lambda t: 50 + 44 * t, .0062, .0045, .45, .034)
    if kind == "locks":
        for q in (-1, 1):
            one(lambda t, q=q: q * (48 + 26 * t), lambda t: 24 + 70 * t, .0085, .005, .5, .062); one(lambda t, q=q: q * (40 + 26 * t), lambda t: 24 + 68 * t, .0055, .006, .45, .040)
        one(lambda t: 8 - 16 * t, lambda t: 20 + 62 * t, .0055, .006, .4); one(lambda t: 14 + 8 * t, lambda t: 20 + 56 * t, .0045, .006, .4)
    return parts


def tone(me, mi, pts):
    """두피 머리카락이 쓰는 색 가운데 중간 밝기인 자리 (앞머리와 같은 색이 되게)"""
    im = next(n.image for n in me.materials[mi].node_tree.nodes if n.type == "TEX_IMAGE"); w, h = im.size; px = im.pixels[:]
    lum = lambda q: sum(px[(min(h - 1, int((q[1] % 1) * h)) * w + min(w - 1, int((q[0] % 1) * w))) * 4 + c] for c in range(3))
    pts = sorted(set(pts), key=lum); return pts[int(len(pts) * .6)]


def apply(varm, meshes, style, bangs=None):
    if style == "long" and not bangs: return
    keep = SHAPE[style][0] is list      # 원래 모델의 긴 묶음을 그대로 쓴다
    o = next(m for m in meshes if m.name.startswith("Hair")); me = o.data; W = o.matrix_world.copy(); I = W.inverted()
    tail = [g for g in islands(me) if not keep and min((W @ me.vertices[i].co).z for i in g) < 1.3]; print("HAIR", style, "묶은 다발", len(tail))
    mi = next(i for i, m in enumerate(me.materials) if "Bangs" in m.name); idx = {i for g in tail for i in g}
    uv = me.uv_layers.active.data; pts = [tuple(uv[l].uv) for p in me.polygons if p.material_index == mi for l in p.loop_indices]; spot = tone(me, mi, pts)
    vg = {g.name: g for g in o.vertex_groups}
    def bind(i, z):
        for g in o.vertex_groups:
            try: g.remove([i])
            except RuntimeError: pass
        ch = [(n, h) for n, h in CHAIN if n in vg]
        if not SHAPE[style][1] or z >= ch[0][1]: vg["J_Bip_C_Head"].add([i], 1, "REPLACE"); return
        for (a, za), (b, zb) in zip(ch, ch[1:] + [("", -1)]):
            if z > zb:
                k = 0 if not b else min(1, max(0, (za - z) / (za - zb))); vg[a].add([i], 1 - k, "REPLACE")
                if b and k > 0: vg[b].add([i], k, "REPLACE")
                return
    parts = SHAPE[style][0](); tailn = len(parts); parts += fringe(bangs) if bangs else []; n0 = len(me.vertices); bm = bmesh.new(); bm.from_mesh(me); mark = bm.verts.layers.int.new("hairnew"); bm.verts.ensure_lookup_table(); old = [bm.verts[i] for i in idx]; lay = bm.loops.layers.uv.active
    new = []
    for pi, (V, F) in enumerate(parts):
        vs = [bm.verts.new(I @ p) for p in V]; new += [(v, 1 if pi < tailn else 2) for v in vs]; fs = []
        for f in F:
            try: q = bm.faces.new([vs[k] for k in f])
            except ValueError: continue
            q.material_index = mi; q.smooth = True; fs.append(q)
            for l in q.loops: l[lay].uv = spot
        bmesh.ops.recalc_face_normals(bm, faces=fs)
    for v, k in new: v[mark] = k
    bmesh.ops.delete(bm, geom=old, context="VERTS"); bm.to_mesh(me); bm.free(); me.update()
    at = me.attributes["hairnew"].data
    for v in me.vertices:
        if at[v.index].value: bind(v.index, (W @ v.co).z if at[v.index].value == 1 else 9)
    me.attributes.remove(me.attributes["hairnew"])
