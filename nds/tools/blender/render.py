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
SKIN, HAIR, JERSEY, TRIM, SHORTS, KNEE, SHOE, EYE, BROW, SOCK = range(10)
ID_RGB = [(1, 0, 0), (0, 1, 0), (0, 0, 1), (1, 1, 0), (1, 0, 1), (0, 1, 1),
          (0.5, 0, 0), (0, 0.5, 0), (0, 0, 0.5), (0.5, 0.5, 0)]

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


def bone_t(bname, wpos):
    """뼈 위에서의 위치 0(머리)~1(꼬리), 쉬는 자세 기준"""
    b = arm.data.bones[bname]
    h = arm.matrix_world @ b.head_local
    t = arm.matrix_world @ b.tail_local
    ax = t - h
    return (wpos - h).dot(ax) / max(ax.length_squared, 1e-9)


def region_of(o, v):
    """몸통 메쉬 꼭짓점 → 부위 (가장 큰 가중치의 뼈 + 뼈 위 위치)"""
    best, bw = None, 0
    for g in v.groups:
        if g.weight > bw:
            bw, best = g.weight, o.vertex_groups[g.group].name
    if best is None:
        return JERSEY
    n = best[len(P):] if best.startswith(P) else best
    w = o.matrix_world @ v.co
    if n in ("Head", "HeadTop_End", "Neck"):
        return SKIN
    if n in ("Spine", "Spine1", "Spine2") or n.endswith("Shoulder"):
        return JERSEY
    if n == "Hips":
        hz = (arm.matrix_world @ arm.data.bones[P + "Hips"].head_local).z
        return JERSEY if w.z > hz + 0.04 else SHORTS
    if n.endswith("UpLeg"):
        t = bone_t(best, w)
        return SHORTS if t < 0.32 else (KNEE if t > 0.9 else SKIN)
    if n.endswith("Leg"):
        t = bone_t(best, w)
        return KNEE if t < 0.12 else (SOCK if t > 0.86 else SKIN)
    if n.endswith("Foot") or "Toe" in n:
        return SHOE
    if n.endswith("Arm") and "Fore" not in n:
        return JERSEY if bone_t(best, w) < 0.33 else SKIN
    return SKIN                                   # 아래팔·손·손가락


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


def aim_bone(bname, d):
    pb = PB[bname]
    mw = arm.matrix_world @ pb.matrix
    cur = mw.to_3x3().col[1].normalized()
    rot = cur.rotation_difference(d).to_matrix()
    m3 = rot @ mw.to_3x3()
    m4 = m3.to_4x4()
    m4.translation = mw.translation
    pb.matrix = arm.matrix_world.inverted() @ m4
    bpy.context.view_layer.update()
    if DEBUG: print('AIM', bname, [round(x,2) for x in d], [round(x,2) for x in (arm.matrix_world @ pb.matrix).to_3x3().col[1].normalized()])


def apply_aims(aims):
    sh = {s: proj(arm.matrix_world @ PB[P + s + "Shoulder"].head)[2] for s in ("Left", "Right")}
    near = min(sh, key=sh.get)
    far = "Left" if near == "Right" else "Right"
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
    hips = arm.matrix_world @ PB[P + "Hips"].head
    place_camera(hips)
    bpy.context.view_layer.update()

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
