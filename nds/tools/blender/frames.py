"""게임 프레임 62개 ← Mixamo 동작의 한 프레임 + 내 팔·다리 각도 덮어쓰기

각도(도): 0 아래, 90 앞, 180 위, 270(또는 -90) 뒤.  [각도, 옆] 이면 옆 성분(바깥 +, 안쪽 -)
near = 카메라에 가까운 쪽 팔·다리 (게임에서 공을 치는 손), far = 먼 쪽
pose = 뼈 지역 축 추가 회전 (Spine 앞으로 숙이기 등)
"""

def F(clip, f, **aim):
    pose = aim.pop("pose", None)
    hand = aim.pop("hand", None)
    trunk = aim.pop("trunk", None)
    legs = aim.pop("legs", None)
    d = {"clip": clip + ".fbx", "f": f}
    if hand:
        d["hand"] = hand
    if legs:
        d["legs"] = legs
    if trunk is not None:
        aim["trunk"] = trunk
    if aim:
        d["aim"] = aim
    if pose:
        d["pose"] = pose
    return d


# 자주 쓰는 팔 모양
PLATFORM = lambda a: dict(near_arm=[a, 0.1], near_fore=[a - 4, -0.3], far_arm=[a, 0.1], far_fore=[a - 4, -0.3])
SETHANDS = lambda a, b: dict(near_arm=[a, 0.25], near_fore=[b, -0.15], far_arm=[a, 0.25], far_fore=[b, -0.15])
BOTHUP = lambda a: dict(near_arm=[a, 0.15], near_fore=[a, 0.05], far_arm=[a, 0.15], far_fore=[a, 0.05])

STAND = ("joyful_jump", 1)
RCV = ("gk_sidestep_r", 8)                                   # 리시브 바탕
HEADUP = {"Spine": [-6, 0, 0], "Neck": [-25, 0, 0], "Head": [-15, 0, 0]}    # 등을 펴고 공을 본다
LOWLEG = lambda h, n, f, o=0.05: dict(hip_h=h, near=n, far=f, out=o)        # 두 발을 바닥에 (IK)
SETB = ("joyful_jump", 1)
SETLEG = dict(near_thigh=34, near_shin=-12, far_thigh=22, far_shin=-24)        # 토스: 무릎을 굽히고
LOOKUP = {"Spine1": [-5, 0, 0], "Neck": [-20, 0, 0], "Head": [-15, 0, 0]}      # 고개를 들어 공을 본다
SETH = lambda a, b, w: dict(near_arm=[a, w], near_fore=[b, -0.25], far_arm=[a, w], far_fore=[b, -0.25])   # 팔꿈치를 벌린 이마 위 손
AIR = ("standing_jump", 28)
AIRLEG = dict(near_thigh=32, near_shin=-40, far_thigh=12, far_shin=-62)   # 공중: 무릎을 뒤로 접는다

