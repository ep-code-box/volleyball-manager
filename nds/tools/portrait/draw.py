#!/usr/bin/env python3
"""초상 그리기: bases.py 가 찍은 머리 위에 눈·눈썹·입과 유니폼을 그려 얹는다. 화풍은 경기 화면(기준 그림 4번 선수)과 같다.

  python3 nds/tools/portrait/draw.py 바탕폴더 출력폴더 [인물키 …]       인물 표: nds/portraits/people.json
"""
import json, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
R = Path(__file__).resolve().parents[2]
W, H, DX = 896, 1088, 92                     # 게임 초상 112x136 의 여덟 배. DX: 얼굴을 가운데로 옮기는 양
LINE, SKIN = (38, 28, 40), np.array([252, 237, 231.])
SKINS = [np.ones(3), np.array([232, 196, 164.]) / [251, 228, 217], np.array([150, 100, 70.]) / [251, 228, 217]]
A0, A1, Z0, Z1, IN, OUT = 8., 64., 1.540, 1.602, 14.3, 43.     # 눈 판의 범위 (face.py 와 같다)
hexc = lambda s: tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))
mul = lambda c, k: tuple(int(max(0, min(255, a * b))) for a, b in zip(c, k if hasattr(k, "__len__") else (k,) * 3))


def smooth(p, closed=False, k=14):           # 점들을 부드럽게 잇는다
    p = [np.array(q, float) for q in p]; q = [p[-1]] + p + p[:2] if closed else [p[0]] + p + [p[-1]]; o = []
    for i in range(1, len(q) - 2):
        a, b, c, d = q[i - 1:i + 3]
        for t in np.linspace(0, 1, k, endpoint=False): o.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return np.array(o + ([] if closed else [q[-2]]))


