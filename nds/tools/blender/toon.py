"""VRoid 모델 + Mixamo 동작 → 카툰 셰이딩(2단 명암) + 외곽선 렌더 (Blender 헤드리스, 시험용)

blender -b -P tools/blender/toon.py -- job.json

job.json
  vrm    : VRoid glb (모델 자체 텍스처를 그대로 쓴다)
  char   : 포즈 조종용 Mixamo 캐릭터 FBX (jennifer.fbx). anim_glb 를 쓰면 생략
  anim_glb: VRoid 뼈 이름으로 키가 든 동작 glb ("self" 면 vrm 안의 동작), clips: [{name, n}]
  poses  : 주요 자세 json (pose_play.py 규칙), keys_only: 주요 자세만 그린다
  preview_frames: 자세 재생 중 뽑을 프레임 이름 목록 (예: ["29"]). 비교 후보 전용
  hide   : 그리지 않을 메시 이름 조각 목록 (예: 안 쓰는 헤어)
  freestyle: 그림 선 굵기(px), crease: 접힌 선 각도(도, 0 이면 끔), inner: 안쪽 선 굵기 비율,
  matline: 재질 경계선 여부, tint: {재질 이름 조각: [r,g,b]}
  clip   : Mixamo 동작 FBX
  frames : 렌더할 동작 프레임 번호 목록
  out    : 출력 폴더 (f00.png …)
  size   : [w, h] 픽셀, height_m: 화면 세로가 몇 미터인가, center_z: 화면 중심 높이(m)
  pitch  : 카메라가 내려다보는 각도(도, 없으면 0)
  yaw    : 옆모습에서 앞쪽으로 돌린 각도(도), line: 외곽선 굵기(m), shade: 그늘 밝기(0~1)
  shade_skin: 피부 그늘 색 [r,g,b], merge: UV 이음매 점 합치기
  fine   : 손과 깃에는 안쪽 선을 그리지 않는다 (바깥 윤곽은 껍데기 외곽선이 그린다)
  face_clean: 눈·눈썹 판에는 선을 그리지 않는다
"""
import bpy, sys, json, math, os
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:]
job = json.load(open(argv[0]))
OUT = job["out"]
os.makedirs(OUT, exist_ok=True)
W, H = job.get("size", [600, 800])

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# ── 포즈 조종용 Mixamo 캐릭터 (렌더 안 함). anim_glb 로 VRoid 뼈 동작을 바로 쓸 때는 필요 없다
arm = None
if job.get("char"):
    bpy.ops.import_scene.fbx(filepath=job["char"])
    arm = next(o for o in scene.objects if o.type == "ARMATURE")
    for o in scene.objects:
        if o.type == "MESH":
            o.hide_render = True
    P = "mixamorig1:" if "mixamorig1:Hips" in arm.data.bones else "mixamorig:"
    PB = arm.pose.bones

# ── VRoid 모델
before, acts0 = set(scene.objects), set(bpy.data.actions)
bpy.ops.import_scene.gltf(filepath=job["vrm"], bone_heuristic="TEMPERANCE")
new = set(scene.objects) - before
varm = next(o for o in new if o.type == "ARMATURE")
vmeshes = [o for o in new if o.type == "MESH"]
for o in vmeshes:
    # 뼈에 안 묶인 메시와 job "hide" 에 이름 일부가 든 메시(예: 안 쓰는 헤어)는 그리지 않는다
    if not o.vertex_groups or any(h in o.name for h in job.get("hide", [])):
        o.hide_render = True
if job.get("hair"):      # 머리 모양 바꾸기 (bob·short·bun·long·braid)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import hair; hair.apply(varm, vmeshes, job["hair"], job.get("bangs"))
if job.get("merge"):
    # UV 이음매에서 갈라진 점을 합친다. 안 합치면 정강이·손목에 이음매가 선으로 그려진다
    import bmesh
    for o in vmeshes:
        if o.name.startswith("Body"):
            bm = bmesh.new(); bm.from_mesh(o.data)
            bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
            bm.to_mesh(o.data); bm.free()
