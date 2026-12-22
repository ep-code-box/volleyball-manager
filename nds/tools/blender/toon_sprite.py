"""카툰 렌더(toon.py 결과)를 게임 스프라이트 크기·색으로 줄여 지금 게임 그림과 나란히 놓는다 (시험용, 롬 데이터는 건드리지 않는다)

python3 tools/blender/toon_sprite.py 렌더폴더 출력폴더
렌더는 세로 1000px = 2.67m 기준. 서 있는 키 1.70m 를 SPR_STAND_H(101 텍셀)에 맞추고 공통 31색(RGB555)·알파 8단계로 줄인다.
"""
import glob, re, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from preview_sprite_color import array, unpack
SRC, OUT = sys.argv[1], Path(sys.argv[2]); OUT.mkdir(parents=True, exist_ok=True)
K = 101 / 1.70 / (1000 / 2.67)

# ── 새 그림: 줄이고 → 공통 팔레트 → 알파 8단계
small = {}
for f in sorted(glob.glob(SRC + "/*.png")):
    a = np.asarray(Image.open(f).convert("RGBA")).astype(float); a[..., :3] *= a[..., 3:] / 255
    s = (round(a.shape[1] * K), round(a.shape[0] * K))
    p = np.dstack([np.asarray(Image.fromarray(a[..., c].astype(np.float32)).resize(s, Image.LANCZOS)) for c in range(4)])
    al = np.clip(p[..., 3:], 0, 255); rgb = np.where(al > 8, p[..., :3] / np.maximum(al, 1) * 255, 0)
    small[Path(f).stem] = np.dstack([np.clip(rgb, 0, 255), al])
px = np.concatenate([v[v[..., 3] > 100][:, :3] for v in small.values()]).astype(np.uint8)
q = Image.fromarray(px[None]).quantize(31, Image.MEDIANCUT, kmeans=8)
pal = np.array(q.getpalette()[:93]).reshape(-1, 3); pal = np.round(pal / 255 * 31) * 255 / 31
new = {}
for n, v in small.items():
    i = ((v[..., None, :3] - pal) ** 2).sum(-1).argmin(-1); al = np.round(v[..., 3] / 255 * 7) / 7 * 255
    new[n] = Image.fromarray(np.dstack([pal[i], al]).astype(np.uint8), "RGBA")

# ── 지금 게임 그림: 롬 데이터를 풀어 같은 몸 크기로
src = (ROOT / "source/sprite_data.c").read_text()
names = re.findall(r"^\s+FR_(\w+),", (ROOT / "source/sprite_data.h").read_text(), re.M)
opal = np.array(list(map(int, re.findall(r"\d+", re.search(r"const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};", src, re.S)[1])))).reshape(32, 3)
body = re.search(r"const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};", src, re.S)[1]
metas = [list(map(int, re.findall(r"-?\d+", r.split("//")[0]))) for r in re.findall(r"\{[^{}]+\}[^\n]*", body)]
data, off = bytes(array(src, "SPR_LZ")), array(src, "SPR_LZ_OFF")


def old(n, k=3):
    i = k * len(names) + names.index(n); m = metas[i]; w, h = m[7], m[8]
    p = np.asarray(unpack(data, off[i], w, h)).reshape(h, w)
    im = Image.fromarray(np.dstack([opal[p & 31], (p >> 5).astype(int) * 255 // 7]).astype(np.uint8), "RGBA")
    s = m[6] / 4096; return im.resize((max(1, round(w * s)), max(1, round(h * s))), Image.BILINEAR)


def crop(im): return im.crop(im.getbbox())


PAIR = [("리시브", "PASS1", "02", 4), ("토스", "SET1", "03", 4), ("스파이크", "BACKSWING", "04", 4), ("블로킹", "BLOCK0", "05", 3), ("서브", "FHIT", "06", 4), ("준비", "READY0", "01", 0)]
font = ImageFont.truetype("/System/Library/Fonts/AppleSDGothicNeo.ttc", 22)


def sheet(scale, zoom, path):
    W, H = round(120 * scale), round(140 * scale); c = Image.new("RGBA", (W * len(PAIR), H * 2), (206, 170, 140, 255))
    for x, (_, o, pre, t) in enumerate(PAIR):
        nn = sorted(n for n in new if n.startswith(pre))[t]
        for y, im in enumerate((crop(old(o)), crop(new[nn]))):
            if scale != 1: im = im.resize((round(im.width * scale), round(im.height * scale)), Image.BILINEAR)
            c.alpha_composite(im, (max(0, x * W + (W - im.width) // 2), max(0, y * H + H - 5 - im.height)))
    c = c.resize((c.width * zoom, c.height * zoom), Image.NEAREST).convert("RGB"); d = ImageDraw.Draw(c)
    for x, p in enumerate(PAIR):
        d.text((x * W * zoom + 8, 4), "지금 · " + p[0], font=font, fill=(40, 25, 30)); d.text((x * W * zoom + 8, H * zoom + 4), "새 모델 · " + p[0], font=font, fill=(40, 25, 30))
    c.save(path)


sheet(1, 3, OUT / "저장크기_비교.png")
sheet(0.6, 5, OUT / "게임크기_비교.png")
print("색", len(pal), "장", len(new))
