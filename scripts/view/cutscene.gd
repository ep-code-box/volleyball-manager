extends Node2D
## 하이라이트 컷인 (유사 라이브2D) — 상단 화면 256x192.
##
## 캐릭터는 레이어로 나뉜다: 뒷팔 / 포니테일 / 몸 / 머리 / 앞머리 / 앞팔.
## 레이어마다 피벗과 회전, 호흡·흔들림(sway)이 따로 걸려 있어서 정지 일러스트가 '살아 있는' 느낌을 낸다.
## 지금은 도형으로 그린 임시 레이어다. ComfyUI로 뽑은 레이어 PNG를 layer_tex[이름]에 넣으면
## 같은 피벗·애니메이션으로 그 텍스처를 그린다 (레이어 원점 = 아래 좌표계의 (0,0) = 허리 중앙).

signal finished

const DUR := 2.1
const T_IMP := 1.2
const SKIN := Color("f3cdb0")
const SKIN_SH := Color("dca889")
const C_BALL := Color("f6d743")
const C_BALL2 := Color("2f6fd6")
const FRONT_SH := Vector2(22, -68)
const BACK_SH := Vector2(-18, -70)
const POS_KR := {"OH": "아웃사이드 히터", "OP": "아포짓", "MB": "미들 블로커", "S": "세터", "L": "리베로"}
const LABEL := {"SPIKE": "SPIKE!", "ACE": "SERVICE ACE!", "BLOCK": "BLOCK!", "DIG": "SUPER DIG!"}
const SUB := {"SPIKE": "강스파이크", "ACE": "서브 에이스", "BLOCK": "철벽 블로킹", "DIG": "슈퍼 디그"}

## 레이어 이름 → Texture2D (비어 있으면 임시 도형)
var layer_tex := {}

var active := false
var t := 0.0
var kind := "SPIKE"
var team: VBTeam
var player: VBPlayer
var font: Font
var font_b: Font
var lines: Array = []
var keys: Array = []
var shake := Vector2.ZERO
var rng := RandomNumberGenerator.new()
var _xf := Transform2D.IDENTITY


func play(k: String, tm: VBTeam, pl: VBPlayer) -> void:
	kind = k
	team = tm
	player = pl
	t = 0.0
	active = true
	visible = true
	modulate.a = 0.0
	keys = _keys_for(k)
	lines.clear()
	for i in 34:
		lines.append(Vector4(rng.randf() * 380.0, rng.randf() * 200.0, rng.randf_range(24, 80), rng.randf_range(420, 900)))
	queue_redraw()


func stop() -> void:
	active = false
	visible = false


func _process(delta: float) -> void:
	if not active:
		return
	t += delta
	if t >= DUR:
		stop()
		finished.emit()
		return
	modulate.a = minf(clampf(t / 0.08, 0.0, 1.0), clampf((DUR - t) / 0.22, 0.0, 1.0))
	if t > T_IMP and t < T_IMP + 0.3:
		var s := (1.0 - (t - T_IMP) / 0.3) * 3.5
		shake = Vector2(rng.randf_range(-s, s), rng.randf_range(-s, s))
	else:
		shake = Vector2.ZERO
	queue_redraw()


# ─────────────────────────────── 포즈 ───────────────────────────────
# f1/b1: 위팔 각도(PI 단위, 0=아래, 1=위, 1.5=앞), f2/b2: 팔꿈치 굽힘(라디안), lean: 상체 기울기

func _pose(lean: float, f1: float, f2: float, b1: float, b2: float) -> Dictionary:
	return {"lean": lean, "f1": f1, "f2": f2, "b1": b1, "b2": b2}