if job.get("fine"):
    for o in vmeshes:
        if not o.name.startswith("Body"): continue
        hg = {g.index for g in o.vertex_groups if any(k in g.name for k in ("_Hand", "Index", "Middle", "Ring", "Little", "Thumb"))}
        hv = {v.index for v in o.data.vertices if sum(g.weight for g in v.groups if g.group in hg) > 0.5}
        cm = {i for i, m in enumerate(o.data.materials) if m and ("CLOTH_02" in m.name or "HairBack" in m.name or "Bottoms" in m.name)}
        jm = {i for i, m in enumerate(o.data.materials) if m and "CLOTH_01" in m.name and "Onepiece" in m.name and "Shell" not in m.name}      # 새 상의(wear.py)는 끝이 매끈해 선을 그대로 긋는다
        X = [abs(v.co.x) for v in o.data.vertices]; Z = [v.co.z for v in o.data.vertices]
        hv |= {i for i, x in enumerate(X) if 0.295 < x < 0.405}      # 팔꿈치 접힘의 잔선
        arm_ = {i for i in range(len(X)) if X[i] > 0.095 and Z[i] > 1.2}
        # 투명도로 자른 두피·소매 끝은 껍데기 외곽선도 없앤다 (투명도가 안 먹어 톱니로 보인다)
        thin = {v for p in o.data.polygons if "HairBack" in (o.data.materials[p.material_index].name) or p.material_index in jm for v in p.vertices
                if p.material_index not in jm or v in arm_}
        vg = o.vertex_groups.new(name="HULL"); vg.add([i for i in range(len(X)) if i not in thin], 1.0, "REPLACE")
        at = o.data.attributes.new("freestyle_face", "BOOLEAN", "FACE")
        mk = [p.material_index in cm or any(v in hv for v in p.vertices) or (p.material_index in jm and any(v in arm_ for v in p.vertices)) for p in o.data.polygons]
        at.data.foreach_set("value", mk); print("FINE", sum(mk))
if job.get("fine"):      # 귀는 투명도로 자른 판이라 판의 네모 테두리에 선을 긋지 않는다 (귀 윤곽은 그림에 있다)
    for o in vmeshes:
        em = {i for i, m in enumerate(o.data.materials) if m and ("EarFace" in m.name or "EyeWhite" in m.name)}      # 눈 판도 같다 (볼 살과 엇갈린 곳에서 껍데기가 비친다)
        if o.name.startswith("Body") or not em: continue
        ev = {v for p in o.data.polygons if p.material_index in em for v in p.vertices}
        vg = o.vertex_groups.new(name="HULL"); vg.add([v.index for v in o.data.vertices if v.index not in ev], 1.0, "REPLACE")
        o.data.attributes.new("freestyle_face", "BOOLEAN", "FACE").data.foreach_set("value", [p.material_index in em for p in o.data.polygons])
print("MESHES", sorted((o.name, o.hide_render) for o in vmeshes))
if varm.animation_data:
    varm.animation_data.action = None
bpy.context.view_layer.update()
vl = (varm.matrix_world @ varm.data.bones["J_Bip_L_UpperArm"].head_local).x
jl = (arm.matrix_world @ arm.data.bones[P + "LeftArm"].head_local).x if arm else vl
if (vl > 0) != (jl > 0):
    varm.rotation_mode = "XYZ"
    varm.rotation_euler.z += math.pi
    bpy.context.view_layer.update()

# ── 카툰 재질: 모델 텍스처 × (밝은 면 1 / 그늘 shade) 두 단, 빛을 받지 않는 발광으로 출력
SHADE = job.get("shade", 0.72)


