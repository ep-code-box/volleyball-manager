"""Mixamo 달리기(사람 동작 기록)를 우리 모델 뼈대 회전으로 옮겨 적는다.
Blender -b --factory-startup -P tools/blender/mocap.py  → nds/mixamo/run_cycle.json (원본처럼 저장소에 넣지 않는다)
몸 전체의 월드 회전 차이(기본 자세 → 그 순간)를 적으므로 팔다리 길이가 달라도 자세가 그대로 옮겨진다. p=0 은 가까운(오른) 발이 닿는 순간."""
import bpy, json
from pathlib import Path
D = Path(__file__).resolve().parents[2] / "mixamo"
START = 16.6                                                            # 오른발이 닿는 프레임
M = {"Hips": "C_Hips", "Spine": "C_Spine", "Spine1": "C_Chest", "Spine2": "C_UpperChest", "Neck": "C_Neck", "Head": "C_Head"}
for a, s in (("Left", "L"), ("Right", "R")):
    M |= {a + "Shoulder": s + "_Shoulder", a + "Arm": s + "_UpperArm", a + "ForeArm": s + "_LowerArm", a + "Hand": s + "_Hand",
          a + "UpLeg": s + "_UpperLeg", a + "Leg": s + "_LowerLeg", a + "Foot": s + "_Foot", a + "ToeBase": s + "_ToeBase"}
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(D / "run_forward.fbx"))
o = next(x for x in bpy.data.objects if x.type == "ARMATURE"); mw = o.matrix_world; f0, f1 = o.animation_data.action.frame_range; N = f1 - f0
bone = lambda n: next(b.name for b in o.data.bones if b.name.split(":")[-1] == n)
rest = {n: (mw @ o.data.bones[bone(n)].matrix_local).to_quaternion() for n in M}
head = {n: mw @ o.data.bones[bone(n)].head_local for n in list(M) + ["LeftToe_End"]}
dirs = {}
for a, s in (("Left", "L"), ("Right", "R")):
    for p, c in (("Arm", "ForeArm"), ("ForeArm", "Hand"), ("UpLeg", "Leg"), ("Leg", "Foot")): dirs[M[a + p]] = list((head[a + c] - head[a + p]).normalized())
sc = bpy.context.scene; K = 36; frames = []
hp = lambda f: (sc.frame_set(int(f), subframe=f - int(f)), mw @ o.pose.bones[bone("Hips")].head)[1].copy()
run = hp(f1) - hp(f0)
for i in range(K):
    f = START + N * i / K; w = f >= f1; f -= N * w
    h = hp(f); h -= run * ((f - f0) / N)
    frames.append({"hip": list(h), "rot": {M[n]: list(((mw @ o.pose.bones[bone(n)].matrix).to_quaternion() @ rest[n].inverted())) for n in M}})
leg = (head["LeftUpLeg"] - head["LeftLeg"]).length + (head["LeftLeg"] - head["LeftFoot"]).length
json.dump({"T": N / 30, "stride": -run.y, "leg": leg, "rest_hip": head["Hips"].z, "dirs": dirs, "frames": frames}, open(D / "run_cycle.json", "w"))
print("MOCAP", K, "보폭", -run.y, "다리", leg, "기본 자세 팔", dirs["L_UpperArm"], "다리", dirs["L_UpperLeg"])
