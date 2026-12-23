#!/usr/bin/env python3
"""3D 모델 동작(카툰 렌더)을 게임용 동작 묶음으로 바꾼다 (시험판: make M3D=1).

  python3 tools/mk3d.py 렌더모음폴더[,폴더2,…] [미리보기.png]   → nitrofs_3d/m3d_lz.bin, source/m3d_data.c, source/m3d_data.h

폴더를 쉼표로 여럿 주면 머리 모양 세트가 그 순서로 이어 붙는다 (선수 hair_style 0 단발·1 짧은 묶음·2 똥머리·3 긴 묶음·4 땋기).
세트마다 장면 수·시각이 같아야 한다: 게임은 장면 번호에 세트 × M3D_N 을 더해 고른다.

렌더모음폴더/<묶음>/f00.png… 와 <자리>/meta.json (tools/blender/toon.py 가 적은 시각·바닥점·손 자리).
원래 선수 그림(sprite_data)은 건드리지 않는다. 색은 게임 공통 32색 번호로 맞춰 팀색·머리색 바꾸기가 그대로 된다.
"""
import json, sys
from pathlib import Path
import numpy as np
from PIL import Image
from scipy import ndimage
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lz10, re
from preview_sprite_color import array

SRCS = [Path(p) for p in sys.argv[1].split(",")]
PXM = 1124 / 3.0                    # 렌더 1m 의 픽셀
K = 101 / 1.70 / PXM                # 서 있는 키 1.70m = 101 텍셀 (지금 게임 그림과 같은 크기)
W, H, BYTES = 160, 128, 9632
# 이름: (그림 폴더, 자리 폴더, 손, [(게임 시각, 렌더 시각)…], 처음, 끝)  — 시각 0 = 공에 닿는 순간
# 네 숫자 = 게임 도약·렌더 도약·게임 착지·렌더 착지 시각 (게임 점프는 0.62초로 정해져 있다)
CLIPS = {
    "SPIKE": ("f_spike", "spike", "hit", (-.34, -.42, .28, .26), -.85, .50),
    "BACKATK": ("f_backattack", "backattack", "hit", (-.34, -.47, .28, .30), -.85, .52),
    "QUICK": ("f_quick", "quick", "hit", (-.34, -.35, .28, .24), -.60, .48),
    "TIP": ("f_tip", "tip", "hit", (-.34, -.42, .28, .26), -.85, .48),
    "ROLL": ("f_roll", "roll", "hit", (-.34, -.42, .28, .26), -.85, .48),
    "SET": ("f_set_high", "set_high", "toss", None, -.45, .46),
    "SETFAST": ("f_set_fast", "set_fast", "toss", None, -.45, .46),
    "BACKSET": ("f_backset", "backset", "toss", None, -.45, .46),
    "JSET": ("g_jset_high", "jset_high", "toss", (-.30, -.33, .32, .21), -.70, .55),
    "JSETFAST": ("g_jset_fast", "jset_fast", "toss", (-.30, -.33, .32, .21), -.70, .55),
    "JBACKSET": ("g_jset_back", "jset_back", "toss", (-.30, -.33, .32, .21), -.70, .55),
    "PASSLOW": ("f_rcv_low", "rcv_low", "arm", None, -.45, .50),
    "PASS": ("f_dig", "dig", "arm", None, -.40, .45),
    "PASSCHEST": ("f_rcv_high", "rcv_high", "arm", None, -.45, .50),
    "DIVE": ("h_E", "dive_E", "far", None, -.60, 1.18),
    "DIVE_NE": ("h_NE", "dive_NE", "far", None, -.60, 1.18),
    "DIVE_SE": ("h_SE", "dive_SE", "far", None, -.60, 1.18),
    "RUNBACK": ("h_run", "run", "arm", None, -.94, .70),
    "SRV_STAND": ("f_serve_stand", "serve_stand", "hit", None, -.66, .50),
    "SRV_UNDER": ("f_serve_under", "serve_under", "hit", None, -.66, .50),
    "SRV_SPIKE": ("f_serve_spike", "serve_spike", "hit", (-.32, -.45, .30, .28), -.95, .55),
    "SRV_JF": ("f_serve_jf", "serve_jf", "hit", (-.32, -.31, .30, .13), -.80, .50),
    "BLOCK": ("r_block", "../r_block", "open", (-.31, -.27, .31, .24), -.45, .55),
    # 되풀이 동작: 네 번째 칸이 숫자면 한 바퀴 길이(초). 이동은 움직인 거리로, 대기는 시간으로 돌린다
    "WALK": ("k_walk", "../k_walk", "open", 1.0, 0, 9), "CARRY": ("s_carry", "../s_carry", "hip", 1.0, 0, 9),
    "JOG": ("k_jog", "../k_jog", "open", .7, 0, 9), "RUN": ("k_run", "../k_run", "open", .6, 0, 9),
    "IDLE": ("s_idle", "../s_idle", "open", 3.6, 0, 9), "WAIT": ("s_wait", "../s_wait", "open", 1.5, 0, 9),
    "NETWAIT": ("s_net", "../s_net", "open", 1.8, 0, 9), "NETUP": ("k_netwait", "../k_netwait", "open", 1.0, 0, 9),
    # 정면에 집중하며 서브를 기다리기: 팔 늘어뜨림 / 허벅지에 손 (tools/blender/stance.py)
    "FOCUS": ("s_idle2", "../s_idle2", "open", 3.6, 0, 9), "FOCUS2": ("s_idle3", "../s_idle3", "open", 3.6, 0, 9),
    "HUDDLE": ("k_huddle", "../k_huddle", "open", 2.0, 0, 9),
    "CHEER": ("k_cheer", "../k_cheer", "open", "all", 0, 9), "CHEER2": ("k_cheer2", "../k_cheer2", "hit", "all", 0, 9),
    "SAD": ("k_sad", "../k_sad", "open", "all", 0, 9), "SAD2": ("k_sad2", "../k_sad2", "open", "all", 0, 9),
    "HIFIVE": ("k_hifive", "../k_hifive", "hit", "all", -9, 9),
    # 서브 전: 공 튕기기(0.62초씩 A~F, 4.00초부터 G), 쥐고 숨 고르기. 차례는 view.c serve_pre
    "BOUNCE": ("s_bounce", "../s_bounce", "hit", "all", -9, 9), "READY": ("s_ready", "../s_ready", "open", "all", -9, 9),
}