def toonify(m):
    if m is None or not m.use_nodes:
        return
    nt = m.node_tree
    tex = next((n for n in nt.nodes if n.type == "TEX_IMAGE"), None)
    bsdf = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
    base = tuple(bsdf.inputs["Base Color"].default_value) if bsdf else (1, 1, 1, 1)
    print("MAT", m.name, "tex" if tex else "-", [round(x, 2) for x in base[:3]])
    for n in list(nt.nodes):
        if tex is None or n.name != tex.name:
            nt.nodes.remove(n)
    L = nt.links
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    diff = nt.nodes.new("ShaderNodeBsdfDiffuse")
    s2r = nt.nodes.new("ShaderNodeShaderToRGB")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.interpolation = "CONSTANT"
    ramp.color_ramp.elements[0].position = 0.0
    skin = (job.get("shade_face") if "Face" in m.name or "EyeWhite" in m.name else None) or (job.get("shade_skin") if "SKIN" in m.name else None) or ((1, 1, 1) if "Shell" in m.name else None)      # 새 상의의 그늘은 옷감 그림에 그려져 있다 (빛으로 계산한 그늘은 경계가 삐뚤빼뚤했다. 2026-12-22 사용자 "그림자처리가 그지 같네")
    ramp.color_ramp.elements[0].color = (*(skin or (SHADE, SHADE, SHADE)), 1)
    ramp.color_ramp.elements[1].position = job.get("cut", 0.35)
    ramp.color_ramp.elements[1].color = (1, 1, 1, 1)
    mul = nt.nodes.new("ShaderNodeMix")
    mul.data_type = "RGBA"
    mul.blend_type = "MULTIPLY"
    mul.inputs["Factor"].default_value = 1.0
    emit = nt.nodes.new("ShaderNodeEmission")
    L.new(diff.outputs["BSDF"], s2r.inputs["Shader"])
    L.new(s2r.outputs["Color"], ramp.inputs["Fac"])
    tint = next((c for k, c in job.get("tint", {}).items() if k in m.name), None)
    sock = lambda col, name: next(x for x in col if x.name == name and x.type == "RGBA")
    print("  TEX", tex.bl_idname if tex else None, [x.name for x in tex.outputs] if tex else "")
    if tex:
        if "EyeWhite" in m.name: tex.image.alpha_mode = "CHANNEL_PACKED"      # 투명한 가장자리가 검게 섞여 눈 둘레에 실금이 보였다
        L.new(tex.outputs[0], sock(mul.inputs, "A"))
    else:
        sock(mul.inputs, "A").default_value = base
    if tint and tex:
        tm = nt.nodes.new("ShaderNodeMix")
        tm.data_type = "RGBA"
        tm.blend_type = "MULTIPLY"
        tm.inputs[0].default_value = 1.0
        L.new(tex.outputs[0], sock(tm.inputs, "A"))
        sock(tm.inputs, "B").default_value = (*tint, 1)
        L.new(sock(tm.outputs, "Result"), sock(mul.inputs, "A"))
    L.new(ramp.outputs[0], sock(mul.inputs, "B"))
    L.new(sock(mul.outputs, "Result"), emit.inputs[0])
    if tex:   # 머리카락 끝·눈 등 텍스처 투명 부분은 비운다
        tr = nt.nodes.new("ShaderNodeBsdfTransparent")
        mix = nt.nodes.new("ShaderNodeMixShader")
        L.new(tex.outputs[1], mix.inputs[0])
        L.new(tr.outputs["BSDF"], mix.inputs[1])
        L.new(emit.outputs["Emission"], mix.inputs[2])
        L.new(mix.outputs["Shader"], out.inputs["Surface"])
    else:
        L.new(emit.outputs["Emission"], out.inputs["Surface"])


done = set()
for o in vmeshes:
    for m in o.data.materials:
        if m and m.name not in done:
            done.add(m.name)
            toonify(m)

