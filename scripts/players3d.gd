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
const HERO := 4.0                 # 하이라이트 주인공은 이만큼 크게 따로 그린다
const KITS := 8.0                 # 팀 옷 수 (nds/tools/mkkit_pc.py)

const SHADER := """
shader_type spatial;
render_mode unshaded, %s;
uniform sampler2D tex : filter_linear_mipmap, repeat_enable;
uniform vec3 skin = vec3(1.0);
uniform vec3 hair = vec3(0.3, 0.25, 0.34);
uniform int part = 0;      // 0 그대로, 1 피부, 2 머리, 3 상의, 4 눈 판 (살색과 눈이 한 그림에 있다), 5 몸(피부 + 반바지), 6 얼굴(피부 + 입)
uniform sampler2D kit_top : filter_linear_mipmap, repeat_disable;      // 팀 무늬 일곱 장을 세로로: 빨강 둘째 색, 초록 셋째 색, 파랑 옆판·반바지 자리
uniform sampler2D kit_bot : filter_linear_mipmap, repeat_disable;
uniform float kit = 0.0;
uniform vec3 wear[7];      // 바탕·둘째·셋째·옆판·반바지·띠1·띠2
uniform vec3 ink = vec3(0.965, 0.96, 0.95);
uniform sampler2D face_eye : filter_linear_mipmap, repeat_disable;      // 표정 여섯 (가로 셋, 세로 둘)
uniform sampler2D face_mouth : filter_linear, repeat_disable;
uniform sampler2D gear : filter_linear_mipmap, repeat_disable;      // 빨강 다리 높이, 초록 팔 거리 (m)
uniform vec3 band_r[11];      // 장비 띠: 어디부터, 어디까지, 0 다리 1 팔
uniform vec4 band_c[11];      // 색. w 가 1 이면 맨살
uniform int bands = 0;
uniform vec4 headband = vec4(0.0);      // 색, 반너비(m). 0 이면 없음
uniform int mood = 0;      // 표정: 0 집중 1 기합 2 이 악물기 3 놀람 4 웃음 5 아쉬움
uniform vec3 shade = vec3(0.8);
uniform sampler2D digits : filter_linear_mipmap;      // 등번호 숫자 0~9 (한 줄)
uniform int num = 0;       // 등번호. 음수면 그림이 좌우로 뒤집혀 붙으므로 숫자를 미리 뒤집어 둔다
uniform vec3 sun = vec3(0.0, 1.0, 0.0);
varying vec3 wn;
varying vec3 rp;      // 선 자세에서의 자리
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
vec4 cloth(sampler2D m, vec2 uv) { return textureGrad(m, vec2(uv.x, (kit + clamp(uv.y, 0.003, 0.997)) / KITS_N), dFdx(uv) / vec2(1.0, KITS_N), dFdy(uv) / vec2(1.0, KITS_N)); }
vec2 tile(vec2 uv) { return (vec2(float(mood %% 3), float(mood / 3)) + clamp(uv, 0.002, 0.998)) / vec2(3.0, 2.0); }
BEND_FN
void vertex() { rp = VERTEX; BEND wn = (MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz; }
void fragment() {
	vec4 t = texture(tex, UV);
	if (part == 4 && mood > 0) t = textureGrad(face_eye, tile(UV), dFdx(UV) / vec2(3.0, 2.0), dFdy(UV) / vec2(3.0, 2.0));
	if (t.a < 0.5) discard;
	vec3 c = t.rgb;
	if (part == 6 && mood > 0) {                           // 입 자리만 표정 그림으로 (얼굴 그림 2048 가운데 674,1421 에서 700x460)
		vec2 m = (UV * 2048.0 - vec2(674.0, 1421.0)) / vec2(700.0, 460.0);
		if (m.x > 0.0 && m.x < 1.0 && m.y > 0.0 && m.y < 1.0) c = textureLod(face_mouth, tile(m), 0.0).rgb;
	}
	if (part == 5) {
		vec4 k = cloth(kit_bot, UV);
		c = mix(c * skin, mix(mix(wear[4], wear[5], k.r), wear[6], k.g), k.b);
		vec4 g = texture(gear, UV);
		for (int i = 0; i < bands; i++) {
			float x = band_r[i].z < 0.5 ? g.r : g.g;
			float e = max(fwidth(x) * 0.7, 0.0015);
			if (x > 0.02) c = mix(c, mix(band_c[i].rgb, vec3(251.0, 228.0, 217.0) / 255.0 * skin, band_c[i].w), smoothstep(band_r[i].x - e, band_r[i].x + e, x) * (1.0 - smoothstep(band_r[i].y - e, band_r[i].y + e, x)));
		}
	}
	else if (part == 1 || part == 6) c *= skin;
	else if (part == 2) c *= hair;
	else if (part == 3) {                                  // 붉은 천은 팀 무늬로, 남색 옆판은 옆판 색으로, 흰 줄은 그대로
		float m = smoothstep(0.18, 0.36, c.r - max(c.g, c.b));
		vec4 k = cloth(kit_top, UV);
		c = mix(c, mix(mix(wear[0], wear[1], k.r), wear[2], k.g) * c.r / 0.816, m);
		c = mix(c, wear[3], k.b);
		c = mix(c, ink, number(UV));
	}
	else if (part == 4) {                                  // 눈 둘레 살색·쌍꺼풀 선만 피부색으로, 흰자·홍채·눈썹은 그대로 (안 하면 짙은 피부에서 눈가만 하얗다)
		float m = smoothstep(0.04, 0.07, c.r - c.b) * (1.0 - smoothstep(0.06, 0.09, c.g - c.b)) * smoothstep(0.5, 0.6, c.r);
		c = mix(c, c * skin, m);
	}
	if (headband.w > 0.0 && (part == 1 || part == 2 || part == 6)) {      // 이마 위에서 뒤통수 아래로 조금 기운 띠
		vec3 q = rp - vec3(0.0, 1.598, -0.022);
		float y = abs(q.y - 0.042 - q.z * 0.16);
		if (length(q) < 0.135 && y < headband.w) c = y > headband.w * 0.8 ? headband.rgb * 0.72 : headband.rgb;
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
BEND_FN
void vertex() { BEND VERTEX += NORMAL * width; }
void fragment() { ALBEDO = vec3(0.004, 0.003, 0.005); }
"""

