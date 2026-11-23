"""Mixamo 캐릭터 + 동작 → 스프라이트용 원본 렌더 (Blender 헤드리스)

blender -b -P tools/blender/render.py -- job.json

job.json
  char   : 캐릭터 FBX (With Skin)
  out    : 출력 폴더 (프레임마다 NAME_id.png, NAME_sh.png, meta.json)
  pxm    : 1미터 = 몇 픽셀 (1배 기준)
  canvas : [w, h] 1배 기준 캔버스, ground_y: 캔버스에서 바닥 줄
  ss     : 슈퍼샘플 배수
  yaw    : 3/4 각도(도)
  frames : [{name, clip, f (프레임 번호), pose: {뼈: [x, y, z] 도, 지역 축 추가 회전}}]

재질은 부위별 단색(ID)으로 칠해 두 번 렌더한다:
  _id : 평면 조명, 부위 색 그대로 → 팔레트 번호로 바뀐다
  _sh : 스튜디오 조명, 흰색 한 가지 → 밝기로 밝은 면/그늘을 가른다
"""
import bpy, sys, json, math, os
from mathutils import Vector, Euler
from bpy_extras.object_utils import world_to_camera_view

argv = sys.argv[sys.argv.index("--") + 1:]
job = json.load(open(argv[0]))
OUT = job["out"]
os.makedirs(OUT, exist_ok=True)
PXM = job.get("pxm", 26.0)
CW, CH = job.get("canvas", [96, 96])
GY = job.get("ground_y", 80)
SS = job.get("ss", 4)
DEBUG = job.get("debug", False)
YAW = math.radians(job.get("yaw", 28))

# 부위 번호 (post.py 와 같게)
SKIN, HAIR, JERSEY, TRIM, SHORTS, KNEE, SHOE, EYE, BROW, SOCK, WHITE = range(11)
ID_RGB = [(1, 0, 0), (0, 1, 0), (0, 0, 1), (1, 1, 0), (1, 0, 1), (0, 1, 1),
          (0.5, 0, 0), (0, 0.5, 0), (0, 0, 0.5), (0.5, 0.5, 0), (0.5, 0, 0.5)]

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
bpy.ops.import_scene.fbx(filepath=job["char"])
arm = next(o for o in scene.objects if o.type == "ARMATURE")
meshes = [o for o in scene.objects if o.type == "MESH"]
P = "mixamorig1:" if "mixamorig1:Hips" in arm.data.bones else "mixamorig:"


def mat(i):
    name = f"ID{i}"
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = (*ID_RGB[i], 1)
    return m


MATS = [mat(i) for i in range(len(ID_RGB))]


# 관절의 "다음 관절" (뼈 꼬리 대신 쓴다: VRoid 는 꼬리 위치가 관절과 맞지 않는다)
VCHILD = {"C_Hips": "C_Spine", "C_Spine": "C_Chest", "C_Chest": "C_UpperChest", "C_UpperChest": "C_Neck", "C_Neck": "C_Head"}
MCHILD = {"Hips": "Spine", "Spine": "Spine1", "Spine1": "Spine2", "Spine2": "Neck", "Neck": "Head"}
for _s, _m in (("L", "Left"), ("R", "Right")):
    VCHILD.update({f"{_s}_Shoulder": f"{_s}_UpperArm", f"{_s}_UpperArm": f"{_s}_LowerArm", f"{_s}_LowerArm": f"{_s}_Hand",
                   f"{_s}_Hand": f"{_s}_Middle1", f"{_s}_UpperLeg": f"{_s}_LowerLeg", f"{_s}_LowerLeg": f"{_s}_Foot",
                   f"{_s}_Foot": f"{_s}_ToeBase"})
    MCHILD.update({f"{_m}Shoulder": f"{_m}Arm", f"{_m}Arm": f"{_m}ForeArm", f"{_m}ForeArm": f"{_m}Hand",
                   f"{_m}Hand": f"{_m}HandMiddle1", f"{_m}UpLeg": f"{_m}Leg", f"{_m}Leg": f"{_m}Foot",
                   f"{_m}Foot": f"{_m}ToeBase"})


