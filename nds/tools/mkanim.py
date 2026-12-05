#!/usr/bin/env python3
"""Gemini 동작 GIF(art/incoming/anim_*.gif) → 96x112 16색 팔레트 인덱스 프레임 (게임 스프라이트 규격)

  python3 tools/mkanim.py [미리보기.png]

처리
  1. 흰 배경·그림자 제거 (가장자리에서 이어진 밝은 무채색만)
  2. 인물을 한 가지 배율로 줄인다 (서 있는 키 = SPR_STAND_H 픽셀), 가장 낮은 점을 바닥에 맞춘다
  3. 색으로 부위를 나눠 팔레트 번호로: 피부 2/3, 머리 4/5, 유니폼 6/7, 반바지 9/10, 무릎보호대 11, 신발 12/13, 외곽선 1
     (팀 색 교체는 유니폼(6/7)·반바지(9/10) 번호를 바꾸는 것으로 그대로 된다)
"""
import colorsys, os, sys
import numpy as np
from collections import deque
from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FW, FH, GROUND = 96, 112, 108
STAND_H = 76                      # 서 있는 키(칸 112 중): 팔을 위로 뻗어도 칸 안에 들어오게 (픽셀) — sprite_data.h SPR_STAND_H 와 같게
SS = 3                            # 부위 판정은 3배 해상도에서, 줄일 때 가장 많은 색


def load_frames(path):
    """GIF 클립이면 프레임들, 시트 이미지(art/sheets/sheet_*.png)면 칸을 잘라 위→아래, 왼→오 순서로"""
    if path.endswith(".png"):
        return load_sheet(path)
    im = Image.open(path)
    out = []
    for k in range(getattr(im, "n_frames", 1)):
        im.seek(k)
        out.append(np.asarray(im.convert("RGB")).copy())
    return out


