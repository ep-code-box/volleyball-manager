#!/usr/bin/env python3
"""선수 스프라이트 시트 자동 생성 (임시 그림 — 같은 규격 PNG로 언제든 교체 가능)

뼈대(관절 각도)로 동작을 정의하고 32x48 픽셀 프레임으로 그린다. 오른쪽을 보는 옆모습.
출력
  gfx/players_sheet.png      팔레트 인덱스 PNG (직접 그린 그림으로 교체할 때 이 규격을 따른다)
  gfx/players_preview.png    팀 색을 입힌 4배 확대 미리보기
  source/sprite_data.c/.h    4bpp 텍스처(256x512) + 프레임 표 + 동작 enum

팔레트 인덱스 규칙 (실행 중 선수마다 색을 바꾼다)
  0 투명  1 외곽선  2 피부  3 피부 그늘  4 머리  5 머리 그늘  6 유니폼  7 유니폼 그늘
  8 트림  9 반바지  10 반바지 그늘  11 무릎보호대  12 신발  13 신발 그늘  14 눈  15 하이라이트
"""
import glob, math, os, sys
import numpy as np
from PIL import Image, ImageDraw
USE3D = os.environ.get("RENDER3D", "1") == "1"   # 기본: 입체 렌더 (RENDER3D=0 이면 예전 선 그림)
if USE3D:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import render3d

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FW, FH = 96, 112
COLS, ROWS = 10, 30           # 중간 시트 (롬에는 낱장 LZ 프레임만), 머리 장식은 그 아래 줄
FOOT_X, GROUND = 40, 108
TW, TH = COLS * FW, ROWS * FH + 16   # 중간 시트 (롬에는 낱장 프레임만 들어간다)
HAIR_V = ROWS * FH

L_TORSO, L_NECK, R_HEAD = 11, 2.2, 4.8
L_UA, L_FA, L_TH, L_SH = 7, 7, 10, 10

# ─────────────────────────────── 동작 정의
# lean: 상체 앞 기울기(도) / head: 고개 / air: 공중 높이(px)
# 팔·다리: (위쪽 각도, 굽힘) — 각도 0 = 아래, 90 = 앞, 180 = 위, 음수 = 뒤
def P(lean=5, head=0, air=0, an=(15, 20), af=(-5, 15), ln=(5, 8), lf=(-6, 8)):
    return dict(lean=lean, head=head, air=air, an=an, af=af, ln=ln, lf=lf)

