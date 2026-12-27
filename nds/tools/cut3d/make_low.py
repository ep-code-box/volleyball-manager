"""DS 컷신용 가벼운 모델: 겉면만 새로 한 겹 뜨고(remesh) 줄인 뒤, 원래 모델의 그림을 새 표면에 옮겨 굽는다
blender -b -P make_low.py -- 모델.glb 머리 앞머리 출력.blend '{"body":[삼각형, 그림 크기], "head":[…], "tail":[…], "zmin": 자르는 높이, "angry": 1}'"""
import bpy, sys, os, json, math
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))) + "/"
glb, style, bangs, out, cfg = sys.argv[sys.argv.index("--") + 1:][:5]; cfg = json.loads(cfg)
bpy.ops.wm.read_factory_settings(use_empty=True); scene = bpy.context.scene
bpy.ops.import_scene.gltf(filepath=glb, bone_heuristic="TEMPERANCE")
varm = next(o for o in scene.objects if o.type == "ARMATURE"); ms = [o for o in scene.objects if o.type == "MESH" and o.vertex_groups]
sys.path.insert(0, R + "nds/tools/blender"); import hair
hair.apply(varm, ms, style, hair.BANGS[style] if bangs == "=" else None if bangs == "-" else bangs)
varm.data.pose_position = "REST"; bpy.context.view_layer.update()
# 원래 모델의 삼각형을 모두 모은다: 자리·UV·그림·뼈 무게
IMG = {}
def image(m):
    if m.name not in IMG:
        t = next((n for n in m.node_tree.nodes if n.type == "TEX_IMAGE" and n.image), None); im = t.image
        a = np.empty(im.size[0] * im.size[1] * 4, dtype=np.float32); im.pixels.foreach_get(a); IMG[m.name] = a.reshape(im.size[1], im.size[0], 4)
    return IMG[m.name]
SRC = {"body": [], "head": [], "tail": [], "hand": []}      # (세 점, 세 UV, 그림 이름, 겉면 뜨기에 쓰나, 무게 셋)
for o in ms:
    me = o.data; me.calc_loop_triangles(); uv = me.uv_layers.active.data; gn = [g.name for g in o.vertex_groups]; mw = o.matrix_world
    P = [mw @ v.co for v in me.vertices]; WG = [{gn[g.group]: g.weight for g in v.groups if g.weight > .01} for v in me.vertices]
    if cfg.get("angry") and o.name.startswith("Face"):
        ei = {i for i, m in enumerate(me.materials) if m and "EyeWhite" in m.name}; used = {v for p in me.polygons if p.material_index in ei for v in p.vertices}; C = [P[v] for v in used]
        x1 = max(abs(c.x) for c in C); z0, z1 = min(c.z for c in C), max(c.z for c in C)
        for c in C: t = min(1, abs(c.x) / x1); h = max(0, min(1, ((c.z - z0) / (z1 - z0) - .30) / .55)); c.z += h * (-.0125 * (1 - t) + .0050 * t)
    for t in me.loop_triangles:
        m = me.materials[t.material_index]; n = m.name; image(m); vs = t.vertices
        hairw = sum(sum(w for g, w in WG[v].items() if "Sec_Hair" in g) for v in vs) / 3; z = sum(P[v].z for v in vs) / 3
        part = "tail" if hairw > .5 or (o.name.startswith("Hair") and "Bangs" not in n and "Ear" not in n and z < 1.50 and P[vs[0]].y > .06) else "head" if o.name.startswith(("Face", "Hair")) or "HairBack" in n or "NeckFace" in n else "body"
        hw = sum(sum(w for g, w in WG[v].items() if any(k in g for k in ("_Hand", "Index", "Middle", "Ring", "Little", "Thumb"))) for v in vs) / 3
        if part == "body" and hw > .5 and "SKIN" in n and cfg.get("hand"): part = "hand"
        solid = not any(k in n for k in ("HairBack", "Iris", "Highlight", "Brow", "Eyeline", "Mouth"))
        SRC[part].append(([P[v].copy() for v in vs], [uv[l].uv.copy() for l in t.loops], n, solid, [WG[v] for v in vs]))
print("SRC", {k: len(v) for k, v in SRC.items()})
def new_mesh(name, V, F):
    me = bpy.data.meshes.new(name); me.from_pydata(V, [], F); o = bpy.data.objects.new(name, me); scene.collection.objects.link(o); return o