def bone_t(bname, wpos, a=None):
    """뼈 위에서의 위치 0(관절)~1(다음 관절), 쉬는 자세 기준"""
    a = a or arm
    b = a.data.bones[bname]
    h = a.matrix_world @ b.head_local
    t = a.matrix_world @ b.tail_local
    if bname.startswith("J_Bip_") and bname[6:] in VCHILD and ("J_Bip_" + VCHILD[bname[6:]]) in a.data.bones:
        t = a.matrix_world @ a.data.bones["J_Bip_" + VCHILD[bname[6:]]].head_local
    ax = t - h
    return (wpos - h).dot(ax) / max(ax.length_squared, 1e-9)


# VRoid 뼈 이름 → Mixamo 이름 (부위 판정·포즈 옮기기 공용)
VMAP = {"C_Hips": "Hips", "C_Spine": "Spine", "C_Chest": "Spine1", "C_UpperChest": "Spine2", "C_Neck": "Neck",
        "C_Head": "Head"}
for _s, _m in (("L", "Left"), ("R", "Right")):
    VMAP.update({f"{_s}_Shoulder": f"{_m}Shoulder", f"{_s}_UpperArm": f"{_m}Arm", f"{_s}_LowerArm": f"{_m}ForeArm",
                 f"{_s}_Hand": f"{_m}Hand", f"{_s}_UpperLeg": f"{_m}UpLeg", f"{_s}_LowerLeg": f"{_m}Leg",
                 f"{_s}_Foot": f"{_m}Foot", f"{_s}_ToeBase": f"{_m}ToeBase"})


def region_core(n, w, best, a, hips_z):
    """뼈 이름(Mixamo 기준) n + 위치 → 부위"""
    if n in ("Head", "HeadTop_End", "Neck"):
        return SKIN
    if n in ("Spine", "Spine1", "Spine2") or n.endswith("Shoulder"):
        return JERSEY
    if n == "Hips":
        return JERSEY if w.z > hips_z + 0.04 else SHORTS
    if n.endswith("UpLeg"):
        t = bone_t(best, w, a)
        return SHORTS if t < 0.32 else (KNEE if t > 0.9 else SKIN)
    if n.endswith("Leg"):
        t = bone_t(best, w, a)
        return KNEE if t < 0.12 else (SOCK if t > 0.86 else SKIN)
    if n.endswith("Foot") or "Toe" in n:
        return SHOE
    if n.endswith("Arm") and "Fore" not in n:
        return JERSEY if bone_t(best, w, a) < 0.33 else SKIN
    return SKIN                                   # 아래팔·손·손가락


def best_bone(o, v):
    best, bw = None, 0
    for g in v.groups:
        if g.weight > bw:
            bw, best = g.weight, o.vertex_groups[g.group].name
    return best


def region_of(o, v):
    """몸통 메쉬 꼭짓점 → 부위 (가장 큰 가중치의 뼈 + 뼈 위 위치)"""
    best = best_bone(o, v)
    if best is None:
        return JERSEY
    n = best[len(P):] if best.startswith(P) else best
    hz = (arm.matrix_world @ arm.data.bones[P + "Hips"].head_local).z
    return region_core(n, o.matrix_world @ v.co, best, arm, hz)


for o in meshes:
    o.data.materials.clear()
    for m in MATS:
        o.data.materials.append(m)
    nm = o.name.lower()
    if "hair" in nm:
        fixed = HAIR
    elif "eyelash" in nm:
        fixed = BROW
    elif "eye" in nm:
        fixed = EYE
    elif "face" in nm:
        fixed = SKIN
    else:
        fixed = None
    vreg = None if fixed is not None else [region_of(o, v) for v in o.data.vertices]
    for poly in o.data.polygons:
        if fixed is not None:
            poly.material_index = fixed
        else:
            cnt = {}
            for vi in poly.vertices:
                cnt[vreg[vi]] = cnt.get(vreg[vi], 0) + 1
            poly.material_index = max(cnt, key=cnt.get)