FRAMES = [
    ("IDLE0", F("joyful_jump", 1)),
    ("IDLE1", F("joyful_jump", 8)),
    ("READY0", F(*STAND, legs=LOWLEG(0.72, 0.30, -0.28, 0.12), trunk=150, head=182, near_arm=[55, 0.12], near_fore=75, far_arm=[55, 0.12], far_fore=75)),   # 사진: 넓은 발, 무릎 굽힘, 고개 들고 공을 봄
    ("READY1", F(*STAND, legs=LOWLEG(0.70, 0.31, -0.29, 0.12), trunk=148, head=184, near_arm=[58, 0.12], near_fore=78, far_arm=[58, 0.12], far_fore=78)),
    ("RUN0", F("run_forward", 1)),
    ("RUN1", F("run_forward", 7)),
    ("RUN2", F("run_forward", 10)),
    ("RUN3", F("run_forward", 16)),
    ("SIDE0", F("gk_sidestep_r", 1)),
    ("SIDE1", F("gk_sidestep_r", 9)),
    ("WALK0", F(*STAND, near_thigh=24, near_shin=14, far_thigh=-18, far_shin=-30, near_arm=-18, near_fore=-6, far_arm=16, far_fore=30)),
    ("WALK1", F(*STAND, near_thigh=2, near_shin=-4, far_thigh=26, far_shin=-36, near_arm=0, near_fore=8, far_arm=-2, far_fore=10)),
    ("PASS0", F(*STAND, legs=LOWLEG(0.60, 0.38, -0.32, 0.12), trunk=145, head=186, **PLATFORM(50))),   # 리시브: 팔을 펴서 수평 45도 아래
    ("PASS1", F(*STAND, legs=LOWLEG(0.66, 0.38, -0.28, 0.12), trunk=152, head=188, **PLATFORM(60))),
    ("PASSSIDE", F(*STAND, legs=LOWLEG(0.60, 0.45, -0.20, 0.2), trunk=145, head=186, **PLATFORM(55))),
    ("OVERPASS", F(*STAND, legs=LOWLEG(0.84, 0.14, -0.10, 0.08), trunk=178, head=210, **SETH(125, 172, 0.55))),
    ("DIG0", F(*STAND, legs=LOWLEG(0.50, 0.45, -0.30, 0.12), trunk=135, head=182, **PLATFORM(48))),
    ("DIG1", F(*STAND, legs=LOWLEG(0.50, 0.45, -0.30, 0.12), trunk=140, head=186, **PLATFORM(65))),
    ("DIVE0", F("gk_dive_r", 19, **PLATFORM(100))),
    ("DIVE1", F("gk_dive_r", 45)),
    ("DIVE2", F("gk_dive_r", 54)),
    ("ROLL0", F("gk_dive_r", 63)),
    ("ROLL1", F("gk_dive_r", 72)),
    ("PANCAKE", F("gk_dive_r", 45, near_arm=[92, 0.1], near_fore=[92, 0])),
    ("DIGKNEE", F("gk_dive_r", 80, **PLATFORM(82))),
    ("DIGLOW", F("gk_scoop", 22, **PLATFORM(90))),
    ("DIGSIDE0", F("gk_scoop", 29, near_arm=[102, 0.2], near_fore=[100, 0.1], far_arm=[60, 0.2], far_fore=[80, 0])),
    ("DIGSIDE1", F("gk_catch_low", 12, near_arm=[122, 0.2], near_fore=[125, 0.1], far_arm=[70, 0.2], far_fore=[90, 0])),
    ("DIGHIGH0", F("gk_catch_jump_high", 16, head=205)),
    ("DIGHIGH1", F("gk_catch_mid", 15, **BOTHUP(166), head=208)),
    ("SET0", F(*STAND, legs=LOWLEG(0.82, 0.14, -0.10, 0.08), trunk=178, head=212, **SETH(118, 172, 0.55))),   # 토스: 몸을 세우고 고개를 젖혀 공을 봄
    ("SET1", F(*STAND, legs=LOWLEG(0.88, 0.12, -0.08, 0.08), trunk=182, head=210, **SETH(155, 168, 0.4))),
    ("BACKSET", F(*STAND, legs=LOWLEG(0.84, 0.12, -0.10, 0.08), trunk=192, head=215, **SETH(172, 192, 0.4))),
    ("JUMPSET0", F(*AIR, **AIRLEG, pose=LOOKUP, **SETH(118, 172, 0.55), head=212)),
    ("JUMPSET1", F(*AIR, **AIRLEG, pose=LOOKUP, **SETH(150, 168, 0.4), head=210)),
    ("UNDERSET", F(*STAND, legs=LOWLEG(0.68, 0.30, -0.25, 0.1), trunk=160, head=196, **PLATFORM(78))),
    ("APPR0", F("run_forward", 12, trunk=150, head=182, near_arm=-60, near_fore=-60, far_arm=-70, far_fore=-70)),
    ("APPR1", F(*STAND, legs=LOWLEG(0.55, 0.22, -0.08, 0.06), trunk=130, head=178, near_arm=[-100, 0.15], near_fore=-100, far_arm=[-100, 0.15], far_fore=-100)),   # 발 디딤: 깊게 앉고 팔은 뒤로
    ("JUMPUP", F(*AIR, trunk=175, head=200, near_thigh=4, near_shin=-4, far_thigh=-4, far_shin=-10, near_arm=[140, 0.1], near_fore=145, far_arm=[140, 0.1], far_fore=145)),
    ("BACKSWING", F(*AIR, hand="far", trunk=192, head=205, near_thigh=10, near_shin=-85, far_thigh=-5, far_shin=-95, far_arm=[195, 0.35], far_fore=[290, 0.25], near_arm=[150, 0.05], near_fore=155)),   # 사진: 등 젖히고 정강이 뒤로 수평, 고개 들어 공
    ("HIT", F(*AIR, hand="far", trunk=172, head=200, near_thigh=25, near_shin=-30, far_thigh=10, far_shin=-45, far_arm=[170, 0.05], far_fore=170, near_arm=[20, 0.2], near_fore=0)),
    ("FOLLOW", F(*AIR, hand="far", trunk=155, head=185, near_thigh=35, near_shin=-5, far_thigh=20, far_shin=-20, far_arm=[40, -0.3], far_fore=[15, -0.25], near_arm=-10, near_fore=-10)),
    ("TIP", F(*AIR, **AIRLEG, hand="far", far_arm=170, far_fore=202, near_arm=140, near_fore=160, head=200)),
    ("ROLLSHOT", F(*AIR, **AIRLEG, hand="far", far_arm=150, far_fore=192, near_arm=120, near_fore=140, head=200)),
    ("PUSH", F(*AIR, **AIRLEG, hand="far", far_arm=128, far_fore=128, near_arm=112, near_fore=112, head=198)),
    ("LAND", F("standing_jump", 47, near_arm=30, near_fore=40, far_arm=30, far_fore=40)),
    ("BLOCKREADY", F(*STAND, legs=LOWLEG(0.82, 0.10, -0.06, 0.1), trunk=178, head=185, near_arm=[62, 0.25], near_fore=[165, 0], far_arm=[62, 0.25], far_fore=[165, 0])),
    ("BLOCK0", F(*AIR, trunk=180, head=190, near_thigh=0, near_shin=0, far_thigh=-3, far_shin=-5, near_arm=[152, 0.02], near_fore=150, far_arm=[152, 0.02], far_fore=150)),   # 블로킹: 몸 수직, 팔은 위로 펴서 앞으로
    ("BLOCK1", F(*AIR, trunk=172, head=188, near_thigh=8, near_shin=-15, far_thigh=0, far_shin=-20, near_arm=[150, 0.02], near_fore=148, far_arm=[150, 0.02], far_fore=148)),
    ("SOFTBLOCK", F(*AIR, **AIRLEG, **BOTHUP(188), head=195)),
    ("STOSS", F(*STAND, hand="far", far_arm=-22, far_fore=0, near_arm=168, near_fore=168, head=210)),
    ("SJUMPBACK", F(*AIR, **AIRLEG, hand="far", pose={"Spine": [-8, 0, 0], "Spine1": [-16, 0, 0]}, far_arm=[215, 0.35], far_fore=[300, 0.2], near_arm=[158, 0.1], near_fore=162, head=205)),
    ("SJUMPHIT", F(*AIR, **AIRLEG, hand="far", pose={"Spine1": [14, 0, 0]}, far_arm=[168, 0.1], far_fore=164, near_arm=[25, 0.2], near_fore=10, head=200)),
    ("FTOSS", F(*STAND, hand="far", far_arm=[205, 0.25], far_fore=310, near_arm=128, near_fore=148, head=210)),
    ("FHIT", F(*STAND, hand="far", far_arm=148, far_fore=148, near_arm=30, near_fore=50, head=200)),
    ("BOUNCE", F("gk_idle", 1, near_arm=42, near_fore=64)),
    ("CHEER0", F("joyful_jump", 21)),
    ("CHEER1", F("victory_boxing", 26)),
    ("CHEER2", F("cheering", 64)),
    ("SAD0", F("defeated", 56)),
    ("SAD1", F("defeated", 111)),
    ("HUDDLE", F("gk_idle", 39, near_arm=[88, 0.3], near_fore=[88, 0.4], far_arm=[-60, 0.3], far_fore=-40)),
    ("WALK2", F(*STAND, far_thigh=24, far_shin=14, near_thigh=-18, near_shin=-30, far_arm=-18, far_fore=-6, near_arm=16, near_fore=30)),
    ("WALK3", F(*STAND, far_thigh=2, far_shin=-4, near_thigh=26, near_shin=-36, far_arm=0, far_fore=8, near_arm=-2, near_fore=10)),
    ("RUN4", F("run_forward", 4)),
    ("RUN5", F("run_forward", 13)),
    ("SIDE2", F("gk_sidestep_r", 5)),
    ("SIDE3", F("gk_sidestep_r", 13)),
]