FRAMES = [
    ("IDLE0", P()), ("IDLE1", P(lean=7, an=(18, 24), af=(-2, 18))),
    ("READY0", P(lean=30, an=(55, 10), af=(50, 10), ln=(50, 85), lf=(25, 75))),
    ("READY1", P(lean=33, an=(58, 14), af=(52, 14), ln=(54, 90), lf=(28, 80))),
    ("RUN0", P(lean=20, an=(-40, 70), af=(40, 70), ln=(40, 30), lf=(-30, 60))),
    ("RUN1", P(lean=22, an=(-10, 70), af=(10, 70), ln=(10, 70), lf=(0, 20))),
    ("RUN2", P(lean=20, an=(40, 70), af=(-40, 70), ln=(-30, 60), lf=(40, 30))),
    ("RUN3", P(lean=22, an=(10, 70), af=(-10, 70), ln=(0, 20), lf=(10, 70))),
    ("SIDE0", P(lean=18, an=(45, 30), af=(40, 30), ln=(28, 35), lf=(-22, 30))),
    ("SIDE1", P(lean=20, an=(48, 30), af=(42, 30), ln=(10, 20), lf=(-5, 20))),
    ("WALK0", P(lean=4, an=(-15, 10), af=(15, 10), ln=(18, 8), lf=(-15, 12))),
    ("WALK1", P(lean=4, an=(15, 10), af=(-15, 10), ln=(-12, 12), lf=(15, 8))),
    ("PASS0", P(lean=35, an=(70, 0), af=(68, 0), ln=(50, 80), lf=(25, 70))),
    ("PASS1", P(lean=25, an=(88, 0), af=(86, 0), ln=(35, 50), lf=(15, 45))),
    ("PASSSIDE", P(lean=28, an=(72, 0), af=(70, 0), ln=(48, 45), lf=(-38, 20))),
    ("OVERPASS", P(lean=8, head=-15, an=(160, 45), af=(155, 45), ln=(20, 30), lf=(5, 20))),
    ("DIG0", P(lean=52, an=(75, 0), af=(73, 0), ln=(72, 105), lf=(8, 90))),
    ("DIG1", P(lean=42, an=(98, 0), af=(96, 0), ln=(60, 95), lf=(5, 85))),
    ("DIVE0", P(lean=68, air=3, an=(100, 0), af=(98, 0), ln=(-15, 35), lf=(-38, 30))),
    ("DIVE1", P(lean=88, head=-20, an=(96, 0), af=(94, 0), ln=(-75, 15), lf=(-85, 25))),
    ("DIVE2", P(lean=80, head=-10, an=(60, 50), af=(40, 60), ln=(-40, 80), lf=(-60, 70))),
    ("ROLL0", P(lean=95, an=(120, 60), af=(110, 60), ln=(80, 140), lf=(70, 130))),
    ("ROLL1", P(lean=130, an=(160, 60), af=(150, 60), ln=(140, 120), lf=(130, 110))),
    ("PANCAKE", P(lean=89, head=-25, an=(92, 0), af=(60, 40), ln=(-80, 10), lf=(-88, 20))),
    ("DIGKNEE", P(lean=36, head=-6, an=(82, 0), af=(80, 0), ln=(72, 95), lf=(8, 128))),
    ("DIGLOW", P(lean=58, head=-12, an=(90, 0), af=(88, 0), ln=(82, 118), lf=(-62, 18))),
    ("DIGSIDE0", P(lean=46, head=-8, an=(102, 0), af=(42, 32), ln=(76, 100), lf=(-42, 28))),
    ("DIGSIDE1", P(lean=36, head=-12, an=(122, 8), af=(60, 32), ln=(70, 92), lf=(-38, 26))),
    ("DIGHIGH0", P(lean=-12, head=-22, an=(150, 32), af=(146, 32), ln=(26, 56), lf=(0, 46))),
    ("DIGHIGH1", P(lean=-6, head=-18, an=(166, 10), af=(162, 10), ln=(20, 40), lf=(-4, 34))),
    ("SET0", P(lean=0, head=-12, an=(160, 110), af=(155, 110), ln=(12, 22), lf=(-4, 16))),
    ("SET1", P(lean=2, head=-15, an=(168, 12), af=(163, 12), ln=(8, 10), lf=(-4, 8))),
    ("BACKSET", P(lean=-16, head=-25, an=(188, 12), af=(184, 12), ln=(10, 12), lf=(-6, 10))),
    ("JUMPSET0", P(lean=2, head=-12, air=6, an=(160, 105), af=(155, 105), ln=(25, 55), lf=(5, 45))),
    ("JUMPSET1", P(lean=4, head=-15, air=7, an=(168, 10), af=(163, 10), ln=(18, 40), lf=(0, 35))),
    ("UNDERSET", P(lean=22, an=(82, 0), af=(80, 0), ln=(32, 42), lf=(2, 32))),
    ("APPR0", P(lean=26, an=(-60, 10), af=(-55, 10), ln=(42, 22), lf=(-30, 40))),
    ("APPR1", P(lean=32, an=(-100, 10), af=(-95, 10), ln=(42, 92), lf=(30, 85))),
    ("JUMPUP", P(lean=4, head=-10, air=8, an=(172, 20), af=(166, 20), ln=(-8, 30), lf=(-20, 22))),
    ("BACKSWING", P(lean=-14, head=-12, air=10, an=(205, 105), af=(150, 10), ln=(-30, 62), lf=(-20, 50))),
    ("HIT", P(lean=10, head=-8, air=10, an=(165, 0), af=(60, 30), ln=(10, 32), lf=(-10, 40))),
    ("FOLLOW", P(lean=30, air=6, an=(70, 10), af=(20, 25), ln=(30, 42), lf=(2, 50))),
    ("TIP", P(lean=4, head=-12, air=10, an=(170, 32), af=(140, 22), ln=(-8, 40), lf=(-18, 35))),
    ("ROLLSHOT", P(lean=2, head=-10, air=10, an=(150, 42), af=(120, 22), ln=(-10, 40), lf=(-20, 35))),
    ("PUSH", P(lean=16, head=-6, air=9, an=(128, 0), af=(112, 0), ln=(5, 38), lf=(-12, 40))),
    ("LAND", P(lean=22, an=(32, 22), af=(22, 22), ln=(50, 82), lf=(40, 72))),
    ("BLOCKREADY", P(lean=0, an=(150, 95), af=(145, 95), ln=(16, 32), lf=(0, 26))),
    ("BLOCK0", P(lean=2, head=-5, air=10, an=(178, 0), af=(176, 0), ln=(0, 12), lf=(-6, 12))),
    ("BLOCK1", P(lean=12, head=-2, air=10, an=(160, 0), af=(158, 0), ln=(4, 18), lf=(-4, 16))),
    ("SOFTBLOCK", P(lean=-2, head=-8, air=8, an=(186, 0), af=(184, 0), ln=(0, 14), lf=(-6, 14))),
    ("STOSS", P(lean=0, head=-12, an=(-22, 22), af=(168, 0), ln=(2, 6), lf=(-10, 6))),
    ("SJUMPBACK", P(lean=-16, head=-12, air=9, an=(207, 102), af=(150, 10), ln=(-28, 58), lf=(-20, 48))),
    ("SJUMPHIT", P(lean=14, head=-6, air=9, an=(160, 0), af=(60, 30), ln=(10, 30), lf=(-10, 38))),
    ("FTOSS", P(lean=2, head=-8, an=(205, 95), af=(128, 20), ln=(8, 6), lf=(-12, 6))),
    ("FHIT", P(lean=12, an=(148, 0), af=(30, 20), ln=(14, 8), lf=(-12, 10))),
    ("BOUNCE", P(lean=32, head=10, an=(42, 42), af=(20, 22), ln=(16, 24), lf=(-10, 22))),
    ("CHEER0", P(lean=-4, head=-12, air=8, an=(175, 32), af=(165, 32), ln=(32, 72), lf=(10, 70))),
    ("CHEER1", P(lean=0, head=-4, an=(130, 22), af=(125, 22), ln=(10, 10), lf=(-8, 10))),
    ("CHEER2", P(lean=-6, head=-14, an=(32, 122), af=(26, 122), ln=(22, 10), lf=(-22, 10))),
    ("SAD0", P(lean=42, head=12, an=(40, 42), af=(36, 42), ln=(26, 32), lf=(10, 26))),
    ("SAD1", P(lean=14, head=30, an=(6, 6), af=(0, 6), ln=(5, 6), lf=(-5, 6))),
    ("HUDDLE", P(lean=26, head=10, an=(88, 12), af=(-88, 12), ln=(14, 16), lf=(-8, 14))),
    ("WALK2", P(lean=4, an=(15, 10), af=(-15, 10), ln=(-12, 12), lf=(15, 8))),
    ("WALK3", P(lean=4, an=(-15, 10), af=(15, 10), ln=(18, 8), lf=(-15, 12))),
    ("RUN4", P(lean=21, an=(-25, 70), af=(25, 70), ln=(25, 50), lf=(-15, 40))),
    ("RUN5", P(lean=21, an=(25, 70), af=(-25, 70), ln=(-15, 40), lf=(25, 50))),
    ("SIDE2", P(lean=19, an=(46, 30), af=(41, 30), ln=(20, 28), lf=(-14, 25))),
    ("SIDE3", P(lean=19, an=(46, 30), af=(41, 30), ln=(14, 24), lf=(-10, 22))),
]

# 머리 장식 (얼굴 중심 기준 16x16 타일, 오른쪽을 본다): 0 단발 1 포니테일 2 똥머리 3 긴 묶음
HAIR_TILES = 4


def dirv(a):
    r = math.radians(a)
    return math.sin(r), math.cos(r)