# ── 눈·눈썹 판은 따로 떼어 선을 그리지 않는다 (얇은 판이 겹쳐 눈가가 얼룩진다)
noline = []
if job.get("face_clean"):
    import bmesh
    for o in [x for x in vmeshes if x.name.startswith("Face")]:
        part = o.copy(); part.data = o.data.copy(); part.name = "Eyes"
        scene.collection.objects.link(part)
        for ob, keep in ((o, True), (part, False)):
            isskin = [bool(m) and "Face_00_SKIN" in m.name for m in ob.data.materials]
            bm = bmesh.new(); bm.from_mesh(ob.data)
            bmesh.ops.delete(bm, geom=[f for f in bm.faces if isskin[f.material_index] != keep], context="FACES")
            bm.to_mesh(ob.data); bm.free()
        noline += [o, part]

if job.get("subsurf"):   # 각진 옆선을 둥글게
    for o in vmeshes:
        if o.name.startswith("Body"):
            m_ = o.modifiers.new("smooth", "SUBSURF"); m_.levels = m_.render_levels = job["subsurf"]

# ── 외곽선: 뒤집은 껍데기(solidify, 뒷면만 보이는 검정)
line = bpy.data.materials.new("LINE")
line.use_nodes = True
nt = line.node_tree
for n in list(nt.nodes):
    nt.nodes.remove(n)
e = nt.nodes.new("ShaderNodeEmission")
e.inputs["Color"].default_value = (0.02, 0.02, 0.03, 1)
o2 = nt.nodes.new("ShaderNodeOutputMaterial")
nt.links.new(e.outputs["Emission"], o2.inputs["Surface"])
line.use_backface_culling = True
LW = job.get("line", 0.006)
for o in vmeshes:
    if o.hide_render or LW <= 0:
        continue
    names = " ".join(m.name for m in o.data.materials if m)
    if "Eye" in names and "Face" not in names and "Body" not in names and "HAIR" not in names.upper():
        continue
    o.data.materials.append(line)
    mod = o.modifiers.new("outline", "SOLIDIFY")
    mod.thickness = LW
    mod.offset = 1.0
    if "HULL" in o.vertex_groups:
        mod.vertex_group = "HULL"
    mod.use_flip_normals = True
    mod.use_rim = False
    mod.material_offset = len(o.data.materials) - 1
    mod.material_offset_rim = len(o.data.materials) - 1

# ── Freestyle 선: 윤곽·접힘선을 그림처럼 (job.freestyle = 픽셀 굵기, 0 이면 끔)
FS = job.get("freestyle", 0)
if FS:
    scene.render.use_freestyle = True
    scene.render.line_thickness_mode = "ABSOLUTE"
    vl_ = scene.view_layers[0]
    vl_.use_freestyle = True
    fs = vl_.freestyle_settings
    CR = job.get("crease", 125)                # 0 이면 접힌 선을 그리지 않는다
    fs.crease_angle = math.radians(CR or 125)
    INNER = job.get("inner", 1.0)              # 안쪽 선 굵기 = 바깥 윤곽선 × inner (원화는 윤곽 굵고 안쪽 가늘다)
    MATB = job.get("matline", False)          # 색 구역(재질) 경계에도 선

    def lineset(name, thick, **sel):
        ls = next((x for x in fs.linesets if x.name == name), None) or fs.linesets.new(name)
        ls.select_by_visibility = True
        for k in ("silhouette", "border", "crease", "external_contour", "material_boundary"):
            setattr(ls, "select_" + k, sel.get(k, False))
        ls.linestyle = bpy.data.linestyles.new(name)
        ls.linestyle.thickness = thick
        ls.linestyle.color = (0.04, 0.03, 0.05)
        ls.linestyle.thickness_position = "CENTER"
        return ls

    for x in list(fs.linesets):
        fs.linesets.remove(x)
    if INNER == 1.0:
        lineset("lines", FS, silhouette=True, border=job.get("border", True), crease=bool(CR), external_contour=True, material_boundary=MATB)
    else:
        lineset("outer", FS, external_contour=True)
        lineset("inner", FS * INNER, silhouette=True, border=job.get("border", True), crease=bool(CR), material_boundary=MATB)

    if job.get("fine"):
        for ls in fs.linesets:
            ls.select_by_face_marks, ls.face_mark_negation, ls.face_mark_condition = True, "EXCLUSIVE", "ONE"
    if noline:
        col = bpy.data.collections.new("noline")
        for o in noline:
            col.objects.link(o)
        for ls in fs.linesets:
            ls.select_by_collection, ls.collection, ls.collection_negation = True, col, "EXCLUSIVE"

