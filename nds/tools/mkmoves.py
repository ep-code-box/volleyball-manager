#!/usr/bin/env python3
"""달리기·블로킹·다이빙·득점 뒤 자세를 바꿔 끼우고, 새 디그·옆걸음·득점 뒤 자세를 동작 묶음 끝에 붙인다: python3 nds/tools/mkmoves.py
  자세 파일은 blender/gait.py · digs.py · blocks.py · after.py · overs.py · stance.py 가 쓴다. 이어서 python3 nds/tools/mkhand3d.py → python3 nds/tools/mkds3d.py
assets/player3d/motion.bin(뼈, PC·DS 공용)과 source/m3d_data.*(장면 표)에 같은 순서로 붙는다. 다시 돌리면 떼고 새로 붙인다. mk3d_pc.py·mk3d.py 를 다시 돌렸으면 이것도 다시."""
import json, os, re, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
R = Path(__file__).parents[2]; T = R / "nds/tools"; MB = R / "assets/player3d/motion.bin"; BL = "/Applications/Blender.app/Contents/MacOS/Blender"
SWAP = {"RUN": ("run", .60), "JOG": ("jog", .70), "BLOCK": ("block_main", None), "DIVE": ("dig_slide", None), "DIVE_NE": ("dig_slide", None), "DIVE_SE": ("dig_slide", None),
        "SAD": ("sad", None), "SAD2": ("sad2", None), "CHEER": ("cheer", None), "HUDDLE": ("huddle", 2.0),
        "WAIT": ("s_wait", 1.5), "SETFAST": ("set_fast", None), "JSETFAST": ("jset_fast", None)}      # 이름: (자세 파일, 한 바퀴 길이 또는 None)
RETIME = ("SAD", "SAD2", "CHEER", "DIVE", "DIVE_NE", "DIVE_SE")      # 길이가 바뀐 동작: 장면 표의 시각도 새 처음·끝으로 고르게 편다 (an_start·an_end 가 이것을 본다)
NEW = {"LUNGE": ("dig_lunge", None), "PANCAKE": ("dig_pancake", None), "DIGROLL": ("dig_roll", None), "SIDE_N": ("side_near", .46), "SIDE_F": ("side_far", .46), "BLOCKN": ("block_near", None), "BLOCKF": ("block_far", None),
       "SAD3": ("sad3", None), "SAD4": ("sad4", None), "CHEER3": ("cheer3", None), "HIGH2": ("high2", None),
       "PUSH": ("push", None), "DUMP": ("dump", None), "DIGKNEE": ("dig_knee", None), "DIGHIGH": ("dig_high", None)}      # 새 동작은 맨 끝에만 (view.c 가 번호 순서에 기댄다)
WARP = {"JSETFAST": (-.30, -.33, .32, .21), "DUMP": (-.30, -.33, .32, .21), "PUSH": (-.34, -.42, .28, .26)}      # 게임 도약·렌더 도약·게임 착지·렌더 착지 (mk3d.py 와 같은 뜻). 뛴 높이는 게임이 준다

FINE = {"dig_lunge": .2, "dig_slide": .2, "dig_pancake": .1, "dig_roll": .2}      # 몸을 날리는 디그: 처음부터 이 시각까지는 1/60초마다 뽑는다 (팔이 0.1초 안에 튀어나와 친다). 그 뒤는 1/30초


def game(t, w):
    if not w: return t
    g0, r0, g1, r1 = w; return t - r0 + g0 if t < r0 else t / r0 * g0 if t < 0 else t / r1 * g1 if t < r1 else t - r1 + g1


