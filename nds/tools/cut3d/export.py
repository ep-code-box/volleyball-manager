"""컷신의 뼈 움직임과 카메라를 적는다 (그림은 그리지 않는다). blender -b -P export.py -- job.json"""
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__)); BL = os.path.join(os.path.dirname(HERE), "blender"); src = open(BL + "/toon.py").read()
a = src.index("def shoot(path, ground):"); b = src.index("def toe_ground():")
HOOK = """
from mathutils import Quaternion
KEY0 = job['key0']; PLAN = {}; OUTF = []; MW0 = varm.matrix_world.copy(); REST = {b.name: b.matrix_local.inverted() for b in varm.data.bones}
def lerp(a, b, u): return a + (b - a) * u
def ease(u): u = max(0, min(1, u)); return u * u * (3 - 2 * u)
exec(open(HERE + '/cams.py').read(), globals())
for n, shot, t in job['plan']: PLAN.setdefault(int(round((t - KEY0) * 120)), []).append((n, shot, t))
def shoot(path, ground):
    fi = int(os.path.basename(path)[1:-4])
    if not PLAN.get(fi): return
    bpy.context.view_layer.update(); PB = varm.pose.bones; mw = varm.matrix_world; hips = mw @ PB['J_Bip_C_Hips'].head; bone = lambda n: mw @ PB['J_Bip_' + n].head
    for n, shot, t in PLAN[fi]:
        ball = ball_at(job['kind'], t, job['hit'], bone); u, cp, lk, fl, roll = CAMS[shot](t, hips, bone); q = (lk - cp).to_track_quat('-Z', 'Y') @ Quaternion((0, 0, 1), math.radians(roll)); C = Matrix.Translation(cp) @ q.to_matrix().to_4x4(); V = C.inverted()
        S = {b.name: mw @ PB[b.name].matrix @ REST[b.name] @ MW0.inverted() for b in varm.data.bones}
        OUTF.append(dict(n=n, shot=shot, t=t, lens=fl, cam=[list(r) for r in C], view=[list(r) for r in V], ball=list(V @ ball), skin={k_: [list(r) for r in m][:3] for k_, m in S.items()},
            local={b.name: list((S[b.parent.name].to_quaternion().inverted() if b.parent else Quaternion()) @ S[b.name].to_quaternion()) for b in varm.data.bones}, hips=list(hips)))
    json.dump(OUTF, open(job['frames'], 'w'))
shoot.px = (0, 0); shoot.marks = {}
"""
src = src[:a] + HOOK + src[b:]
src = src.replace("sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))", "sys.path.insert(0, BL)")
exec(compile(src, BL + "/toon.py", "exec"), globals())
