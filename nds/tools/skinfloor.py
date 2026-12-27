"""동작 묶음의 한 장면에서 몸 겉면(피부)이 바닥(0)보다 얼마나 내려갔는지 재고, 모자란 만큼만 골반을 부드럽게 들어 올린다. mkmoves.py 가 쓴다.
  python3 nds/tools/skinfloor.py [동작…]     지금 motion.bin 의 바닥 뚫림·뜸을 잰다 (2026-12-28: 뼈 자리만 보던 검사로는 신발 끝·정수리가 5~17cm 묻히는 것을 놓쳤다)"""
import json, struct, sys
from pathlib import Path
import numpy as np
R = Path(__file__).parents[2]; b = (R / "assets/player3d/model_0.bin").read_bytes(); n = struct.unpack_from("<I", b, 12)[0]; J = json.loads(b[20:20 + n]); B = b[28 + n:]; N = J["nodes"]
par = {c: i for i, x in enumerate(N) for c in x.get("children", [])}; ix = {x.get("name"): i for i, x in enumerate(N)}; order = []


def walk(i):
    order.append(i)
    for c in N[i].get("children", []): walk(c)


def acc(i):
    a = J["accessors"][i]; v = J["bufferViews"][a["bufferView"]]; dt = {5126: "<f4", 5123: "<u2", 5121: "u1", 5125: "<u4"}[a["componentType"]]; k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
    o = v.get("byteOffset", 0) + a.get("byteOffset", 0); z = np.dtype(dt).itemsize * k; st = v.get("byteStride") or z
    r = np.ndarray((a["count"], k), dt, B, o, (st, np.dtype(dt).itemsize)).astype(float); return r / {"u1": 255, "<u2": 65535}.get(dt, 1) if a.get("normalized") else r


def rot(q): x, y, z, w = np.array(q, float) / np.linalg.norm(q); return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


for i in range(len(N)):
    if i not in par: walk(i)
SK = []
for x in N:
    if "mesh" in x and "skin" in x:
        s = J["skins"][x["skin"]]; ib = acc(s["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
        for p in J["meshes"][x["mesh"]]["primitives"]: a = p["attributes"]; v = acc(a["POSITION"]); SK.append((s["joints"], ib, np.c_[v, np.ones(len(v))], acc(a["JOINTS_0"]).astype(int), acc(a["WEIGHTS_0"])))


def low(row, names):
    """이 장면에서 겉면의 가장 낮은 높이 (m, 키 1.70m 모델)"""
    q = {ix[s]: row[4 + k * 4:8 + k * 4] for k, s in enumerate(names)}; W = {}
    for i in order:
        x = N[i]; M = np.eye(4); M[:3, :3] = rot(q.get(i, x.get("rotation", [0, 0, 0, 1]))) * np.array(x.get("scale", [1, 1, 1])); M[:3, 3] = row[1:4] if x.get("name") == "J_Bip_C_Hips" else x.get("translation", [0, 0, 0]); W[i] = W[par[i]] @ M if i in par else M
    return min(np.einsum("nk,nkb,nb->n", w, (np.array([W[k] for k in js]) @ ib)[:, 1][j], v).min() for js, ib, v, j, w in SK)


def raise_up(a, names, ok=.012):
    """a: 장면 × (시각, 골반 xyz, 뼈 회전…). 허용치를 넘게 묻힌 장면을 이웃 장면까지 완만하게 들어 올린다"""
    a = np.array(a, float); need = np.maximum(0, np.array([-low(r, names) for r in a]) - ok); e = np.pad(need, 2, mode="edge"); m = np.max([e[i:i + len(need)] for i in range(5)], 0); e = np.pad(m, 2, mode="edge")
    up = np.maximum(need, sum(w * e[i:i + len(need)] for i, w in enumerate((.1, .24, .32, .24, .1)))); a[:, 2] += up; return a, up.max()


def clips(m):
    nc, nb = struct.unpack_from("<2I", m); names = [m[8 + i * 32:40 + i * 32].split(b"\0")[0].decode() for i in range(nb)]; o = 8 + nb * 32; C = {}
    for _ in range(nc): s = m[o:o + 16].split(b"\0")[0].decode(); nk = struct.unpack_from("<I", m, o + 20)[0]; o += 24; C[s] = np.frombuffer(m, "<f4", nk * (4 + nb * 4), o).reshape(nk, -1); o += nk * (4 + nb * 4) * 4
    return names, C


if __name__ == "__main__":
    names, C = clips((R / "assets/player3d/motion.bin").read_bytes())
    for c in sys.argv[1:] or C: v = [low(r, names) for r in C[c]]; k = int(np.argmin(v)); print(f"{c:12} 가장 깊이 {v[k]:+.3f}m ({C[c][k, 0]:.2f}초)  가장 뜬 장면 {max(v):+.3f}m")