# 화면 위(등)·아래(얼굴)로 돌아선 그림: DS 에서만 쓴다. PC 판은 같은 동작의 모델을 돌려 세운다 (mk3d_pc.py 는 위 CLIPS 만 읽는다)
# 순서가 뜻을 갖는다: view.c 가 원래 토스 번호에서 이 번호를 셈한다. 그림은 toon.py 를 yaw -75(위)·105(아래)로 돌린 것
VERT = ["WALK", "JOG", "SET", "SETFAST", "BACKSET", "JSET", "JSETFAST", "JBACKSET"]
for _n in VERT:
    for _d in ("UP", "DN"):
        _s = CLIPS[_n]; _p = f"{_s[0]}_{_d.lower()}"; CLIPS[f"{_n}_{_d}"] = (_p, "../" + _p, *_s[2:])

HALF = ("IDLE", "FOCUS", "FOCUS2", "WAIT", "NETWAIT")     # 열두 명이 늘 하는 느린 동작은 한 장씩 건너뛴다 (NDS 그림 올리는 시간)

src = (ROOT / "source/sprite_data.c").read_text()
grab = lambda n: np.array(list(map(int, re.findall(r"\d+", re.search(r"const uint8_t " + n + r"\[32\](?:\[3\])? = \{(.*?)\};", src, re.S)[1]))))
RGB, GROUP = grab("SPR_RGB").reshape(32, 3).astype(float), grab("SPR_GROUP")


# 부위 번호: 0 옷 팀색, 1 피부, 2 머리, 3 어두운 천·외곽선, 4 흰색(신발·팔 보호대·양말)
POOL = [[21, 25], [5, 6, 9, 12, 13, 15, 16, 17, 18, 20, 22], [23, 24, 26, 28], [27, 29, 30, 31], [1, 2, 4, 14, 19]]


