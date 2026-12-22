#!/usr/bin/env python3
"""3D 선수 모델 원본 관리 (원본·설정: nds/art/model3d, 설명은 그 폴더의 README.md)

  python3 tools/model3d.py build          player_v02.glb → 옷·머리 → 얼굴 → 새 상의 → player_v16.glb 를 다시 만든다
  python3 tools/model3d.py check          다시 만든 것이 저장된 모델과 같은지, 설정이 가리키는 자세 파일이 다 있는지 검사
  python3 tools/model3d.py jobs 폴더 [머리]  그 폴더에 렌더 설정 jk_*.json 을 쓴다 (머리: bob short bun long braid, 없으면 원래 묶음)
"""
import hashlib, json, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]; M = ROOT / "art/model3d"; B = ROOT / "tools/blender"
FINAL = M / "player_v16.glb"


def build(dst):
    with tempfile.TemporaryDirectory() as t:
        mid = Path(t) / "uniform.glb"; out = Path(t) / "face.glb"
        subprocess.run([sys.executable, B / "paint_uniform.py", M / "player_v02.glb", mid], check=True, stdout=subprocess.DEVNULL)
        subprocess.run([sys.executable, B / "face.py", mid, out, M / "jaw_ref.glb"], check=True, stdout=subprocess.DEVNULL)
        subprocess.run([sys.executable, B / "wear.py", M / "player_v02.glb", out, dst], check=True, stdout=subprocess.DEVNULL)


def jobs(d, hair=None):
    d = Path(d).resolve(); d.mkdir(parents=True, exist_ok=True); J = json.loads((M / "jobs.json").read_text())
    for n, own in J["묶음"].items():
        j = {**J["공통"], **own}
        for k in j.pop("_없음", []): j.pop(k, None)
        j.update(vrm=str(FINAL), out=str(d / n), poses=str(B / "poses" / j["poses"]))
        if hair: j.update(hair=hair, bangs=J["머리"][hair])
        (d / f"jk_{n}.json").write_text(json.dumps(j, ensure_ascii=False))
    print(len(J["묶음"]), "개 설정 →", d)


sha = lambda p: hashlib.sha1(Path(p).read_bytes()).hexdigest()
if __name__ == "__main__":
    c = sys.argv[1] if len(sys.argv) > 1 else ""
    if c == "build": build(FINAL); print(FINAL, sha(FINAL))
    elif c == "jobs": jobs(*sys.argv[2:4])
    elif c == "check":
        with tempfile.TemporaryDirectory() as t:
            build(Path(t) / "a.glb"); a, b = sha(Path(t) / "a.glb"), sha(FINAL)
        J = json.loads((M / "jobs.json").read_text()); miss = [v["poses"] for v in J["묶음"].values() if not (B / "poses" / v["poses"]).exists()]
        print("다시 만든 모델", "같음" if a == b else f"다름 {a} {b}", "| 빠진 자세 파일", miss or "없음"); sys.exit(a != b or bool(miss))
    else: print(__doc__)
