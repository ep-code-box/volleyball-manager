extends Node
## 3D 컷신의 선수 (nds/source/cut3d.c 가 진행을 정한다). 원래 모델을 컷신용 원근 카메라로 따로 그려 두면
## 위 화면 셰이더가 흰 띠·그림자·실루엣을 입혀 붙인다. 뼈 움직임·카메라: assets/player3d/cut.bin (nds/tools/mkcut3d.py)
## NDS 판은 같은 움직임을 가벼운 모델로 DS 3D 칩이 직접 그린다.

const FR := 19          # 한 장의 앞머리: 엉덩이 3, 카메라 12, 초점 1, 공 3 (r3d_host.c cut_fr)
const HEAD := 14        # 몇 명, 머리 모양, 피부, 번호, 상의 3, 머리색 3, 옷, 장비 3
const VIEW := 16        # r3d_host.c CutOut
const WIDTH := [0.0062, 0.0011, 0.0030]      # 장면마다 외곽선 굵기(m): 전신·눈·상반신

var actors                       # players3d.gd: 모델과 재질을 빌려 쓴다
var vp: Array[SubViewport] = []
var cam: Array[Camera3D] = []
var body := [null, null]
var line: Array[ShaderMaterial] = []
var names: Array[StringName] = []
var ids := PackedInt32Array()
var frames: Array[PackedFloat32Array] = []
var buf := PackedByteArray()


func setup(core, a, px: Vector2i) -> bool:
	actors = a
	var f := FileAccess.open("res://assets/player3d/cut.bin", FileAccess.READ)
	if f == null:
		return false
	var nf := f.get_32()
	var nb := f.get_32()
	for i in nb:
		names.append(StringName(f.get_buffer(32).get_string_from_ascii()))
	var head := PackedFloat32Array([nf])
	for i in nf:
		var d := f.get_buffer((FR + nb * 4) * 4).to_float32_array()
		frames.append(d)
		head.append_array(d.slice(0, FR))
	core.cut_frames(head.to_byte_array())
	for k in 2:
		var v := SubViewport.new()
		v.size = px
		v.own_world_3d = true
		v.transparent_bg = true
		v.msaa_3d = Viewport.MSAA_4X
		v.positional_shadow_atlas_size = 0
		v.render_target_update_mode = SubViewport.UPDATE_DISABLED
		add_child(v)
		vp.append(v)
		var c := Camera3D.new()
		c.near = 0.05
		c.far = 40.0
		v.add_child(c)
		c.current = true
		cam.append(c)
		line.append(actors.line_mat.duplicate())
	buf.resize(4 * (HEAD + 2 * VIEW))
	return true


func _angry(m: MeshInstance3D) -> void:      # 눈·눈썹이 그려진 판을 비튼다 (make_low.py 의 angry 와 같은 식)
	var src := m.mesh
	var hit := false
	for i in src.get_surface_count():
		hit = hit or (src.surface_get_material(i) as Material).resource_name.contains("EyeWhite")
	if not hit:
		return
	var out := ArrayMesh.new()
	for i in src.get_surface_count():
		var arr := src.surface_get_arrays(i)
		if (src.surface_get_material(i) as Material).resource_name.contains("EyeWhite"):
			var v: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]
			var x1 := 0.0
			var y0 := 99.0
			var y1 := -99.0
			for p in v:
				x1 = maxf(x1, absf(p.x)); y0 = minf(y0, p.y); y1 = maxf(y1, p.y)
			for j in v.size():
				var p := v[j]
				var t := minf(1.0, absf(p.x) / x1)
				var h := clampf(((p.y - y0) / (y1 - y0) - 0.30) / 0.55, 0.0, 1.0)
				p.y += h * (-0.0125 * (1.0 - t) + 0.0050 * t)
				v[j] = p
			arr[Mesh.ARRAY_VERTEX] = v
		out.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr, [], {}, src.surface_get_format(i) & Mesh.ARRAY_FLAG_USE_8_BONE_WEIGHTS)
		out.surface_set_material(i, src.surface_get_material(i))
	m.mesh = out


