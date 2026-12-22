"""3D 몸 하나로 자세 밑그림 만들기 (docs/SPRITE_SPEC.md: 몸 크기·비율이 모든 프레임에서 같다)
사용자 VRoid 모델(nds/vroid/volleyT.glb)에 frames.py 의 자세를 입혀 고해상도로 렌더하고,
부위 ID 렌더 × 명암 렌더를 합쳐 유니폼 색을 칠한 밑그림을 만든다 → AI 가 이 위에 화풍을 입힌다 (그리드 img2img)

python3 tools/blender/build_hd.py [VRM 경로] [출력 폴더]   기본: nds/vroid/volleyT.glb → nds/art/vroid_hd/
"""
import json, os, subprocess, sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import frames as spec

NDS = os.path.dirname(os.path.dirname(HERE))
BLENDER = os.environ.get("BLENDER", "/Applications/Blender.app/Contents/MacOS/Blender")
VRM = sys.argv[1] if len(sys.argv) > 1 else os.path.join(NDS, "vroid/volleyT.glb")
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(NDS, "art/vroid_hd")
RAW = os.path.join(OUT, "_raw")
# 부위 색 (render.py 의 SKIN, HAIR, JERSEY, TRIM, SHORTS, KNEE, SHOE, EYE, BROW, SOCK, WHITE 순서)
COL = [(244, 205, 178), (28, 24, 36), (214, 44, 62), (30, 30, 36), (24, 24, 30), (34, 34, 40),
       (238, 238, 240), (70, 45, 55), (35, 25, 30), (246, 246, 248), (255, 255, 255)]
ID_RGB = [(1, 0, 0), (0, 1, 0), (0, 0, 1), (1, 1, 0), (1, 0, 1), (0, 1, 1),
          (0.5, 0, 0), (0, 0.5, 0), (0, 0, 0.5), (0.5, 0.5, 0), (0.5, 0, 0.5)]
ONLY = os.environ.get("ONLY", "").split()
# 체형: 뼈 굵기(X·Z)만 키운다, 길이는 그대로. 사용자 VRoid 는 너무 말랐고(사용자), 예전 값(허벅지 1.38)은 짧고 통통해 보였다 → 그 사이
# 환경 변수 BODYK 로 전체 세기 조절 (0 = 모델 그대로, 1 = 아래 값)
_K = float(os.environ.get("BODYK", "1"))
def _b(x): return round(1 + (x - 1) * _K, 3)
BODY = {k: (_b(v[0]), v[1], _b(v[2])) for k, v in {
    "C_Hips": (1.18, 1.0, 1.12), "C_Spine": (0.95, 1.0, 0.98), "C_UpperChest": (1.04, 1.0, 1.04),
    "L_UpperLeg": (1.25, 1.0, 1.25), "R_UpperLeg": (1.25, 1.0, 1.25),
    "L_LowerLeg": (1.15, 1.0, 1.15), "R_LowerLeg": (1.15, 1.0, 1.15),
    "L_UpperArm": (1.12, 1.0, 1.12), "R_UpperArm": (1.12, 1.0, 1.12),
    "L_LowerArm": (1.08, 1.0, 1.08), "R_LowerArm": (1.08, 1.0, 1.08),
}.items()}
BODY.update({"Sec_L_Bust1": (_b(1.3),) * 3, "Sec_R_Bust1": (_b(1.3),) * 3})


def srgb(c):
    c = np.asarray(c, np.float32)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def main():
    os.makedirs(RAW, exist_ok=True)
    job = {"char": os.path.join(NDS, "mixamo/jennifer.fbx"), "vrm": VRM, "out": RAW, "pxm": 52.0,
           "canvas": [192, 192], "ground_y": 160, "ss": 4, "yaw": 14, "frames": [],
           "body": BODY}
    for name, d in spec.FRAMES:
        if ONLY and name not in ONLY:
            continue
        f = dict(d)
        f["name"] = name
        f["clip"] = os.path.join(NDS, "mixamo", d["clip"])
        job["frames"].append(f)
    jp = os.path.join(RAW, "job.json")
    json.dump(job, open(jp, "w"), indent=1)
    r = subprocess.run([BLENDER, "-b", "-P", os.path.join(HERE, "render.py"), "--", jp], capture_output=True, text=True)
    if "RENDERED" not in r.stdout:
        sys.stderr.write(r.stdout[-3000:] + r.stderr[-3000:])
        raise SystemExit("Blender 렌더 실패")
    ids = np.array([srgb(c) * 255 for c in ID_RGB], np.float32)
    col = np.array(COL, np.float32)
    for f in job["frames"]:
        n = f["name"]
        idim = np.asarray(Image.open(os.path.join(RAW, n + "_id.png")).convert("RGBA")).astype(np.float32)
        shim = np.asarray(Image.open(os.path.join(RAW, n + "_sh.png")).convert("RGBA")).astype(np.float32)
        a = idim[..., 3] > 127
        d = ((idim[..., None, :3] - ids[None, None]) ** 2).sum(-1)
        k = d.argmin(-1)
        lum = shim[..., :3].mean(-1) / 255.0
        shade = np.clip(0.62 + 0.5 * (lum - 0.55), 0.45, 1.08)[..., None]
        rgb = np.clip(col[k] * shade, 0, 255)
        img = np.full(rgb.shape, 255, np.float32)
        img[a] = rgb[a]
        Image.fromarray(img.astype(np.uint8)).save(os.path.join(OUT, n + ".png"))
    print("밑그림", len(job["frames"]), "장 →", OUT)


if __name__ == "__main__":
    main()