def regions(a, mk):
    """원래 크기 그림에서 부위를 나눈다. 색이 확실한 점만 믿고, 섞인 점(가장자리 번짐)은 가장 가까운 확실한 부위를 따른다.
    줄인 뒤에 색으로 짐작하면 피부와 외곽선이 섞인 회색 점이 흰 천으로 넘어가, 피부가 어두운 선수에게 흰 테두리가 남았다 (2026-12-20)"""
    rgb = a[..., :3].astype(int); r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]; hi, lo = rgb.max(-1), rgb.min(-1); on = a[..., 3] > 127
    red = (r - np.maximum(g, b) > 90) & (g < 130)
    skin = ~red & (r > 195) & (r - b >= 11)
    white = (lo >= 205) & (r - b < 8)
    hair = ~red & (hi < 112) & (b - g > 11) & (r - g > 2)
    dark = ~red & ~hair & (hi < 80)
    white &= ndimage.binary_opening(white & on, iterations=3)      # 얇은 흰 줄·눈동자 빛은 줄이면 점으로 깜빡인다
    lab, n = ndimage.label(white); arms = [mk[q] for q in ("R_LowerArm", "L_LowerArm")]
    for i, (cy, cx) in enumerate(ndimage.center_of_mass(white, lab, range(1, n + 1)) if n else []):   # 팔꿈치 보호대는 이 크기에서 흰 얼룩으로 보여 피부로 친다
        if min(np.hypot(cx - x, cy - y) for x, y in arms) < 45: white[lab == i + 1] = False; skin |= lab == i + 1
    seed = np.full(on.shape, -1)
    for i, m in enumerate((red, skin, hair, dark, white)): seed[m & on] = i
    for i in (0, 1, 2):                                            # 티끌 조각은 믿지 않는다
        lab, n = ndimage.label(seed == i); size = np.bincount(lab.ravel()); seed[(lab > 0) & (size[lab] < 40)] = -1
    near = ndimage.distance_transform_edt(seed < 0, return_distances=False, return_indices=True)
    reg = seed[near[0], near[1]]; reg[~on] = -1
    return reg


def quant(rgb, reg, size):
    """부위마다 차지한 넓이로 이 점의 부위를 정하고, 색은 그 부위에 쓰는 번호 안에서만 고른다"""
    part = np.stack([np.asarray(Image.fromarray((reg == i).astype(np.float32)).resize(size, Image.BOX)) for i in range(5)])
    part[3] *= .62                                                 # 외곽선에 얇은 팔·손가락이 먹히지 않게
    win = part.argmax(0); out = np.zeros(win.shape, np.uint8)
    for i, p in enumerate(POOL):
        m = win == i; c = RGB[p]; v = rgb[m]
        if len(v): out[m] = np.array(p)[((v[:, None] - c) ** 2).sum(-1).argmin(1)]
    return out


def shrink(im, k):
    a = np.asarray(im).astype(np.float32).copy(); a[..., :3] *= a[..., 3:] / 255
    s = (round(a.shape[1] * k), round(a.shape[0] * k))
    p = np.dstack([np.asarray(Image.fromarray(a[..., c]).resize(s, Image.LANCZOS)) for c in range(4)])
    al = np.clip(p[..., 3], 0, 255); rgb = np.clip(np.where(al[..., None] > 8, p[..., :3] / np.maximum(al, 1)[..., None] * 255, 0), 0, 255)
    return rgb, al


def point(m, how):
    mid = lambda a, b, u=.5: [m[a][i] * (1 - u) + m[b][i] * u for i in (0, 1)]
    if how == "hip": return [m["R_Middle2"][0] + 4, m["R_Middle2"][1] - 14]          # 한 팔로 허리에 낀 공의 중심
    if how == "hit": return mid("R_Hand", "R_Middle2", .7)
    if how == "far": return mid("L_Hand", "L_Middle2", .7)
    if how == "arm": a, b = mid("R_LowerArm", "R_Hand", .75), mid("L_LowerArm", "L_Hand", .75)
    elif how == "open": a, b = mid("R_Hand", "R_Middle2", .6), mid("L_Hand", "L_Middle2", .6)
    else: a, b = m["R_Middle2"], m["L_Middle2"]
    return [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2]