func _make(k: int, style: int) -> void:
	if body[k]:
		body[k].root.queue_free()
	var b = actors._new_body(style)
	actors.remove_child(b.root)
	vp[k].add_child(b.root)
	for m: MeshInstance3D in b.root.find_children("*", "MeshInstance3D", true, false):
		var mats := []
		for i in m.mesh.get_surface_count():
			mats.append(m.get_surface_override_material(i))
		_angry(m)
		for i in mats.size():
			m.set_surface_override_material(i, mats[i])
			if mats[i].next_pass:
				mats[i].next_pass = line[k]
	body[k] = b
	if ids.is_empty():
		for n in names:
			ids.append(b.sk.find_bone(n))


func update(core, mat: ShaderMaterial) -> void:
	core.read_cut(buf)
	var a := buf.to_float32_array()
	if a[0] < 0.5:
		for v in vp:
			v.render_target_update_mode = SubViewport.UPDATE_DISABLED
		return
	var fill := PackedVector4Array()
	var rim := PackedVector4Array()
	var shade := PackedVector4Array()
	var ofs := PackedVector2Array()
	for k in 2:
		var o := HEAD + k * VIEW
		fill.append(Vector4(a[o + 4] / 255.0, a[o + 5] / 255.0, a[o + 6] / 255.0, a[o + 3]))
		rim.append(Vector4(a[o + 7] / 255.0, a[o + 8] / 255.0, a[o + 9] / 255.0, a[o + 10]))
		shade.append(Vector4(a[o + 11] / 255.0, a[o + 12] / 255.0, a[o + 13] / 255.0, 1.0 if a[o + 14] != 0.0 else 0.0))
		ofs.append(Vector2(a[o + 14] / 256.0, a[o + 15] / 192.0))
		if a[o] < 0.5:
			vp[k].render_target_update_mode = SubViewport.UPDATE_DISABLED
			continue
		var style := clampi(int(a[1]), 0, actors.HAIRS - 1)
		if body[k] == null or body[k].style != style:
			_make(k, style)
		var b = body[k]
		actors._dress(b, clampi(int(a[2]), 0, 2), int(a[10]), Vector3(a[7], a[8], a[9]), int(a[3]), 0, int(a[11]), int(a[12]), int(a[13]))
		_pose(k, b, a[o + 2])
		line[k].set_shader_parameter("width", WIDTH[clampi(int(a[o + 1]), 0, 2)])
		vp[k].render_target_update_mode = SubViewport.UPDATE_ALWAYS
	mat.set_shader_parameter("cut_fill", fill)
	mat.set_shader_parameter("cut_rim", rim)
	mat.set_shader_parameter("cut_shadow", shade)
	mat.set_shader_parameter("cut_ofs", ofs)


func _pose(k: int, b, fr: float) -> void:
	var i := clampi(int(fr), 0, frames.size() - 1)
	var p := frames[i]
	var q := frames[i + 1] if fmod(fr, 25.0) < 19.0 and i + 1 < frames.size() else p
	var u := fr - floorf(fr)
	var v := func(o: int) -> Vector3: return Vector3(p[o], p[o + 1], p[o + 2]).lerp(Vector3(q[o], q[o + 1], q[o + 2]), u)
	b.sk.set_bone_pose_position(actors.hips, v.call(0))
	for n in ids.size():
		if ids[n] < 0:
			continue
		var o := FR + n * 4
		b.sk.set_bone_pose_rotation(ids[n], Quaternion(p[o], p[o + 1], p[o + 2], p[o + 3]).normalized().slerp(Quaternion(q[o], q[o + 1], q[o + 2], q[o + 3]).normalized(), u))
	var bs := Basis(v.call(3), v.call(6), v.call(9)).orthonormalized()
	cam[k].transform = Transform3D(bs, v.call(12))
	cam[k].fov = rad_to_deg(2.0 * atan(96.0 / lerpf(p[15], q[15], u)))
	var back := bs.z
	var sun := (Vector3(back.x, 0, back.z).normalized() * 0.55 + Vector3(-0.25, 0.75, 0)).normalized()
	for m in b.mats:
		m[0].set_shader_parameter("sun", sun)
