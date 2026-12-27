#!/usr/bin/env python3
"""PC 판(Godot) 실시간 3D 선수 재료 만들기.

  sh tools/bones_all.sh 렌더모음폴더 ; python3 tools/mk3d_pc.py 렌더모음폴더

→ ../assets/player3d/model_0.bin (게임에 안 쓰는 표정 모양·법선 그림·축소판을 뺀 모델, 머리는 단발), hair_0~17.bin (머리 겉면만)
  ../assets/player3d/motion.bin  (동작마다의 뼈 회전. 동작 순서는 m3d_data.h 의 M3_ 번호와 같다)
동작 목록·시각 맞추기는 mk3d.py 의 CLIPS 를 그대로 읽는다 (NDS 그림과 PC 모델이 같은 시각에 공을 친다).
"""
import json, re, struct, sys, io
from pathlib import Path
from PIL import Image
ROOT = Path(__file__).resolve().parents[1]; D = Path(sys.argv[1] if len(sys.argv) > 1 else "."); OUT = ROOT.parent / "assets/player3d"; OUT.mkdir(parents=True, exist_ok=True)
s = (ROOT / "tools/mk3d.py").read_text(); ns = {}; exec(s[s.index("CLIPS = {"):s.index("\n}\n") + 2], ns); CLIPS = ns["CLIPS"]