# ── VRoid(VRM) 모델: 렌더는 이 모델로, 포즈는 Jennifer(Mixamo) 뼈 방향을 옮겨 받는다
varm = None
if job.get("vrm"):
    before = set(scene.objects)
    bpy.ops.import_scene.gltf(filepath=job["vrm"], bone_heuristic="TEMPERANCE")   # 뼈가 자식 쪽을 향하게
    new_objs = set(scene.objects) - before
    varm = next(o for o in new_objs if o.type == "ARMATURE")
    for o in meshes:
        o.hide_render = True            # Jennifer 는 보이지 않는 포즈 조종용
    VMAT = {"EyeIris": EYE, "EyeWhite": WHITE, "EyeHighlight": WHITE, "FaceEyeline": BROW, "FaceEyelash": BROW,
            "FaceBrow": BROW, "FaceMouth": SKIN, "Face_00_SKIN": SKIN, "HAIR": HAIR, "Accessory": TRIM, "Shoes": SHOE}
    vhz = (varm.matrix_world @ varm.data.bones["J_Bip_C_Hips"].head_local).z
    for o in [o for o in new_objs if o.type == "MESH"]:
        if not o.vertex_groups or "EyeExtra" in str([m.name for m in o.data.materials if m]):
            pass
        if not o.vertex_groups:
            o.hide_render = True        # 충돌용 구 등
            continue
        names = [m.name if m else "" for m in o.data.materials]
        fixed = {}
        for i, nm in enumerate(names):
            for key, r in VMAT.items():
                if key in nm:
                    fixed[i] = r
            if "EyeExtra" in nm or ("CLOTH" in nm and "Shoes" not in nm):
                fixed[i] = -1        # 교복·넥타이는 지우고 맨몸을 유니폼 색으로 칠한다
        vreg = {}
        orig = [poly.material_index for poly in o.data.polygons]   # 재질을 비우면 번호가 0으로 돌아가므로 먼저 적어 둔다
        for poly in o.data.polygons:
            mi = poly.material_index
            if mi in fixed:
                continue
            for vi in poly.vertices:
                if vi not in vreg:
                    v = o.data.vertices[vi]
                    best = best_bone(o, v)
                    if best is None or not best.startswith("J_Bip_"):
                        vreg[vi] = JERSEY
                    else:
                        n = VMAP.get(best[6:], "Hand" if "_L_" in best or "_R_" in best else "Spine")
                        vreg[vi] = region_core(n, o.matrix_world @ v.co, best, varm, vhz)
        hide_idx = len(MATS)
        o.data.materials.clear()
        for m in MATS:
            o.data.materials.append(m)
        hide_mat = bpy.data.materials.get("HIDE") or bpy.data.materials.new("HIDE")
        o.data.materials.append(hide_mat)
        polys_hide = []
        for poly in o.data.polygons:
            mi = orig[poly.index]
            if mi in fixed:
                poly.material_index = fixed[mi] if fixed[mi] >= 0 else hide_idx
            else:
                cnt = {}
                for vi in poly.vertices:
                    cnt[vreg[vi]] = cnt.get(vreg[vi], 0) + 1
                poly.material_index = max(cnt, key=cnt.get)
        # 숨길 면(EyeExtra)은 지운다
        import bmesh
        bm = bmesh.new(); bm.from_mesh(o.data)
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index == hide_idx], context="FACES")
        bm.to_mesh(o.data); bm.free()
    # 앞 방향 맞추기: VRoid 왼팔이 Jennifer 왼팔과 같은 쪽(+X)에 있게
    bpy.context.view_layer.update()
    vl = (varm.matrix_world @ varm.data.bones["J_Bip_L_UpperArm"].head_local).x
    jl = (arm.matrix_world @ arm.data.bones[P + "LeftArm"].head_local).x
    if (vl > 0) != (jl > 0):
        varm.rotation_mode = "XYZ"
        varm.rotation_euler.z += math.pi
        bpy.context.view_layer.update()
    if varm.animation_data:
        varm.animation_data.action = None

