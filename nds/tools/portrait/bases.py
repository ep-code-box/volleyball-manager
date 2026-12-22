#!/usr/bin/env python3
"""초상 바탕 뽑기: 경기 속 3D 모델의 머리를 초상 카메라로 찍는다 (머리 모양 × 앞머리마다 민얼굴 한 장 + 눈 자리 좌표 한 장).

  python3 nds/tools/portrait/bases.py 출력폴더 bob:full bun:locks …

좌표 장은 눈 판 그림을 (가로 자리, 세로 자리, 255) 색으로 바꿔 찍은 것. draw.py 가 이 색을 읽어 눈을 제자리에 앉힌다.
"""
import io, json, struct, subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image
R = Path(__file__).resolve().parents[2]; OUT = Path(sys.argv[1]).resolve(); OUT.mkdir(parents=True, exist_ok=True)
SKIN = (252, 237, 231); VIEW = dict(yaw=62, size=[896, 1088], height_m=.46, center_z=1.555, pitch=0.0, line=.0021, freestyle=3.2)


def variant(dst, uv):
    d = (R / "art/model3d/player_v16.glb").read_bytes(); n = struct.unpack("<I", d[12:16])[0]; g = json.loads(d[20:20 + n]); B = bytearray(d[28 + n:])
    m = next(m for m in g["materials"] if "EyeWhite" in m["name"]); im = g["images"][g["textures"][m["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]]
    v = g["bufferViews"][im["bufferView"]]; o = v.get("byteOffset", 0); a = np.asarray(Image.open(io.BytesIO(bytes(B[o:o + v["byteLength"]]))).convert("RGBA")).copy(); h, w = a.shape[:2]
    if uv: a[..., 0] = np.linspace(0, 255, w)[None]; a[..., 1] = np.linspace(0, 255, h)[:, None]; a[..., 2] = 255
    else: a[..., :3] = SKIN
    f = io.BytesIO(); Image.fromarray(a).save(f, "PNG"); B.extend(bytes(-len(B) % 4)); g["bufferViews"].append(dict(buffer=0, byteOffset=len(B), byteLength=len(f.getvalue()))); im["bufferView"] = len(g["bufferViews"]) - 1; im["mimeType"] = "image/png"
    B.extend(f.getvalue()); B.extend(bytes(-len(B) % 4)); g["buffers"][0]["byteLength"] = len(B); t = json.dumps(g, separators=(",", ":")).encode(); t += b" " * (-len(t) % 4)
    dst.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(t) + len(B)) + struct.pack("<II", len(t), 0x4E4F534A) + t + struct.pack("<II", len(B), 0x004E4942) + B)


J = json.loads((R / "art/model3d/jobs.json").read_text())["공통"]; jobs = []
pose = OUT / "pose.json"; pose.write_text(json.dumps({"fps": 30, "jump": [99, 100, 0], "run": [[-1, 0.2], [9, 0.2]], "track": True, "clasp": False, "from": 0, "keys": [{"t": t, "name": f"p{i}", "pel": [1, 4.0], "che": [2, 2], "head": [0, -3], "aN": [-7, 11, 13, 6, 0, 0], "aF": [5, 21, 12, 2, 0, 0], "lN": [0, 0, 90, 5], "lF": [0, 0, 90, 5], "grip": [16], "feet": [-.05, .11, .1, -.13], "hip": [-.01, .045, .992], "up": [0, 0], "roll": [2, 0]} for i, t in enumerate((0, .3))]}))
for uv in (0, 1): variant(OUT / f"m{uv}.glb", uv)
for hb in sys.argv[2:]:
    h, b = hb.split(":")
    for uv in (0, 1):
        n = f"{h}_{b}_{uv}"
        if list((OUT / n).glob("f*.png")): continue
        j = {**J, **VIEW, "vrm": str(OUT / f"m{uv}.glb"), "out": str(OUT / n), "poses": str(pose), "hair": h, "fps": 3}
        if b != "-": j["bangs"] = b
        (OUT / f"{n}.json").write_text(json.dumps(j)); jobs.append(n)
run = lambda n: subprocess.Popen(["/Applications/Blender.app/Contents/MacOS/Blender", "-b", "--factory-startup", "-t", "2", "-P", R / "tools/blender/toon.py", "--", OUT / f"{n}.json"], stdout=open(OUT / f"{n}.log", "w"), stderr=subprocess.STDOUT)
for i in range(0, len(jobs), 3): [p.wait() for p in [run(n) for n in jobs[i:i + 3]]]
print("찍음", len(jobs))