func _keys_for(k: String) -> Array:
	match k:
		"BLOCK":
			return [
				[0.0, _pose(0.05, 1.9, 0.3, 1.9, 0.3)],
				[0.6, _pose(-0.02, 1.02, 0.0, 0.98, 0.0)],
				[1.12, _pose(-0.04, 1.0, 0.0, 0.97, 0.0)],
				[1.24, _pose(0.12, 1.1, 0.1, 1.08, 0.1)],
				[DUR, _pose(0.1, 1.09, 0.08, 1.07, 0.08)],
			]
		"DIG":
			return [
				[0.0, _pose(0.1, 1.9, 0.0, 1.9, 0.0)],
				[0.6, _pose(0.34, 1.78, 0.0, 1.76, 0.0)],
				[1.12, _pose(0.38, 1.77, 0.0, 1.75, 0.0)],
				[1.26, _pose(0.26, 1.6, 0.0, 1.58, 0.0)],
				[DUR, _pose(0.22, 1.56, 0.0, 1.54, 0.0)],
			]
		_:
			return [
				[0.0, _pose(0.0, 1.9, 0.3, 1.9, 0.3)],
				[0.6, _pose(-0.14, 0.86, -0.5, 1.08, 0.1)],
				[1.12, _pose(-0.18, 0.84, -0.7, 1.1, 0.05)],
				[1.26, _pose(0.08, 1.14, 0.0, 1.6, 0.4)],
				[1.65, _pose(0.18, 1.6, 0.25, 1.85, 0.4)],
				[DUR, _pose(0.18, 1.62, 0.28, 1.85, 0.4)],
			]


func _pose_at(tt: float) -> Dictionary:
	for i in range(keys.size() - 1):
		var k0: Array = keys[i]
		var k1: Array = keys[i + 1]
		if tt <= k1[0]:
			var u := smoothstep(float(k0[0]), float(k1[0]), tt)
			var a: Dictionary = k0[1]
			var b: Dictionary = k1[1]
			var out := {}
			for key in a:
				out[key] = lerpf(a[key], b[key], u)
			return out
	return keys[keys.size() - 1][1]


func _xf_base(tt: float) -> Transform2D:
	var push := 1.22 + 0.07 * smoothstep(0.0, T_IMP, tt)
	if tt > T_IMP:
		push += 0.06 * exp(-(tt - T_IMP) * 9.0)
	var bp := Vector2(80, 212) if kind != "DIG" else Vector2(74, 224)
	var breath := 1.0 + 0.012 * sin(tt * 6.0)
	return Transform2D(0.0, Vector2(push, push * breath), 0.0, bp)


func _xf_body(tt: float) -> Transform2D:
	return _xf_base(tt) * Transform2D(float(_pose_at(tt)["lean"]), Vector2.ZERO)


func _arm_points(shoulder: Vector2, a1: float, a2: float) -> Array:
	var elbow := shoulder + Vector2(0, 30).rotated(a1 * PI)
	var hand := elbow + Vector2(0, 27).rotated(a1 * PI + a2)
	return [elbow, hand]


func _front_hand_screen(tt: float) -> Vector2:
	var ps := _pose_at(tt)
	var pts := _arm_points(FRONT_SH, ps["f1"], ps["f2"])
	return _xf_body(tt) * Vector2(pts[1])


# ─────────────────────────────── 그리기 ───────────────────────────────

func _draw() -> void:
	if not active:
		return
	var c1: Color = team.color
	var c2: Color = team.color2
	var hair: Color = team.hair
	# 배경: 팀 컬러 대각 스트라이프 + 스피드 라인
	draw_rect(Rect2(0, 0, 256, 192), c1.darkened(0.6))
	for i in range(-4, 12):
		var x := i * 34.0 + fmod(t * 70.0, 34.0)
		draw_colored_polygon(PackedVector2Array([Vector2(x, 0), Vector2(x + 15, 0), Vector2(x - 41, 192), Vector2(x - 56, 192)]), c1.darkened(0.42))
	for l in lines:
		var lv: Vector4 = l
		var lx := fposmod(lv.x - t * lv.w, 380.0) - 60.0
		draw_line(Vector2(lx, lv.y), Vector2(lx + lv.z, lv.y - lv.z * 0.2), Color(1, 1, 1, 0.28), 1.0)
	var hit := _front_hand_screen(T_IMP) + Vector2(4, -6)
	# 임팩트 집중선
	if t >= T_IMP:
		var e := t - T_IMP
		var a := clampf(1.0 - e * 2.2, 0.0, 1.0)
		for i in 18:
			var ang := i * TAU / 18.0 + 0.1
			var r0 := 12.0 + e * 260.0
			draw_line(hit + Vector2.from_angle(ang) * r0, hit + Vector2.from_angle(ang) * (r0 + 26.0), Color(1, 1, 0.85, a), 2.0)
	_draw_rig(c1, c2, hair)
	_draw_ball(hit)
	_draw_text(c1)
	# 플래시
	if t < 0.12:
		draw_rect(Rect2(0, 0, 256, 192), Color(1, 1, 1, (1.0 - t / 0.12) * 0.8))
	if t >= T_IMP and t < T_IMP + 0.18:
		draw_rect(Rect2(0, 0, 256, 192), Color(1, 1, 1, (1.0 - (t - T_IMP) / 0.18) * 0.85))