# 카메라: 직교, 캐릭터 왼쪽(화면 오른쪽을 본다)에서 YAW 만큼 앞쪽으로 돈다
cam_data = bpy.data.cameras.new("cam")
cam_data.type = "ORTHO"
cam_data.ortho_scale = max(CW, CH) / PXM
cam = bpy.data.objects.new("cam", cam_data)
scene.collection.objects.link(cam)
scene.camera = cam
scene.render.resolution_x = CW * SS
scene.render.resolution_y = CH * SS
scene.render.resolution_percentage = 100
scene.render.film_transparent = True
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
scene.render.engine = "BLENDER_WORKBENCH"
scene.display.render_aa = "OFF"
scene.view_settings.view_transform = "Standard"
sh = scene.display.shading
sh.show_cavity = False
sh.show_object_outline = False
sh.show_shadows = False
sh.show_specular_highlight = False
FWD = Vector((math.cos(YAW), math.sin(YAW), 0))      # 카메라가 보는 방향
cam.rotation_mode = "QUATERNION"
cam.rotation_quaternion = FWD.to_track_quat("-Z", "Y")
# 캔버스 중심이 바닥에서 얼마나 위인가 (1배 픽셀 → 미터)
CENTER_UP = (GY - CH / 2) / PXM


def place_camera(target):
    c = Vector((target.x, target.y, 0)) + Vector((0, 0, CENTER_UP))
    cam.location = c - FWD * 20


def proj(w):
    p = world_to_camera_view(scene, cam, w)
    return [p.x * CW, (1 - p.y) * CH, p.z]


clips = {}


def load_clip(path):
    if path in clips:
        return clips[path]
    before = set(bpy.data.actions)
    objs = set(scene.objects)
    bpy.ops.import_scene.fbx(filepath=path)
    act = next(a for a in bpy.data.actions if a not in before)
    for o in set(scene.objects) - objs:
        bpy.data.objects.remove(o, do_unlink=True)
    act.use_fake_user = True
    clips[path] = act
    return act


from mathutils import Matrix

AIM_BONES = {"arm": "Arm", "fore": "ForeArm", "thigh": "UpLeg", "shin": "Leg"}
AIM_ORDER = ["arm", "fore", "thigh", "shin"]
FWD_W = Vector((0, -1, 0))                # 캐릭터 앞 (화면 오른쪽)
UP_W = Vector((0, 0, 1))
OUT_W = {"Left": Vector((1, 0, 0)), "Right": Vector((-1, 0, 0))}


def aim_dir(spec, side):
    """각도(도): 0 아래, 90 앞, 180 위, 음수/270 뒤. [각도, 옆] 이면 옆(바깥 +, 안쪽 -) 성분 추가"""
    a, lat = (spec, 0.0) if not isinstance(spec, list) else (spec[0], spec[1])
    r = math.radians(a)
    d = FWD_W * math.sin(r) - UP_W * math.cos(r) + OUT_W[side] * lat
    return d.normalized()


def aim_bone(bname, d, a=None):
    a = a or arm
    pb = a.pose.bones[bname]
    mw = a.matrix_world @ pb.matrix
    cur = mw.to_3x3().col[1].normalized()
    rot = cur.rotation_difference(d).to_matrix()
    m3 = rot @ mw.to_3x3()
    m4 = m3.to_4x4()
    m4.translation = mw.translation
    pb.matrix = a.matrix_world.inverted() @ m4
    bpy.context.view_layer.update()


def apply_aims(aims):
    sh = {s: proj(arm.matrix_world @ PB[P + s + "Shoulder"].head)[2] for s in ("Left", "Right")}
    near = min(sh, key=sh.get)
    far = "Left" if near == "Right" else "Right"
    if "trunk" in aims:   # 상체(척추) 기울기: 0 아래, 180 위, 150 = 30도 앞으로 숙임
        aim_bone(P + "Spine", aim_dir(aims["trunk"], "Left"))
    if "head" in aims:    # 고개(목·머리) 방향: 180 똑바로, 200~215 공을 올려다봄, 160 아래를 봄
        aim_bone(P + "Neck", aim_dir(aims["head"], "Left"))
        aim_bone(P + "Head", aim_dir(aims["head"], "Left"))
    for part in AIM_ORDER:
        for which, side in (("near", near), ("far", far)):
            k = f"{which}_{part}"
            if k in aims:
                aim_bone(P + side + AIM_BONES[part], aim_dir(aims[k], side))