def cell_of(job):
    """그림 한 장 → (압축한 칸, 칸, 배율, 잘라 낸 자리·크기). 장마다 따로라 여러 코어로 나눠 돌린다"""
    f, m = job; k = K
    im = Image.open(f).convert("RGBA"); reg = regions(np.asarray(im), m[4])
    while True:
        rgb, al = shrink(im, k); a7 = np.round(al / 255 * 7).astype(np.uint8); ys, xs = np.where(a7 > 0)
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1; w = (x1 - x0 + 3) // 4 * 4; h = y1 - y0
        if w <= W and h <= H and w * h <= BYTES: break
        k *= .97
    x1 = min(x0 + w, a7.shape[1]); x0 = x1 - w
    idx = quant(rgb, reg, (rgb.shape[1], rgb.shape[0]))[y0:y1, x0:x1]; cell = (a7[y0:y1, x0:x1] << 5) | idx; cell[a7[y0:y1, x0:x1] == 0] = 0
    z = bytearray(lz10.compress(cell.astype(np.uint8).tobytes())); z.extend(bytes(-len(z) % 4)); z = bytes(z)
    return z, cell, k, x0, y0, w, h


def main(pool):
    lib, offs, metas, seen, big, preview = bytearray(), [], [], {}, 0, []
    sets = []
    for SRC in SRCS:
        clips = []
        lib, big = one_set(pool, SRC, lib, offs, metas, clips, seen, big, preview)
        sets.append(clips)
    N = len(metas) // len(sets)
    for k, s in enumerate(sets): assert [(n, f - k * N, r) for n, f, r in s] == sets[0], f"{SRCS[k]}: 장면 수·시각이 첫 세트와 달라요"
    clips = sets[0]
    finish(lib, offs, metas, clips, big, preview, N, len(sets))


def clip_rows(SRC, name, spec, allow_missing=False):
    """원래 번호·시각으로 게임용 프레임을 고른다. 일부만 다시 뽑아도 번호를 당기지 않는다."""
    pic, pos, how, warp, t0, t1 = spec
    directory = SRC / (pos if pos.startswith("..") else "dry_" + pos).replace("../", "")
    source_meta = directory / "source_meta.json"
    meta = json.load(open(source_meta if source_meta.exists() else directory / "meta.json"))
    manifest = SRC / pic / "frame_sources.json"
    fs = [SRC / pic / f for f in json.load(open(manifest))] if manifest.exists() else sorted((SRC / pic).glob("f*.png"))
    assert len(fs) == len(meta), (name, len(fs), len(meta))
    def game(t):
        if isinstance(warp, float): return t - warp
        if not warp or warp == "all": return t
        g0, r0, g1, r1 = warp
        return t - r0 + g0 if t < r0 else t / r0 * g0 if t < 0 else t / r1 * g1 if t < r1 else t - r1 + g1
    use = []
    for i, (f, m) in enumerate(zip(fs, meta)):
        g = game(m[0])
        if isinstance(warp, float) and g > warp - .01: continue
        if name in HALF and i % 2: continue
        if g < t0 - .03 or g > t1 + .02 or (abs(g) > .13 and i % 2 and not isinstance(warp, (float, str))): continue
        if not allow_missing: assert f.is_file(), f"필요한 그림이 없습니다: {f}"
        use.append((g, f, m))
    return use


def one_set(pool, SRC, lib, offs, metas, clips, seen, big, preview):
    for name, spec in CLIPS.items():
        pic, pos, how, warp, t0, t1 = spec
        rows = []; first = len(metas); use = clip_rows(SRC, name, spec)
        done = pool.imap(cell_of, [(f, m) for _, f, m in use])
        for g, f, m in use:
            lift = m[5] if isinstance(warp, tuple) else 0; mk = m[4]
            z, cell, k, x0, y0, w, h = next(done)
            if z not in seen: seen[z] = len(lib); lib.extend(z); big = max(big, len(z))
            hx, hy = point(mk, how); ground = mk["root"][1] * k - y0 - lift * PXM * k
            offs.append((seen[z], len(z)))
            metas.append([round(mk["head"][0] * k - x0), round(mk["head"][1] * k - y0), 0, round(mk["root"][0] * k - x0), round(hx * k - x0), round(hy * k - y0), round(4096 * K / k), w, h, min(255, round(ground))])
            rows.append(round(g * 1000)); preview.append((name, cell))
        zero = min(range(len(rows)), key=lambda q: abs(rows[q])); shift = rows[zero]
        rows = [r - shift if abs(r - shift) < 60 else r for r in rows]                                   # 가장 가까운 장면이 정확히 0초가 되게
        clips.append((name, first, rows))
    return lib, big


