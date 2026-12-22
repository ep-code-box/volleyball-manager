#!/bin/sh
# 3D 동작 36개의 뼈 움직임을 블렌더로 뽑는다: sh tools/bones_all.sh <렌더모음폴더>  (설정은 그 폴더의 jk_<묶음>.json)
# → <렌더모음폴더>/b_<묶음>/bones.json, 그다음 python3 tools/mk3d_pc.py
D="$1"; HERE=$(cd "$(dirname "$0")" && pwd)
python3 - "$D" "$HERE" <<'P' | xargs -P 5 -I{} sh -c '/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P "$1/blender/toon.py" -- "$2" > "$2.log" 2>&1 || echo 실패 "$2"' _ "$HERE" {}
import json, re, sys, os
D, H = sys.argv[1:]
src = open(H + "/mk3d.py").read(); src = src[src.index("CLIPS = {"):src.index("\n}\n") + 2]; ns = {}; exec(src, ns)
for pic in dict.fromkeys(c[0] for c in ns["CLIPS"].values()):
    j = json.load(open(f"{D}/jk_{pic}.json")); j.update(out=f"{D}/b_{pic}", bones=True, dry=True, fps=30.0, freestyle=0, subsurf=0, fine=False)
    p = f"{D}/jb_{pic}.json"; json.dump(j, open(p, "w")); print(p)
P