def model(hair=None, name="model.bin"):
    """hair: hair_export.py 가 적은 머리 메시 json. 주면 원래 모델의 머리 메시를 그것으로 바꿔 끼운다 (머리 모양별 모델)"""
    vrm = json.load(open(D / "jk_f_spike.json"))["vrm"]; d = open(vrm, "rb").read(); n = struct.unpack("<I", d[12:16])[0]
    g = json.loads(d[20:20 + n]); blob = d[28 + n:]
    out = bytearray(); acc, views, imgs = [], [], []
    def view(b, **k):
        while len(out) % 4: out.append(0)
        views.append(dict(buffer=0, byteOffset=len(out), byteLength=len(b), **k)); out.extend(b); return len(views) - 1
    def raw(i): v = g["bufferViews"][i]; return v, blob[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
    amap = {}
    SIZE = {5121: 1, 5123: 2, 5125: 4, 5126: 4}; NUM = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
    def accessor(i, target=None):
        if i in amap: return amap[i]
        a = dict(g["accessors"][i]); v, b = raw(a["bufferView"]); e = SIZE[a["componentType"]] * NUM[a["type"]]; st = v.get("byteStride", e); o = a.pop("byteOffset", 0)
        data = b[o:o + e * a["count"]] if st == e else b"".join(b[o + k * st:o + k * st + e] for k in range(a["count"]))
        a["bufferView"] = view(data, **({"target": target} if target else {})); acc.append(a); amap[i] = len(acc) - 1; return amap[i]
    mats, mmap, tmap, texs = [], {}, {}, []
    def texture(t):
        if t in tmap: return tmap[t]
        im = g["images"][g["textures"][t]["source"]]; p = Image.open(io.BytesIO(raw(im["bufferView"])[1])).convert("RGBA")
        if max(p.size) > 2048: p.thumbnail((2048, 2048), Image.LANCZOS)
        f = io.BytesIO(); p.save(f, "PNG"); imgs.append(dict(name=f"tex{t}", mimeType="image/png", bufferView=view(f.getvalue()))); texs.append(dict(source=len(imgs) - 1)); tmap[t] = len(texs) - 1; return tmap[t]
    def material(i):
        if i in mmap: return mmap[i]
        m = g["materials"][i]; mats.append(dict(name=m["name"].replace(" (Instance)", ""), alphaMode="MASK", alphaCutoff=.5, doubleSided=m.get("doubleSided", False), pbrMetallicRoughness=dict(metallicFactor=0, baseColorTexture=dict(index=texture(m["pbrMetallicRoughness"]["baseColorTexture"]["index"]))))); mmap[i] = len(mats) - 1; return mmap[i]
    def fresh(rows, fmt, kind, ctype, target=None, mm=False):
        b = b"".join(struct.pack(fmt, *r) for r in rows); a = dict(bufferView=view(b, **({"target": target} if target else {})), componentType=ctype, count=len(rows), type=kind)
        if mm: a.update(min=[min(r[i] for r in rows) for i in range(len(rows[0]))], max=[max(r[i] for r in rows) for i in range(len(rows[0]))])
        acc.append(a); return len(acc) - 1
    def hair_prims(m):
        hj = json.load(open(hair)); node = next(x for x in g["nodes"] if x.get("mesh") == g["meshes"].index(m)); joints = g["skins"][node["skin"]]["joints"]
        jix = {g["nodes"][n]["name"]: k for k, n in enumerate(joints)}; mix = {x["name"]: k for k, x in enumerate(g["materials"])}; ps = []
        for mat, P in hj.items():
            ps.append(dict(attributes=dict(POSITION=fresh(P["pos"], "<3f", "VEC3", 5126, 34962, True), NORMAL=fresh(P["nor"], "<3f", "VEC3", 5126, 34962), TEXCOORD_0=fresh(P["uv"], "<2f", "VEC2", 5126, 34962),
                JOINTS_0=fresh([[jix.get(b, 0) for b in j] for j in P["j"]], "<4H", "VEC4", 5123, 34962), WEIGHTS_0=fresh(P["w"], "<4f", "VEC4", 5126, 34962)),
                indices=fresh([[i] for i in P["idx"]], "<I", "SCALAR", 5125, 34963), material=material(mix[mat])))
        return ps
    meshes = []
    for m in g["meshes"]:
        if hair and m["name"].startswith("Hair"): meshes.append(dict(name="Hair", primitives=hair_prims(m))); continue
        ps = [dict(attributes={k: accessor(v, 34962) for k, v in p["attributes"].items() if k in ("POSITION", "NORMAL", "TEXCOORD_0", "JOINTS_0", "WEIGHTS_0")}, indices=accessor(p["indices"], 34963), material=material(p["material"])) for p in m["primitives"] if g["accessors"][p["indices"]]["count"]]
        meshes.append(dict(name=m["name"].split(" ")[0], primitives=ps))
    skins = [dict(joints=k["joints"], inverseBindMatrices=accessor(k["inverseBindMatrices"])) for k in g["skins"]]
    j = dict(asset=dict(version="2.0"), scene=0, scenes=g["scenes"], nodes=g["nodes"], meshes=meshes, skins=skins, materials=mats, textures=texs, images=imgs, accessors=acc, bufferViews=views, buffers=[dict(byteLength=len(out))])
    for x in j["nodes"]: x.pop("extras", None)
    t = json.dumps(j, separators=(",", ":"), ensure_ascii=False).encode(); t += b" " * (-len(t) % 4); out.extend(bytes(-len(out) % 4))
    (OUT / name).write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(t) + len(out)) + struct.pack("<II", len(t), 0x4E4F534A) + t + struct.pack("<II", len(out), 0x004E4942) + out)
    print("모델", name, (OUT / name).stat().st_size, "바이트, 삼각형", sum(acc[p["indices"]]["count"] // 3 for m in meshes for p in m["primitives"]), [m["name"] for m in mats])


def motion():
    clips = []; names = set()
    for name, (pic, pos, how, warp, t0, t1) in CLIPS.items():
        rows = json.load(open(D / f"b_{pic}/bones.json")); loop = isinstance(warp, float)
        def game(t):
            if loop: return t / warp
            if not warp or warp == "all": return t
            g0, r0, g1, r1 = warp
            return t - r0 + g0 if t < r0 else t / r0 * g0 if t < 0 else t / r1 * g1 if t < r1 else t - r1 + g1
        b = rows[0][0] if loop else 0
        rows = [(game(r[0] - b), r[1] if isinstance(warp, tuple) else 0, r[2], r[3]) for r in rows]
        if loop: rows = [r for r in rows if r[0] < 1 - 1e-4]                                  # 한 바퀴 = 0~1, 끝은 처음과 이어진다
        clips.append((name, loop, rows)); [names.update(r[3]) for r in rows]
    names = sorted(names); o = bytearray(struct.pack("<II", len(clips), len(names)))
    for n in names: o += n.encode().ljust(32, b"\0")
    for name, loop, rows in clips:
        o += name.encode().ljust(16, b"\0") + struct.pack("<II", loop, len(rows)); last = {}
        for t, up, h, q in rows:                                                              # 블렌더(위 = z) → glTF(위 = y): (x, y, z) → (x, z, -y)
            o += struct.pack("<4f", t, h[0], h[2] - up, -h[1])
            for n in names:
                w, x, y, z = q.get(n, (1, 0, 0, 0)); v = (x, z, -y, w); p = last.get(n, v)
                if sum(a * b for a, b in zip(v, p)) < 0: v = tuple(-a for a in v)
                last[n] = v; o += struct.pack("<4f", *v)
    (OUT / "motion.bin").write_bytes(o); print("동작", len(clips), "개, 움직이는 뼈", len(names), "개,", len(o), "바이트", {c[0]: len(c[2]) for c in clips})


def digits():
    """등번호 숫자 0~9 를 한 줄로 (칸마다 96×128). 셰이더가 선수 번호대로 골라 상의에 그린다"""
    from PIL import ImageDraw, ImageFont
    font = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 400); im = Image.new("L", (960, 128))
    for k in range(10):
        b = font.getbbox(str(k)); c = Image.new("L", (b[2] - b[0], b[3] - b[1])); ImageDraw.Draw(c).text((-b[0], -b[1]), str(k), font=font, fill=255); w = min(84, round(c.width * 116 / c.height)); im.paste(c.resize((w, 116), Image.LANCZOS), (k * 96 + (96 - w) // 2, 6))
    f = io.BytesIO(); im.save(f, "PNG"); (OUT / "digits.bin").write_bytes(f.getvalue())


def hair_bin(src, name):
    """머리 겉면만 (2026-12-27): 몸·얼굴 그림은 모두 같으므로 모양마다 통째로 두지 않는다. 뼈 이름표, 재질마다 [이름 40, 점 수, 번호 수, 점(자리 3f, 그림 자리 2f, 법선 3b+0, 뼈 4B, 무게 4B), 번호 H]"""
    P = json.load(open(src)); names = sorted({b for p in P.values() for j in p["j"] for b in j if b}); o = bytearray(struct.pack("<II", len(names), len(P)))
    for n in names: o += n.encode().ljust(32, b"\0")
    for m, p in P.items():
        o += m.replace(" (Instance)", "").encode().ljust(40, b"\0") + struct.pack("<II", len(p["pos"]), len(p["idx"]))
        for a, u, n, j, w in zip(p["pos"], p["uv"], p["nor"], p["j"], p["w"]):
            k = [int(round(x * 255)) for x in w]; k[0] += 255 - sum(k); o += struct.pack("<5f4b4B4B", *a, *u, *(max(-127, min(127, round(x * 127))) for x in n), 0, *(names.index(b) if b else 0 for b in j), *k)
        o += struct.pack(f"<{len(p['idx'])}H", *p["idx"]) + bytes(len(p["idx"]) % 2 * 2)
    (OUT / name).write_bytes(o); return len(o)
def read_hair(path):
    import numpy as np
    d = Path(path).read_bytes(); nb, np_ = struct.unpack_from("<II", d); o = 8 + nb * 32; R = {}
    for _ in range(np_):
        nm = d[o:o + 40].split(b"\0")[0].decode(); nv, ni = struct.unpack_from("<II", d, o + 40); o += 48; V = np.frombuffer(d, np.dtype([("pos", "<f4", 3), ("uv", "<f4", 2), ("nor", "i1", 4), ("j", "u1", 4), ("w", "u1", 4)]), nv, o); o += nv * 32
        R[nm] = dict(pos=V["pos"], uv=V["uv"], idx=np.frombuffer(d, "<u2", ni, o).astype(int).reshape(-1, 3)); o += (ni + ni % 2) * 2
    return R


if __name__ == "__main__":
    digits()
    H = D / "pc_hair"; HAIRS = re.findall(r'^ *STYLES = |\("(\w+)", ', (ROOT / "tools/blender/hair.py").read_text().split("\nSTYLES = ")[1].split("\nSHAPE")[0])      # 머리 모양 이름 (선수 머리 번호 순서: source/look.h)
    model(str(H / "bob.json"), "model_0.bin"); print("머리", {h: hair_bin(H / f"{h}.json", f"hair_{i}.bin") // 1024 for i, h in enumerate(HAIRS)}, "KB")
    if "--model-only" not in sys.argv: motion()