def finish(lib, offs, metas, clips, big, preview, N, NS):
    # 그림 묶음은 PC 판(m3d_data.c)에만 들어간다. DS 는 mkds3d.py 의 live3d.bin 을 쓴다
    T = [t for _, _, r in clips for t in r]
    h = ["// 자동 생성: tools/mk3d.py (3D 모델 동작 시험판)", "#pragma once", "#include \"sprite_data.h\"", f"#define M3D_N {N}      // 머리 모양 한 세트의 장면 수", f"#define M3D_SETS {NS}   // 머리 모양 세트 수 (장면 번호 + 세트 × M3D_N)", f"#define M3D_LZ_MAX {big}", "#define M3_BASE 2000   // 장면 번호가 이 값 이상이면 3D 동작 (아래는 원래 선수 그림)",
         "enum {" + ", ".join("M3_" + c[0] for c in clips) + ", M3_COUNT};", "#define M3D_VERT 1   // 위아래로 돌아선 동작이 들어 있다", "#define M3D_FOCUS 1  // 서브를 기다리는 자세 두 가지가 들어 있다", "typedef struct { uint16_t first, n; } M3Clip;", "extern const M3Clip M3D_CLIP[];",
         "extern const int16_t M3D_T[];        // 장면마다 나오는 시각(1/1000초, 0 = 공에 닿는 순간)", "extern const uint32_t M3D_OFF[], M3D_LEN[];", "extern const SprFrame M3D_FRAMES[];   // M3D_N × M3D_SETS", "extern const uint8_t M3D_LZ[];"]
    (ROOT / "source/m3d_data.h").write_text("\n".join(h) + "\n")
    c = ["// 자동 생성: tools/mk3d.py", "#ifdef M3D", '#include "m3d_data.h"', "const M3Clip M3D_CLIP[] = {" + ", ".join(f"{{{f}, {len(r)}}}" for _, f, r in clips) + "};",
         "const int16_t M3D_T[] = {" + ",".join(map(str, T)) + "};", "const uint32_t M3D_OFF[] = {" + ",".join(str(o[0]) for o in offs) + "};", "const uint32_t M3D_LEN[] = {" + ",".join(str(o[1]) for o in offs) + "};",
         "const SprFrame M3D_FRAMES[] = {"] + ["    {" + ", ".join(map(str, m)) + "}," for m in metas] + ["};", "#ifdef SPIKE_HOST", "const uint8_t M3D_LZ[] __attribute__((aligned(4))) = {"]
    c += ["    " + ",".join(map(str, lib[i:i + 64])) + "," for i in range(0, len(lib), 64)] + ["};", "#endif", "#endif"]
    (ROOT / "source/m3d_data.c").write_text("\n".join(c) + "\n")
    sys.path.insert(0, str(ROOT / "tools")); import m3d_split; m3d_split.split()
    print(f"머리 {NS}벌, 동작 {len(clips)}개, 장면 {len(metas)}장, 압축 {len(lib)} 바이트, 가장 큰 장면 {big}")
    for (n, f, r) in clips: print(n, len(r), r[0], r[-1], "손", metas[f + r.index(0)][3:6], "바닥", metas[f + r.index(0)][7:])
    if len(sys.argv) > 2:                                                                                    # 미리보기: 접촉 장면, 공통 색
        pal = RGB.astype(np.uint8); rows = (len(clips) + 8) // 9; im = Image.new("RGB", (170 * 9, 140 * rows * NS), (196, 130, 100))   # 머리 세트마다 줄을 나눠 아래로
        for k in range(NS):
            for i, (_, f, r) in enumerate(clips):
                j = k * N + f + r.index(0); cell = preview[j][1]
                t = Image.fromarray(np.dstack([pal[cell & 31], (cell >> 5) * 36]).astype(np.uint8), "RGBA"); m = metas[j]; t.putpixel((min(max(m[4], 0), m[7] - 1), min(max(m[5], 0), m[8] - 1)), (0, 255, 0, 255))
                im.paste(t, (i % 9 * 170, (k * rows + i // 9) * 140 + 138 - t.height), t)
        im.resize((im.width * 2, im.height * 2), Image.NEAREST).save(sys.argv[2])


if __name__ == "__main__":
    from multiprocessing import Pool
    with Pool() as p: main(p)