func _set_xf(xf: Transform2D) -> void:
	_xf = xf
	draw_set_transform_matrix(xf)


func _layer(lname: String, xf: Transform2D, placeholder: Callable) -> void:
	_set_xf(xf)
	if layer_tex.has(lname):
		var tex: Texture2D = layer_tex[lname]
		draw_texture(tex, -tex.get_size() * 0.5)
	else:
		placeholder.call()


func _draw_rig(c1: Color, c2: Color, hair: Color) -> void:
	var base := _xf_base(t)
	base.origin += shake
	var ps := _pose_at(t)
	var body := base * Transform2D(float(ps["lean"]), Vector2.ZERO)
	var neck := Vector2(1, -80)
	var head_rot := 0.035 * sin(t * 3.1) - float(ps["lean"]) * 0.35
	var head := body * Transform2D(head_rot, neck) * Transform2D(0.0, -neck)
	var tail_pv := Vector2(-16, -112)
	var sway := 0.22 * sin(t * 7.0)
	if t > T_IMP:
		sway += 0.6 * exp(-(t - T_IMP) * 5.0) * sin((t - T_IMP) * 18.0)
	var tail := head * Transform2D(sway, tail_pv) * Transform2D(0.0, -tail_pv)

	# 스파이크 백스윙 동안은 때리는 팔이 머리 뒤로 넘어가므로 머리보다 먼저 그린다
	var arm_behind := (kind == "SPIKE" or kind == "ACE") and t < T_IMP + 0.02
	var front_arm := func(): _draw_arm(FRONT_SH, ps["f1"], ps["f2"], c1, c2, true)
	_layer("arm_back", body, func(): _draw_arm(BACK_SH, ps["b1"], ps["b2"], c1, c2, false))
	_layer("ponytail", tail, func(): _draw_ponytail(hair, c1))
	_layer("body", body, func(): _draw_body(c1, c2))
	if arm_behind:
		_layer("arm_front", body, front_arm)
	_layer("head", head, func(): _draw_head(hair))
	_layer("bangs", head, func(): _draw_bangs(hair, c1))
	if not arm_behind:
		_layer("arm_front", body, front_arm)
	draw_set_transform_matrix(Transform2D.IDENTITY)


func _draw_body(c: Color, c2: Color) -> void:
	draw_rect(Rect2(-6, -88, 13, 14), SKIN_SH)
	var torso := PackedVector2Array([Vector2(-25, -72), Vector2(-8, -79), Vector2(10, -79), Vector2(27, -71),
		Vector2(22, -32), Vector2(18, 8), Vector2(-17, 8), Vector2(-22, -32)])
	draw_colored_polygon(torso, c)
	draw_colored_polygon(PackedVector2Array([Vector2(-25, -72), Vector2(-15, -71), Vector2(-11, -30),
		Vector2(-8, 8), Vector2(-17, 8), Vector2(-22, -32)]), c.darkened(0.25))
	draw_colored_polygon(PackedVector2Array([Vector2(-8, -79), Vector2(10, -79), Vector2(1, -64)]), SKIN)
	draw_polyline(PackedVector2Array([Vector2(-9, -79), Vector2(1, -63), Vector2(11, -79)]), c2, 2.0)
	draw_line(Vector2(-22, -33), Vector2(22, -33), c2.darkened(0.1), 1.0)
	draw_string(font_b, Vector2(-20, -38), str(player.num), HORIZONTAL_ALIGNMENT_CENTER, 44, 26, c2)