class Pen:
    """두 배 크기로 그리고 줄인다"""
    def __init__(s, w, h, f=lambda p: p): s.im = Image.new("RGBA", (w * 2, h * 2)); s.d = ImageDraw.Draw(s.im); s.f = f
    def P(s, pts): return [tuple(np.array(s.f(p)) * 2) for p in pts]
    def fill(s, pts, c): s.d.polygon(s.P(pts), fill=(*c, 255))
    def line(s, pts, w, c=LINE):             # w: 굵기 하나 또는 [(위치, 굵기)…]
        q = s.P(pts); t = np.linspace(0, 1, len(q)); w = np.interp(t, *zip(*w)) if hasattr(w, "__len__") else np.full(len(q), float(w))
        for i, ((x, y), r) in enumerate(zip(q, w)):
            s.d.ellipse((x - r, y - r, x + r, y + r), fill=(*c, 255))
            if i: s.d.line([q[i - 1], (x, y)], fill=(*c, 255), width=max(1, int(r * 2)))
    def out(s): return s.im.resize((s.im.width // 2, s.im.height // 2), Image.LANCZOS)


# ── 눈: e 0 안쪽 ~ 1 바깥, h 높이(mm). 표정마다 [벌어짐, 눈썹 안쪽 높이, 눈썹 바깥 높이, 눈동자 크기, 눈동자 아래로]
EMO = {"neutral": (1, 0, 0, 1, 0), "smile": (.70, 1.2, -.6, 1, 0), "sad": (.80, 3.6, -3.0, 1, 1.6), "fierce": (.88, -2.0, 1.6, .98, 0), "surprise": (1.16, 3.0, 2.0, .90, 0), "angry": (.94, -3.2, 2.2, .94, 0)}
def eye(p, emo):
    TW, TH = 1024, 800; op, bi, bo, ir, dn = EMO[emo]
    pen = Pen(TW, TH, lambda q: ((IN + (OUT - IN) * q[0] - A0) / (A1 - A0) * TW, (1 - (1.550 + q[1] / 1000 - Z0) / (Z1 - Z0)) * TH))
    o = p.get("open", 1.) * op * 1.20; tilt = p.get("tilt", 1.5); wd = p.get("wide", 1.18); mid = 6.
    lid = lambda e, h: (.50 + (e - .5) * wd, mid + (h - mid) * (o if h > mid else 1) + tilt * (e - .4) + (1.8 * (1 - abs(e - .5) * 1.6) if emo == "smile" and h < 5 else 0))
    LID = [lid(*q) for q in ((-.10, 11.0), (.10, 15.6), (.36, 18.6), (.66, 19.6), (.94, 19.0), (1.12, 20.4), (1.30, 24.6))]      # 눈머리는 낮고 눈꼬리는 길게 올라간다
    ink, lash = (34, 25, 38), p.get("lash", 1.)
    LOW = [lid(.97, 14), lid(.86, 6.2), lid(.62, 1.6), lid(.34, 1.2), lid(.08, 4.8), LID[0]]
    white = np.vstack([smooth(LID[:5]), smooth([LID[4]] + LOW)]); pen.fill(white, (252, 248, 247))
    m = pen.im.copy(); ip = Pen(TW, TH, pen.f); c = p.get("iris", (170, 122, 84)); C = (.51 + p.get("gaze", .0), 10.6 - dn)
    def oval(rx, ry, col, dx=0, dy=0): t = np.linspace(0, 2 * np.pi, 60); ip.fill([(C[0] + dx + rx * ir * np.cos(a), C[1] + dy + ry * ir * np.sin(a)) for a in t], col)
    oval(.290, 11.8, mul(c, .40)); oval(.246, 10.2, mul(c, .86)); oval(.200, 5.6, mul(c, 1.30), 0, -4.0); oval(.115, 6.0, mul(c, .22), 0, .6); oval(.056, 2.3, (255, 255, 255), -.10, 3.8)
    sh = Pen(TW, TH, pen.f); sh.fill(np.vstack([smooth(LID[:5]), smooth(LID[:5])[::-1] - (0, 5.2)]), (92, 66, 84)); q = np.asarray(sh.im).copy(); q[..., 3] = q[..., 3] * .42; ip.im.alpha_composite(Image.fromarray(q))      # 윗눈꺼풀 그늘
    a = np.asarray(ip.im).copy(); a[..., 3] = np.minimum(a[..., 3], np.asarray(m)[..., 3]); pen.im.alpha_composite(Image.fromarray(a)); pen.d = ImageDraw.Draw(pen.im)
    pen.line(smooth(LOW[1:5]), [(0, 4), (.35, 5), (1, 1.5)], (146, 98, 100))
    pen.line(smooth([LID[4], lid(.98, 14), lid(.91, 8.5)]), [(0, 12), (1, 3)], ink)
    pen.line(smooth(LID), [(0, 7), (.2, 17 * lash), (.5, 27 * lash), (.78, 26 * lash), (1, 3)], ink)
    pen.line(smooth([(q[0], q[1] + 5.2) for q in (lid(.14, 15.8), lid(.48, 19.2), lid(.92, 19.8))]), [(0, 2), (.5, 4.5), (1, 2)], (196, 142, 136))
    b = p.get("brow", 1.); bh = p.get("browh", 0.); arch = p.get("arch", 1.0); br = p.get("browc", (62, 47, 58))
    pen.line(smooth([(-.04, 28.6 + bh + bi), (.30, 30.8 + bh + bi * .55 + arch * .6), (.80, 33.6 + bh + bo * .6 + arch), (1.28, 32.0 + bh + bo)]), [(0, 13 * b), (.25, 22 * b), (.62, 18 * b), (1, 3)], br)
    return np.asarray(pen.out())


# ── 입: 화면에서 바로 그린다 (얼굴이 오른쪽으로 돌아 있어 오른쪽 절반이 짧다)
MX, MY = 444, 694
def mouth(im, emo, p, sk):
    pen = Pen(W, H); w = p.get("mouth", 1.) * .82; X = lambda t: MX + (44 * t if t < 0 else 29 * t) * w; ink = (104, 54, 64); lip = mul(p.get("lip", (222, 150, 144)), sk); c = p.get("curl", 0.)
    L, Rt, mid, gap = {"neutral": (0 - c, -1 - c, 0, 0), "smile": (-6, -8, 2, 0), "sad": (4, 4, -1, 0), "fierce": (2, 1, 0, 0), "surprise": (1, 0, -1, 9), "angry": (5, 3, -3, 6)}[emo]
    top = smooth([(X(-1), MY + L), (X(-.45), MY - 2 + mid * .6), (X(-.05), MY + mid), (X(.42), MY - 2 + mid * .6), (X(1), MY + Rt)])
    if gap: pen.fill(np.vstack([top, smooth([(X(.8), MY + Rt + 1), (X(.4), MY + gap + 1), (X(-.35), MY + gap + 2), (X(-.8), MY + L + 1)])]), (118, 50, 62))
    pen.fill(np.vstack([smooth([(X(-.62), MY + 4 + gap), (X(0), MY + 5 + gap + mid * .5), (X(.62), MY + 3 + gap)]), smooth([(X(.55), MY + 7 + gap), (X(0), MY + 15 + gap), (X(-.55), MY + 8 + gap)])]), lip)       # 아랫입술
    pen.line(top, [(0, 2.4), (.5, 4.6), (1, 2)], ink)
    pen.line(smooth([(474, 612), (480, 634), (478, 648)]), [(0, 1), (.6, 2.6), (1, 1)], mul((206, 158, 150), sk))                                       # 콧날
    im.alpha_composite(pen.out())


# ── 옷: 검은 깃의 민소매 유니폼 (기준 그림). kind "track" 은 감독 트레이닝복, "suit" 는 정장
def body(kind, team, sk):
    pen = Pen(W, H); skin = mul(SKIN, sk); shade = mul((246, 208, 200), sk); dk = (30, 32, 52)
    out = [(262, 846), (200, 876), (126, 904), (82, 944), (60, 1010), (50, 1100), (640, 1100), (632, 1010), (610, 944), (566, 904), (494, 874), (424, 846)]
    sil = np.vstack([smooth(out[:6]), smooth(out[6:])])
    pen.fill([(281, 712), (278, 838), (262, 870), (436, 870), (404, 838), (396, 748), (330, 748)], skin); pen.fill([(281, 716), (278, 850), (322, 850), (352, 806), (396, 790), (396, 748), (330, 748)], shade)      # 목: 턱 그늘
    pen.line(smooth([(281, 712), (280, 780), (268, 852)]), 4.6); pen.line(smooth([(396, 748), (397, 800), (412, 850)]), 4.6)
    if kind == "jersey":
        pen.fill(sil, skin); pen.fill(np.vstack([smooth([(126, 904), (82, 944), (60, 1010), (50, 1100)]), smooth([(104, 1100), (108, 1020), (128, 956), (160, 894)])]), shade)
        L = [(196, 878), (206, 930), (200, 1010), (176, 1100)]; Rr = [(500, 876), (492, 930), (498, 1010), (518, 1100)]
        pen.fill(np.vstack([smooth(L), smooth(Rr)[::-1], [(424, 846), (262, 846)]]), team)
        pen.fill(np.vstack([smooth([(262, 900), (300, 980), (286, 1100)]), smooth([(232, 1100), (228, 1000), (206, 900)])]), mul(team, .84))
        for s, wd in ((L, 34), (Rr, -28)):
            c = smooth(s); pen.fill(np.vstack([c, c[::-1] + (wd, 0)]), dk); pen.line(c + (wd, 0), 3.4, (250, 246, 244)); pen.line(c, 4.2)
        pen.line(smooth([(410, 1000), (440, 1040), (446, 1100)]), [(0, 1), (.5, 2.4), (1, 2.4)], mul(team, .62))
        pen.fill([(286, 838), (346, 948), (398, 838)], skin); pen.fill([(286, 838), (346, 948), (322, 850)], shade)      # 깃 사이로 보이는 목 아래
        for s in ([(246, 812), (222, 858), (262, 930), (300, 962), (344, 952), (296, 884), (270, 830)], [(420, 812), (452, 858), (420, 926), (388, 958), (348, 952), (388, 884), (404, 830)]):
            pen.fill(s, dk); pen.line(s + s[:1], 3.6)
        pen.line([(236, 868), (270, 930), (300, 950)], 3, (250, 246, 244)); pen.line([(442, 868), (414, 922), (390, 944)], 3, (250, 246, 244))
    else:
        base = team; pen.fill(sil, base); pen.fill(np.vstack([smooth([(180, 874), (96, 902), (46, 950), (22, 1020), (12, 1100)]), smooth([(120, 1100), (130, 1000), (170, 920), (206, 880)])]), mul(base, .78))
        if kind == "track":
            pen.line(smooth([(214, 866), (150, 930), (128, 1010), (122, 1100)]), 5, (240, 238, 240)); pen.line(smooth([(482, 864), (560, 930), (590, 1010), (596, 1100)]), 5, (240, 238, 240))
            col = [(232, 806), (222, 880), (330, 946), (450, 878), (434, 806), (398, 850), (336, 896), (276, 852)]; pen.fill(col, mul(base, 1.25)); pen.line(col + col[:1], 4)
            pen.line([(334, 900), (338, 1100)], 3.4); pen.line([(334, 946), (334, 976)], 5, (200, 200, 208))
        else:
            pen.fill([(262, 836), (338, 1100), (430, 836)], (248, 246, 246)); pen.fill([(318, 902), (360, 902), (374, 1100), (306, 1100)], hexc("2c3a6c")); pen.fill([(314, 880), (364, 880), (356, 914), (322, 914)], hexc("35457e"))
            for s in ([(246, 816), (232, 860), (312, 922), (326, 884), (272, 830)], [(424, 816), (446, 858), (366, 922), (352, 884), (404, 830)]): pen.fill(s, (252, 250, 250)); pen.line(s + s[:1], 3)
            for s in ([(224, 852), (172, 900), (236, 960), (208, 984), (322, 1100), (268, 940)], [(454, 850), (516, 896), (446, 956), (474, 980), (356, 1100), (416, 940)]): pen.fill(s, mul(base, 1.12)); pen.line(s + s[:1], 3.4)
    pen.line(smooth(out[:6]), 4.6); pen.line(smooth(out[6:]), 4.6)
    return pen.out()


def slim(im, p):                             # 얼굴을 갸름하게: 전체 폭 조금, 볼 아래로 갈수록 더 (가운데 x 350 기준)
    k0, k1 = p.get("slim", (.93, .88)); src = np.asarray(im); yy, xx = np.mgrid[0:H, 0:W]; t = np.clip((yy - 560) / 180, 0, 1); t = t * t * (3 - 2 * t); k = k0 + (k1 / k0 * k0 - k0) * t
    from scipy.ndimage import map_coordinates
    c = 356 + 30 * t; X = c + (xx - c) / k; f = lambda ch: map_coordinates(ch.astype(float), [yy, X], order=1, mode="constant")
    if src.ndim == 2: return Image.fromarray(f(src).clip(0, 255).astype(np.uint8))
    a = src[..., 3] / 255.; o = [f(src[..., i] * a) for i in range(3)]; al = f(a); return Image.fromarray(np.dstack([np.where(al > .003, q / np.maximum(al, .003), 0) for q in o] + [al * 255]).clip(0, 255).astype(np.uint8))


def head(base, name): return np.asarray(Image.open(sorted((base / name).glob("f*.png"))[-1]).convert("RGBA")).astype(float)


def portrait(base, p, emo, bg=(216, 196, 200)):
    a, uv = head(base, p["base"] + "_0"), head(base, p["base"] + "_1"); rgb, al = a[..., :3], a[..., 3]; sk = SKINS[p.get("skin", 0)]
    yy, xx = np.mgrid[0:H, 0:W]; hi = rgb.max(-1); r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    hair = (al > 60) & (hi < 135) & (b - g > 8) & (r - g > 2) & ~((yy > 800) & (xx > 225) & (xx < 440))      # 옛 옷의 남색은 붉은 기가 없어 걸러진다
    hair &= ~((yy > 690) & (hi < 48))                                                                         # 턱·목의 외곽선은 머리가 아니다 (머리 외곽선은 아래 edge 가 되찾는다)
    is_skin = (al > 60) & (r > 190) & (r - b > 6)
    if p.get("male"):
        cut = ((xx - 372) / 196) ** 2 + ((yy - 480) / 214) ** 2 > 1; cut |= (yy > 590) & (xx < 262); al[cut & (hair | ((hi < 75) & ((yy < 560) | (xx < 236)))) & (yy < 1000)] = 0; hair &= ~cut
    # 입 선 지우기 → 피부·머리 색 입히기
    e = ((xx - MX + 4) / 60) ** 2 + ((yy - MY - 2) / 15) ** 2 < 1; rgb[e & (al > 0)] = SKIN; is_skin |= e & (al > 0)
    hc = np.array(hexc(p["hair"]), float); hc = np.array([60, 50, 74.]) if hc.max() < 44 else hc * 1.2 + 12      # 검은 머리는 기준 그림처럼 보랏빛으로 (새까맣게 칠하면 결이 안 보인다)
    k = np.clip((hi - 46) / 18, 0, 1)[..., None] * hair[..., None]; rgb[:] = rgb * (1 - k) + np.clip(rgb * (hc / np.array([66, 54, 90.])), 0, 255) * k;      # 외곽선은 검게 둔다
    rgb[is_skin] = rgb[is_skin] * sk
    # 눈
    m = (uv[..., 2] > 246) & (uv[..., 3] > 250) & (np.abs(uv[..., :3] - a[..., :3]).sum(-1) > 12 * 0) & (np.abs(uv[..., 0] - uv[..., 2]) + np.abs(uv[..., 1] - uv[..., 2]) > 24)
    from scipy.ndimage import binary_erosion
    m = binary_erosion(m, iterations=3)                                                                        # 판 가장자리의 섞인 색은 좌표로 쓰지 않는다
    E = eye(p, emo).astype(float); eh, ew = E.shape[:2]; u = uv[..., 0][m] / 255 * (ew - 1); v = uv[..., 1][m] / 255 * (eh - 1)
    from scipy.ndimage import map_coordinates, gaussian_filter
    um, vm = np.zeros((H, W)), np.zeros((H, W)); w_ = gaussian_filter(m.astype(float), 1.6) + 1e-9; um[m], vm[m] = u, v; um, vm = gaussian_filter(um, 1.6) / w_, gaussian_filter(vm, 1.6) / w_      # 8비트 계단을 편다
    pre = E.copy(); pre[..., :3] *= E[..., 3:] / 255; s = np.stack([map_coordinates(gaussian_filter(pre[..., c], .9), [vm[m], um[m]], order=1) for c in range(4)], -1); rgb[m] = rgb[m] * (1 - s[:, 3:] / 255) + s[:, :3]
    # 층 쌓기: 배경 → 머리·얼굴(옷 빼고) → 새 옷 → 목 앞으로 온 머리
    from scipy.ndimage import binary_dilation
    edge = binary_dilation(hair & (yy > 700), iterations=5) & (yy < 1088) & ((xx < 262) | (xx > 418)) & (hi < 75) & (b - r < 14); hair |= edge; keep = ((yy < 766) & ~((yy > 722) & (xx < 280))) | hair
    A = np.dstack([rgb, al * keep]).clip(0, 255).astype(np.uint8); im = Image.new("RGBA", (W, H), (*bg, 255)); shift = lambda q: Image.fromarray(np.roll(np.asarray(q), DX, 1))
    hs = np.roll(np.roll(gaussian_filter((hair & (yy < 640)).astype(float), 1.2), 20, 0), 8, 1); face_ = is_skin & (yy > 380) & (yy < 760) & (xx > 215)
    A[..., :3] = np.where((face_ & (hs > .5) & ~m)[..., None], np.minimum(A[..., :3], np.array(mul((247, 214, 206), sk))), A[..., :3])                       # 앞머리·옆머리가 얼굴에 드리운 그늘
    lay = Image.fromarray(A); face = lay.copy(); mouth(face, emo, p, sk); face = slim(face, p); A = np.asarray(slim(lay, p)).copy()
    hair = np.asarray(slim(Image.fromarray((hair * 255).astype(np.uint8)), p)) > 127
    im.alpha_composite(shift(face)); im.alpha_composite(shift(body(p.get("wear", "jersey"), hexc(p["team"]), sk)))
    front = A.copy(); chin = (yy < 768) & ~hair; front[..., 3] = front[..., 3] * ((hair & (yy < 846) & ((xx < 286) | (xx > 392))) | (chin & (yy > 700))); im.alpha_composite(shift(Image.fromarray(front)))
    if p.get("glasses"):
        pen = Pen(W, H, lambda q: (q[0] + DX, q[1])); t = np.linspace(0, 2 * np.pi, 60)
        for cx, rx in ((352, 56), (486, 34)): pen.line([(cx + rx * np.sign(np.cos(k)) * abs(np.cos(k)) ** .7, 590 + 36 * np.sign(np.sin(k)) * abs(np.sin(k)) ** .7) for k in t], 4, (52, 44, 54))
        pen.line([(408, 580), (452, 580)], 3.4, (52, 44, 54)); pen.line([(296, 578), (222, 566)], 3.4, (52, 44, 54)); im.alpha_composite(pen.out())
    z = p.get("zoom", .74); x0 = (W - W * z) / 2 - 10; y0 = p.get("top", 182); return im.convert("RGB").crop((int(x0), y0, int(x0 + W * z), int(y0 + H * z))).resize((W, H), Image.LANCZOS)


if __name__ == "__main__":
    base, out = Path(sys.argv[1]), Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True); D = json.loads((R / "portraits/people.json").read_text())
    for k in sys.argv[3:] or D:
        for emo in EMO if D[k].get("emos") else ["neutral"]: portrait(base, D[k], emo).save(out / (k + ("" if emo == "neutral" else "_" + emo) + ".png"))
    print("그림", len(sys.argv[3:] or D))