def skeleton(p):
    """관절 좌표 (엉덩이 기준). 반환: dict"""
    j = {}
    hip = (0.0, 0.0)
    j["hip"] = hip
    tdx, tdy = dirv(180 - p["lean"])
    sh = (hip[0] + tdx * L_TORSO, hip[1] + tdy * L_TORSO)
    j["sh"] = sh
    hdx, hdy = dirv(180 - p["lean"] - p["head"])
    j["head"] = (sh[0] + hdx * (L_NECK + R_HEAD), sh[1] + hdy * (L_NECK + R_HEAD))
    j["head_ang"] = p["lean"] + p["head"]
    for side in ("n", "f"):
        a, b = p["a" + side]
        ex, ey = dirv(a)
        el = (sh[0] + ex * L_UA, sh[1] + ey * L_UA)
        hx, hy = dirv(a + b)
        j["el" + side] = el
        j["ha" + side] = (el[0] + hx * L_FA, el[1] + hy * L_FA)
        t, k = p["l" + side]
        kx, ky = dirv(t)
        kn = (hip[0] + kx * L_TH, hip[1] + ky * L_TH)
        sx, sy = dirv(t - k)
        an = (kn[0] + sx * L_SH, kn[1] + sy * L_SH)
        j["kn" + side] = kn
        j["an" + side] = an
    return j


def draw_frame(p):
    j = skeleton(p)
    pts = [v for k, v in j.items() if isinstance(v, tuple)]
    low = max(y for x, y in pts) + 1.5          # 가장 낮은 점(발·몸)이 바닥에 닿게
    oy = GROUND - low          # 점프 높이는 게임에서 위치로 준다
    # 그림이 프레임 밖으로 잘리지 않게 프레임마다 발 위치를 옮긴다 (팔·머리 여유 5px)
    xs = [x for x, y in pts]
    lo, hi = min(xs) - 6, max(xs) + 6
    ox = FOOT_X
    if hi + ox > FW - 1: ox = FW - 1 - hi
    if lo + ox < 1: ox = 1 - lo
    ox = round(ox)
    T = lambda q: (q[0] + ox, q[1] + oy)
    if USE3D:
        im = render3d.render(j, p, FW, FH, ox, oy)
        c3, s3 = math.cos(render3d.YAW), math.sin(render3d.YAW)
        R = lambda q, z=0.0: (ox + q[0] * c3 - z * s3, q[1] + oy)
        hx, hy = R(j["head"])
        nx, ny = R(j["han"], render3d.HALF + 0.4)
        return im, (hx, hy, j["head_ang"], ox, nx, ny)
    im = Image.new("P", (FW, FH), 0)
    d = ImageDraw.Draw(im)

    def limb(a, b, w, c):
        d.line([T(a), T(b)], fill=c, width=w)
        r = w / 2 - 0.3
        for q in (a, b):
            x, y = T(q)
            d.ellipse([x - r, y - r, x + r, y + r], fill=c)

    # 먼 쪽 팔다리 (그늘색)
    limb(j["hip"], j["knf"], 4, 3); limb(j["knf"], j["anf"], 3, 3)
    d.rectangle([T(j["knf"])[0] - 1.5, T(j["knf"])[1] - 1, T(j["knf"])[0] + 1.5, T(j["knf"])[1] + 1.5], fill=11)
    fx, fy = T(j["anf"]); d.rectangle([fx - 1, fy - 1, fx + 3, fy + 1], fill=13)
    limb(j["sh"], j["elf"], 3, 7); limb(j["elf"], j["haf"], 3, 3)
    # 몸통
    hx, hy = T(j["hip"]); sx, sy = T(j["sh"])
    nx, ny = -(sy - hy), (sx - hx)
    ln = math.hypot(nx, ny) or 1
    nx, ny = nx / ln, ny / ln
    body = [(sx + nx * 3.6, sy + ny * 3.6), (sx - nx * 3.6, sy - ny * 3.6), (hx - nx * 3.1, hy - ny * 3.1), (hx + nx * 3.1, hy + ny * 3.1)]
    d.polygon(body, fill=6)
    d.line([(sx + nx * 3.6, sy + ny * 3.6), (hx + nx * 3.1, hy + ny * 3.1)], fill=7)
    d.line([(sx - nx * 1.5, sy - ny * 1.5), (sx + nx * 1.5, sy + ny * 1.5)], fill=8)   # 칼라 트림
    # 반바지
    mid = (j["hip"][0] * 0.6 + j["sh"][0] * 0.4, j["hip"][1] * 0.6 + j["sh"][1] * 0.4)
    kn_mid = ((j["knn"][0] + j["knf"][0]) / 2, (j["knn"][1] + j["knf"][1]) / 2)
    th = (j["hip"][0] * 0.55 + kn_mid[0] * 0.45, j["hip"][1] * 0.55 + kn_mid[1] * 0.45)
    limb(j["hip"], th, 6, 9)
    limb((j["hip"][0] * 0.7 + mid[0] * 0.3, j["hip"][1] * 0.7 + mid[1] * 0.3), j["hip"], 6, 9)
    # 가까운 다리
    limb(j["hip"], j["knn"], 4, 2); limb(j["knn"], j["ann"], 3, 2)
    limb(j["hip"], (j["hip"][0] * 0.4 + j["knn"][0] * 0.6, j["hip"][1] * 0.4 + j["knn"][1] * 0.6), 5, 9)
    kx, ky = T(j["knn"]); d.rectangle([kx - 1.5, ky - 1, kx + 1.5, ky + 1.5], fill=11)
    fx, fy = T(j["ann"]); d.rectangle([fx - 1, fy - 1, fx + 3, fy + 1], fill=12)
    d.point((fx - 1, fy + 1), fill=13)
    # 머리
    cx, cy = T(j["head"])
    d.ellipse([cx - R_HEAD, cy - R_HEAD, cx + R_HEAD, cy + R_HEAD], fill=2)
    ha = math.radians(j["head_ang"])
    # 머리카락 (뒤통수·정수리) — 고개 기울기를 따른다
    for k in range(-60, 181, 15):
        a = math.radians(k + 180) - ha
        px, py = cx + math.cos(a) * (R_HEAD - 1.1), cy + math.sin(a) * (R_HEAD - 1.1)
        d.ellipse([px - 1.6, py - 1.6, px + 1.6, py + 1.6], fill=4)
    fxe, fye = cx + math.cos(-0.25 - ha * 0.2) * 2.4, cy + math.sin(0.25) * 1.2 - 0.5
    d.point((round(fxe), round(fye)), fill=14)
    # 가까운 팔
    limb(j["sh"], j["eln"], 3, 6); limb(j["eln"], j["han"], 3, 2)
    hx2, hy2 = T(j["han"]); d.point((round(hx2), round(hy2)), fill=2)
    # 외곽선
    px = im.load()
    out = []
    for y in range(FH):
        for x in range(FW):
            if px[x, y] == 0:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    xx, yy = x + dx, y + dy
                    if 0 <= xx < FW and 0 <= yy < FH and px[xx, yy] not in (0, 1):
                        out.append((x, y))
                        break
    for q in out:
        px[q] = 1
    hnx, hny = T(j["han"])
    return im, (cx, cy, j["head_ang"], ox, hnx, hny)