# ── 빛: 앞 위에서 (명암 계산용, 색은 발광으로 나감)
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
scene.collection.objects.link(sun)
sun.data.energy = 3.0
YAW = math.radians(job.get("yaw", 15))
FWD = Vector((math.cos(YAW), math.sin(YAW), 0))            # 카메라가 보는 방향 (render.py 와 같음)
sun.rotation_mode = "QUATERNION"
ld = (Matrix.Rotation(YAW - math.radians(15), 3, "Z") @ Vector((0.6, -0.5, -0.65))).normalized()  # 카메라와 함께 돈다
#               # 빛이 가는 방향: 앞(-Y)·카메라 쪽·위에서
sun.rotation_quaternion = ld.to_track_quat("-Z", "Y")

# ── 카메라: 직교, 옆모습
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
cam.data.type = "ORTHO"
cam.data.ortho_scale = job.get("height_m", 2.2) * max(W, H) / H
scene.collection.objects.link(cam)
scene.camera = cam
cam.rotation_mode = "QUATERNION"
PITCH = math.radians(job.get("pitch", 0)); LOOK = Vector((FWD.x * math.cos(PITCH), FWD.y * math.cos(PITCH), -math.sin(PITCH)))
cam.rotation_quaternion = LOOK.to_track_quat("-Z", "Y")
r = scene.render
r.resolution_x, r.resolution_y, r.resolution_percentage = W, H, 100
r.film_transparent = True
r.image_settings.file_format = "PNG"
r.image_settings.color_mode = "RGBA"
for eng in ("BLENDER_EEVEE", "BLENDER_EEVEE_NEXT"):
    try:
        r.engine = eng
        break
    except TypeError:
        pass
scene.view_settings.view_transform = "Standard"
try:
    scene.eevee.taa_render_samples = 8
except AttributeError:
    pass

# ── 포즈 옮기기 (render.py 와 같은 방식: Mixamo 뼈 방향 → VRoid 뼈)
VMAP = {"C_Hips": "Hips", "C_Spine": "Spine", "C_Chest": "Spine1", "C_UpperChest": "Spine2", "C_Neck": "Neck",
        "C_Head": "Head"}
VCHILD = {"C_Hips": "C_Spine", "C_Spine": "C_Chest", "C_Chest": "C_UpperChest", "C_UpperChest": "C_Neck", "C_Neck": "C_Head"}
MCHILD = {"Hips": "Spine", "Spine": "Spine1", "Spine1": "Spine2", "Spine2": "Neck", "Neck": "Head"}
for s, mm in (("L", "Left"), ("R", "Right")):
    VMAP.update({f"{s}_Shoulder": f"{mm}Shoulder", f"{s}_UpperArm": f"{mm}Arm", f"{s}_LowerArm": f"{mm}ForeArm",
                 f"{s}_Hand": f"{mm}Hand", f"{s}_UpperLeg": f"{mm}UpLeg", f"{s}_LowerLeg": f"{mm}Leg",
                 f"{s}_Foot": f"{mm}Foot", f"{s}_ToeBase": f"{mm}ToeBase"})
    VCHILD.update({f"{s}_Shoulder": f"{s}_UpperArm", f"{s}_UpperArm": f"{s}_LowerArm", f"{s}_LowerArm": f"{s}_Hand",
                   f"{s}_Hand": f"{s}_Middle1", f"{s}_UpperLeg": f"{s}_LowerLeg", f"{s}_LowerLeg": f"{s}_Foot",
                   f"{s}_Foot": f"{s}_ToeBase"})
    MCHILD.update({f"{mm}Shoulder": f"{mm}Arm", f"{mm}Arm": f"{mm}ForeArm", f"{mm}ForeArm": f"{mm}Hand",
                   f"{mm}Hand": f"{mm}HandMiddle1", f"{mm}UpLeg": f"{mm}Leg", f"{mm}Leg": f"{mm}Foot",
                   f"{mm}Foot": f"{mm}ToeBase"})
