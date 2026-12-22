"""자세 렌더와 지금 게임 스프라이트를 같은 박자로 나란히 움직여 본다 (시험용, 롬 데이터는 건드리지 않는다)

python3 tools/blender/pose_compare.py 렌더폴더 자세.json 출력.gif   (렌더: 세로 1124px = 3.0m, 화면 중심 1.35m)
"""
import glob, json, re, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
ROOT = Path(__file__).resolve().parents[2]; sys.path.insert(0, str(ROOT / "tools"))
from preview_sprite_color import array, unpack
src = (ROOT / "source/sprite_data.c").read_text()
names = re.findall(r"^\s+FR_(\w+),", (ROOT / "source/sprite_data.h").read_text(), re.M)
opal = np.array(list(map(int, re.findall(r"\d+", re.search(r"const uint8_t SPR_RGB\[32\]\[3\] = \{(.*?)\n\};", src, re.S)[1])))).reshape(32, 3)
body = re.search(r"const SprFrame SPR_FRAMES\[\] = \{(.*?)\n\};", src, re.S)[1]
metas = [list(map(int, re.findall(r"-?\d+", r.split("//")[0]))) for r in re.findall(r"\{[^{}]+\}[^\n]*", body)]
data, off = bytes(array(src, "SPR_LZ")), array(src, "SPR_LZ_OFF")
S = json.load(open(sys.argv[2])); t0, t1, H = S["jump"]; PX = 101 / 1.70; W, HH, GY = 170, 178, 170


def old(n):
    i = 3 * len(names) + names.index(n); m = metas[i]; w, h = m[7], m[8]; p = np.asarray(unpack(data, off[i], w, h)).reshape(h, w); s = m[6] / 4096
    im = Image.fromarray(np.dstack([opal[p & 31], (p >> 5).astype(int) * 255 // 7]).astype(np.uint8), "RGBA")
    return im.resize((max(1, round(w * s)), max(1, round(h * s))), Image.BILINEAR), m[3] * s, m[9] * s


KF = re.search(r"k_%s\[\] = \{(.*?)\};" % Path(sys.argv[2]).stem, (ROOT / "source/view.c").read_text(), re.S)      # 게임이 지금 쓰는 시각표
OLD = [(float(a), b) for a, b in re.findall(r"\{(-?[\d.]+)f?, FR_(\w+)\}", KF[1])]
small = []
for f in sorted(glob.glob(sys.argv[1] + "/f*.png")):
    a = np.asarray(Image.open(f).convert("RGBA")).astype(float); a[..., :3] *= a[..., 3:] / 255; k = PX / (1124 / 3.0)
    p = np.dstack([np.asarray(Image.fromarray(a[..., c].astype(np.float32)).resize((round(a.shape[1] * k), round(a.shape[0] * k)), Image.LANCZOS)) for c in range(4)])
    al = np.clip(p[..., 3:], 0, 255); small.append(np.dstack([np.clip(np.where(al > 8, p[..., :3] / np.maximum(al, 1) * 255, 0), 0, 255), al]))
px = np.concatenate([v[v[..., 3] > 100][:, :3] for v in small]).astype(np.uint8)
pal = np.array(Image.fromarray(px[None]).quantize(31, Image.MEDIANCUT, kmeans=8).getpalette()[:93]).reshape(-1, 3); pal = np.round(pal / 255 * 31) * 255 / 31
font = ImageFont.truetype("/System/Library/Fonts/AppleSDGothicNeo.ttc", 22); frames = []; strip = []
for i, v in enumerate(small):
    t = S["keys"][0]["t"] + i / S["fps"]; c = Image.new("RGBA", (W * 2, HH), (206, 170, 140, 255)); ImageDraw.Draw(c).line((0, GY, W * 2, GY), fill=(170, 130, 100, 255))
    k = ([b for a, b in OLD if a <= t + 1e-6] or [OLD[0][1]])[-1]; im, fx, g = old(k); u = (t - t0) / (t1 - t0); h = 4 * H * u * (1 - u) * PX if 0 < u < 1 else 0
    c.alpha_composite(im, (max(0, round(75 - fx)), max(0, round(GY - g - h))))
    n = Image.fromarray(np.dstack([pal[((v[..., None, :3] - pal) ** 2).sum(-1).argmin(-1)], np.round(v[..., 3] / 255 * 7) / 7 * 255]).astype(np.uint8), "RGBA")
    y = round(GY - (1.35 + 1.5) * PX)                        # 렌더 위쪽 끝의 높이
    n = n.crop((0, max(0, -y), n.width, n.height)); c.alpha_composite(n, (max(0, W + 85 - n.width // 2), max(0, y)))
    strip.append(c); z = c.resize((c.width * 3, c.height * 3), Image.NEAREST).convert("RGB"); d = ImageDraw.Draw(z)
    d.text((10, 6), "지금 게임 그림", font=font, fill=(40, 25, 30)); d.text((W * 3 + 10, 6), "새 모델", font=font, fill=(40, 25, 30)); frames.append(z)
frames += [frames[-1]] * 10
frames[0].save(sys.argv[3], save_all=True, append_images=frames[1:], duration=[50] * (len(frames)), loop=0)