def hair_tile(style):
    im = Image.new("P", (16, 16), 0)
    d = ImageDraw.Draw(im)
    c = (8, 8)    # 머리 중심
    if style == 1:      # 포니테일: 뒤쪽으로 흘러내림
        d.ellipse([1, 4, 5, 8], fill=4)
        d.polygon([(2, 6), (0, 9), (0, 13), (2, 15), (3, 11), (4, 7)], fill=4)
        d.line([(1, 8), (1, 13)], fill=5)
        d.point((3, 6), fill=8)
    elif style == 2:    # 똥머리
        d.ellipse([3, 0, 8, 5], fill=4)
        d.arc([3, 0, 8, 5], 200, 330, fill=5)
    elif style == 3:    # 긴 묶음 (낮게)
        d.polygon([(2, 7), (1, 11), (2, 15), (4, 15), (5, 10), (4, 7)], fill=4)
        d.line([(2, 11), (3, 14)], fill=5)
    px = im.load()
    out = []
    for y in range(16):
        for x in range(16):
            if px[x, y] == 0:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    xx, yy = x + dx, y + dy
                    if 0 <= xx < 16 and 0 <= yy < 16 and px[xx, yy] not in (0, 1):
                        out.append((x, y)); break
    for q in out:
        px[q] = 1
    return im


PREVIEW_PAL = [
    (0, 0, 0), (26, 20, 30), (241, 199, 165), (210, 160, 125), (42, 29, 26), (24, 16, 14),
    (230, 74, 131), (170, 45, 90), (255, 255, 255), (28, 28, 40), (16, 16, 24), (60, 60, 70),
    (240, 240, 240), (170, 170, 180), (20, 14, 30), (255, 255, 255),
]


SRC = os.environ.get("SPRITE_SRC", "anim")      # blender: Mixamo+Blender 렌더 / sdf: 입체 도형 렌더