# 보조 장비 (nds/source/look.h 의 LEG_·ARM_ 순서). [어디부터, 어디까지(m), 0 다리 1 팔, 색 0 맨살 1 검정 2 흰색 3 팀 색 4 둘째 색 5 솔기]
const BLACK := Vector3(0.10, 0.10, 0.14)
const WHITE := Vector3(0.96, 0.96, 0.95)
const LEG := [[],
	[[.19, .70, 0, 1], [.480, .636, 0, 1], [.688, .702, 0, 3], [.19, .204, 0, 3], [.466, .472, 0, 5], [.644, .650, 0, 5]],
	[[.19, .43, 0, 3], [.416, .43, 0, 2], [.19, .204, 0, 2]],
	[[.14, .425, 0, 2], [.385, .402, 0, 3], [.352, .369, 0, 3]],
	[[.64, .90, 0, 1]]]
const ARM := [[], [[.27, .41, 1, 0]], [[.27, .41, 1, 0], [.225, .535, 1, 1], [.225, .238, 1, 3]], [[.27, .41, 1, 0], [.225, .535, 1, 2], [.225, .238, 1, 3]], [[.27, .41, 1, 0], [.495, .545, 1, 3]]]

# 경기 선수는 뼈에 맞춰 몸을 구부리는 계산을 셰이더 안에서 한다 (2026-12-27).
# 엔진의 방식(호환 렌더러의 transform feedback)은 부위마다 그래픽을 멈췄다 가서, 열두 명이면 맥에서 한 장의 80%가 기다림이었다 (15~29장)
# 뼈 행렬은 그림 한 장에 담는다: 한 줄이 한 사람, 세 칸이 뼈 하나 (행렬의 가로줄 셋). 컷신 선수(cut3d.gd)는 엔진 방식 그대로다
const BONE_ROWS := 32
const BEND_FN := """
uniform sampler2D bones : filter_nearest, repeat_disable;
uniform int row = -1;
void bend(vec4 id, vec4 w, inout vec3 v, inout vec3 n) {
	vec4 a = vec4(0.0), b = vec4(0.0), c = vec4(0.0);
	for (int i = 0; i < 4; i++) {
		if (w[i] <= 0.0) continue;
		int x = int(id[i] + 0.5) * 3;
		a += texelFetch(bones, ivec2(x, row), 0) * w[i];
		b += texelFetch(bones, ivec2(x + 1, row), 0) * w[i];
		c += texelFetch(bones, ivec2(x + 2, row), 0) * w[i];
	}
	vec4 p = vec4(v, 1.0);
	v = vec3(dot(a, p), dot(b, p), dot(c, p));
	n = normalize(vec3(dot(a.xyz, n), dot(b.xyz, n), dot(c.xyz, n)));
}
"""
const BEND := "bend(CUSTOM0, CUSTOM1, VERTEX, NORMAL);"