func _draw_head(hair: Color) -> void:
	draw_circle(Vector2(0, -102), 23.0, hair)
	draw_circle(Vector2(3, -99), 18.5, SKIN)
	draw_colored_polygon(PackedVector2Array([Vector2(-14, -96), Vector2(20, -98), Vector2(11, -82),
		Vector2(2, -79), Vector2(-9, -86)]), SKIN)
	draw_circle(Vector2(-12, -97), 4.0, SKIN_SH)
	_eye(Vector2(3, -99), 1.0)
	_eye(Vector2(15, -99), 0.78)
	draw_line(Vector2(-3, -108), Vector2(7, -105), hair, 2.2)
	draw_line(Vector2(12, -105), Vector2(19, -108), hair, 2.2)
	draw_circle(Vector2(17, -91), 2.6, Color(1, 0.45, 0.45, 0.35))
	if t > T_IMP - 0.05 and t < T_IMP + 0.7:
		_set_xf_local(Vector2(10, -87), Vector2(1.0, 1.25))
		draw_circle(Vector2.ZERO, 2.8, Color("7a2a32"))
		_restore()
	else:
		draw_line(Vector2(7, -87), Vector2(13, -88), Color("a2525a"), 1.3)


var _saved := Transform2D.IDENTITY


func _set_xf_local(at: Vector2, scl: Vector2) -> void:
	_saved = _xf
	draw_set_transform_matrix(_xf * Transform2D(0.0, scl, 0.0, at))


func _restore() -> void:
	draw_set_transform_matrix(_saved)


func _eye(c: Vector2, sx: float) -> void:
	_set_xf_local(c, Vector2(sx, 1.35))
	draw_circle(Vector2.ZERO, 3.2, Color("1d1626"))
	draw_circle(Vector2(0, 0.8), 1.8, Color("4a3b78"))
	draw_circle(Vector2(0.9, -1.2), 1.0, Color.WHITE)
	_restore()


func _draw_bangs(hair: Color, c1: Color) -> void:
	draw_colored_polygon(PackedVector2Array([
		Vector2(-21, -100), Vector2(-22, -114), Vector2(-12, -125), Vector2(2, -128), Vector2(16, -123),
		Vector2(24, -111), Vector2(23, -98), Vector2(18, -106), Vector2(14, -99), Vector2(9, -108),
		Vector2(4, -101), Vector2(-2, -110), Vector2(-8, -101), Vector2(-13, -108)]), hair)
	draw_colored_polygon(PackedVector2Array([Vector2(-20, -104), Vector2(-14, -104), Vector2(-12, -84), Vector2(-17, -88)]), hair)
	# 헤어밴드
	draw_line(Vector2(-22, -113), Vector2(22, -116), c1, 3.0)
	draw_line(Vector2(-6, -126), Vector2(10, -124), hair.lightened(0.35), 1.2)


func _draw_ponytail(hair: Color, c1: Color) -> void:
	var o := Vector2(-16, -112)
	var pts := PackedVector2Array()
	for v in [Vector2(0, 0), Vector2(-8, -8), Vector2(-26, -4), Vector2(-42, 12), Vector2(-50, 36),
			Vector2(-40, 27), Vector2(-30, 19), Vector2(-14, 10)]:
		pts.append(o + Vector2(v))
	draw_colored_polygon(pts, hair)
	draw_circle(o, 3.6, c1)


func _draw_arm(shoulder: Vector2, a1: float, a2: float, jersey: Color, trim: Color, near: bool) -> void:
	var pts := _arm_points(shoulder, a1, a2)
	var elbow: Vector2 = pts[0]
	var hand: Vector2 = pts[1]
	var skin := SKIN if near else SKIN_SH
	draw_line(shoulder, elbow, skin, 11.0)
	draw_line(elbow, hand, skin, 10.0)
	draw_circle(elbow, 5.2, skin)
	draw_circle(hand, 6.6, skin)
	var sl := shoulder + (elbow - shoulder) * 0.4
	draw_line(shoulder, sl, jersey if near else jersey.darkened(0.25), 14.0)
	draw_line(sl - (elbow - shoulder).normalized() * 1.5, sl, trim, 14.0)
	draw_circle(shoulder, 7.0, jersey if near else jersey.darkened(0.25))