def load_sheet(path):
    import cutsheet
    rgb = np.asarray(Image.open(path).convert("RGB"))
    h, w, _ = rgb.shape
    bg = cutsheet.background_mask(rgb)
    boxes = cutsheet.merge(cutsheet.components(~bg, min_px=h * w // 3000), gap=max(6, w // 100))
    big = max(b[4] for b in boxes)
    boxes = [b for b in boxes if b[4] > big * 0.15]
    rows = []
    for b in sorted(boxes, key=lambda b: (b[1] + b[3]) / 2):
        cy = (b[1] + b[3]) / 2
        for r in rows:
            if abs(r[0] - cy) < (b[3] - b[1]) * 0.45:
                r[1].append(b); break
        else:
            rows.append([cy, [b]])
    order = [b for r in sorted(rows, key=lambda r: r[0]) for b in sorted(r[1], key=lambda b: b[0])]
    mw = max(b[2] - b[0] for b in order) + 40
    mh = max(b[3] - b[1] for b in order) + 40
    out = []
    for x0, y0, x1, y1, _ in order:
        cv = np.full((mh, mw, 3), 255, np.uint8)
        cw, ch = x1 - x0, y1 - y0
        ox, oy = (mw - cw) // 2, mh - 20 - ch          # 발(가장 낮은 점)을 같은 높이에
        cv[oy:oy + ch, ox:ox + cw] = rgb[y0:y1, x0:x1]
        out.append(cv)
    return out


def bg_mask(rgb):
    """가장자리에서 이어진 밝고 채도 낮은 영역 = 배경(그림자 포함)"""
    r, g, b = rgb[..., 0].astype(int), rgb[..., 1].astype(int), rgb[..., 2].astype(int)
    mx, mn = np.maximum(np.maximum(r, g), b), np.minimum(np.minimum(r, g), b)
    light = (mx > 150) & (mx - mn < 38)
    if XLMODE:   # XL 그림: 흰 신발·양말(밝은 회색)이 배경으로 지워져 발이 잘렸다 → 거의 순백만 배경
        light = (mn > 238) & (mx - mn < 14)
    h, w = light.shape
    bg = np.zeros((h, w), bool)
    q = deque()
    for x in range(w):
        for y in (0, h - 1):
            if light[y, x] and not bg[y, x]:
                bg[y, x] = True; q.append((y, x))
    for y in range(h):
        for x in (0, w - 1):
            if light[y, x] and not bg[y, x]:
                bg[y, x] = True; q.append((y, x))
    while q:
        y, x = q.popleft()
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            ny, nx = y + dy, x + dx
            if 0 <= ny < h and 0 <= nx < w and light[ny, nx] and not bg[ny, nx]:
                bg[ny, nx] = True; q.append((ny, nx))
    if XLMODE:   # 밑그림 흐림에서 생긴 옅은 후광(밝은 무채색 테두리)만 세 겹 벗긴다
        from scipy import ndimage
        halo = (mx > 222) & (mx - mn < 22)
        for _ in range(3):
            edge = ndimage.binary_dilation(bg) & ~bg & halo
            bg |= edge
    return bg


def remove_pockets(rgb, fg):
    """팔·다리 사이처럼 가장자리와 이어지지 않은 흰 구멍을 배경으로: 유니폼 번호(둘레가 주황)와 발 근처 흰색(양말·신발)은 남긴다"""
    f = rgb.astype(np.float32) / 255
    mx, mn = f.max(axis=2), f.min(axis=2)
    light = fg & (mx > 0.78) & ((mx - mn) < 0.16)
    if STYLE3:   # 이 화풍은 피부가 아주 밝다(채도 0.13): 거의 순백만 틈으로 본다 (피부가 통째로 지워졌다)
        light = fg & (mn > 0.93) & ((mx - mn) < 0.04)
    h, w = light.shape
    ys, xs = np.nonzero(fg)
    top, bot = ys.min(), ys.max()
    hue_or = (f[..., 0] > 0.6) & (f[..., 0] - f[..., 2] > 0.35) & (f[..., 1] < 0.7)     # 주황 계열
    seen = np.zeros((h, w), bool)
    out = fg.copy()
    for y0 in range(h):
        for x0 in range(w):
            if light[y0, x0] and not seen[y0, x0]:
                comp = [(y0, x0)]; seen[y0, x0] = True; q = deque(comp); cells = []
                while q:
                    y, x = q.popleft(); cells.append((y, x))
                    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        ny, nx = y + dy, x + dx
                        if 0 <= ny < h and 0 <= nx < w and light[ny, nx] and not seen[ny, nx]:
                            seen[ny, nx] = True; q.append((ny, nx))
                cy = sum(c[0] for c in cells) / len(cells)
                rel = (cy - top) / max(bot - top, 1)
                rel_top = (min(c[0] for c in cells) - top) / max(bot - top, 1)
                if (rel > 0.80 and rel_top > 0.84) or len(cells) < 10:
                    continue                                     # 발 근처 흰색(양말·신발) / 점 같은 하이라이트
                # (가운데가 발 근처라도 위로 길게 뻗은 흰 틈 = 다리 사이 배경 → 지운다)
                ring = 0; orange = 0
                for (y, x) in cells[::3]:
                    for dy, dx in ((2, 0), (-2, 0), (0, 2), (0, -2)):
                        ny, nx = y + dy, x + dx
                        if 0 <= ny < h and 0 <= nx < w and not light[ny, nx] and fg[ny, nx]:
                            ring += 1; orange += hue_or[ny, nx]
                if ring and orange / ring > 0.45:
                    continue                                     # 유니폼 번호·줄무늬
                for (y, x) in cells:
                    out[y, x] = False
    return out


def biggest_component(fg):
    """남은 얼룩(노이즈)을 버리고 가장 큰 덩어리와 그 근처만"""
    h, w = fg.shape
    lab = np.zeros((h, w), np.int32)
    sizes = {}
    n = 0
    for y0 in range(0, h, 2):
        for x0 in range(0, w, 2):
            if fg[y0, x0] and not lab[y0, x0]:
                n += 1
                q = deque([(y0, x0)]); lab[y0, x0] = n; c = 0
                while q:
                    y, x = q.popleft(); c += 1
                    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        ny, nx = y + dy, x + dx
                        if 0 <= ny < h and 0 <= nx < w and fg[ny, nx] and not lab[ny, nx]:
                            lab[ny, nx] = n; q.append((ny, nx))
                sizes[n] = c
    if not sizes:
        return fg
    big = max(sizes, key=sizes.get)
    keep = np.zeros_like(fg)
    for k, v in sizes.items():
        if k == big or v > sizes[big] * 0.04:
            keep |= lab == k
    return keep


XLMODE = False   # True: XL 화풍(분홍 유니폼·검정 반바지) 색 규칙
STYLE3 = False   # True: ChatGPT 메인 화풍(2026-11-25, 아주 밝은 피부·보라빛 검은 머리·빨강/검정 상의) — 실제 쓰인 색에 가장 가까운 부위로 (key "g…")
# 그 그림들에서 뽑은 색 → 부위 (k-means 16색을 사람이 이름 붙임). 그늘 단계는 shade() 가 밝기로 나눈다
STYLE3_COLORS = [
    ((251, 228, 217), 2), ((229, 194, 192), 2), ((240, 210, 200), 2),                     # 피부
    ((77, 63, 88), 4), ((64, 54, 74), 4), ((97, 87, 97), 4), ((90, 75, 105), 4),          # 머리카락 (보라빛)
    ((208, 66, 69), 6), ((160, 51, 57), 6), ((220, 127, 129), 6), ((185, 60, 64), 6),     # 상의 빨강
    ((41, 41, 49), 9), ((51, 48, 57), 9), ((31, 31, 36), 9),                              # 하의·보호대·상의 검정
    ((253, 252, 252), 12), ((193, 186, 188), 12), ((167, 160, 163), 12), ((141, 134, 138), 12), ((121, 110, 116), 12),  # 흰 소매·보호대·양말·신발
]
FOOT_FAR = 0.72  # STYLE3: 머리 중심에서 (가장 먼 몸 점 거리 × 이것) 이상 떨어진 흰 조각만 양말·신발
STYLE2 = False   # True: 통일 화풍(2026-11-25, 빨강·검정 투톤 상의·광택 머리) 추가 규칙 — convert_images(key 가 "u" 로 시작)


def classify(rgb, fg, body_top, body_bot):
    """픽셀 → 부위 번호 (0 배경, 1 외곽선 …). rgb: HxWx3, fg: 전경 마스크"""
    h, w, _ = rgb.shape
    out = np.zeros((h, w), np.uint8)
    f = rgb.astype(np.float32) / 255
    mx, mn = f.max(axis=2), f.min(axis=2)
    v = mx
    s = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-6), 0)
    r, g, b = f[..., 0], f[..., 1], f[..., 2]
    # 색상(도)
    d = np.maximum(mx - mn, 1e-6)
    hue = np.where(mx == r, ((g - b) / d) % 6, np.where(mx == g, (b - r) / d + 2, (r - g) / d + 4)) * 60
    ys = np.arange(h)[:, None] * np.ones((1, w))
    rel = (ys - body_top) / max(body_bot - body_top, 1)           # 0 머리끝 … 1 발끝

    orange = (hue > 5) & (hue < 42) & (s > 0.55) & (v > 0.5)
    skin = (hue > 8) & (hue < 38) & (s > 0.18) & (s <= 0.55) & (v > 0.6)
    blue = (hue > 195) & (hue < 260) & (s > 0.3)
    navy = blue & (v < 0.45)
    shoe_blue = blue & (v >= 0.45)
    dark = (v < 0.32) & ((s < 0.5) | XLMODE)   # XL 그림 머리카락은 아주 어두운 보라(채도 높음)
    white = (s < 0.22) & (v > 0.7)

    out[fg] = 12                                                    # 기본: 신발 흰색
    out[fg & white] = 12
    out[fg & skin] = 2
    out[fg & orange] = 6
    out[fg & navy] = 9
    out[fg & shoe_blue] = 13
    out[fg & dark] = 1
    # 어두운 덩어리: 윗부분이면 머리카락, 아랫부분이면 무릎보호대, 얇은 선은 외곽선
    thick = np.asarray(Image.fromarray((fg & dark).astype(np.uint8) * 255).filter(ImageFilter.MinFilter(5))) > 0
    thick = np.asarray(Image.fromarray(thick.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(5))) > 0
    out[fg & dark & thick & (rel < 0.28)] = 4
    out[fg & dark & thick & (rel >= 0.28) & (rel < 0.86)] = 11
    if XLMODE:
        # XL 화풍 그림: 유니폼은 분홍·자홍(색상 300~360·0~8도), 반바지는 검정
        # 피부: 붉은 기 도는 분홍빛(색상 340~360·0~40도, 채도 낮음~중간)까지 — 그늘이 회색으로 떨어지지 않게
        skin_x = ((hue < 40) | (hue > 340)) & (s > 0.08) & (s <= 0.55) & (v > 0.45) & ~dark
        out[fg & skin_x] = 2
        out[fg & (rel > 0.84) & (s < 0.2) & (v > 0.6)] = 12   # 발끝의 채도 낮은 밝은 색 = 흰 신발 (피부로 잡히던 것)
        pinkish = (((hue > 300) & (s > 0.6)) | ((hue < 8) & (s > 0.62))) & (v > 0.3)   # 유니폼은 채도가 높다
        out[fg & pinkish] = 6
        # 검은 덩어리 중 유니폼에 맞닿은 것 = 반바지(9), 떨어진 아래쪽 것 = 무릎보호대(11)로 둔다
        from scipy import ndimage
        lab, nl = ndimage.label(fg & dark & thick & (rel >= 0.2))
        near = ndimage.binary_dilation(out == 6, iterations=4)
        for i in range(1, nl + 1):
            m = lab == i
            if (m & near).sum() > 3:
                out[m] = 9
    if XLMODE and STYLE3:
        cs = np.array([c for c, _ in STYLE3_COLORS], np.float32)
        ls = np.array([l for _, l in STYLE3_COLORS], np.uint8)
        d = ((rgb.astype(np.float32)[..., None, :] - cs[None, None]) ** 2).sum(-1)
        res = np.zeros((h, w), np.uint8)
        res[fg] = ls[d.argmin(-1)][fg]
        from scipy import ndimage
        # 검은 머리 ↔ 반바지 검정 가르기 (2026-11-26 사용자 "머리털"·"살색점"): 아주 검은 머리는 반바지 검정(9)에 더 가까워
        # 포니테일 절반이 9번이 됐고 게임에서 팀 반바지색으로 얼룩졌다. 원본에서 머리는 더 밝고 붉은 기(밝기 61~75, R-B +7~13),
        # 검정 천(반바지·무릎)은 더 어둡고 중립(밝기 ~49, R-B +1~6). 확실한 칸만 씨앗으로 잡고, 애매한 칸은 이어진 쪽에서
        # 먼저 닿는 편을 따른다 (색만으로 칸마다 정하면 점박이, 위치만으로 정하면 자세마다 예외가 생겼다)
        rb = rgb[..., 0].astype(np.int16) - rgb[..., 2]
        vv = rgb.max(axis=2)
        dk = fg & np.isin(res, (4, 9))
        Hs = dk & (vv >= 62) & (rb >= 9)
        Bs = dk & (vv <= 46) & (rb <= 4)
        if Hs.any() and Bs.any():
            free = dk & ~Hs & ~Bs
            st8 = np.ones((3, 3), bool)
            for _ in range(400):
                gh = ndimage.binary_dilation(Hs, st8) & free
                gb = ndimage.binary_dilation(Bs, st8) & free
                tie = gh & gb
                gh &= ~tie; gb &= ~tie
                free &= ~tie   # 같은 걸음에 둘 다 닿은 칸은 원래 분류 그대로
                if not (gh.any() or gb.any()):
                    break
                Hs |= gh; Bs |= gb; free &= ~(gh | gb)
            res[Hs] = 4
            res[Bs] = 9
        # 검정 덩어리 중 아래쪽(무릎 근처) 떨어진 것 = 무릎 보호대
        lab, nl = ndimage.label(res == 9)
        for i in range(1, nl + 1):
            m = lab == i
            yy = np.nonzero(m)[0]
            if yy.mean() > body_top + (body_bot - body_top) * 0.58 and m.sum() < 0.04 * fg.sum():
                res[m] = 11
        # 흰색(12)은 발(양말·신발)만 남긴다 (2026-11-26 "스프라이트 지저분"): 원본 가장자리의 피부+흰 배경 섞인 색,
        # 피부 하이라이트, 손목 밴드가 모두 흰색=신발로 잡혀 팔·손 둘레에 흰/회색 점이 프레임마다 11~15조각 붙었다.
        # 발은 어떤 자세에서도 머리에서 가장 멀다(머리→발 > 머리→손) → 머리 중심에서 먼 조각만 발로 본다
        hair = res == 4
        hy0, hx0 = (np.nonzero(hair)[0].mean(), np.nonzero(hair)[1].mean()) if hair.any() else (body_top, w / 2)
        fy, fx = np.nonzero(fg)
        dmax = np.sqrt((fy - hy0) ** 2 + (fx - hx0) ** 2).max() if len(fy) else 1
        lab, nl = ndimage.label(res == 12, structure=np.ones((3, 3)))
        foot = np.zeros(res.shape, bool)
        for i in range(1, nl + 1):
            my, mx_ = np.nonzero(lab == i)
            if len(my) >= 6 and np.sqrt((my - hy0) ** 2 + (mx_ - hx0) ** 2).max() >= FOOT_FAR * dmax:
                foot |= lab == i
        stray = (res == 12) & ~foot
        # 상의색(6)이 다리 쪽(머리에서 먼 곳)에 따로 떨어져 있으면 상의가 아니다: 신발 빨간 밑창·다리 그늘이 분홍 얼룩으로 남았다
        lab6, n6 = ndimage.label(res == 6, structure=np.ones((3, 3)))
        for i in range(1, n6 + 1):
            my, mx_ = np.nonzero(lab6 == i)
            if len(my) < 0.04 * fg.sum() and np.sqrt((my.mean() - hy0) ** 2 + (mx_.mean() - hx0) ** 2) >= 0.58 * dmax:
                stray |= lab6 == i
        for _ in range(8):   # 둘레에서 가장 많은 부위로 흡수 (안쪽으로 몇 번에 걸쳐)
            if not stray.any():
                break
            best, bestc = np.zeros_like(res), np.zeros(res.shape, np.float32)
            for lab_ in (2, 4, 6, 9, 11):
                c = ndimage.uniform_filter(((res == lab_) & ~stray).astype(np.float32), 5)   # 흡수될 칸 자신은 세지 않는다
                upd = c > bestc
                best[upd] = lab_
                bestc[upd] = c[upd]
            take = stray & (bestc > 0)
            res[take] = best[take]
            stray &= ~take
        res[stray] = 2
        return res
    if XLMODE and STYLE2:
        # 빨간 상의: 밝은 부분은 채도가 낮아져(0.3~) 회색·피부로 잘못 잡혔다. 피부는 주황빛(색상 6~40도), 상의는 330~360·0~6도
        red = (((hue > 330) | (hue <= 6)) & (s > 0.28) & (v > 0.25)) & ~dark
        out[fg & red] = 6
        # 상의의 검정 옆판(상의에 둘러싸인 검정)은 상의 그늘색으로 — 하의·외곽선과 구분
        from scipy import ndimage
        jersey = ndimage.binary_closing(out == 6, iterations=6)
        out[fg & jersey & (out != 6) & (out != 2) & (rel < 0.55)] = 7
    # 배경이 아닌데 위에서 걸리지 않은 어중간한 색: 가장 가까운 부위로 (오렌지 계열이면 유니폼)
    rest = fg & (out == 12) & ~white
    out[rest & (hue > 5) & (hue < 45) & (s > 0.4)] = 6
    # 그 밖의 어중간한 색(외곽선 둘레의 중간 회색 등)은 흰색이 아니라 밝기에 따라 외곽선/회색으로
    # (기본값 흰색으로 떨어지면 다리 사이·팔 사이에 흰 줄이 생겼다)
    rest = fg & (out == 12) & ~white
    out[rest & (v < 0.62)] = 1
    out[rest & (v >= 0.62)] = 13
    if XLMODE and STYLE2:
        # 남은 회색·흰색·선(발끝 신발 제외)은 둘레에서 가장 많은 부위로 흡수: 머리카락 광택·상의 밝은 곳의 회색 얼룩
        from scipy import ndimage
        grey = fg & np.isin(out, (1, 12, 13)) & ((rel < 0.8) | (v < 0.75))   # 아래쪽은 신발·양말(아주 밝은 흰색)만 남긴다: 종아리 선이 회색 줄로 남아 다리가 끊겨 보였다
        for _ in range(6):
            if not grey.any(): break
            best, bestc = np.zeros_like(out), np.zeros(out.shape, np.float32)
            for lab_ in (2, 4, 6, 7, 9):
                c = ndimage.uniform_filter((out == lab_).astype(np.float32), 5)
                upd = c > bestc
                best[upd] = lab_; bestc[upd] = c[upd]
            take = grey & (bestc > 0.15)
            out[take] = best[take]
            grey &= ~take
    return out


