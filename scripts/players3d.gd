extends SubViewport
## PC 판 선수: 살아 있는 3D 모델. 게임 코드(nds/source/view.c)가 "누가 어떤 동작의 몇 초째인가"를 넘기면
## 모델의 뼈를 그 시각으로 움직여 4x4 칸에 한 명씩 그린다. 위 화면은 그 칸을 선수 자리에 붙인다 (공·네트와 앞뒤 순서는 게임이 정한다).
## 재료: assets/player3d (nds/tools/mk3d_pc.py 가 만든다). NDS 판은 같은 모델·같은 동작에서 뽑은 그림을 쓴다.

const CELL := Vector2(4.0, 3.0)   # 한 칸(m)과 바닥점 높이: r3d.h 의 R3_CELL_* 와 같아야 한다
const UNDER := 0.5
const YAW := 15.0                 # 카메라가 앞쪽으로 돈 각도·내려다보는 각도 (NDS 그림을 뽑은 카메라와 같다)
const PITCH := 8.0
const BLEND := 0.10               # 동작이 바뀔 때 앞 자세에서 이어지는 시간(초)
const LINE := 0.0042              # 외곽선 굵기(m)

const SHADER := """
shader_type spatial;
render_mode unshaded, %s;
uniform sampler2D tex : filter_linear_mipmap, repeat_enable;
uniform vec3 skin = vec3(1.0);
uniform vec3 jersey = vec3(0.8, 0.2, 0.2);
uniform vec3 hair = vec3(0.3, 0.25, 0.34);
uniform int part = 0;      // 0 그대로, 1 피부, 2 머리, 3 상의, 4 눈 판 (살색과 눈이 한 그림에 있다)
uniform vec3 shade = vec3(0.8);
uniform sampler2D digits : filter_linear_mipmap;      // 등번호 숫자 0~9 (한 줄)
uniform int num = 0;       // 등번호. 음수면 그림이 좌우로 뒤집혀 붙으므로 숫자를 미리 뒤집어 둔다
uniform vec3 sun = vec3(0.0, 1.0, 0.0);
varying vec3 wn;
vec3 lin(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
// 상의 그림(wear.py): 왼쪽 반이 앞판, 오른쪽 반이 뒤판. 번호 칸 = 가운데 세로, 높이, 한 글자 폭
float number(vec2 uv) {
	bool rear = uv.x > 0.5;
	vec3 r = rear ? vec3(0.4083, 0.2979, 0.1768) : vec3(0.3487, 0.1766, 0.0702);
	int v = abs(num);
	int n = v > 9 ? 2 : 1;
	float x = (uv.x - (rear ? 0.75 : 0.25)) / r.z;
	if (num < 0) x = -x;
	x += float(n) * 0.5;
	float y = (uv.y - r.x) / r.y + 0.5;
	if (v == 0 || x < 0.0 || x >= float(n) || y < 0.0 || y > 1.0) return 0.0;
	int k = (n == 2 && x < 1.0) ? v / 10 : v %% 10;
	return textureLod(digits, vec2((float(k) + clamp(fract(x), 0.01, 0.99)) / 10.0, y), 0.0).r;
}
void vertex() { wn = (MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz; }
void fragment() {
	vec4 t = texture(tex, UV);
	if (t.a < 0.5) discard;
	vec3 c = t.rgb;
	if (part == 1) c *= skin;
	else if (part == 2) c *= hair;
	else if (part == 3) {                                  // 붉은 천만 팀색으로, 남색·흰 줄은 그대로
		float m = smoothstep(0.18, 0.36, c.r - max(c.g, c.b));
		c = mix(c, jersey * c.r / 0.816, m);
		c = mix(c, vec3(0.965, 0.96, 0.95), number(UV));
	}
	else if (part == 4) {                                  // 눈 둘레 살색·쌍꺼풀 선만 피부색으로, 흰자·홍채·눈썹은 그대로 (안 하면 짙은 피부에서 눈가만 하얗다)
		float m = smoothstep(0.04, 0.07, c.r - c.b) * (1.0 - smoothstep(0.06, 0.09, c.g - c.b)) * smoothstep(0.5, 0.6, c.r);
		c = mix(c, c * skin, m);
	}
	vec3 n = normalize(wn) * (FRONT_FACING ? 1.0 : -1.0);
	c *= mix(shade, vec3(1.0), smoothstep(0.10, 0.16, dot(n, sun)));   // 두 단 명암
	ALBEDO = clamp(c, 0.0, 1.0);
}
"""
const LINE_SHADER := """
shader_type spatial;
render_mode unshaded, cull_front;
uniform float width = 0.004;
void vertex() { VERTEX += NORMAL * width; }
void fragment() { ALBEDO = vec3(0.004, 0.003, 0.005); }
"""

class Body:
	var root: Node3D
	var sk: Skeleton3D
	var mats := []           # [재질, 부위]
	var look := ""           # 지금 입힌 색
	var clip := -1
	var blend := 1.0
	var from_rot := []
	var from_pos := Vector3.ZERO
	var rot := []
	var pos := Vector3.ZERO
	var seen := -1
	var style := 0           # 머리 모양 (선수 hair_style 0~4)