func _draw_ball(hit: Vector2) -> void:
	var start: Vector2
	var vel: Vector2
	match kind:
		"BLOCK":
			start = Vector2(280, 40)
			vel = Vector2(300, 520)
		"DIG":
			start = Vector2(260, 0)
			vel = Vector2(140, -520)
		_:
			start = hit + Vector2(40, -64)
			vel = Vector2(840, 430)
	var p: Vector2
	if t < T_IMP:
		p = start.lerp(hit, smoothstep(0.1, T_IMP, t))
	else:
		p = hit + vel * (t - T_IMP)
		for i in range(1, 7):
			var q := hit + vel * maxf(0.0, t - T_IMP - i * 0.012)
			draw_circle(q, 8.0 - i, Color(1, 1, 0.6, 0.3 - i * 0.04))
	draw_circle(p, 8.5, C_BALL)
	var spin := t * 14.0
	draw_arc(p, 5.5, spin, spin + 2.0, 10, C_BALL2, 3.0)
	draw_arc(p, 5.5, spin + 3.2, spin + 4.6, 10, C_BALL2, 3.0)
	draw_arc(p, 8.5, 0.0, TAU, 20, Color(0, 0, 0, 0.45), 1.0)


func _draw_text(c1: Color) -> void:
	# 이름 플레이트
	var py := 142.0 if kind != "DIG" else 100.0
	var px := lerpf(270.0, 126.0, smoothstep(0.15, 0.45, t))
	draw_colored_polygon(PackedVector2Array([Vector2(px + 8, py), Vector2(px + 150, py),
		Vector2(px + 142, py + 32), Vector2(px, py + 32)]), Color(0.04, 0.05, 0.09, 0.88))
	draw_colored_polygon(PackedVector2Array([Vector2(px + 8, py), Vector2(px + 13, py),
		Vector2(px + 5, py + 32), Vector2(px, py + 32)]), c1)
	draw_string(font_b, Vector2(px + 14, py + 17), player.name, HORIZONTAL_ALIGNMENT_LEFT, 128, 14, Color.WHITE)
	var info := "#%d  %s  ·  %s" % [player.num, POS_KR.get(player.pos, ""), team.short]
	draw_string(font, Vector2(px + 14, py + 28), info, HORIZONTAL_ALIGNMENT_LEFT, 128, 8, Color(1, 1, 1, 0.75))
	# 기술명 (임팩트에 맞춰 쾅)
	if t >= T_IMP:
		var e := t - T_IMP
		var s := 1.0 + 0.9 * exp(-e * 14.0)
		var label: String = LABEL.get(kind, "NICE!")
		var fs := 22 if label.length() > 8 else 28
		draw_set_transform_matrix(Transform2D(-0.1, Vector2(s, s), -0.25, Vector2(176, 36)))
		draw_string_outline(font_b, Vector2(-90, 0), label, HORIZONTAL_ALIGNMENT_CENTER, 180, fs, 7, Color(0.06, 0.05, 0.1))
		draw_string(font_b, Vector2(-90, 0), label, HORIZONTAL_ALIGNMENT_CENTER, 180, fs, Color("ffe14d"))
		draw_set_transform_matrix(Transform2D.IDENTITY)
		var sub: String = SUB.get(kind, "")
		var sa := clampf(e / 0.15, 0.0, 1.0)
		draw_string_outline(font_b, Vector2(136, 58), sub, HORIZONTAL_ALIGNMENT_CENTER, 110, 11, 5, Color(0.06, 0.05, 0.1, sa))
		draw_string(font_b, Vector2(136, 58), sub, HORIZONTAL_ALIGNMENT_CENTER, 110, 11, Color(1, 1, 1, sa))