def despeckle(im, al):
    """튀는 점·작은 구멍 정리 (2026-11-24 점검: 프레임마다 외톨이 색 점 70~90개, 몸 안 작은 구멍 2~10개)
    - 위아래좌우에 같은 색이 하나도 없는 점: 둘레 8칸 중 가장 많은 색으로 (실루엣 가장자리 점은 외곽선이라 둔다)
    - 몸 안에 갇힌 6칸 이하 투명 구멍: 둘레 색으로 채우고 불투명하게
    im: P 이미지(색 번호), al: 알파 0~7 배열 → (im, al) 새것"""
    from scipy import ndimage
    a = np.asarray(im).astype(np.int16).copy()
    al = al.astype(np.uint8).copy()
    H, W = a.shape
    op = al >= 4
    # 0) 검은 외곽선(1번) 없애기: 원본 그림에 남은 테두리가 가장자리 8~18%만 남아 '있다 없다' 해 보였다.
    #    맞닿은 부위의 그늘색으로 바꾼다 (피부→피부 그늘, 유니폼→유니폼 그늘…) → 경계는 남고 검은 선만 사라진다
    SHADE = {2: 3, 3: 3, 4: 5, 5: 5, 6: 7, 7: 7, 8: 13, 12: 13, 15: 13, 13: 13, 9: 10, 10: 10, 11: 11, 14: 14}
    # 눈·눈썹은 남긴다: 머리카락 5칸 안, 피부에 둘러싸인 안쪽 검은 점
    hair_near = ndimage.binary_dilation((a == 4) | (a == 5), iterations=5)
    skin = (a == 2) | (a == 3)
    inner = ndimage.binary_erosion(op)
    keep = (a == 1) & hair_near & inner & (ndimage.binary_dilation(skin) )
    for _ in range(6):   # 두꺼운 선은 바깥에서 안으로 몇 번에 걸쳐
        ol = (a == 1) & op & ~keep
        if not ol.any():
            break
        out = a.copy()
        ys, xs = np.nonzero(ol)
        for y, x in zip(ys, xs):
            nb = [a[y + dy, x + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                  if (dy or dx) and 0 <= y + dy < H and 0 <= x + dx < W and op[y + dy, x + dx] and a[y + dy, x + dx] != 1]
            if nb:
                out[y, x] = SHADE.get(int(np.bincount(nb).argmax()), int(np.bincount(nb).argmax()))
        a = out
    a[(a == 1) & op & ~keep] = 14
    # 0b) 1픽셀 틈 메우기 (2026-11-26 "스프라이트 지저분"): 원본(512×768)이 흐려 먼 쪽 팔의 테두리가 끊기고,
    #     배경 판정이 그 틈으로 팔 안쪽 하이라이트까지 번져 지웠다 → 팔이 테두리+홈 무늬(문신처럼)로 보였다.
    #     좌우 또는 위아래 양쪽이 몸인 투명 칸을 둘레 다수 색으로 채운다
    for _ in range(3):
        L_ = np.zeros_like(op); R_ = np.zeros_like(op); U_ = np.zeros_like(op); D_ = np.zeros_like(op)
        L_[:, 1:] = op[:, :-1]; R_[:, :-1] = op[:, 1:]; U_[1:, :] = op[:-1, :]; D_[:-1, :] = op[1:, :]
        slit = ~op & ((L_ & R_) | (U_ & D_))
        if not slit.any():
            break
        out = a.copy()
        for y, x in zip(*np.nonzero(slit)):
            nb = [a[y + dy, x + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                  if (dy or dx) and 0 <= y + dy < H and 0 <= x + dx < W and op[y + dy, x + dx]]
            out[y, x] = np.bincount(nb).argmax()
        a = out
        al[slit] = 7
        op |= slit
    # 1) 작은 구멍
    lt, nt = ndimage.label(~op)
    edge = set(np.unique(np.concatenate([lt[0], lt[-1], lt[:, 0], lt[:, -1]])).tolist())
    for t in range(1, nt + 1):
        if t in edge:
            continue
        m = lt == t
        if m.sum() > 6:
            continue
        ring = ndimage.binary_dilation(m) & ~m & op
        vals = a[ring]
        if len(vals):
            a[m] = np.bincount(vals).argmax()
            al[m] = 7
            op[m] = True
    # 2) 외톨이 색 점 (두 번)
    for _ in range(2):
        out = a.copy()
        for y in range(1, H - 1):
            for x in range(1, W - 1):
                if not op[y, x] or keep[y, x]:
                    continue
                v = a[y, x]
                n4 = ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1))
                if not all(op[q] for q in n4):
                    continue   # 실루엣 가장자리: 외곽선
                if any(a[q] == v for q in n4):
                    continue
                nb = [a[y + dy, x + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1) if (dy or dx) and op[y + dy, x + dx]]
                out[y, x] = np.bincount(nb).argmax()
        a = out
    # 4) 머리카락 하이라이트가 흰색(양말·신발·밴드 색)으로 잡힌 것 → 머리색 (헤어 시트 그림은 색이 부드러워 머리 가장자리에 흰 점·선이 많았다)
    #    흰 덩어리의 둘레가 주로 머리(4·5)·외곽선이면 머리, 피부·유니폼에 붙은 것(손목 밴드)·발(신발)은 둔다
    #    피부 안에 갇힌 작은 유니폼색 얼룩(다리 그늘이 유니폼으로 잡힌 것) → 피부 그늘
    def fix_blobs(vals, ok_nb, to, max_px):
        nonlocal a
        lab, n = ndimage.label(np.isin(a, vals))
        if not n: return
        for i in range(1, n + 1):
            m = lab == i
            if m.sum() > max_px: continue
            ring = ndimage.binary_dilation(m) & ~m & op
            if not ring.any(): continue
            nb = a[ring]
            if np.isin(nb, ok_nb).mean() >= 0.6:
                a[m] = to
    fix_blobs([8, 12, 13, 15], [4, 5, 1, 14], 4, 60)
    fix_blobs([6, 7], [2, 3, 1], 3, 40)
    # 머리카락 속 살색 점 (머리끝·광택이 피부색으로 잡힌 것) → 머리 그늘색 (2026-11-26 사용자 "살색점")
    fix_blobs([2, 3], [4, 5, 1, 14], 5, 14)
    # 머리와 배경 경계의 살색 점(검은 머리와 밝은 배경 사이 중간색): 불투명 이웃의 절반 이상이 머리카락이면 머리 그늘색
    for _ in range(3):
        hm = np.isin(a, (4, 5)).astype(np.int16); om = (a > 0).astype(np.int16)
        k3 = np.ones((3, 3), np.int16)
        hn = ndimage.convolve(hm, k3, mode="constant") - hm
        on = ndimage.convolve(om, k3, mode="constant") - om
        t = np.isin(a, (2, 3)) & (hn * 2 >= on) & (hn >= 2) & ~keep
        if not t.any():
            break
        a[t] = 5
    # 5) 밝은색/그늘색 점박이 다듬기 (2026-11-26 "스프라이트 지저분"): 원본 팔꿈치·주름 선이 피부 그늘 1픽셀 줄로 남아
    #    팔이 문신처럼 얼룩져 보였다. 몸 안쪽(실루엣 가장자리 아님)의 1픽셀 폭 그늘 줄·외톨이 점을 밝은색으로
    inner4 = op.copy()
    inner4[1:, :] &= op[:-1, :]; inner4[:-1, :] &= op[1:, :]; inner4[:, 1:] &= op[:, :-1]; inner4[:, :-1] &= op[:, 1:]
    for lt_, dk_ in ((2, 3), (4, 5), (6, 7), (9, 10)):
        part = (a == lt_) | (a == dk_)
        for v_, o_ in ((dk_, lt_), (lt_, dk_)):
            m = a == v_
            thin = m & ~ndimage.binary_opening(m, structure=np.ones((2, 2)))
            # 둘레 8칸이 대부분 같은 부위의 다른 단계일 때만 (다른 부위와의 경계선은 둔다)
            other = ndimage.uniform_filter((a == o_).astype(np.float32), 3) * 9
            only = ndimage.uniform_filter((op & ~part).astype(np.float32), 3) == 0   # 둘레 3×3 에 다른 부위가 없음 (팔처럼 가는 곳 포함)
            flip = thin & inner4 & ~keep & (other >= 3) & only | (m & inner4 & ~keep & (other >= 7))
            a[flip] = o_
    # 6) 실루엣 테두리 정리 (2026-11-26 "끝에 픽셀 정리 안 됐어"): 위의 점 정리는 '실루엣 가장자리 점은 외곽선'이라 두어서
    #    테두리에 흰·회색(배경과 섞인 색)·피부 그늘·검정 점이 프레임당 ~47개 남았다.
    #    - 이웃이 하나뿐인 삐죽 튀어나온 칸은 지운다
    #    - 둘레(불투명 8칸)에 같은 색이 1칸 이하인 테두리 칸은 둘레에서 가장 많은 색으로 (신발처럼 흰색이 모인 곳은 둘레도 흰색이라 남는다)
    for _ in range(2):
        opq = al >= 1
        nbn = ndimage.convolve(opq.astype(np.int16), np.ones((3, 3), np.int16), mode="constant") - opq
        spur = opq & (nbn <= 1)
        a[spur] = 0; al[spur] = 0; opq &= ~spur
        edge = opq & ~ndimage.binary_erosion(opq)
        out = a.copy()
        for y, x in zip(*np.nonzero(edge & ~keep)):
            nb = [a[y + dy, x + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                  if (dy or dx) and 0 <= y + dy < H and 0 <= x + dx < W and opq[y + dy, x + dx]]
            if nb and nb.count(a[y, x]) <= 1:
                out[y, x] = np.bincount(nb).argmax()
        a = out
    res = Image.new("P", im.size, 0)
    res.putdata(a.ravel().astype(np.uint8).tolist())
    return res, al


_BL = None
ORIG_NAMES = None


def main(ART=None, write=True):
    global _BL, ORIG_NAMES
    if ORIG_NAMES is None: ORIG_NAMES = {n for n, _ in FRAMES}
    sheet = Image.new("P", (TW, TH), 0)
    table = []
    bl = None
    an = {}
    an_alpha = {}
    if SRC == "anim":   # Gemini 동작 클립 우선, 표에 없는 프레임은 Blender(VRoid)로
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import mkanim, anim_frames
        clips = {}
        for nm, (clip, idx, mode) in anim_frames.ANIM.items():
            gif = os.path.join(ROOT, "art/anim", f"anim_{clip}.gif")
            sheet_png = os.path.join(ROOT, "art/sheets", f"sheet_{clip}.png")
            if clip not in clips:
                gif = os.path.join(ROOT, "art/anim", f"anim_{clip}.gif")
                sheet_png = os.path.join(ROOT, "art/sheets", f"sheet_{clip}.png")   # Gemini 이미지 시트 (영상이 막힐 때)
                clips[clip] = mkanim.convert_clip(gif if os.path.exists(gif) else sheet_png)
            a = clips[clip][idx]
            al_src = mkanim.ALPHAS.get(gif if os.path.exists(gif) else sheet_png)
            an_alpha[nm] = al_src[idx] if al_src else None
            im = Image.new("P", (FW, FH), 0)
            im.putdata(a.ravel().tolist())
            nx, ny = mkanim.hand_xy(a, mode)
            an[nm] = (im, (FW // 2, 20, 0, FW // 2, nx, ny))
    if SRC in ("blender", "anim"):
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "blender"))
        import build
        if _BL is None:
            _BL = build.render_all()
            build.preview(_BL, os.path.join(ROOT, "gfx/blender_preview.png"))
        bl = _BL
    # XL 화풍 프레임 (art/xl/NAME.png): 원래 프레임 자세를 밑그림으로 Illustrious-XL 로 다시 그린 것 → 있으면 그것으로 바꾼다
    # 크기는 원래 프레임의 인물 키에 맞추고, 머리·손 위치 정보는 원래 것을 쓴다 (자세가 같다)
    # 그림 폴더: art/gpt (ChatGPT 메인 화풍, 2026-11-26 기본) / art/xl (예전 로컬 XL). SPRITE_ART=xl 로 되돌린다
    ART = ART or os.environ.get("SPRITE_ART", "gpt")
    XL = os.path.join(ROOT, "art", ART)
    if os.environ.get("XL", "1") == "1" and os.path.isdir(XL):
        import mkanim, anim_frames
        # 새 프레임: FRAMES 에 없는 이름의 그림 — 방향 그림(<프레임>_<방향>) 또는 대체 중인 자세(anim_frames.FALLBACK)
        # 머리 위치 등 정보는 바탕 프레임 것을 빌리고, 손 위치·크기는 새 그림에서 잰다
        known = ORIG_NAMES   # 여러 세트를 차례로 만들 때 앞 세트가 붙인 새 프레임도 바탕을 다시 찾게
        base_of = {}
        for fp in sorted(glob.glob(os.path.join(XL, "*.png"))):
            n = os.path.basename(fp)[:-4]
            if n in known: continue
            b = n.rsplit("_", 1)[0] if "_" in n and n.rsplit("_", 1)[1] in anim_frames.DRAW_DIRS else anim_frames.FALLBACK.get(n)
            if b in known:
                base_of[n] = b
                if n not in dict(FRAMES): FRAMES.append((n, dict(FRAMES)[b]))
        if base_of: print("새 프레임", base_of)
        # 통일 화풍 그림 목록 (art/xl/style2.txt): 빨강·검정 투톤 상의 → 색 분류 규칙을 따로
        st2p = os.path.join(XL, "style2.txt")
        style2 = set(open(st2p, encoding="utf-8").read().split()) if os.path.exists(st2p) else set()
        names, rgbs, scales = [], [], []
        for name, _p in FRAMES:
            fp = os.path.join(XL, name + ".png")
            src_name = base_of.get(name, name)
            orig = an.get(src_name) or (bl.get(src_name) if bl is not None else None)
            if not os.path.exists(fp) or orig is None:
                continue
            oa = np.asarray(orig[0])
            ys = np.nonzero(oa)[0]
            h0 = ys.max() - ys.min() + 1                     # 원래 인물 키 (텍셀)
            rgb = np.asarray(Image.open(fp).convert("RGB"))
            fgm = ~mkanim.bg_mask(rgb)
            gy = np.nonzero(mkanim.biggest_component(fgm))[0]
            names.append(name); rgbs.append(rgb); scales.append(h0 / max(gy.max() - gy.min() + 1, 1))
        # 몸 크기 맞춤 (art/xl/body_size.json): 인물 키(팔·자세 따라 달라진다) 대신
        # OpenPose 뼈 길이(몸통·허벅지·정강이·위팔, tools/bodylen.py)로 잰 몸 크기를 모든 프레임에서 같게 한다 — 자세마다 선수가 커졌다 작아졌다 했다
        bs_path = os.path.join(XL, "body_size.json")
        if names and os.path.exists(bs_path) and os.environ.get("BODYFIT", "1") == "1":
            import json
            size = json.load(open(bs_path, encoding="utf-8"))["size"]
            have = [i for i, n in enumerate(names) if n in size]
            if have:
                c = float(np.median([scales[i] * size[names[i]] for i in have]))   # 전체 평균 크기는 지금과 같게
                for i in have:
                    scales[i] = c / size[names[i]]
                print(f"몸 크기 맞춤 {len(have)}/{len(names)} 프레임")
        if names:
            res = {}
            if ART.startswith("gpt"):   # ChatGPT 메인 화풍: 이 화풍의 실제 색으로 부위 분류 (mkanim STYLE3)
                groups = (([*range(len(names))], "gpt"),)
            else:
                groups = (([i for i, n in enumerate(names) if n not in style2], "xl"), ([i for i, n in enumerate(names) if n in style2], "u2"))
            for grp, key in groups:
                if not grp: continue
                o = mkanim.convert_images([rgbs[i] for i in grp], [scales[i] for i in grp], key)
                for i, a, al in zip(grp, o, mkanim.ALPHAS[key]): res[i] = (a, al)
            out = [res[i][0] for i in range(len(names))]
            alps = [res[i][1] for i in range(len(names))]
            for name, a, al in zip(names, out, alps):
                im = Image.new("P", (FW, FH), 0)
                im.putdata(a.ravel().tolist())
                src_name = base_of.get(name, name)
                meta = (an.get(src_name) or bl[src_name])[1]
                # 손 위치(공 닿는 점)는 새 그림에서 다시 잰다: XL 그림은 팔 길이·비율이 달라 예전 값이면 공이 손에서 어긋난다
                mode = anim_frames.ANIM[src_name][2] if src_name in anim_frames.ANIM else ("up" if src_name.startswith(("SET", "JUMPSET", "BACKSET", "BLOCK", "OVERPASS")) else "forward")
                nx, ny = mkanim.hand_xy(a, mode)
                meta = meta[:4] + (nx, ny)
                an[name] = (im, meta)
                an_alpha[name] = al
            print(f"XL 화풍 프레임 {len(names)}개")
    alpha_sheet = np.zeros((TH, TW), np.uint8)
    for i, (name, p) in enumerate(FRAMES):
        if name in an:
            im, (hx, hy, ha, fx, nx, ny) = an[name]
        elif bl is not None:
            im, (hx, hy, ha, fx, nx, ny) = bl[name]
        else:
            im, (hx, hy, ha, fx, nx, ny) = draw_frame(p)
        col, row = i % COLS, i // COLS
        ai = an_alpha.get(name)
        if ai is None:
            ai = (np.asarray(im) > 0).astype(np.uint8) * 7
        if os.environ.get("DESPECKLE", "1") == "1":
            im, ai = despeckle(im, ai)
        sheet.paste(im, (col * FW, row * FH))
        alpha_sheet[row * FH:(row + 1) * FH, col * FW:(col + 1) * FW] = ai
        table.append((name, col * FW, row * FH, hx, hy, ha, fx, nx, ny))
    assert len(FRAMES) <= COLS * ROWS
    for s in range(HAIR_TILES):
        sheet.paste(hair_tile(s), (s * 16, HAIR_V))
    pal = []
    for c in PREVIEW_PAL:
        pal.extend(c)
    sheet.putpalette(pal + [0] * (768 - len(pal)))
    os.makedirs(os.path.join(ROOT, "gfx"), exist_ok=True)
    suf = "" if ART in ("gpt", "xl") else "_" + ART
    sheet.save(os.path.join(ROOT, f"gfx/players_sheet{suf}.png"))
    prev = sheet.convert("RGB").resize((TW * 2, TH * 2), Image.NEAREST)
    prev.save(os.path.join(ROOT, f"gfx/players_preview{suf}.png"))

    # 낱장 프레임 라이브러리 (메인 RAM) — VRAM에는 선수별 칸에 지금 프레임만 스트리밍한다
    px = sheet.load()
    def pack(x0, y0, w, h):
        out = bytearray()
        for y in range(y0, y0 + h):
            for x in range(x0, x0 + w, 2):
                out.append((px[x, y] & 15) | ((px[x + 1, y] & 15) << 4))
        return out
    def pack8(x0, y0, w, h):   # A3I5: 위 3비트 알파(0~7) + 아래 5비트 색 번호
        out = bytearray()
        for y in range(y0, y0 + h):
            for x in range(x0, x0 + w):
                out.append(((int(alpha_sheet[y, x]) & 7) << 5) | (px[x, y] & 31))
        return out
    # 프레임마다 LZ77(BIOS 0x10)로 압축해 이어 붙인다 (200~250프레임이면 비압축 2.7MB라 4MB RAM에 안 들어간다)
    import lz10
    lz, raw_n = [], 0
    for name, u, v, *_ in table:
        raw = bytes(pack8(u, v, FW, FH))
        raw_n += len(raw)
        z = bytearray(lz10.compress(raw))
        while len(z) % 4: z.append(0)   # BIOS 풀기는 4바이트 정렬 주소에서
        lz.append(bytes(z))
    rows = [y for y in range(FH) for x in range(FW) if px[x, y] not in (0, 1)]   # IDLE0 = 시트 첫 칸
    res = dict(table=table, lz=lz, raw_n=raw_n, stand_h=GROUND - min(rows) + 1, hair=pack(0, HAIR_V, 64, 16), art=ART)
    if write:
        write_out([res])
    return res


def write_out(sets):
    """세트들(헤어 모양별 같은 프레임 묶음)을 이어 붙여 source/sprite_data.* 로. 세트 k 의 프레임 i = k*FR_COUNT + i"""
    import json
    correction_path = os.path.join(ROOT, 'tools', 'sprite_scale_corrections.json')
    corrections = json.load(open(correction_path, encoding='utf-8'))['sets'] if os.path.exists(correction_path) else {}
    # 옛 변환 경로도 같은 최대 칸으로 포장하고 원래 표시 영역은 메타데이터에 남긴다.
    for st in sets:
        if 'width' not in st:
            st.update(width=160,height=128,geometry=[(FW,FH,GROUND)]*len(st['table']))
    width, height = sets[0]['width'], sets[0]['height']
    table = sets[0]["table"]
    names0 = [t[0] for t in table]
    for st in sets[1:]:
        assert [t[0] for t in st["table"]] == names0, "세트마다 프레임 목록이 같아야 한다"
    lib, offs, raw_n = bytearray(), [], 0
    for st in sets:
        raw_n += st["raw_n"]
        for z in st["lz"]:
            offs.append(len(lib)); lib += z
    hair, stand_h = sets[0]["hair"], sets[0]["stand_h"]
    builtin_hair = int(sets[0].get("builtin_hair", True))
    assert all(int(st.get("builtin_hair", True)) == builtin_hair for st in sets)
    direction_type = "uint16_t" if len(table) > 256 else "uint8_t"
    cache_bytes=(max(w*h for st in sets for w,h,g in st["geometry"])+31)//32*32
    h = ["// 자동 생성: tools/mksprite.py", "#pragma once", "#include <stdint.h>", "",
         "typedef struct { int16_t hx, hy, ha, fx, nx, ny; uint16_t scale_q12; uint8_t w, h, ground; } SprFrame;   // 머리 중심, 고개 각도(도), 발 x, 가까운 손, 표시 배율(Q12)",
         "extern const uint8_t SPR_LZ[];       // 프레임마다 LZ77 압축 (풀면 해당 SprFrame.w*h 바이트 A3I5)",
         "extern const uint32_t SPR_LZ_OFF[];  // 프레임 → SPR_LZ 안 시작 위치 (세트 k 의 프레임 i = k*FR_COUNT+i)",
         "extern const uint8_t SPR_HAIR[];     // 64x16 (헤어 장식 4종, 예전 방식)",
         "extern const SprFrame SPR_FRAMES[];",
         "extern const uint16_t SPR_STORAGE_SCALE_Q12[];   // 자세 보정을 적용하기 전 저장 칸 복원 배율",
         f"#define SPR_W {width}", f"#define SPR_H {height}", f"#define SPR_GROUND {GROUND}", "#define SPR_BASE_W 96   // 무대 배율의 기존 기준 폭",
         f"#define SPR_BYTES {cache_bytes}   // 최대 압축 해제 크기, 캐시 행은 32바이트 정렬",
         f"#define SPR_BUILTIN_HAIR {builtin_hair}   // 1이면 완성 그림, 0이면 분리 머리 부품을 실행 중 조립",
         f"#define SPR_SETS {len(sets)}   // 헤어 모양별 프레임 세트 ({', '.join(st['art'] for st in sets)}) — 선수 hair_style 로 고른다",
         f"#define SPR_STAND_H {stand_h}.0f   // IDLE0 서 있는 키(텍셀)", "", "enum {"]
    for name, *_ in table:
        h.append(f"    FR_{name},")
    h += ["    FR_COUNT", "};"]
    import anim_frames as _af
    have = set(names0)
    h.append("// 대체 프레임: 그림이 생기면 FRAMES 에 들어와 이 줄이 사라진다")
    for new_, old_ in _af.FALLBACK.items():
        if new_ not in have:
            h.append(f"#define FR_{new_} FR_{old_}")
    h += ["// 방향별 프레임: SPR_DIR[프레임][0 NE, 1 N, 2 SE, 3 S] (그림이 없으면 그 프레임 그대로)",
          f"extern const {direction_type} SPR_DIR[][4];"]
    color32 = "palette" in sets[0]
    h.append(f"#define SPR_PAL_COLORS {32 if color32 else 16}")
    if color32:
        h += ["extern const uint8_t SPR_RGB[32][3];", "extern const uint8_t SPR_GROUP[32];   // 2 피부, 4 머리, 6 상의, 0 원화 고정색"]
    with open(os.path.join(ROOT, "source/sprite_data.h"), "w", encoding="utf-8") as output:
        output.write("\n".join(h) + "\n")
    c = ["// 자동 생성: tools/mksprite.py", '#include "sprite_data.h"', ""]
    def arr(name, data):
        c.append(f"const uint8_t {name}[] __attribute__((aligned(4))) = {{")
        for k in range(0, len(data), 32):
            c.append("    " + ",".join(str(x) for x in data[k:k + 32]) + ",")
        c.append("};")
    arr("SPR_LZ", lib)
    c.append("const uint32_t SPR_LZ_OFF[] = {" + ",".join(map(str, offs)) + "};")
    arr("SPR_HAIR", hair)
    idx = {name: i for i, name in enumerate(names0)}
    c.append(f"const {direction_type} SPR_DIR[][4] = {{")
    for name in names0:
        c.append("    {" + ", ".join(str(idx.get(f"{name}_{d}", idx[name])) for d in _af.DRAW_DIRS) + f"}},   // {name}")
    c.append("};")
    storage_scales = [q for st in sets for q in st.get('scales', [4096]*len(st['table']))]
    c.append('const uint16_t SPR_STORAGE_SCALE_Q12[] = {' + ','.join(map(str, storage_scales)) + '};')
    c.append("const SprFrame SPR_FRAMES[] = {")
    for st in sets:
        c.append(f"    // 세트 {st['art']}")
        for i, (name, u, v, hx, hy, ha, fx, nx, ny) in enumerate(st["table"]):
            q = st.get("scales", [4096] * len(st["table"]))[i]
            factor = corrections.get(st['art'], {}).get(name, 1.0)
            assert math.isfinite(factor) and 0.5 <= factor <= 1.5, f'{name}: 자세 보정 배율 범위 오류'
            q = round(q * factor)
            assert 0 < q <= 65535, f"{name}: 표시 배율 저장 범위 초과"
            w, h_, ground = st["geometry"][i]
            assert 0 < w <= width and 0 < ground < h_ <= height
            c.append(f"    {{{round(hx)}, {round(hy)}, {round(ha)}, {fx}, {round(nx)}, {round(ny)}, {q}, {w}, {h_}, {ground}}},   // {name}")
    c.append("};")
    if color32:
        c.append("const uint8_t SPR_RGB[32][3] = {")
        c += ["    {" + ",".join(map(str, rgb)) + "}," for rgb in sets[0]["palette"]]
        c.append("};")
        c.append("const uint8_t SPR_GROUP[32] = {" + ",".join(map(str, sets[0]["groups"])) + "};")
    with open(os.path.join(ROOT, "source/sprite_data.c"), "w", encoding="utf-8") as output:
        output.write("\n".join(c) + "\n")
    print(f"세트 {len(sets)}개 × 프레임 {len(table)}개, 압축 {len(lib)}바이트 (원래 {raw_n}, {raw_n / max(1, len(lib)):.1f}배)")


if __name__ == "__main__":
    # 확정 원화는 원화색 보존 경로로. 옛 부위색 변환은 명시적으로만 실행한다.
    if os.environ.get("SPRITE_COLOR", "1") != "0" and os.path.exists(os.path.join(ROOT, "tools", "sprite_layout.json")):
        from mksprite_color import main as color_main
        color_main()
        raise SystemExit(0)
    sets = os.environ.get("SPRITE_SETS")   # 예: gpt_h0,gpt_h1,gpt_h2,gpt_h3 (헤어 모양 순서 = 엔진 hair_style)
    if sets:
        write_out([main(a, write=False) for a in sets.split(",")])
    else:
        main()