class Rig:                   # 머리 모양 하나의 겉면과, 그 겉면이 쓰는 뼈 (모두가 같이 쓴다)
	var meshes := []         # 셰이더로 구부리는 겉면
	var bone := PackedInt32Array()
	var bind: Array[Transform3D] = []

class Body:
	var rig: Rig
	var row := -1            # 뼈 그림의 줄 (-1 이면 엔진이 구부린다)
	var root: Node3D
	var sk: Skeleton3D
	var mats := []           # [재질, 부위]
	var look := ""           # 지금 입힌 색
	var clip := -1
	var blend := 1.0
	var blend_len := BLEND
	var clip_t := 0.0
	var from_rot := []
	var from_pos := Vector3.ZERO
	var rot := []
	var pos := Vector3.ZERO
	var seen := -1
	var style := 0           # 머리 모양 (nds/source/look.h 0~17)

var bodies := {}
var scene: PackedScene
const HAIRS := 18                     # 머리 모양 가짓수 (look.h LOOK_HAIRS)
var hair_mesh := {}                   # 머리 모양 → 겉면 (hair_N.bin). 몸과 얼굴은 모두 같은 모델을 쓴다
const STRIDE := 20                    # 선수 한 명이 넘어오는 수 (r3d.h R3Actor)
var digits: ImageTexture
var hero: SubViewport                 # 주인공 한 칸: 같은 세상을 가까이 비추는 둘째 카메라
var hero_cam: Camera3D
var look_dir: Vector3
var kits := []                        # 팀마다 옷 색 (kits.bin)
var art := {}                         # 무늬·표정 그림
var clips: Array[Animation] = []
var looped: Array[bool] = []
var bone_names: Array[StringName] = []
var bone_ids := PackedInt32Array()
var hips := -1
var roll_clip := -1                    # 구르기 디그의 번호 (뒤돌아선 채 끝난다)
var right: Vector3
var up: Vector3
var sun: Vector3
var line_mat: ShaderMaterial
var shaders := {}
var buf := PackedByteArray()
var tick := 0
var rigs := {}
var bone_img: ImageTexture
var bone_buf := PackedFloat32Array()
var bone_w := 0
var bend_shaders := {}
var bend_line: Shader


func setup(px_per_m: float) -> bool:
	if not _load_motion("res://assets/player3d/motion.bin"):
		return false
	scene = _load_model("res://assets/player3d/model_0.bin")
	if scene == null:
		return false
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
	look_dir = look
	hero = SubViewport.new()
	hero.size = Vector2i(int(CELL.x * px_per_m * HERO), int(CELL.y * px_per_m * HERO))
	hero.world_3d = find_world_3d()
	hero.transparent_bg = true
	hero.msaa_3d = Viewport.MSAA_4X
	hero.positional_shadow_atlas_size = 0
	hero.render_target_update_mode = SubViewport.UPDATE_DISABLED
	add_child(hero)
	hero_cam = Camera3D.new()
	hero_cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	hero_cam.size = CELL.y
	hero_cam.near = 1.0
	hero_cam.far = 60.0
	hero.add_child(hero_cam)
	hero_cam.current = true
	for k in ["cull_back", "cull_disabled"]:
		var s := Shader.new()
		var code := (SHADER % k).replace("KITS_N", "%.1f" % KITS)
		s.code = _bend(code, false)
		shaders[k] = s
		bend_shaders[k] = Shader.new()
		bend_shaders[k].code = _bend(code, true)
	var ls := Shader.new()
	ls.code = _bend(LINE_SHADER, false)
	bend_line = Shader.new()
	bend_line.code = _bend(LINE_SHADER, true)
	line_mat = ShaderMaterial.new()
	line_mat.shader = ls
	line_mat.set_shader_parameter("width", LINE)
	var im := Image.new()
	if im.load_png_from_buffer(FileAccess.get_file_as_bytes("res://assets/player3d/digits.bin")) == OK:
		im.generate_mipmaps()
		digits = ImageTexture.create_from_image(im)
	kits = JSON.parse_string(FileAccess.get_file_as_string("res://assets/player3d/kits.bin"))
	for k in ["gear", "kit_top", "kit_bot", "face_eye", "face_mouth"]:
		var ki := Image.new()
		if ki.load_png_from_buffer(FileAccess.get_file_as_bytes("res://assets/player3d/%s.bin" % k)) == OK:
			ki.generate_mipmaps()
			art[k] = ImageTexture.create_from_image(ki)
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
		if f.get_buffer(16).get_string_from_ascii() == "DIGROLL":
			roll_clip = c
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