def shade(out, rgb):
    """밝은/그늘 두 단계: 부위 안에서 밝기가 낮은 쪽을 그늘 번호로"""
    f = rgb.astype(np.float32) / 255
    v = f.max(axis=2)
    res = out.copy()
    for base, dk in ((2, 3), (4, 5), (6, 7), (9, 10), (12, 13)):
        m = out == base
        if m.sum() < 8:
            continue
        thr = np.percentile(v[m], 38 if base != 4 else 25)
        res[m & (v < thr)] = dk
    return res


AA = True     # 테두리 반투명(A3I5 텍스처). False 면 예전처럼 반 이상 덮인 칸만
ALPHAS = {}   # 클립 경로 → 프레임마다 알파(0~7) 배열: 3배 해상도에서 몸이 덮은 비율 (테두리 AA)


def coverage(idx, w, h):
    blk = idx[:h * SS, :w * SS].reshape(h, SS, w, SS).transpose(0, 2, 1, 3).reshape(h, w, SS * SS)
    cnt = (blk > 0).sum(axis=2)
    return np.clip(np.round(cnt * 7.0 / (SS * SS)), 0, 7).astype(np.uint8), blk


def shrink(idx, w, h):
    """3배 해상도 인덱스 → 목표 크기 (블록에서 가장 많은 색, 투명이 많으면 투명)"""
    H, W = idx.shape
    blk = idx[:h * SS, :w * SS].reshape(h, SS, w, SS).transpose(0, 2, 1, 3).reshape(h, w, SS * SS)
    res = np.zeros((h, w), np.uint8)
    for y in range(h):
        for x in range(w):
            v = blk[y, x]
            nz = v[v > 0]
            if len(nz) == 0 or (not AA and len(nz) * 2 < len(v) - 1):
                continue
            res[y, x] = np.bincount(nz).argmax()
    return res