def leg_ik(legs):
    """두 발을 바닥에: hip_h = 엉덩이 관절 높이(m), near/far = 발의 앞뒤 위치(m, 앞 +), out = 옆 벌림"""
    sh = {s: proj(arm.matrix_world @ PB[P + s + "Shoulder"].head)[2] for s in ("Left", "Right")}
    near = min(sh, key=sh.get)
    far = "Left" if near == "Right" else "Right"
    for which, side in (("near", near), ("far", far)):
        if which not in legs:
            continue
        up, lo = PB[P + side + "UpLeg"], PB[P + side + "Leg"]
        hj = arm.matrix_world @ up.head
        l1 = ((arm.matrix_world @ up.tail) - hj).length
        l2 = ((arm.matrix_world @ lo.tail) - (arm.matrix_world @ lo.head)).length
        gz = hj.z - legs["hip_h"]
        t = Vector((hj.x, hj.y, gz + 0.08)) + FWD_W * legs[which] + OUT_W[side] * legs.get("out", 0.0)
        d = t - hj
        dist = min(d.length, l1 + l2 - 1e-4)
        a = (l1 * l1 + dist * dist - l2 * l2) / (2 * dist)
        h = math.sqrt(max(l1 * l1 - a * a, 0))
        dn = d.normalized()
        bend = (FWD_W - dn * FWD_W.dot(dn)).normalized()      # 무릎은 앞으로 굽힌다
        knee = hj + dn * a + bend * h
        aim_bone(P + side + "UpLeg", (knee - hj).normalized())
        kn = arm.matrix_world @ lo.head
        aim_bone(P + side + "Leg", (t - kn).normalized())


VORDER = ["C_Hips", "C_Spine", "C_Chest", "C_UpperChest", "C_Neck", "C_Head"] + \
    [f"{s}_{b}" for s in ("L", "R") for b in ("Shoulder", "UpperArm", "LowerArm", "Hand", "UpperLeg", "LowerLeg", "Foot", "ToeBase")]


def transfer_pose():
    """Jennifer 뼈의 월드 방향을 VRoid 뼈에 그대로 (부모부터 차례로). 비틀림은 무시"""
    for pb in varm.pose.bones:
        pb.matrix_basis.identity()
    bpy.context.view_layer.update()
    VPB = varm.pose.bones
    for vb in VORDER:
        jn = P + VMAP[vb]
        vn = "J_Bip_" + vb
        if jn not in PB or vn not in VPB:
            continue
        jp = PB[jn]
        mc = MCHILD.get(VMAP[vb])
        jt = (arm.matrix_world @ PB[P + mc].head) if mc and (P + mc) in PB else (arm.matrix_world @ jp.tail)
        d = jt - (arm.matrix_world @ jp.head)            # Jennifer: 관절 → 다음 관절
        if d.length < 1e-6:
            continue
        vc = VCHILD.get(vb)
        if vc and ("J_Bip_" + vc) in VPB:                 # VRoid: 관절 → 다음 관절 방향을 맞춘다
            pb = VPB[vn]
            mw = varm.matrix_world @ pb.matrix
            cur = (varm.matrix_world @ VPB["J_Bip_" + vc].head) - mw.translation
            rot = cur.normalized().rotation_difference(d.normalized()).to_matrix()
            m4 = (rot @ mw.to_3x3()).to_4x4()
            m4.translation = mw.translation
            pb.matrix = varm.matrix_world.inverted() @ m4
            bpy.context.view_layer.update()
        else:
            aim_bone(vn, d.normalized(), varm)
    # 엉덩이 위치를 맞춘다 (카메라·바닥 기준이 같도록)
    jh = arm.matrix_world @ PB[P + "Hips"].head
    vh = varm.matrix_world @ varm.pose.bones["J_Bip_C_Hips"].head
    varm.location += jh - vh
    bpy.context.view_layer.update()


# 체형 (VRoid 뼈 굵기 조절): 성인 운동선수 글래머 체형. 뼈 길이 방향(Y)은 그대로, 굵기(X·Z)만
BODY = job.get("body", {
    "C_Hips": (1.28, 1.0, 1.2),        # 골반
    "C_Spine": (0.86, 1.0, 0.92),        # 허리
    "C_Chest": (1.0, 1.0, 1.02),
    "C_UpperChest": (1.06, 1.0, 1.06),
    "L_UpperLeg": (1.38, 1.0, 1.38), "R_UpperLeg": (1.38, 1.0, 1.38),   # 허벅지
    "L_LowerLeg": (1.22, 1.0, 1.22), "R_LowerLeg": (1.22, 1.0, 1.22),   # 종아리
    "L_UpperArm": (1.2, 1.0, 1.2), "R_UpperArm": (1.2, 1.0, 1.2),
    "L_LowerArm": (1.12, 1.0, 1.12), "R_LowerArm": (1.12, 1.0, 1.12),
    "Sec_L_Bust1": (1.55, 1.55, 1.55), "Sec_R_Bust1": (1.55, 1.55, 1.55),     # 가슴
})
if varm:
    for b in varm.data.bones:
        b.inherit_scale = "NONE"        # 굵기는 자식 뼈로 번지지 않게