static func _bend(code: String, on: bool) -> String:
	return code.replace("BEND_FN", BEND_FN if on else "").replace("BEND ", (BEND + " ") if on else "")


## 머리 모양의 겉면 (nds/tools/mk3d_pc.py hair_bin 이 적은 순서대로 읽는다)
func _hair(style: int, m: MeshInstance3D, sk: Skeleton3D) -> Mesh:
	if hair_mesh.has(style):
		return hair_mesh[style]
	var f := FileAccess.open("res://assets/player3d/hair_%d.bin" % style, FileAccess.READ)
	if f == null:
		return m.mesh
	var at := {}      # 뼈 이름 → 이 겉면의 뼈 번호
	for i in m.skin.get_bind_count():
		var bn := m.skin.get_bind_bone(i)
		at[String(m.skin.get_bind_name(i)) if bn < 0 else sk.get_bone_name(bn)] = i
	var mat := {}
	for i in m.mesh.get_surface_count():
		mat[m.mesh.surface_get_material(i).resource_name] = m.mesh.surface_get_material(i)
	var nb := f.get_32()
	var np := f.get_32()
	var id := PackedInt32Array()
	for i in nb:
		id.append(at.get(f.get_buffer(32).get_string_from_ascii(), 0))
	var out := ArrayMesh.new()
	for k in np:
		var nm := f.get_buffer(40).get_string_from_ascii()
		var nv := f.get_32()
		var ni := f.get_32()
		var d := f.get_buffer(nv * 32)
		var x := f.get_buffer((ni + ni % 2) * 2)
		var pos := PackedVector3Array()
		var nor := PackedVector3Array()
		var uv := PackedVector2Array()
		var bo := PackedInt32Array()
		var we := PackedFloat32Array()
		var ix := PackedInt32Array()
		for i in nv:
			var o := i * 32
			pos.append(Vector3(d.decode_float(o), d.decode_float(o + 4), d.decode_float(o + 8)))
			uv.append(Vector2(d.decode_float(o + 12), d.decode_float(o + 16)))
			nor.append(Vector3(d.decode_s8(o + 20), d.decode_s8(o + 21), d.decode_s8(o + 22)).normalized())
			for j in 4:
				bo.append(id[d[o + 24 + j]])
				we.append(d[o + 28 + j] / 255.0)
		for i in range(0, ni, 3):      # glTF 와 Godot 은 면이 도는 방향이 반대다
			ix.append(x.decode_u16(i * 2)); ix.append(x.decode_u16(i * 2 + 4)); ix.append(x.decode_u16(i * 2 + 2))
		var arr := []
		arr.resize(Mesh.ARRAY_MAX)
		arr[Mesh.ARRAY_VERTEX] = pos
		arr[Mesh.ARRAY_NORMAL] = nor
		arr[Mesh.ARRAY_TEX_UV] = uv
		arr[Mesh.ARRAY_BONES] = bo
		arr[Mesh.ARRAY_WEIGHTS] = we
		arr[Mesh.ARRAY_INDEX] = ix
		out.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
		out.surface_set_material(k, mat[nm])
	hair_mesh[style] = out
	return out