GROUPS = [((6, 7), 10), ((12, 13), 4), ((2, 3), 3), ((9, 10), 4), ((4, 5), 3), ((11,), 3)]   # (부위 번호들, 이보다 작은 고립 조각은 흡수)


def cleanup(a):
    """축소 뒤 정리: 부위마다 작은 고립 조각(다리 위 유니폼 점, 머리 속 흰 점 등)을 둘레에서 가장 많은 부위로 바꾼다.
    그 부위에서 가장 큰 덩어리는 크기와 상관없이 남긴다"""
    from collections import deque
    a = a.copy()
    h, w = a.shape
    for _ in range(2):
        for ids, minsz in GROUPS:
            m = np.isin(a, ids)
            seen = np.zeros_like(m)
            comps = []
            for y in range(h):
                for x in range(w):
                    if m[y, x] and not seen[y, x]:
                        q = deque([(y, x)]); seen[y, x] = True; pts = []
                        while q:
                            cy, cx = q.popleft(); pts.append((cy, cx))
                            for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                                ny, nx = cy + dy, cx + dx
                                if 0 <= ny < h and 0 <= nx < w and m[ny, nx] and not seen[ny, nx]:
                                    seen[ny, nx] = True; q.append((ny, nx))
                        comps.append(pts)
            if not comps:
                continue
            big = max(len(c) for c in comps)
            for pts in comps:
                if len(pts) >= minsz or len(pts) == big:
                    continue
                cnt = {}
                for cy, cx in pts:
                    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
                        ny, nx = cy + dy, cx + dx
                        if 0 <= ny < h and 0 <= nx < w:
                            v = int(a[ny, nx])
                            if v > 1 and v not in ids:
                                cnt[v] = cnt.get(v, 0) + 1
                if cnt:
                    nv = max(cnt, key=cnt.get)
                    for cy, cx in pts:
                        a[cy, cx] = nv
    return a