def act(o): bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active = o
def apply(o, name): act(o); bpy.ops.object.modifier_apply(modifier=name)
import bmesh
def build(part, ntri, size, vox):
    S = SRC[part]; zmin = cfg.get("zmin", -9); T = [s for s in S if s[3] and max(p.z for p in s[0]) > zmin - .05]
    V = [p for s in T for p in s[0]]; o = new_mesh("Low" + part, V, [(i * 3, i * 3 + 1, i * 3 + 2) for i in range(len(T))])
    bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-4); bm.to_mesh(o.data); bm.free()
    if part != "hand":      # 손은 손가락이 붙지 않게 원래 면을 그대로 줄인다
        m = o.modifiers.new("s", "SOLIDIFY"); m.thickness = vox * 2.2; m.offset = -1 if part != "tail" else 0; apply(o, "s")      # 얇은 판을 두께 있게 (안쪽으로)
        m = o.modifiers.new("r", "REMESH"); m.mode = "VOXEL"; m.voxel_size = vox; apply(o, "r")
        bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table(); seen = set(); isl = []      # 속에 갇힌 면은 버리고 겉 껍데기만
        for f in bm.faces:
            if f.index in seen: continue
            st = [f]; seen.add(f.index); g = []
            while st:
                q = st.pop(); g.append(q)
                for e in q.edges:
                    for h in e.link_faces:
                        if h.index not in seen: seen.add(h.index); st.append(h)
            isl.append(g)
        isl.sort(key=len, reverse=True); keep = isl[:1] if part != "tail" else [g for g in isl if len(g) > len(isl[0]) * .15 and sum(f.calc_area() * f.normal.dot(f.calc_center_median() - g[0].calc_center_median()) for f in g) > 0]
        ks = {f.index for g in keep for f in g}; bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index not in ks], context="FACES"); print(part, "섬", [len(g) for g in isl[:6]], "남김", len(keep))
        if zmin > -5: bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, zmin), plane_no=(0, 0, -1), clear_outer=True)
        bm.to_mesh(o.data); bm.free()
        m = o.modifiers.new("sm", "SMOOTH"); m.factor = .5; m.iterations = {"body": 2, "head": 3, "tail": 6}.get(part, 0); apply(o, "sm")
        n = sum(len(p.vertices) - 2 for p in o.data.polygons); m = o.modifiers.new("p", "DECIMATE"); m.ratio = min(1, 36000 / n); apply(o, "p")
        bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table(); tr = BVHTree.FromBMesh(bm); G = [Vector((math.cos(i * 2.39996) * math.sqrt(1 - (1 - 2 * (i + .5) / 40) ** 2), math.sin(i * 2.39996) * math.sqrt(1 - (1 - 2 * (i + .5) / 40) ** 2), 1 - 2 * (i + .5) / 40)) for i in range(40)]; hid = []
        for f in bm.faces:
            c = f.calc_center_median() + f.normal * 5e-4; free = 0; tot = 0
            for d in G:
                if d.dot(f.normal) < .25: continue
                tot += 1; h = tr.ray_cast(c, d, .5)[0]; free += h is None
            if free < tot * .2: hid.append(f)
        print(part, "안 보이는 면", len(hid), "/", len(bm.faces)); bmesh.ops.delete(bm, geom=hid, context="FACES")
        seen = set(); isl = []; bm.faces.index_update()
        for f in bm.faces:
            if f in seen: continue
            st = [f]; seen.add(f); g = []
            while st:
                q = st.pop(); g.append(q)
                for e in q.edges:
                    for h in e.link_faces:
                        if h not in seen: seen.add(h); st.append(h)
            isl.append(g)
        big = max(len(g) for g in isl); bmesh.ops.delete(bm, geom=[f for g in isl if len(g) < big * .03 for f in g], context="FACES"); bm.to_mesh(o.data); bm.free()
    # 잘 보이는 곳(손·얼굴 윤곽)에 삼각형을 몰아 준다
    g = o.vertex_groups.new(name="KEEP")
    for v in o.data.vertices:
        c = v.co; w = 1.0
        if part == "head": w = .4 if c.y < -.02 and c.z < 1.66 else 1.0
        g.add([v.index], w, "REPLACE")
    hi = o.copy(); hi.data = o.data.copy(); scene.collection.objects.link(hi)
    n = sum(len(p.vertices) - 2 for p in o.data.polygons); m = o.modifiers.new("d", "DECIMATE"); m.ratio = ntri / n; m.vertex_group = "KEEP"; m.vertex_group_factor = 1.0; apply(o, "d")
    m = o.modifiers.new("w", "SHRINKWRAP"); m.target = hi; m.wrap_method = "NEAREST_SURFACEPOINT"; m.wrap_mode = "ON_SURFACE"; apply(o, "w"); bpy.data.objects.remove(hi, do_unlink=True)
    bm = bmesh.new(); bm.from_mesh(o.data); bm.verts.ensure_lookup_table(); co = {}      # 면이 둥근 곳을 가로질러 안으로 파고든 만큼 꼭짓점을 조금 밀어낸다
    for v in bm.verts:
        if v.is_boundary or not v.link_edges: continue
        lap = sum((e.other_vert(v).co for e in v.link_edges), Vector()) / len(v.link_edges) - v.co; k = -lap.dot(v.normal); co[v] = v.co + v.normal * max(-.002, min(.004, k * .16))
    for v, c in co.items(): v.co = c
    bm.to_mesh(o.data); bm.free()
    o.vertex_groups.remove(o.vertex_groups["KEEP"]); o.data.calc_loop_triangles(); print(part, n, "->", len(o.data.loop_triangles), flush=True)
    bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5); bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5); bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bad = []
    print(part, "접힌 면", len(bad)); bm.to_mesh(o.data); bm.free()
    for p in o.data.polygons: p.use_smooth = True
    act(o); bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.smart_project(angle_limit=math.radians(cfg.get("uvang", 74)), island_margin=cfg.get("margin", .006)); bpy.ops.object.mode_set(mode="OBJECT")
    if part == "head":      # 얼굴은 정면에서 비춘 그림 한 장으로 크게 (왼쪽 5/8), 나머지는 오른쪽에
        me = o.data; uvl = me.uv_layers.active.data; FX, FZ0, FZ1 = .083, 1.475, 1.665
        for p_ in me.polygons:
            c = p_.center; front = p_.normal.y < -.30 and c.y < .0 and c.z < FZ1 and c.z > FZ0
            for li in p_.loop_indices:
                v = me.vertices[me.loops[li].vertex_index].co
                if front: uvl[li].uv = ((min(1, max(0, (v.x + FX) / (2 * FX)))) * .61 + .005, min(1, max(0, (v.z - FZ0) / (FZ1 - FZ0))) * .98 + .01)
                else: u = uvl[li].uv; uvl[li].uv = (.635 + u.x * .36, u.y)
    out_size = size; size *= 2      # 두 배로 구워 반으로 줄인다 (경계가 부드럽게)
    # 굽기: 새 표면의 점마다 가장 가까운 원래 그림을 찾는다 (투명한 곳은 지나쳐 아래 그림)
    AV = [p for s in S for p in s[0]]; bvh = BVHTree.FromPolygons(AV, [(i * 3, i * 3 + 1, i * 3 + 2) for i in range(len(S))]); acc = np.zeros((size, size, 3)); src = np.zeros((size, size, 3), np.float32) - 1; MATS = sorted({s[2] for s in S}); hit = np.zeros((size, size), bool)
    LAST = [0, 0, 0]
    def col(i, p):
        q, u, nm, _, _ = S[i]; a, b, c = q; v0, v1, v2 = b - a, c - a, p - a; d00, d01, d11, d20, d21 = v0.dot(v0), v0.dot(v1), v1.dot(v1), v2.dot(v0), v2.dot(v1); D = d00 * d11 - d01 * d01 or 1e-12
        v = (d11 * d20 - d01 * d21) / D; w = (d00 * d21 - d01 * d20) / D; t = u[0] * (1 - v - w) + u[1] * v + u[2] * w; im = IMG[nm]; h, wd = im.shape[:2]; LAST[:] = [MATS.index(nm), t.x % 1, t.y % 1]; return im[int(t.y % 1 * h) % h, int(t.x % 1 * wd) % wd]
    me = o.data; me.calc_loop_triangles(); uvl = me.uv_layers.active.data; nv = [v.normal.copy() for v in me.vertices]; REACH = {"body": .03, "head": .035, "tail": .03, "hand": .004}[part]
    for t in me.loop_triangles:
        A = [Vector((uvl[l].uv.x * size, uvl[l].uv.y * size)) for l in t.loops]; pos = [me.vertices[v].co for v in t.vertices]; no = [nv[v] for v in t.vertices]
        x0, x1 = int(min(a.x for a in A)) - 1, int(max(a.x for a in A)) + 2; y0, y1 = int(min(a.y for a in A)) - 1, int(max(a.y for a in A)) + 2
        den = (A[1].y - A[2].y) * (A[0].x - A[2].x) + (A[2].x - A[1].x) * (A[0].y - A[2].y)
        if abs(den) < 1e-9: continue
        for y in range(max(0, y0), min(size, y1)):
            for x in range(max(0, x0), min(size, x1)):
                px, py = x + .5, y + .5; l0 = ((A[1].y - A[2].y) * (px - A[2].x) + (A[2].x - A[1].x) * (py - A[2].y)) / den; l1 = ((A[2].y - A[0].y) * (px - A[2].x) + (A[0].x - A[2].x) * (py - A[2].y)) / den; l2 = 1 - l0 - l1
                if min(l0, l1, l2) < -.12 or hit[y, x] and min(l0, l1, l2) < 0: continue
                p = pos[0] * l0 + pos[1] * l1 + pos[2] * l2; nn = (no[0] * l0 + no[1] * l1 + no[2] * l2).normalized(); c = None; org = p + nn * REACH; left = REACH * 2.2
                for _ in range(8):
                    h, hn, hi, hd = bvh.ray_cast(org, -nn, left)
                    if h is None: break
                    k = col(hi, h)
                    if k[3] > .5: c = k; break
                    org = h - nn * 1e-4; left -= hd
                if c is None:
                    h, hn, hi, hd = bvh.find_nearest(p); c = col(hi, h)
                nm_ = S[hi][2]; k_ = (.99, .945, .93) if "Body_00_SKIN" in nm_ else (.90, .90, .91) if "Shoes" in nm_ else (1, 1, 1)      # 원래 모델의 만화풍 그늘만큼
                acc[y, x] = [c[q_] * k_[q_] for q_ in range(3)]; src[y, x] = LAST; hit[y, x] = True
    if cfg.get("src"): np.savez_compressed(out.replace(".blend", f"_{part}.npz"), src=src, mats=MATS)      # 점마다 원래 그림의 어느 자리인가 (경기용 모델의 팀 무늬: mkds3d.py)
    for _ in range(6):      # 이음매 번짐 막기
        e = np.zeros_like(acc); k = np.zeros((size, size))
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)): s = np.roll(hit, (dy, dx), (0, 1)); e += np.roll(acc, (dy, dx), (0, 1)) * s[..., None]; k += s
        f = ~hit & (k > 0); acc[f] = e[f] / k[f][:, None]; hit |= f
    size = out_size; acc = acc.reshape(size, 2, size, 2, 3).mean((1, 3))
    im = bpy.data.images.new("low_" + part, size, size); im.pixels.foreach_set(np.dstack([acc, np.ones((size, size))]).astype(np.float32).ravel()); im.pack()
    im.filepath_raw = out.replace(".blend", f"_{part}.png"); im.file_format = "PNG"; im.save()
    # 뼈 무게: 가장 가까운 원래 면에서
    names = {}
    solid = [i for i, s in enumerate(S) if s[3]]; b2 = BVHTree.FromPolygons([p for i in solid for p in S[i][0]], [(i * 3, i * 3 + 1, i * 3 + 2) for i in range(len(solid))])
    for v in me.vertices:
        h, _, hi, _ = b2.find_nearest(v.co); q, _, _, _, w = S[solid[hi]]; ds_ = [1 / ((h - a).length + 1e-4) for a in q]; s = sum(ds_); W = {}
        for k in range(3):
            for g_, x in w[k].items(): W[g_] = W.get(g_, 0) + x * ds_[k] / s
        for g_, x in sorted(W.items(), key=lambda a: -a[1])[:4]:
            if g_ not in names: names[g_] = o.vertex_groups.new(name=g_)
            names[g_].add([v.index], x, "REPLACE")
    mt = bpy.data.materials.new("LOW_" + part); mt.use_nodes = True; tx = mt.node_tree.nodes.new("ShaderNodeTexImage"); tx.image = im; me.materials.clear(); me.materials.append(mt); return o
L = [build(k, *cfg[k], vox) for k, vox in (("body", cfg.get("vox", .0045)), ("head", .0035), ("tail", .005), ("hand", 0)) if k in cfg and SRC[k]]
def dump(o):
    me = o.data; me.calc_loop_triangles(); uv = me.uv_layers.active.data; gn = [g.name for g in o.vertex_groups]
    return dict(name=o.name[3:], v=[list(v.co) for v in me.vertices], n=[list(v.normal) for v in me.vertices], w=[[(gn[g.group], g.weight) for g in v.groups] for v in me.vertices],
                t=[[(me.loops[l].vertex_index, uv[l].uv.x, uv[l].uv.y) for l in t.loops] for t in me.loop_triangles])
json.dump([dump(o) for o in L], open(out.replace(".blend", ".json"), "w"))
bpy.data.libraries.write(out, set(L), fake_user=True); print("LOWDONE", [(o.name, len(o.data.loop_triangles)) for o in L])