var bodies := {}
var scene: PackedScene
var scenes: Array[PackedScene] = []   # 머리 모양별 모델 (model_0.bin … 없으면 기본 model.bin)
const STRIDE := 14                    # 선수 한 명이 넘어오는 수 (r3d.h R3Actor)
var digits: ImageTexture
var clips: Array[Animation] = []
var looped: Array[bool] = []
var bone_names: Array[StringName] = []
var bone_ids := PackedInt32Array()
var hips := -1
var right: Vector3
var up: Vector3
var sun: Vector3
var line_mat: ShaderMaterial
var shaders := {}
var buf := PackedByteArray()
var tick := 0


func setup(px_per_m: float) -> bool:
	if not _load_motion("res://assets/player3d/motion.bin"):
		return false
	scene = _load_model("res://assets/player3d/model.bin")
	if scene == null:
		return false
	for i in 5:
		var p := "res://assets/player3d/model_%d.bin" % i
		var sc: PackedScene = _load_model(p) if FileAccess.file_exists(p) else null
		scenes.append(sc if sc else scene)
	size = Vector2i(int(CELL.x * 4 * px_per_m), int(CELL.y * 4 * px_per_m))
	own_world_3d = true
	transparent_bg = true
	msaa_3d = Viewport.MSAA_4X
	render_target_update_mode = SubViewport.UPDATE_ALWAYS
	positional_shadow_atlas_size = 0
	var y := deg_to_rad(YAW)
	var p := deg_to_rad(PITCH)
	var look := Vector3(cos(y) * cos(p), -sin(p), -sin(y) * cos(p))   # 블렌더 (x, y, z) → (x, z, -y)
	right = look.cross(Vector3.UP).normalized()
	up = right.cross(look).normalized()
	var ld := Vector3(0.6, -0.65, 0.5).normalized()                   # 빛이 가는 방향 (toon.py 와 같다)
	sun = -ld
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = CELL.y * 4
	cam.near = 1.0
	cam.far = 60.0
	add_child(cam)
	cam.look_at_from_position(-look * 30.0, Vector3.ZERO, Vector3.UP)
	cam.current = true
	for k in ["cull_back", "cull_disabled"]:
		var s := Shader.new()
		s.code = SHADER % k
		shaders[k] = s
	var ls := Shader.new()
	ls.code = LINE_SHADER
	line_mat = ShaderMaterial.new()
	line_mat.shader = ls
	line_mat.set_shader_parameter("width", LINE)
	var im := Image.new()
	if im.load_png_from_buffer(FileAccess.get_file_as_bytes("res://assets/player3d/digits.bin")) == OK:
		im.generate_mipmaps()
		digits = ImageTexture.create_from_image(im)
	buf.resize(16 * STRIDE * 4)
	return true


func _load_model(path: String) -> PackedScene:
	var doc := GLTFDocument.new()
	var st := GLTFState.new()
	var bytes := FileAccess.get_file_as_bytes(path)
	if bytes.is_empty() or doc.append_from_buffer(bytes, "", st) != OK:
		return null
	var n := doc.generate_scene(st)
	for c in n.find_children("*", "", true, false):
		c.owner = n
	var ps := PackedScene.new()
	ps.pack(n)
	n.free()
	return ps


func _load_motion(path: String) -> bool:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return false
	var nc := f.get_32()
	var nb := f.get_32()
	for i in nb:
		bone_names.append(StringName(f.get_buffer(32).get_string_from_ascii()))
	for c in nc:
		f.get_buffer(16)
		var loop := f.get_32() != 0
		var nk := f.get_32()
		var data := f.get_buffer(nk * (4 + nb * 4) * 4).to_float32_array()
		var an := Animation.new()
		an.length = 1.0 if loop else data[(nk - 1) * (4 + nb * 4)] + 10.0   # 시각은 10을 더해 담는다 (음수 시각이 있어서). 되풀이 동작은 0~1
		an.loop_mode = Animation.LOOP_LINEAR if loop else Animation.LOOP_NONE
		var tp := an.add_track(Animation.TYPE_POSITION_3D)
		for b in nb:
			an.add_track(Animation.TYPE_ROTATION_3D)
		for k in nk:
			var o := k * (4 + nb * 4)
			var t := data[o] if loop else data[o] + 10.0
			an.position_track_insert_key(tp, t, Vector3(data[o + 1], data[o + 2], data[o + 3]))
			for b in nb:
				var q := o + 4 + b * 4
				an.rotation_track_insert_key(b + 1, t, Quaternion(data[q], data[q + 1], data[q + 2], data[q + 3]).normalized())
		clips.append(an)
		looped.append(loop)
	return true