SELOUT = {2: 3, 3: 3, 6: 7, 7: 7, 12: 13, 13: 13}   # 피부·유니폼·흰색은 같은 계열 어두운 색으로 테두리 (나머지는 외곽선 색 1)


RING = False   # True 면 실루엣 바깥에 1픽셀 어두운 테두리


def outline(a):
    """실루엣 바깥 한 줄 테두리. 닿은 부위가 밝은 색이면 그 부위의 그늘색으로(셀아웃) → 검은 줄보다 부드럽다.
    머리끝·발끝처럼 한 픽셀만 튀어나온 테두리 계단은 지운다"""
    h, w = a.shape
    a = a.copy()
    # 1) 원본의 굵은 검은 선이 가장자리에 덩어리로 남은 것: 바깥과 닿은 어두운 칸(1)은 안쪽 이웃 부위의 그늘색으로
    for _ in range(2):
        b = a.copy()
        for y in range(h):
            for x in range(w):
                if a[y, x] != 1:
                    continue
                edge = False
                cnt = {}
                for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    ny, nx = y + dy, x + dx
                    if not (0 <= ny < h and 0 <= nx < w) or a[ny, nx] == 0:
                        edge = True
                    elif a[ny, nx] > 1:
                        v = SELOUT.get(int(a[ny, nx]), int(a[ny, nx]))
                        cnt[v] = cnt.get(v, 0) + 1
                if edge and cnt:
                    b[y, x] = max(cnt, key=cnt.get)
        a = b
    if not RING:
        return a   # 바깥 테두리 없이: 도트 계단이 덜 도드라진다 (사용자 의견: 도트 느낌이 촌스럽다)
    solid = a != 0
    o = a.copy()
    for y in range(h):
        for x in range(w):
            if solid[y, x]:
                continue
            nb = []
            for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                ny, nx = y + dy, x + dx
                if 0 <= ny < h and 0 <= nx < w and solid[ny, nx]:
                    nb.append(int(a[ny, nx]))
            if not nb:
                continue
            if len(nb) == 1:
                # 대각선 계단 모서리: 이 칸이 두 대각선 이웃 사이 오목한 곳이 아니면 테두리 생략 (계단이 덜 두꺼워진다)
                diag = sum(1 for dy, dx in ((1, 1), (1, -1), (-1, 1), (-1, -1))
                           if 0 <= y + dy < h and 0 <= x + dx < w and solid[y + dy, x + dx])
                if diag == 0:
                    continue
            cnt = {}
            for v in nb:
                k = SELOUT.get(v, 1)
                cnt[k] = cnt.get(k, 0) + 1
            o[y, x] = 1   # 바깥 테두리는 1픽셀 어두운 색으로 균일하게 (셀아웃은 코트 색에 묻혀 실루엣이 흐려졌다)
    return o