## 겉면에서 뼈 번호·무게를 셰이더가 읽는 자리(CUSTOM0·1)로 옮긴 사본. 실제로 쓰는 뼈만 센다
func _rig(style: int, body: Body) -> Rig:
	if rigs.has(style):
		return rigs[style]
	var r := Rig.new()
	for m: MeshInstance3D in body.root.find_children("*", "MeshInstance3D", true, false):
		var slot := {}      # 이 겉면의 뼈 번호 → 뼈 그림의 칸
		var out := ArrayMesh.new()
		for i in m.mesh.get_surface_count():
			var arr := m.mesh.surface_get_arrays(i)
			var ids: PackedInt32Array = arr[Mesh.ARRAY_BONES]
			var ws: PackedFloat32Array = arr[Mesh.ARRAY_WEIGHTS]
			var per := ids.size() / (arr[Mesh.ARRAY_VERTEX] as PackedVector3Array).size()
			var ci := PackedFloat32Array()
			var cw := PackedFloat32Array()
			for v in ids.size() / per:
				for j in 4:
					var id := ids[v * per + j]
					var w := ws[v * per + j]
					if w > 0.0 and not slot.has(id):
						var sb := m.skin.get_bind_bone(id)
						if sb < 0:
							sb = body.sk.find_bone(m.skin.get_bind_name(id))
						slot[id] = r.bone.size()
						r.bone.append(sb)
						r.bind.append(m.skin.get_bind_pose(id))
					ci.append(slot.get(id, 0))
					cw.append(w)
			arr[Mesh.ARRAY_BONES] = null
			arr[Mesh.ARRAY_WEIGHTS] = null
			arr[Mesh.ARRAY_CUSTOM0] = ci
			arr[Mesh.ARRAY_CUSTOM1] = cw
			out.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr, [], {}, (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT) | (Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM1_SHIFT))
			out.surface_set_material(i, m.mesh.surface_get_material(i))
		r.meshes.append(out)
	rigs[style] = r
	if r.bone.size() * 3 > bone_w:      # 뼈가 더 많은 모델이 처음 나오면 그림을 넓힌다
		bone_w = r.bone.size() * 3
		bone_buf.resize(bone_w * BONE_ROWS * 4)
		bone_buf.fill(0.0)
		var im := Image.create_from_data(bone_w, BONE_ROWS, false, Image.FORMAT_RGBAF, bone_buf.to_byte_array())
		if bone_img == null:
			bone_img = ImageTexture.create_from_image(im)
		else:
			bone_img.set_image(im)
	return r


## 지금 자세의 뼈 행렬을 그 사람의 줄에 적는다
func _write_bones(b: Body) -> void:
	var o := b.row * bone_w * 4
	for i in b.rig.bone.size():
		var t := b.sk.get_bone_global_pose(b.rig.bone[i]) * b.rig.bind[i]
		var x := t.basis.x
		var y := t.basis.y
		var z := t.basis.z
		var p := t.origin
		bone_buf[o] = x.x; bone_buf[o + 1] = y.x; bone_buf[o + 2] = z.x; bone_buf[o + 3] = p.x
		bone_buf[o + 4] = x.y; bone_buf[o + 5] = y.y; bone_buf[o + 6] = z.y; bone_buf[o + 7] = p.y
		bone_buf[o + 8] = x.z; bone_buf[o + 9] = y.z; bone_buf[o + 10] = z.z; bone_buf[o + 11] = p.z
		o += 12


