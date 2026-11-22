"""몇 프레임만 시험 렌더: python3 try.py out.png  (아래 CANDS 를 고쳐 쓴다)"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import frames as spec, build
from frames import F, SETHANDS, AIR, AIRLEG
STAND = ("joyful_jump", 1)
KNEE = dict(near_thigh=18, near_shin=-6, far_thigh=8, far_shin=-14)
KNEE2 = dict(near_thigh=34, near_shin=-12, far_thigh=22, far_shin=-24)
H = lambda a, b, w: dict(near_arm=[a, w], near_fore=[b, -0.25], far_arm=[a, w], far_fore=[b, -0.25])
PLAT = lambda a: dict(near_arm=[a, 0.1], near_fore=[a - 4, -0.3], far_arm=[a, 0.1], far_fore=[a - 4, -0.3])
LOW = dict(near_thigh=78, near_shin=-5, far_thigh=40, far_shin=-30)
UP = {"Neck": [-25, 0, 0], "Head": [-15, 0, 0]}
UP2 = {"Spine": [-6, 0, 0], "Neck": [-25, 0, 0], "Head": [-15, 0, 0]}
CANDS = [
    ("h70", F("gk_sidestep_r", 8, legs=dict(hip_h=0.70, near=0.30, far=-0.30, out=0.05), pose=UP2, **PLAT(55))),
    ("h62", F("gk_sidestep_r", 8, legs=dict(hip_h=0.62, near=0.32, far=-0.32, out=0.05), pose=UP2, **PLAT(55))),
    ("h55", F("gk_sidestep_r", 8, legs=dict(hip_h=0.55, near=0.34, far=-0.30, out=0.05), pose=UP2, **PLAT(55))),
    ("idle_h62", F("gk_idle", 1, legs=dict(hip_h=0.62, near=0.32, far=-0.32, out=0.05), pose=UP2, **PLAT(55))),
    ("h62_hit", F("gk_sidestep_r", 8, legs=dict(hip_h=0.66, near=0.34, far=-0.26, out=0.05), pose=UP2, **PLAT(72))),
    ("h50_dig", F("gk_sidestep_r", 8, legs=dict(hip_h=0.50, near=0.42, far=-0.30, out=0.08), pose=UP2, **PLAT(70))),
]
spec.FRAMES = CANDS
res = build.render_all(os.path.join(os.environ.get("TMPDIR", "/tmp"), "vb_try"))
names = [n for n, _ in CANDS]
spec.FRAMES = CANDS
build.spec.FRAMES = CANDS
build.preview(res, sys.argv[1], sc=4, cols=len(CANDS))