def convert_images(rgbs, scales, key):
    """낱장 그림들(RGB 배열)을 프레임마다 정한 배율로 변환 (XL 화풍 프레임: 원래 스프라이트 키에 맞춘다)"""
    global XLMODE, STYLE2, STYLE3
    XLMODE = True
    STYLE2 = str(key).startswith("u")
    STYLE3 = str(key).startswith("g")
    try:
        return convert_clip(key, scales, frames=rgbs)
    finally:
        XLMODE = False
        STYLE2 = False
        STYLE3 = False


XFORM = []   # 마지막 변환의 프레임별 (xa, ya, fsc, ox, oy): 원본 점 → 스프라이트 점 = ((x-xa)*fsc*SS+ox)/SS, ((y-ya)*fsc*SS+oy)/SS (머리 위치 옮기기용)


def convert_clip(path, scale=None, frames=None):
    frames = load_frames(path) if frames is None else frames
    XFORM.clear()
    rows = []
    for rgb in frames:
        bg = bg_mask(rgb)
        fg = biggest_component(~bg)
        fg = remove_pockets(rgb, fg)
        ys, xs = np.nonzero(fg)
        rows.append((rgb, fg, ys.min(), ys.max(), xs.min(), xs.max()))
    if scale is None:
        # 첫 프레임(서 있는 자세)의 키로 배율을 정한다
        _, _, y0, y1, _, _ = rows[0]
        scale = STAND_H / max(y1 - y0 + 1, 1)
    res, alphas = [], []
    for k, (rgb, fg, y0, y1, x0, x1) in enumerate(rows):
        pad = 4
        ya, yb, xa, xb = max(0, y0 - pad), min(rgb.shape[0], y1 + 1 + pad), max(0, x0 - pad), min(rgb.shape[1], x1 + 1 + pad)
        crop = rgb[ya:yb, xa:xb]
        fgc = fg[ya:yb, xa:xb]
        # 3배 해상도(최종 크기의 3배)로 크기 변환
        sk = scale[k] if isinstance(scale, (list, tuple)) else scale
        fsc = min(sk, (GROUND - 2) / crop.shape[0], (FW - 2) / crop.shape[1])   # 칸(위·옆)을 넘으면 그 프레임만 줄인다
        tw, th = round(crop.shape[1] * fsc * SS), round(crop.shape[0] * fsc * SS)
        im = Image.fromarray(crop).resize((max(th and tw, 1), max(th, 1)), Image.LANCZOS)
        mk = Image.fromarray((fgc * 255).astype(np.uint8)).resize(im.size, Image.LANCZOS)
        rgb3 = np.asarray(im)
        fg3 = np.asarray(mk) > 127
        cls = classify(rgb3, fg3, 0, rgb3.shape[0])
        cls = shade(cls, rgb3)
        small = shrink(np.pad(cls, ((0, SS * FH), (0, SS * FW))), FW, FH) if False else None
        # 프레임 캔버스(3배)에 배치: 가장 낮은 점 = 바닥, 가로는 인물 중심
        canvas = np.zeros((FH * SS, FW * SS), np.uint8)
        hh, ww = cls.shape
        oy = GROUND * SS - hh
        cxs = np.nonzero(cls > 0)[1]
        ox = FW * SS // 2 - int(cxs.mean())      # 몸의 무게중심이 칸 가운데에 오게 (프레임마다 몸이 흔들리지 않는다)
        # 칸 밖으로 나가면 안으로 민다 (다이빙·런지처럼 옆으로 긴 자세가 칸 끝에서 잘렸다)
        lo, hi = int(cxs.min()), int(cxs.max())
        if hi - lo + 1 <= FW * SS - 2 * SS:
            if ox + lo < SS: ox = SS - lo
            if ox + hi > FW * SS - 1 - SS: ox = FW * SS - 1 - SS - hi
        ys0, xs0 = max(0, -oy), max(0, -ox)
        ys1, xs1 = min(hh, FH * SS - oy), min(ww, FW * SS - ox)
        canvas[oy + ys0:oy + ys1, ox + xs0:ox + xs1] = cls[ys0:ys1, xs0:xs1]
        XFORM.append((xa, ya, cls.shape[1] / crop.shape[1] / SS, ox, oy))
        fr = outline(cleanup(shrink(canvas, FW, FH)))
        al, _ = coverage(canvas, FW, FH)
        al[fr == 0] = 0
        al[(fr != 0) & (al == 0)] = 1
        res.append(fr)
        alphas.append(al)
    ALPHAS[path] = alphas
    return res


