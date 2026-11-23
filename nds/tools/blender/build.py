"""frames.py 의 62프레임을 Blender로 렌더하고 96x112 팔레트 프레임으로 만든다.

python3 tools/blender/build.py [--preview out.png]   # 단독 실행: 미리보기 시트
mksprite.py 는 SPRITE_SRC=blender 일 때 이 모듈의 render_all() 을 쓴다.
"""
import json, os, subprocess, sys, tempfile
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import frames as spec
import post

NDS = os.path.dirname(os.path.dirname(HERE))
MIXAMO = os.path.join(NDS, "mixamo")
BLENDER = os.environ.get("BLENDER", "/Applications/Blender.app/Contents/MacOS/Blender")
PXM, YAW, SS = 52.0, 14, 4      # 옆모습 쪽으로: 팔다리가 몸과 겹치지 않아 실루엣이 읽힌다


def render_all(out_dir=None):
    out_dir = out_dir or os.path.join(tempfile.gettempdir(), "vb_blender_render")
    vrm = os.path.join(NDS, "vroid/hairsample_female.glb")   # 애니풍 모델 (CC0, 없으면 Mixamo 모델 그대로)
    job = {"char": os.path.join(MIXAMO, "jennifer.fbx"), "out": out_dir, "pxm": PXM,
           "canvas": [192, 192], "ground_y": 160, "ss": SS, "yaw": YAW, "frames": []}
    if os.path.exists(vrm):
        job["vrm"] = vrm
    for name, d in spec.FRAMES:
        f = dict(d)
        f["name"] = name
        f["clip"] = os.path.join(MIXAMO, d["clip"])
        job["frames"].append(f)
    os.makedirs(out_dir, exist_ok=True)
    jp = os.path.join(out_dir, "job.json")
    json.dump(job, open(jp, "w"), indent=1)
    r = subprocess.run([BLENDER, "-b", "-P", os.path.join(HERE, "render.py"), "--", jp],
                       capture_output=True, text=True)
    if "RENDERED" not in r.stdout:
        sys.stderr.write(r.stdout[-3000:] + r.stderr[-3000:])
        raise SystemExit("Blender 렌더 실패")
    res = {}
    for name, arr, meta, clipped in post.frames(out_dir):
        if clipped:
            print(f"  경고: {name} 프레임 밖으로 잘림")
        im = Image.new("P", (post.FW, post.FH), 0)
        im.putdata(arr.ravel().tolist())
        res[name] = (im, meta)
    return res


PAL = [(0, 0, 0), (26, 20, 30), (241, 199, 165), (210, 160, 125), (42, 29, 26), (24, 16, 14), (230, 74, 131),
       (170, 45, 90), (255, 255, 255), (28, 28, 40), (16, 16, 24), (60, 60, 70), (240, 240, 240), (170, 170, 180),
       (20, 14, 30), (255, 255, 255)]


def preview(res, path, sc=2, cols=10):
    names = [n for n, _ in spec.FRAMES]
    cw, ch = (post.FW + 2) * sc, (post.FH + 14) * sc
    rows = (len(names) + cols - 1) // cols
    W = Image.new("RGB", (cols * cw, rows * ch), (90, 110, 90))
    d = ImageDraw.Draw(W)
    for i, n in enumerate(names):
        x, y = (i % cols) * cw, (i // cols) * ch
        d.rectangle([x, y, x + post.FW * sc, y + post.FH * sc], fill=(110, 130, 110))
        if n in res:
            im, m = res[n]
            a = np.asarray(im)
            rgb = Image.fromarray(np.array(PAL, np.uint8)[a]).resize((post.FW * sc, post.FH * sc), Image.NEAREST)
            mask = Image.fromarray((a > 0).astype(np.uint8) * 255).resize((post.FW * sc, post.FH * sc), Image.NEAREST)
            W.paste(rgb, (x, y), mask)
            hx, hy, ha, fx, nx, ny = m
            d.ellipse([x + nx * sc - 3, y + ny * sc - 3, x + nx * sc + 3, y + ny * sc + 3], outline=(255, 220, 0))
            d.line([x + fx * sc, y + (post.FH - 2) * sc, x + fx * sc, y + post.FH * sc], fill=(0, 200, 255), width=2)
        d.text((x + 2, y + post.FH * sc + 3), n, fill=(255, 255, 255))
    W.save(path)


if __name__ == "__main__":
    out = sys.argv[sys.argv.index("--preview") + 1] if "--preview" in sys.argv else os.path.join(NDS, "gfx/blender_preview.png")
    res = render_all()
    preview(res, out)
    print("미리보기:", out)