VORDER = ["C_Hips", "C_Spine", "C_Chest", "C_UpperChest", "C_Neck", "C_Head"] + \
    [f"{s}_{b}" for s in ("L", "R") for b in ("Shoulder", "UpperArm", "LowerArm", "Hand", "UpperLeg", "LowerLeg", "Foot", "ToeBase")]


def transfer_pose():
    for pb in varm.pose.bones:
        pb.matrix_basis.identity()
    bpy.context.view_layer.update()
    VPB = varm.pose.bones
    for vb in VORDER:
        jn, vn = P + VMAP[vb], "J_Bip_" + vb
        if jn not in PB or vn not in VPB:
            continue
        jp = PB[jn]
        mc = MCHILD.get(VMAP[vb])
        jt = (arm.matrix_world @ PB[P + mc].head) if mc and (P + mc) in PB else (arm.matrix_world @ jp.tail)
        d = jt - (arm.matrix_world @ jp.head)
        if d.length < 1e-6:
            continue
        pb = VPB[vn]
        mw = varm.matrix_world @ pb.matrix
        vc = VCHILD.get(vb)
        cur = ((varm.matrix_world @ VPB["J_Bip_" + vc].head) - mw.translation) if vc and ("J_Bip_" + vc) in VPB \
            else mw.to_3x3().col[1]
        rot = cur.normalized().rotation_difference(d.normalized()).to_matrix()
        m4 = (rot @ mw.to_3x3()).to_4x4()
        m4.translation = mw.translation
        pb.matrix = varm.matrix_world.inverted() @ m4
        bpy.context.view_layer.update()
    jh = arm.matrix_world @ PB[P + "Hips"].head
    vh = varm.matrix_world @ varm.pose.bones["J_Bip_C_Hips"].head
    varm.location += jh - vh
    bpy.context.view_layer.update()


CZ = job.get("center_z", 0.95)


def shoot(path, ground):
    hips = varm.matrix_world @ varm.pose.bones["J_Bip_C_Hips"].head
    at = getattr(shoot, "fixed", None) or (hips.x, hips.y)      # fixed: 발이 땅에 붙은 동작은 카메라도 제자리
    cam.location = Vector((at[0], at[1], ground + CZ)) - LOOK * 20
    bpy.context.view_layer.update()
    k = W / cam.data.ortho_scale if W >= H else H / cam.data.ortho_scale; m = cam.matrix_world.to_3x3(); v = Vector((at[0], at[1], 0))
    shoot.px = (round(v.dot(m.col[0]) * k, 1), round(-v.dot(m.col[1]) * k, 1))      # 카메라가 따라간 만큼 화면에서 움직인 양(px)
    def px(p): q = p - cam.location; return [round(W / 2 + q.dot(m.col[0]) * k, 1), round(H / 2 - q.dot(m.col[1]) * k, 1)]
    bone = lambda n: varm.matrix_world @ varm.pose.bones["J_Bip_" + n].head
    shoot.marks = dict(root=px(Vector((at[0], at[1], ground))), head=px(bone("C_Head")), **{n: px(bone(n)) for n in ("R_Hand", "R_Middle2", "R_LowerArm", "L_Hand", "L_Middle2", "L_LowerArm")})   # 화면 속 바닥점·손 자리(px)
    if job.get("dry"): return                                                                                  # 그림 없이 자리만 잰다
    if job.get("resume") and os.path.isfile(path):
        print("기존 그림 유지:", path, flush=True)
        return
    r.filepath = path
    bpy.ops.render.render(write_still=True)