def bones():
    with tempfile.TemporaryDirectory() as d:
        subprocess.run([sys.executable, T / "model3d.py", "jobs", d], check=True, stdout=subprocess.DEVNULL); base = json.load(open(Path(d) / "jk_h_E.json")); names = list(dict.fromkeys(n for n, _ in [*SWAP.values(), *NEW.values()]))
        for n in names:
            j = {**base, "poses": str(T / f"blender/poses/{n}.json"), "out": f"{d}/{n}", "bones": True, "dry": True, "fps": 60.0 if n in FINE else 30.0, "freestyle": 0, "subsurf": 0, "fine": False}; json.dump(j, open(f"{d}/{n}.json", "w"))
        run = lambda n: subprocess.run([BL, "-b", "--factory-startup", "-P", T / "blender/toon.py", "--", f"{d}/{n}.json"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        with ThreadPoolExecutor(int(os.environ.get("BLENDERS", 3))) as ex: list(ex.map(run, names))      # 블렌더 하나가 약 4GB 라 셋까지만
        O = {n: json.load(open(f"{d}/{n}/bones.json")) for n in names}
        for n, t1 in FINE.items(): z = min(range(len(O[n])), key=lambda i: abs(O[n][i][0])); O[n] = [r for i, r in enumerate(O[n]) if r[0] <= t1 + 1e-3 or (i - z) % 2 == 0]
        return O


B = bones(); m = MB.read_bytes(); nc, nb = struct.unpack_from("<2I", m); names = [m[8 + i * 32:40 + i * 32].split(b"\0")[0].decode() for i in range(nb)]; o = 8 + nb * 32; C = {}
for _ in range(nc): s = o; nk = struct.unpack_from("<I", m, o + 20)[0]; o += 24 + nk * (4 + nb * 4) * 4; C[m[s:s + 16].split(b"\0")[0].decode()] = m[s:o]


def pack(name, pic, T1):
    w = WARP.get(name); rows = [(game(r[0], w) if not T1 else (r[0] - B[pic][0][0]) / T1, [r[2][0], r[2][1], r[2][2] - (r[1] if w else 0)], r[3]) for r in B[pic]]; rows = [r for r in rows if not T1 or r[0] < 1 - 1e-3]
    out = name.encode().ljust(16, b"\0") + struct.pack("<II", bool(T1), len(rows)); last = {}
    for t, h, q in rows:
        out += struct.pack("<4f", t, h[0], h[2], -h[1])                                           # 블렌더(위 = z) → glTF(위 = y)
        for n in names:
            w, x, y, z = q.get(n, (1, 0, 0, 0)); v = (x, z, -y, w); p = last.get(n, v); v = tuple(-a for a in v) if sum(a * b for a, b in zip(v, p)) < 0 else v; last[n] = v; out += struct.pack("<4f", *v)
    print(name, len(rows), "장", f"{rows[0][0]:.2f}~{rows[-1][0]:.2f}"); return out, [round(r[0] * 1000) for r in rows]


hp = R / "nds/source/m3d_data.h"; cp = R / "nds/source/m3d_data.c"; h = hp.read_text(); c = cp.read_text(); info = []
en = [x.strip()[3:] for x in re.search(r"enum \{(M3_.*?)\};", h)[1].split(",")][:-1]; en = [x for x in en if x not in NEW]; C = {k: v for k, v in C.items() if k not in NEW}
clip = re.findall(r"\{(\d+), (\d+)\}", re.search(r"M3D_CLIP\[\] = \{(.*?)\};", c)[1])[:len(en)]
for n, (p, t) in SWAP.items():
    C[n], tt = pack(n, p, t)      # 장면 표는 그대로 두고, 길이가 바뀐 것만 시각을 편다
    if n in RETIME:
        f0, k = map(int, clip[en.index(n)]); g = re.search(r"M3D_T\[\] = \{(.*?)\};", c); v = [x for x in g[1].split(",") if x.strip()]
        v[f0:f0 + k] = [str(round(tt[0] + (tt[-1] - tt[0]) * i / (k - 1))) for i in range(k)]; c = c.replace(g[0], "M3D_T[] = {" + ",".join(v) + "};")
for n, (p, t) in NEW.items(): C[n], tt = pack(n, p, t); info.append((n, tt))
sys.path.insert(0, str(T)); import numpy as np, skinfloor
for n in ("DIVE", "DIVE_NE", "DIVE_SE", "LUNGE", "PANCAKE", "DIGROLL", "DIGKNEE"):                                                   # 바닥에 눕는 동작: 신발 끝·정수리가 묻히지 않게
    a, up = skinfloor.raise_up(np.frombuffer(C[n], "<f4", offset=24).reshape(-1, 4 + nb * 4), names); C[n] = C[n][:24] + a.astype("<f4").tobytes(); print(n, f"가장 많이 들어 올린 높이 {up * 100:.1f}cm")
MB.write_bytes(struct.pack("<II", len(C), nb) + m[8:8 + nb * 32] + b"".join(C.values()))

# 장면 표: 모델만 있는 동작이라 그림 칸은 서 있는 장면 것을 빌린다
now = int(re.search(r"M3D_N (\d+)", h)[1]); n0 = int((re.search(r"M3D_N0 (\d+)", h) or [0, now])[1]); sets = int(re.search(r"M3D_SETS (\d+)", h)[1]); add = sum(len(t) for _, t in info); idle = int(clip[en.index("IDLE")][0]); f = n0
h = re.sub(r"#define M3D_N0 .*\n|#define M3_MOVES .*\n", "", h); h = re.sub(r"#define M3D_N \d+", f"#define M3D_N {n0 + add}", h)
h = re.sub(r"enum \{M3_.*?\};\n", "enum {" + ", ".join("M3_" + x for x in [*en, *NEW, "COUNT"]) + f"}};\n#define M3D_N0 {n0}      // 그림에서 온 장면 수 (나머지는 tools/mkmoves.py)\n#define M3_MOVES {len(C) - len(NEW)}      // motion.bin 에서 M3_{info[0][0]} 의 번호\n", h, count=1); hp.write_text(h)
for _, t in info: clip.append((f, len(t))); f += len(t)
c = re.sub(r"M3D_CLIP\[\] = \{.*?\};", lambda _: "M3D_CLIP[] = {" + ", ".join(f"{{{a}, {b}}}" for a, b in clip) + "};", c)
for tag, per, fill in (("M3D_T", 1, [x for _, t in info for x in t]), ("M3D_OFF", sets, None), ("M3D_LEN", sets, None)):
    g = re.search(tag + r"\[\] = \{(.*?)\};", c); v = [x for x in g[1].split(",") if x.strip()]; out = []
    for s in range(per): w = v[s * now:s * now + n0]; out += w + (fill or [w[idle]] * add)
    c = c.replace(g[0], tag + "[] = {" + ",".join(map(str, out)) + "};")
L = c.split("\n"); i = next(k for k, l in enumerate(L) if l.startswith("const SprFrame M3D_FRAMES[]")); e = next(k for k in range(i, len(L)) if L[k] == "};"); fr = [l for l in L[i + 1:e] if l.startswith("    {")]; assert len(fr) == now * sets, (len(fr), now, sets)
S = [fr[s * now:s * now + n0] + [fr[s * now + idle]] * add for s in range(sets)]; cp.write_text("\n".join(L[:i + 1] + S[0] + ["#ifdef SPIKE_HOST"] + [x for s in S[1:] for x in s] + ["#endif"] + L[e:])); print("장면", n0, "+", add)