func _new_body(style: int) -> Body:
	var b := Body.new()
	b.style = style
	b.root = scenes[style].instantiate()
	add_child(b.root)
	b.sk = b.root.find_children("*", "Skeleton3D", true, false)[0]
	if bone_ids.is_empty():
		for n in bone_names:
			bone_ids.append(b.sk.find_bone(n))
		hips = b.sk.find_bone(&"J_Bip_C_Hips")
	b.rot.resize(bone_ids.size())
	b.from_rot.resize(bone_ids.size())
	for m: MeshInstance3D in b.root.find_children("*", "MeshInstance3D", true, false):
		m.extra_cull_margin = 4.0
		for i in m.mesh.get_surface_count():
			var src := m.mesh.surface_get_material(i) as BaseMaterial3D
			var nm := src.resource_name
			var sm := ShaderMaterial.new()
			sm.shader = shaders["cull_disabled" if src.cull_mode == BaseMaterial3D.CULL_DISABLED else "cull_back"]
			sm.set_shader_parameter("tex", src.albedo_texture)
			sm.set_shader_parameter("sun", sun)
			sm.set_shader_parameter("digits", digits)
			var part := 2 if nm.contains("HAIR") else 1 if nm.contains("SKIN") or nm.contains("FaceMouth") else 3 if nm.contains("CLOTH_01") else 4 if nm.contains("EyeWhite") else 0
			sm.set_shader_parameter("part", part)
			var flat := nm.contains("Face_00") or nm.contains("Eye") or nm.contains("FaceMouth")
			sm.set_shader_parameter("shade", Vector3.ONE if flat else Vector3(0.99, 0.89, 0.87) if part == 1 else Vector3.ONE if part == 3 else Vector3(0.8, 0.8, 0.8))
			if not (nm.contains("Eye") or nm.contains("FaceMouth") or nm.contains("HairBack")):
				sm.next_pass = line_mat
			m.set_surface_override_material(i, sm)
			b.mats.append([sm, part])
	return b


func _dress(b: Body, skin: int, jersey: Vector3, hair: Vector3, num: int) -> void:
	var key := "%d %s %s %d" % [skin, jersey, hair, num]
	if b.look == key:
		return
	b.look = key
	var sk: Vector3 = [Vector3.ONE, Vector3(224, 176, 138) / Vector3(251, 228, 217), Vector3(150, 100, 70) / Vector3(251, 228, 217)][skin]
	for m in b.mats:
		m[0].set_shader_parameter("skin", sk)
		m[0].set_shader_parameter("jersey", jersey / 255.0)
		m[0].set_shader_parameter("num", num)
		m[0].set_shader_parameter("hair", hair / Vector3(77, 63, 88))


## 이번 화면의 선수들을 움직인다. 게임이 넘긴 순서가 곧 칸 번호다
func update_actors(core, dt: float) -> void:
	tick += 1
	var n: int = core.read_actors(buf)
	var a := buf.to_float32_array()
	for i in n:
		var o := i * STRIDE
		var id := int(a[o])
		var style := clampi(int(a[o + 10]), 0, 4)
		var b: Body = bodies.get(id)
		if b != null and b.style != style:   # 교체로 같은 자리에 머리가 다른 선수가 들어왔다
			b.root.queue_free()
			b = null
		if b == null:
			b = _new_body(style)
			bodies[id] = b
		_dress(b, clampi(int(a[o + 3]), 0, 2), Vector3(a[o + 4], a[o + 5], a[o + 6]), Vector3(a[o + 7], a[o + 8], a[o + 9]), int(a[o + 12]))
		var c := int(a[o + 1])
		var an := clips[c]
		var t := a[o + 2] if looped[c] else a[o + 2] + 10.0
		if b.clip != c:
			b.blend = 1.0 if b.clip < 0 or b.seen < tick - 3 else 0.0
			b.from_rot = b.rot.duplicate()
			b.from_pos = b.pos
			b.clip = c
		b.seen = tick
		b.blend = minf(1.0, b.blend + dt / BLEND)
		var w := smoothstep(0.0, 1.0, b.blend)
		b.pos = an.position_track_interpolate(0, t)
		if w < 1.0:
			b.pos = b.from_pos.lerp(b.pos, w)
		for k in bone_ids.size():
			var q := an.rotation_track_interpolate(k + 1, t)
			if w < 1.0:
				q = (b.from_rot[k] as Quaternion).slerp(q, w)
			b.rot[k] = q
			b.sk.set_bone_pose_rotation(bone_ids[k], q)
		b.sk.set_bone_pose_position(hips, b.pos)
		var cx := (i % 4 - 1.5) * CELL.x
		var cy := (1.5 - i / 4) * CELL.y - CELL.y * 0.5 + UNDER
		b.root.basis = Basis(right, a[o + 13]) * Basis(Vector3.UP, a[o + 11])   # 움직이는 쪽으로 돌아서고, 하이라이트 카메라가 높거나 낮으면 그만큼 기울여 보인다
		b.root.position = right * cx + up * cy
		b.root.visible = true
	for id in bodies:
		if bodies[id].seen != tick:
			bodies[id].root.visible = false
