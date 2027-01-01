"""공이 닿는 순간의 손 자리를 3D 모델의 뼈에서 바로 잰다 → nds/source/hand3d_data.h
  python3 nds/tools/mkhand3d.py      (동작을 다시 뽑아 motion.bin 이 바뀌면 다시 돌린다)
그림에서 잰 옛 손 표는 스파이크가 실제 손과 가로 17cm·세로 13cm 어긋나 있었다 (2026-12-27).
값은 모델 크기(키 1.70m)의 미터, 순서는 앞·위·옆(화면 안쪽 +), 공의 중심까지 더한 자리다."""
import json, struct
from pathlib import Path
import numpy as np
R = Path(__file__).parents[2]; BALL = .105 / 1.25      # 몸을 1.25배로 그리므로 공 반지름은 모델 크기로 이만큼
HOW = dict(SPIKE="hit", BACKATK="hit", QUICK="hit", TIP="hit", ROLL="hit", SET="toss", SETFAST="toss", BACKSET="toss", JSET="toss", JSETFAST="toss", JBACKSET="toss",
           PASSLOW="arm", PASS="arm", PASSCHEST="arm", DIVE="far", LUNGE="far", PANCAKE="far", DIGROLL="far", BLOCK="block", BLOCKN="block", BLOCKF="block", PUSH="block", DUMP="hit", DIGKNEE="arm", DIGHIGH="block", RUNBACK="arm", SRV_STAND="hit", SRV_UNDER="hit", SRV_SPIKE="hit", SRV_JF="hit")

m = (R / "assets/player3d/motion.bin").read_bytes(); nc, nb = struct.unpack_from("<2I", m); o = 8; N = {}
for i in range(nb): N[m[o:o + 32].split(b"\0")[0].decode()] = i; o += 32
C = {}
for _ in range(nc):
    name = m[o:o + 16].split(b"\0")[0].decode(); nk = struct.unpack_from("<I", m, o + 20)[0]; o += 24
    C[name] = np.frombuffer(m, "<f4", nk * (4 + nb * 4), o).reshape(nk, -1); o += nk * (4 + nb * 4) * 4
b = (R / "assets/player3d/model_0.bin").read_bytes(); nd = json.loads(b[20:20 + struct.unpack_from("<I", b, 12)[0]])["nodes"]
par = {k: i for i, x in enumerate(nd) for k in x.get("children", [])}; ix = {x.get("name"): i for i, x in enumerate(nd)}


def rot(q): x, y, z, w = q; return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def pose(clip, t):
    a = C[clip]; k = min(max(int(np.searchsorted(a[:, 0], t)), 1), len(a) - 1); w = float(np.clip((t - a[k - 1, 0]) / (a[k, 0] - a[k - 1, 0]), 0, 1)); return a[k - 1] * (1 - w) + a[k] * w


def at(row, name):
    ch, i = [], ix["J_Bip_" + name]
    while True:
        ch.append(i)
        if i not in par: break
        i = par[i]
    r, p = np.eye(3), np.zeros(3)
    for i in ch[::-1]:
        x = nd[i]; t = row[1:4] if x["name"] == "J_Bip_C_Hips" else np.array(x.get("translation", [0, 0, 0]), float); q = np.array(x.get("rotation", [0, 0, 0, 1]), float)
        if x["name"] in N: q = row[4 + N[x["name"]] * 4:][:4]; q = q / np.linalg.norm(q)
        p = p + r @ t; r = r @ rot(q)
    return p


def point(clip, t):
    r = pose(clip, t); how = HOW[clip]; palm = lambda s: at(r, s + "_Hand") * .3 + at(r, s + "_Middle2") * .7
    if how in ("hit", "far"): return palm("R" if how == "hit" else "L")
    if how == "block": return (palm("R") + palm("L")) / 2
    if how == "toss": return (at(r, "R_Middle2") + at(r, "L_Middle2")) / 2
    return sum(at(r, s + "_LowerArm") * .25 + at(r, s + "_Hand") * .75 for s in "RL") / 2


out = []
for c, how in HOW.items():
    p = point(c, 0)
    if how == "hit": d = point(c, .012) - point(c, -.012); d[0] = 0; d /= np.linalg.norm(d); p = p + d * (BALL + .015)      # 손이 나가는 쪽 앞에 공이 있다
    elif how == "arm":                                                                                                      # 두 팔뚝 위
        r = pose(c, 0); f = sum(at(r, s + "_Hand") - at(r, s + "_LowerArm") for s in "RL"); d = np.array([0, f[2], -f[1]]); d /= np.linalg.norm(d); p = p + d * np.sign(d[1] if abs(d[1]) > .2 else 1) * (BALL + .035)
    elif how == "block": p = p + np.array([0, .03, BALL + .01])                                                             # 두 손바닥 앞
    elif how == "far": p = p + np.array([0, BALL + .02, 0])
    else: p = p + np.array([0, .045, 0])                                                                                    # 손끝 사이에 담긴다
    out.append(f"    [M3_{c}] = {{{p[2]:.3f}f, {p[1]:.3f}f, {p[0]:.3f}f}},")
(R / "nds/source/hand3d_data.h").write_text("// 자동 생성: tools/mkhand3d.py (공이 닿는 순간 공 중심의 자리: 앞·위·옆, 키 1.70m 모델의 미터)\n#pragma once\nstatic const float HAND3D[M3_COUNT][3] = {\n" + "\n".join(out) + "\n};\n")
print("\n".join(out))
