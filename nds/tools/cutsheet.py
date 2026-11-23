#!/usr/bin/env python3
"""그림 시트(흰 배경에 인물 여러 명) → 인물마다 투명 배경 PNG
   python3 tools/cutsheet.py 시트.png 출력폴더 [이름접두어]

- 가장자리에서 이어진 흰색·밝은 회색(그림자)을 배경으로 지운다 (인물 안의 흰 양말·신발은 남는다)
- 남은 덩어리를 인물 단위로 묶고, 위→아래, 왼→오 순서로 번호를 붙인다
"""
import os, sys
import numpy as np
from PIL import Image
from collections import deque


def background_mask(rgb):
    h, w, _ = rgb.shape
    r, g, b = rgb[..., 0].astype(int), rgb[..., 1].astype(int), rgb[..., 2].astype(int)
    mx, mn = np.maximum(np.maximum(r, g), b), np.minimum(np.minimum(r, g), b)
    light = (mn > 168) & (mx - mn < 22)          # 흰색·밝은 회색 그림자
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
    return bg


def components(fg, min_px):
    h, w = fg.shape
    lab = np.zeros((h, w), np.int32)
    boxes = []
    n = 0
    for y0 in range(0, h, 2):
        for x0 in range(0, w, 2):
            if fg[y0, x0] and not lab[y0, x0]:
                n += 1
                q = deque([(y0, x0)]); lab[y0, x0] = n
                ys, xs, cnt = [y0, y0], [x0, x0], 0
                while q:
                    y, x = q.popleft(); cnt += 1
                    ys[0] = min(ys[0], y); ys[1] = max(ys[1], y); xs[0] = min(xs[0], x); xs[1] = max(xs[1], x)
                    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        ny, nx = y + dy, x + dx
                        if 0 <= ny < h and 0 <= nx < w and fg[ny, nx] and not lab[ny, nx]:
                            lab[ny, nx] = n; q.append((ny, nx))
                if cnt >= min_px:
                    boxes.append([xs[0], ys[0], xs[1] + 1, ys[1] + 1, cnt])
    return boxes


def merge(boxes, gap):
    """가까운 덩어리(떨어진 손·머리카락 끝)를 하나의 인물로"""
    changed = True
    while changed:
        changed = False
        for i in range(len(boxes)):
            for j in range(i + 1, len(boxes)):
                a, b = boxes[i], boxes[j]
                if a[0] - gap < b[2] and b[0] - gap < a[2] and a[1] - gap < b[3] and b[1] - gap < a[3]:
                    boxes[i] = [min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3]), a[4] + b[4]]
                    del boxes[j]; changed = True; break
            if changed:
                break
    return boxes


def main():
    src, out = sys.argv[1], sys.argv[2]
    prefix = sys.argv[3] if len(sys.argv) > 3 else os.path.splitext(os.path.basename(src))[0]
    os.makedirs(out, exist_ok=True)
    im = Image.open(src).convert("RGB")
    rgb = np.asarray(im)
    bg = background_mask(rgb)
    fg = ~bg
    h, w = fg.shape
    gap = int(os.environ.get("CUT_GAP", max(6, w // 100)))   # 덩어리를 한 인물로 묶는 거리 (붙어 나오면 줄인다)
    boxes = merge(components(fg, min_px=h * w // 3000), gap=gap)
    big = max(b[4] for b in boxes)
    boxes = [b for b in boxes if b[4] > big * 0.15]
    rowh = h / 8
    boxes.sort(key=lambda b: (round(((b[1] + b[3]) / 2) / rowh), b[0]))
    # 같은 줄 판정을 다시: 세로 중심이 가까우면 같은 줄
    rows = []
    for b in sorted(boxes, key=lambda b: (b[1] + b[3]) / 2):
        cy = (b[1] + b[3]) / 2
        for r in rows:
            if abs(r[0] - cy) < (b[3] - b[1]) * 0.45:
                r[1].append(b); break
        else:
            rows.append([cy, [b]])
    order = [b for r in sorted(rows, key=lambda r: r[0]) for b in sorted(r[1], key=lambda b: b[0])]
    rgba = np.dstack([rgb, np.where(bg, 0, 255).astype(np.uint8)])
    for i, (x0, y0, x1, y1, _) in enumerate(order, 1):
        Image.fromarray(rgba[y0:y1, x0:x1]).save(os.path.join(out, f"{prefix}_{i}.png"))
    print(f"{src}: 인물 {len(order)}명 → {out}/{prefix}_1..{len(order)}.png")


if __name__ == "__main__":
    main()