PAL = [(0, 0, 0), (26, 20, 30), (241, 199, 165), (210, 160, 125), (42, 29, 26), (24, 16, 14), (230, 74, 131),
       (170, 45, 90), (255, 255, 255), (28, 28, 40), (16, 16, 24), (60, 60, 70), (240, 240, 240), (170, 170, 180),
       (20, 14, 30), (255, 255, 255)]


def hand_xy(a, mode, head_at=None):
    """공 닿는 손의 위치 (프레임 좌표). forward: 가장 오른쪽 덩어리, up: 가장 위 덩어리
    head_at=(x, y): 머리 중심. 그 점에 가장 가까운 살색 덩어리(얼굴)는 손에서 뺀다"""
    # 손 = 피부(2·3) 중 머리 둘레(머리카락 4·5에서 5칸)를 뺀 곳. 몸 전체로 재면 팔을 앞으로 뻗은 점프 서브에서 머리가 '가장 위'로 잡혔다
    from scipy import ndimage
    skin = (a == 2) | (a == 3)
    head = ndimage.binary_dilation((a == 4) | (a == 5), iterations=5)
    cand = skin & ~head
    if head_at is not None:
        # 8.5등신 재작화(2026-12-06)는 얼굴이 머리카락에서 5칸 넘게 드러나 '가장 위 덩어리'로 얼굴이 잡혔다(공이 머리에 붙음)
        lab, n = ndimage.label(cand)
        if n > 1:
            hx, hy = head_at
            yy, xx = np.nonzero(lab)
            d = (xx - hx) ** 2 + (yy - hy) ** 2
            face = lab[yy[d.argmin()], xx[d.argmin()]]
            fy, fx = np.nonzero(lab == face)
            if ((fx - hx) ** 2 + (fy - hy) ** 2).min() <= 36:   # 머리 중심 6칸 안에 닿는 덩어리만 얼굴로 본다
                cand = cand & (lab != face)
    ys, xs = np.nonzero(cand)
    if len(ys) < 4:
        ys, xs = np.nonzero(a > 1)
    if len(ys) == 0:
        return FW // 2, FH // 2
    if mode == "up":
        m = ys <= ys.min() + 4
        return int(xs[m].mean()), int(ys.min() + 2)
    m = xs >= xs.max() - 5
    return int(xs.max() - 2), int(ys[m].mean())


def preview(clips, path, sc=2, step=3):
    n = max(len(v) for v in clips.values())
    cols = (n + step - 1) // step
    W = Image.new("RGB", (cols * (FW + 2) * sc, len(clips) * (FH + 2) * sc), (90, 110, 90))
    for r, (name, fr) in enumerate(clips.items()):
        for c, i in enumerate(range(0, len(fr), step)):
            a = fr[i]
            im = Image.fromarray(np.array(PAL, np.uint8)[a]).resize((FW * sc, FH * sc), Image.NEAREST)
            mk = Image.fromarray((a > 0).astype(np.uint8) * 255).resize((FW * sc, FH * sc), Image.NEAREST)
            W.paste(im, (c * (FW + 2) * sc, r * (FH + 2) * sc), mk)
    W.save(path)


if __name__ == "__main__":
    inc = os.path.join(ROOT, "art/anim")
    names = [f[:-4] for f in sorted(os.listdir(inc)) if f.startswith("anim_") and f.endswith(".gif")]
    clips = {n: convert_clip(os.path.join(inc, n + ".gif")) for n in names}
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "gfx/anim_preview.png")
    preview(clips, out)
    print("클립", {n: len(v) for n, v in clips.items()}, "→", out)