func _new_body(style: int, row := -1) -> Body:
	var b := Body.new()
	b.style = style
	b.row = row
	b.root = scene.instantiate()
	add_child(b.root)
	b.sk = b.root.find_children("*", "Skeleton3D", true, false)[0]
	for m: MeshInstance3D in b.root.find_children("*", "MeshInstance3D", true, false):
		for i in m.mesh.get_surface_count():
			if m.mesh.surface_get_material(i).resource_name.contains("Bangs"):
				m.mesh = _hair(style, m, b.sk)
				break
	if bone_ids.is_empty():
		for n in bone_names:
			bone_ids.append(b.sk.find_bone(n))
		hips = b.sk.find_bone(&"J_Bip_C_Hips")
	b.rot.resize(bone_ids.size())
	b.from_rot.resize(bone_ids.size())
	var line := line_mat
	var nth := 0
	if row >= 0:
		b.rig = _rig(style, b)
		line = ShaderMaterial.new()
		line.shader = bend_line
		line.set_shader_parameter("width", LINE)
		line.set_shader_parameter("bones", bone_img)
		line.set_shader_parameter("row", row)
	for m: MeshInstance3D in b.root.find_children("*", "MeshInstance3D", true, false):
		m.extra_cull_margin = 4.0
		if row >= 0:
			m.mesh = b.rig.meshes[nth]
			m.skin = null
			m.skeleton = NodePath()
			nth += 1
		for i in m.mesh.get_surface_count():
			var src := m.mesh.surface_get_material(i) as BaseMaterial3D
			var nm := src.resource_name
			var sm := ShaderMaterial.new()
			sm.shader = (bend_shaders if row >= 0 else shaders)["cull_disabled" if src.cull_mode == BaseMaterial3D.CULL_DISABLED else "cull_back"]
			if row >= 0:
				sm.set_shader_parameter("bones", bone_img)
				sm.set_shader_parameter("row", row)
			sm.set_shader_parameter("tex", src.albedo_texture)
			sm.set_shader_parameter("sun", sun)
			sm.set_shader_parameter("digits", digits)
			var part := 2 if nm.contains("HAIR") else 5 if nm.contains("Body_00_SKIN") else 6 if nm.contains("Face_00_SKIN") else 1 if nm.contains("SKIN") or nm.contains("FaceMouth") else 3 if nm.contains("CLOTH_01") else 4 if nm.contains("EyeWhite") else 0
			sm.set_shader_parameter("part", part)
			for k in ([] if part < 3 else ["kit_top"] if part == 3 else ["kit_bot", "gear"] if part == 5 else ["face_eye"] if part == 4 else ["face_mouth"]):
				sm.set_shader_parameter(k, art.get(k))
			var flat := nm.contains("Face_00") or nm.contains("Eye") or nm.contains("FaceMouth")
			sm.set_shader_parameter("shade", Vector3.ONE if flat else Vector3(0.99, 0.89, 0.87) if part == 1 or part == 5 else Vector3.ONE if part == 3 else Vector3(0.8, 0.8, 0.8))
			if not (nm.contains("Eye") or nm.contains("FaceMouth") or nm.contains("HairBack")):
				sm.next_pass = line
			m.set_surface_override_material(i, sm)
			b.mats.append([sm, part])
	return b


func _dress(b: Body, skin: int, kit: int, hair: Vector3, num: int, mood := 0, leg := 0, arm := 0, band := 0) -> void:
	var key := "%d %d %s %d %d %d %d %d" % [skin, kit, hair, num, mood, leg, arm, band]
	if b.look == key:
		return
	b.look = key
	var sk: Vector3 = [Vector3.ONE, Vector3(224, 176, 138) / Vector3(251, 228, 217), Vector3(150, 100, 70) / Vector3(251, 228, 217)][skin]
	var kd: Dictionary = kits[kit % 8]
	var lib := kit >= 8
	var wear := PackedVector3Array()
	for h in kd["libero" if lib else "main"]:
		var c := Color(h)
		wear.append(Vector3(c.r, c.g, c.b))
	var ic := Color(kd["ink_libero" if lib else "ink"])
	var bs: Array = LEG[leg] + ARM[arm]
	var br := PackedVector3Array()
	var bc := PackedVector4Array()
	for q in bs:
		var c: Vector3 = [Vector3.ONE, BLACK, WHITE, wear[0], wear[1], BLACK * 2.6][q[3]]
		br.append(Vector3(q[0], q[1], q[2]))
		bc.append(Vector4(c.x, c.y, c.z, 1.0 if q[3] == 0 else 0.0))
	br.resize(11)
	bc.resize(11)
	var hb: Vector3 = wear[0] if band == 2 else BLACK * 1.3 if band == 3 else WHITE
	for m in b.mats:
		m[0].set_shader_parameter("skin", sk)
		m[0].set_shader_parameter("headband", Vector4(hb.x, hb.y, hb.z, [0.0, 0.018, 0.012, 0.012, 0.007][band]))
		if m[1] == 5:
			m[0].set_shader_parameter("band_r", br)
			m[0].set_shader_parameter("band_c", bc)
			m[0].set_shader_parameter("bands", bs.size())
		m[0].set_shader_parameter("wear", wear)
		m[0].set_shader_parameter("kit", float(kit % 8))
		m[0].set_shader_parameter("ink", Vector3(ic.r, ic.g, ic.b))
		m[0].set_shader_parameter("mood", mood)
		m[0].set_shader_parameter("num", num)
		m[0].set_shader_parameter("hair", hair / Vector3(77, 63, 88))


