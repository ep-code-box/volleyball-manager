"""PC 판 머리 모양: hair.py 로 바꾼 머리 메시만 뽑아 json 으로 적는다 (mk3d_pc.py 가 원래 모델의 머리 메시와 바꿔 끼운다).

blender -b --factory-startup -P tools/blender/hair_export.py -- 모델.glb 머리 앞머리(= 이면 hair.py STYLES 대로) 출력.json

모델 전체를 블렌더로 다시 내보내면 뼈 기준 방향이 바뀌어 동작(motion.bin)이 어긋날 수 있어서, 머리 메시의 점·면만 옮긴다.
좌표는 glTF 기준 (블렌더 (x, y, z) → glTF (x, z, -y)), 뼈는 이름으로 적는다.
"""
import bpy, sys, os, json
argv = sys.argv[sys.argv.index("--") + 1:]
glb, style, bangs, out = argv[0], argv[1], (None if argv[2] == "-" else argv[2]), argv[3]
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
before = set(scene.objects)
bpy.ops.import_scene.gltf(filepath=glb, bone_heuristic="TEMPERANCE")
new = set(scene.objects) - before
varm = next(o for o in new if o.type == "ARMATURE")
vmeshes = [o for o in new if o.type == "MESH"]
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import hair
hair.apply(varm, vmeshes, style, hair.BANGS[style] if bangs == "=" else bangs)
o = next(m for m in vmeshes if m.name.startswith("Hair")); me = o.data
me.calc_loop_triangles()
try: me.calc_normals_split()
except AttributeError: pass
uv = me.uv_layers.active.data
names = [g.name for g in o.vertex_groups]
prims = {}
for t in me.loop_triangles:
    mat = me.materials[t.material_index].name
    P = prims.setdefault(mat, dict(key={}, pos=[], nor=[], uv=[], j=[], w=[], idx=[]))
    tri = []
    for li in t.loops:
        l = me.loops[li]; v = me.vertices[l.vertex_index]; n = l.normal; u = uv[li].uv
        k = (l.vertex_index, round(u[0], 5), round(u[1], 5), round(n.x, 3), round(n.y, 3), round(n.z, 3))
        if k not in P["key"]:
            P["key"][k] = len(P["pos"])
            P["pos"].append([v.co.x, v.co.z, -v.co.y]); P["nor"].append([n.x, n.z, -n.y]); P["uv"].append([u[0], 1 - u[1]])
            gs = sorted(((g.weight, names[g.group]) for g in v.groups if g.weight > 0), reverse=True)[:4]
            s = sum(w for w, _ in gs) or 1
            P["j"].append([b for _, b in gs] + [""] * (4 - len(gs))); P["w"].append([w / s for w, _ in gs] + [0] * (4 - len(gs)))
        tri.append(P["key"][k])
    P["idx"] += tri
for P in prims.values(): del P["key"]
json.dump(prims, open(out, "w"))
print("HAIR_EXPORT", style, bangs, {m: len(P["pos"]) for m, P in prims.items()})