def apply_body():
    for k, sc in BODY.items():
        name = ("J_" + k) if k.startswith("Sec_") else ("J_Bip_" + k)
        pb = varm.pose.bones.get(name)
        if pb:
            pb.scale = sc
    bpy.context.view_layer.update()


if arm.animation_data is None:
    arm.animation_data_create()
meta = {}
PB = arm.pose.bones
for fr in job["frames"]:
    name = fr["name"]
    act = load_clip(fr["clip"]) if fr.get("clip") else None
    ad = arm.animation_data
    ad.action = act
    if act is not None and hasattr(ad, "action_slot") and act.slots:
        ad.action_slot = act.slots[0]
    scene.frame_set(int(fr.get("f", 1)))
    # 동작 값을 굳힌 뒤 동작을 떼고, 내 포즈 수정을 얹는다 (렌더 때 동작이 다시 덮어쓰지 않게)
    saved = {pb.name: (pb.location.copy(), pb.rotation_quaternion.copy()) for pb in PB}
    ad.action = None
    for pb in PB:
        pb.rotation_mode = "QUATERNION"
        pb.location, pb.rotation_quaternion = saved[pb.name]
    for bn, e in fr.get("pose", {}).items():
        pb = PB[P + bn]
        q = Euler([math.radians(a) for a in e], "XYZ").to_quaternion()
        pb.rotation_quaternion = pb.rotation_quaternion @ q
    bpy.context.view_layer.update()
    if fr.get("aim"):
        apply_aims(fr["aim"])
    if fr.get("legs"):
        leg_ik(fr["legs"])
    if varm:
        transfer_pose()
        apply_body()
    hips = arm.matrix_world @ PB[P + "Hips"].head
    place_camera(hips)
    bpy.context.view_layer.update()

    if varm:   # 메타(머리·손·발)는 렌더되는 VRoid 뼈에서
        INV = {v: k for k, v in VMAP.items()}
        VPB = varm.pose.bones
        def W(b, tail=False):
            if b == "HeadTop_End":
                return varm.matrix_world @ VPB["J_Bip_C_Head"].tail
            vb = VPB["J_Bip_" + INV[b]]
            return varm.matrix_world @ (vb.tail if tail else vb.head)
    else:
        W = lambda b, tail=False: arm.matrix_world @ (PB[P + b].tail if tail else PB[P + b].head)
    head_c = (W("Head") + W("HeadTop_End")) * 0.5
    hands = {s: W(s + "Hand") for s in ("Left", "Right")}
    near = min(hands, key=lambda s: proj(hands[s])[2])
    m = {
        "hips": proj(hips), "head": proj(head_c), "headtop": proj(W("HeadTop_End")),
        "neck": proj(W("Neck")), "near_hand": proj(hands[near]),
        "hand": proj(hands[near if fr.get("hand", "near") == "near" else ("Left" if near == "Right" else "Right")]),
        "far_hand": proj(hands["Left" if near == "Right" else "Right"]),
        "feet": [proj(W("LeftToeBase")), proj(W("RightToeBase"))],
    }
    meta[name] = m

    sh.light = "FLAT"
    sh.color_type = "MATERIAL"
    scene.render.filepath = os.path.join(OUT, name + "_id.png")
    bpy.ops.render.render(write_still=True)
    sh.light = "STUDIO"
    sh.color_type = "SINGLE"
    sh.single_color = (0.8, 0.8, 0.8)
    scene.render.filepath = os.path.join(OUT, name + "_sh.png")
    bpy.ops.render.render(write_still=True)

json.dump({"canvas": [CW, CH], "ground_y": GY, "ss": SS, "frames": meta},
          open(os.path.join(OUT, "meta.json"), "w"), indent=1)
print("RENDERED", len(meta))