## 이번 화면의 선수들을 움직인다. 게임이 넘긴 순서가 곧 칸 번호다
func update_actors(core, dt: float) -> void:
	tick += 1
	var n: int = core.read_actors(buf)
	var a := buf.to_float32_array()
	var star := -1
	for i in n:
		var o := i * STRIDE
		var id := int(a[o])
		var style := clampi(int(a[o + 10]), 0, HAIRS - 1)
		var b: Body = bodies.get(id)
		if b != null and b.style != style:   # 교체로 같은 자리에 머리가 다른 선수가 들어왔다
			b.root.queue_free()
			b = null
		if b == null:
			b = _new_body(style, id)
			bodies[id] = b
		_dress(b, clampi(int(a[o + 3]), 0, 2), int(a[o + 14]), Vector3(a[o + 7], a[o + 8], a[o + 9]), int(a[o + 12]), clampi(int(a[o + 15]), 0, 5), clampi(int(a[o + 17]), 0, 4), clampi(int(a[o + 18]), 0, 4), clampi(int(a[o + 19]), 0, 4))
		var c := int(a[o + 1])
		var an := clips[c]
		var t := a[o + 2] if looped[c] else a[o + 2] + 10.0
		if b.clip != c:
			b.blend = 1.0 if b.clip < 0 or b.seen < tick - 3 else 0.0
			b.from_rot = b.rot.duplicate()
			b.from_pos = b.pos
			if b.clip == roll_clip and b.clip_t > 0.6:   # 구르기는 뒤돌아선 채 끝나고 게임이 몸 방향을 반 바퀴 이어받는다: 섞을 앞 자세도 같이 돌려 둔다
				for k in bone_ids.size():
					if bone_ids[k] == hips:
						b.from_rot[k] = Quaternion(Vector3.UP, PI) * (b.from_rot[k] as Quaternion)
				b.from_pos = Vector3(-b.from_pos.x, b.from_pos.y, -b.from_pos.z)
			var rise := an.position_track_interpolate(0, t).y - b.from_pos.y   # 낮은 자세에서 일어서 걷거나 뛸 때는 높이 차이만큼 천천히 잇는다
			b.blend_len = BLEND + clampf(rise - 0.1, 0.0, 0.3) * 0.5
			b.clip = c
		b.seen = tick
		b.clip_t = a[o + 2]
		b.blend = minf(1.0, b.blend + dt / b.blend_len)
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
		_write_bones(b)
		var cx := (i % 4 - 1.5) * CELL.x
		var cy := (1.5 - i / 4) * CELL.y - CELL.y * 0.5 + UNDER
		b.root.basis = Basis(right, a[o + 13]) * Basis(Vector3.UP, a[o + 11])   # 움직이는 쪽으로 돌아서고, 하이라이트 카메라가 높거나 낮으면 그만큼 기울여 보인다
		b.root.position = right * cx + up * cy
		b.root.visible = true
		if a[o + 16] > 0.5:
			star = i
			hero_cam.look_at_from_position(right * cx + up * (cy - UNDER + CELL.y * 0.5) - look_dir * 30.0, right * cx + up * (cy - UNDER + CELL.y * 0.5), Vector3.UP)
	if n > 0 and bone_img:
		bone_img.update(Image.create_from_data(bone_w, BONE_ROWS, false, Image.FORMAT_RGBAF, bone_buf.to_byte_array()))
	hero.render_target_update_mode = SubViewport.UPDATE_ALWAYS if star >= 0 else SubViewport.UPDATE_DISABLED
	for id in bodies:
		if bodies[id].seen != tick:
			bodies[id].root.visible = false