def toe_ground():
    return min((varm.matrix_world @ varm.pose.bones[f"J_Bip_{s}_ToeBase"].head).z for s in "LR") - 0.03


if job.get("poses"):
    # 숫자로 적은 주요 자세 (pose_play.py)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import pose_play
    pose_play.run(varm, job, shoot, OUT)
    sys.exit(0)

if job.get("anim_glb"):
    # VRoid 뼈 이름 그대로 키가 들어간 glb (동작마다 액션 하나) → 모델에 바로 입힌다
    if job["anim_glb"] in ("self", job["vrm"]):   # 모델 glb 안에 든 동작을 그대로 쓴다
        new_acts = [x for x in bpy.data.actions if x not in acts0]
    else:
        objs, acts = set(scene.objects), set(bpy.data.actions)
        bpy.ops.import_scene.gltf(filepath=job["anim_glb"], bone_heuristic="TEMPERANCE")
        new_acts = [x for x in bpy.data.actions if x not in acts]
        for o in set(scene.objects) - objs:
            bpy.data.objects.remove(o, do_unlink=True)
    for x in new_acts:
        x.use_fake_user = True
    print("ACTIONS", [(x.name, tuple(x.frame_range)) for x in new_acts])
    if varm.animation_data is None:
        varm.animation_data_create()
    n = 0
    for clip in job["clips"]:
        # 같은 이름으로 시작하는 액션 중 가장 짧은 이름(예: _inplace 판이 아닌 쪽)을 고른다
        act = min((x for x in new_acts if x.name.startswith(clip["name"])), key=lambda x: len(x.name))
        varm.animation_data.action = act
        if hasattr(varm.animation_data, "action_slot") and act.slots:
            varm.animation_data.action_slot = act.slots[0]
        f0, f1 = act.frame_range
        k = clip.get("n", 6)
        scene.frame_set(int(f0))
        ground = toe_ground()
        for i in range(k):
            scene.frame_set(int(round(f0 + (f1 - f0) * i / max(k - 1, 1))))
            shoot(os.path.join(OUT, f"{clip['name']}_{i:02d}.png"), ground)
            n += 1
    print("RENDERED", n)
    sys.exit(0)

objs = set(scene.objects)
acts = set(bpy.data.actions)
bpy.ops.import_scene.fbx(filepath=job["clip"])
act = next(a for a in bpy.data.actions if a not in acts)
for o in set(scene.objects) - objs:
    bpy.data.objects.remove(o, do_unlink=True)
if arm.animation_data is None:
    arm.animation_data_create()
arm.animation_data.action = act
if hasattr(arm.animation_data, "action_slot") and act.slots:
    arm.animation_data.action_slot = act.slots[0]
print("CLIP", act.name, tuple(act.frame_range))

ground = None
for i, f in enumerate(job["frames"]):
    scene.frame_set(int(f))
    transfer_pose()
    hips = varm.matrix_world @ varm.pose.bones["J_Bip_C_Hips"].head
    if ground is None:   # 첫 프레임 기준 바닥 = 두 발끝 중 낮은 쪽
        ground = min((varm.matrix_world @ varm.pose.bones[f"J_Bip_{s}_ToeBase"].head).z for s in "LR") - 0.03
    cam.location = Vector((hips.x, hips.y, ground + CZ)) - LOOK * 20
    bpy.context.view_layer.update()
    r.filepath = os.path.join(OUT, f"f{i:02d}.png")
    bpy.ops.render.render(write_still=True)
print("RENDERED", len(job["frames"]))
