extends Node2D
## PC(Godot) 판: NDS 판 게임 코드(nds/source)를 GDExtension(bin/libspike.dylib)으로 그대로 돌린다.
## 이 스크립트는 화면 두 장을 보여 주고 키보드·마우스를 NDS 입력으로 바꿔 넘기기만 한다.
## 게임 내용을 고치려면 nds/source 를 고치고 `make -C native` (NDS 롬과 PC 판이 같이 바뀐다).
##
## 조작: 방향키 · Z=A · X=B · S=X · A=Y · Q=L · W=R · Enter=START · Shift=SELECT · 아래 화면 클릭=터치
## 실행 인자: --scale=3 (위 화면 해상도 배수 1~4) --seed=123 --soft (예전 소프트웨어 그리기) --flat (선수를 NDS 판과 같은 그림으로)
## 선수는 실시간 3D 모델 (scripts/players3d.gd, 2026-12-20 사용자 결정)
##
## 위 화면 그리기 (2026-11-30 맥 최적화): C 본체가 소프트웨어로 칠하던 3D(프레임 시간의 85%)를 GPU 로 옮겼다.
## C 는 삼각형 목록·텍스처 뱅크·팔레트·관중석/HUD 층만 넘기고, 여기서 SubViewport 에 배경 → 관중석 → 3D 메시 → HUD 순서로 그린다.
## 선수 스프라이트(A3I5 색 번호)는 셰이더가 팔레트로 바꾸고 쌍선형으로 읽는다 (소프트웨어 판과 같은 방식)

const NDS_A := 1
const NDS_B := 2
const NDS_SELECT := 4
const NDS_START := 8
const NDS_RIGHT := 16
const NDS_LEFT := 32
const NDS_UP := 64
const NDS_DOWN := 128
const NDS_R := 256
const NDS_L := 512
const NDS_X := 1024
const NDS_Y := 2048
const KEYMAP := {
	KEY_Z: NDS_A, KEY_X: NDS_B, KEY_S: NDS_X, KEY_A: NDS_Y, KEY_Q: NDS_L, KEY_W: NDS_R,
	KEY_ENTER: NDS_START, KEY_SHIFT: NDS_SELECT,
	KEY_UP: NDS_UP, KEY_DOWN: NDS_DOWN, KEY_LEFT: NDS_LEFT, KEY_RIGHT: NDS_RIGHT,
}
const SCREEN := Vector2(512, 384)   # 화면 한 장을 그리는 크기 (NDS 256x192 의 2배)

var mobile := OS.get_name() == "Android"
var mobile_layout = preload("res://scripts/mobile_layout.gd").new()
var core
var scale_k := 3
var top_buf := PackedByteArray()
var bot_buf := PackedByteArray()
var top_tex: ImageTexture
var bot_tex: ImageTexture
var held := 0
var prev := 0
var acc := 0.0
var gpu := true
var test_keys := {}   # 시험용 --keys=DOWN@10,A@20 (프레임 번호에 그 키를 한 번 누름)
var frame_no := 0
var prof := false   # 시험용 --prof: 프레임마다 진행+그리기 준비 시간(마이크로초) 평균·최악을 종료 때 출력
var prof_sum := 0
var prof_max := 0
var prof_n := 0
var in_match := false
var top_vp: SubViewport
var back_rect: ColorRect
var crowd_spr: Sprite2D
var mesh_inst: MeshInstance2D
var hud_spr: Sprite2D
var amesh := ArrayMesh.new()
var mesh_buf := PackedByteArray()
var tex_buf := PackedByteArray()
var layer_buf := PackedByteArray()
var bank_tex: Array[ImageTexture] = []
var pal_tex: ImageTexture
var crowd_tex: ImageTexture
var hud_tex: ImageTexture
var flat := false
var actors: SubViewport
var cut
var sound
var net
var shots := {}   # 시험용 --shot=파일@프레임,…  (그 프레임의 창을 PNG 로 저장, 마지막 것을 찍으면 끝낸다)

const TOP_SHADER := """
shader_type canvas_item;
render_mode blend_premul_alpha, unshaded;
uniform sampler2D bank0 : filter_nearest;
uniform sampler2D bank1 : filter_nearest;
uniform sampler2D pal : filter_nearest;
uniform sampler2D actors : filter_linear;
uniform sampler2D hero : filter_linear_mipmap;      // 하이라이트 주인공 한 칸 (고해상도)
uniform sampler2D cut0 : filter_linear;      // 3D 컷신 선수 (cut3d.gd)
uniform sampler2D cut1 : filter_linear;
uniform vec4 cut_fill[2];                    // 실루엣 색 (a = 켬)
uniform vec4 cut_rim[2];                     // 둘레 띠 색, a = 굵기(256 화면 픽셀)
uniform vec4 cut_shadow[2];
uniform vec2 cut_ofs[2];
vec4 cut_px(int k, vec2 p) {
	if (p.x < 0.0 || p.y < 0.0 || p.x > 1.0 || p.y > 1.0) return vec4(0.0);
	return k == 0 ? textureLod(cut0, p, 0.0) : textureLod(cut1, p, 0.0);
}
float cut_grow(int k, vec2 p, float r) {     // 모습을 r 만큼 부풀린 알파
	float a = cut_px(k, p).a;
	if (r <= 0.0) return a;
	for (int i = 0; i < 16; i++) {
		float t = float(i) * 0.3926991;
		vec2 d = vec2(cos(t) / 256.0, sin(t) / 192.0) * r;
		a = max(a, max(cut_px(k, p + d).a, cut_px(k, p + d * 0.5).a));
	}
	return a;
}
vec4 cut_char(int k, vec2 p) {
	vec4 c = cut_px(k, p);
	if (cut_fill[k].a > 0.5) c = vec4(cut_fill[k].rgb * c.a, c.a);
	float r = cut_rim[k].a;
	if (r > 0.0) c += vec4(cut_rim[k].rgb, 1.0) * cut_grow(k, p, r) * (1.0 - c.a);
	if (cut_shadow[k].a > 0.5) c += vec4(cut_shadow[k].rgb, 1.0) * cut_grow(k, p - cut_ofs[k], r) * (1.0 - c.a);
	return c;
}
vec4 texel(int b, ivec2 p, int row) {
	if (p.x < 0 || p.y < 0 || p.x >= 512 || p.y >= 256) return vec4(0.0);
	int t = int(round((b == 0 ? texelFetch(bank0, p, 0).r : texelFetch(bank1, p, 0).r) * 255.0));
	int a3 = t >> 5;
	if (a3 == 0) return vec4(0.0);
	float a = float(a3) / 7.0;
	vec3 c = texelFetch(pal, ivec2(t & 31, row), 0).rgb;
	return vec4(c * a, a);
}
void fragment() {
	if (UV.x > 900.0) {
		COLOR = cut_char(COLOR.g > 0.75 ? 1 : 0, UV - vec2(1000.0, 0.0));
	} else if (UV.x < 0.0) {
		COLOR = COLOR;   // 단색: 이미 미리 곱한 알파
	} else if (COLOR.b > 0.5) {
		if (COLOR.r > 0.5) {                     // 바닥에 누운 그림자: 모델 모습만 검게, 가장자리는 부드럽게
			float s = 0.0;
			for (int i = 0; i < 9; i++) s += texture(actors, UV + vec2(float(i % 3 - 1), float(i / 3 - 1)) * 0.0022).a;
			COLOR = vec4(vec3(0.07, 0.03, 0.09) * s / 9.0, s / 9.0) * COLOR.a;
		} else COLOR = (COLOR.g > 0.5 ? texture(hero, UV) : texture(actors, UV)) * COLOR.a;   // 3D 모델 한 칸 (이미 미리 곱한 알파)
	} else {
		int row = int(round(COLOR.r * 255.0));
		int b = COLOR.g > 0.5 ? 1 : 0;
		vec2 f = UV - 0.5;
		ivec2 p0 = ivec2(floor(f));
		vec2 t = f - vec2(p0);
		vec4 s = texel(b, p0, row) * (1.0 - t.x) * (1.0 - t.y) + texel(b, p0 + ivec2(1, 0), row) * t.x * (1.0 - t.y)
			+ texel(b, p0 + ivec2(0, 1), row) * (1.0 - t.x) * t.y + texel(b, p0 + ivec2(1, 1), row) * t.x * t.y;
		COLOR = s * COLOR.a;
	}
}
"""


func _ready() -> void:
	get_window().title = "스파이크 매니저"   # 앱 파일 이름은 영문(한글이면 맥 서명이 깨진다), 창 제목만 한글
	var seed_val := randi()
	for a in OS.get_cmdline_user_args():
		if a == "--mobile-layout":
			mobile = true
		elif a.begins_with("--scale="):
			scale_k = int(a.split("=")[1])
		elif a.begins_with("--seed="):
			seed_val = int(a.split("=")[1])
		elif a == "--soft":
			gpu = false
		elif a == "--flat":
			flat = true
		elif a.begins_with("--shot="):
			for kv in a.split("=")[1].split(","):
				shots[int(kv.split("@")[1])] = kv.split("@")[0]
		elif a == "--prof":
			prof = true
		elif a.begins_with("--keys="):
			var names := {"A": NDS_A, "B": NDS_B, "X": NDS_X, "START": NDS_START, "DOWN": NDS_DOWN, "UP": NDS_UP, "LEFT": NDS_LEFT, "RIGHT": NDS_RIGHT, "L": NDS_L, "Y": NDS_Y, "LY": NDS_L | NDS_Y, "LX": NDS_L | NDS_X}
			for kv in a.split("=")[1].split(","):
				var p := kv.split("@")
				test_keys[int(p[1])] = names.get(p[0], 0)
	if mobile:
		get_window().content_scale_aspect = Window.CONTENT_SCALE_ASPECT_EXPAND
		if OS.get_name() == "Android":
			DisplayServer.screen_set_orientation(DisplayServer.SCREEN_PORTRAIT)
		_update_mobile_layout()
		get_viewport().size_changed.connect(_update_mobile_layout)
	core = ClassDB.instantiate("SpikeCore")
	if core == null:
		push_error("SpikeCore 를 못 불러왔다: make -C native 로 bin/libspike.dylib 를 만들어야 한다")
		return
	if OS.get_name() == "Android":
		var save_bytes := ProjectSettings.globalize_path("user://save.dat").to_utf8_buffer()
		save_bytes.append(0)
		core.save_path(save_bytes)
	if gpu:
		core.init(1, seed_val)   # 소프트웨어 그림판은 쓰지 않으니 가장 작게
		core.gpu(1)
		_setup_gpu()
	else:
		scale_k = core.init(scale_k, seed_val)
		top_buf.resize(256 * scale_k * 192 * scale_k * 4)
	bot_buf.resize(256 * 192 * 4)
	sound = preload("res://scripts/sound.gd").new()
	add_child(sound)
	net = preload("res://scripts/net.gd").new()
	net.setup(core)
	add_child(net)
	_step(0)
	if gpu:
		_update_gpu()
	else:
		top_tex = ImageTexture.create_from_image(Image.create_from_data(256 * scale_k, 192 * scale_k, false, Image.FORMAT_RGBA8, top_buf))
	bot_tex = ImageTexture.create_from_image(Image.create_from_data(256, 192, false, Image.FORMAT_RGBA8, bot_buf))
	texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR


func _setup_gpu() -> void:
	mesh_buf.resize(3 * 8 + 8192 * 3 * 32)
	tex_buf.resize(2 * 512 * 256 + 64 * 32 * 4)
	layer_buf.resize(2 * 256 * 192 * 4 + 16)
	if not flat:
		actors = preload("res://scripts/players3d.gd").new()
		add_child(actors)   # 위 화면보다 먼저 그려지게 먼저 붙인다
		if actors.setup(57.0 * scale_k):
			core.models(1)
		else:
			push_warning("3D 선수 재료(assets/player3d)가 없어 그림으로 그린다")
			actors.queue_free()
			actors = null
	if actors:
		cut = preload("res://scripts/cut3d.gd").new()
		add_child(cut)
		if not cut.setup(core, actors, Vector2i(384 * scale_k, 288 * scale_k)):
			cut.queue_free()
			cut = null
	top_vp = SubViewport.new()
	top_vp.size = Vector2i(256 * scale_k, 192 * scale_k)
	top_vp.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	top_vp.disable_3d = true
	add_child(top_vp)
	var world := Node2D.new()
	world.scale = Vector2(scale_k, scale_k)
	top_vp.add_child(world)
	back_rect = ColorRect.new()
	back_rect.size = Vector2(256, 192)
	world.add_child(back_rect)
	crowd_spr = Sprite2D.new()
	crowd_spr.centered = false
	crowd_spr.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
	world.add_child(crowd_spr)
	mesh_inst = MeshInstance2D.new()
	mesh_inst.mesh = amesh
	var mat := ShaderMaterial.new()
	var sh := Shader.new()
	sh.code = TOP_SHADER
	mat.shader = sh
	mesh_inst.material = mat
	world.add_child(mesh_inst)
	hud_spr = Sprite2D.new()
	hud_spr.centered = false
	hud_spr.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
	world.add_child(hud_spr)
	var blank := Image.create(512, 256, false, Image.FORMAT_R8)
	bank_tex = [ImageTexture.create_from_image(blank), ImageTexture.create_from_image(blank)]
	pal_tex = ImageTexture.create_from_image(Image.create(32, 64, false, Image.FORMAT_RGBA8))
	mat.set_shader_parameter("bank0", bank_tex[0])
	mat.set_shader_parameter("bank1", bank_tex[1])
	mat.set_shader_parameter("pal", pal_tex)
	if actors:
		mat.set_shader_parameter("actors", actors.get_texture())
		mat.set_shader_parameter("hero", actors.hero.get_texture())
	if cut:
		mat.set_shader_parameter("cut0", cut.vp[0].get_texture())
		mat.set_shader_parameter("cut1", cut.vp[1].get_texture())
	var empty := Image.create(256, 192, false, Image.FORMAT_RGBA8)
	crowd_tex = ImageTexture.create_from_image(empty)
	hud_tex = ImageTexture.create_from_image(empty)
	crowd_spr.texture = crowd_tex
	hud_spr.texture = hud_tex


func _update_gpu(dt: float = 1.0 / 60.0) -> void:
	if actors:
		actors.update_actors(core, dt)
	if cut:
		cut.update(core, mesh_inst.material)
	# 텍스처 뱅크·팔레트 (바뀌었을 때만)
	if core.read_tex(tex_buf) > 0:
		bank_tex[0].update(Image.create_from_data(512, 256, false, Image.FORMAT_R8, tex_buf.slice(0, 512 * 256)))
		bank_tex[1].update(Image.create_from_data(512, 256, false, Image.FORMAT_R8, tex_buf.slice(512 * 256, 2 * 512 * 256)))
		pal_tex.update(Image.create_from_data(32, 64, false, Image.FORMAT_RGBA8, tex_buf.slice(2 * 512 * 256, 2 * 512 * 256 + 64 * 32 * 4)))
	# 관중석·HUD·배경색·카메라
	core.read_layers(layer_buf)
	var L := 256 * 192 * 4
	crowd_tex.update(Image.create_from_data(256, 192, false, Image.FORMAT_RGBA8, layer_buf.slice(0, L)))
	hud_tex.update(Image.create_from_data(256, 192, false, Image.FORMAT_RGBA8, layer_buf.slice(L, 2 * L)))
	back_rect.color = Color8(layer_buf[2 * L], layer_buf[2 * L + 1], layer_buf[2 * L + 2])
	var cz := layer_buf.decode_float(2 * L + 4)
	var cx := layer_buf.decode_float(2 * L + 8)
	var cy := layer_buf.decode_float(2 * L + 12)
	crowd_spr.scale = Vector2(cz, cz)            # 관중석 텍셀 (x, y) 는 화면 (x - cx)·cz 에
	crowd_spr.position = Vector2(-cx * cz, -cy * cz)
	# 3D 삼각형 목록
	var nbytes: int = core.read_mesh(mesh_buf)
	amesh.clear_surfaces()
	var n := (nbytes - 24) / 32
	if n <= 0:
		return
	var a := 8 + n * 8
	var b := a + 8 + n * 16
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = bytes_to_var(mesh_buf.slice(0, a))
	arrays[Mesh.ARRAY_COLOR] = bytes_to_var(mesh_buf.slice(a, b))
	arrays[Mesh.ARRAY_TEX_UV] = bytes_to_var(mesh_buf.slice(b, b + 8 + n * 8))
	amesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)


func _step(down: int, el: int = 1) -> void:
	var touching := false
	var tp := Vector2i(-1, -1)
	if Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT):
		var m := get_local_mouse_position()
		if mobile:
			tp = mobile_layout.touch(m)
			touching = tp.x >= 0
		elif Rect2(Vector2(0, SCREEN.y), SCREEN).has_point(m):
			touching = true
			tp = Vector2i(int(m.x * 256.0 / SCREEN.x), int((m.y - SCREEN.y) * 192.0 / SCREEN.y))
	in_match = (core.frame(down, held, tp.x, tp.y, (1 if touching else 0) | (el << 1)) & 1) != 0


func _process(delta: float) -> void:
	if core == null:
		return
	held = 0
	frame_no += 1
	for f in test_keys:
		if frame_no >= f and frame_no < f + 6:   # 몇 프레임 누르고 있는다 (진행이 없는 프레임에 눌러 사라지지 않게)
			held |= test_keys[f]
	for k in KEYMAP:
		if Input.is_physical_key_pressed(k):
			held |= KEYMAP[k]
	# NDS 처럼 1/60초 단위로 진행 (창 주사율이 달라도 게임 속도는 같다)
	acc = minf(acc + delta, 4.0 / 60.0)
	# 밀린 프레임은 한 번에 진행하고 한 번만 그린다 (예전엔 최대 4번 따로 진행하며 매번 다시 그려 한 번 밀리면 더 밀렸다)
	var n := 0
	while acc >= 1.0 / 60.0:
		acc -= 1.0 / 60.0
		n += 1
	if n == 0:
		return
	var t0 := Time.get_ticks_usec()
	_step(held & ~prev, n)
	sound.update(core)
	prev = held
	if gpu:
		_update_gpu(n / 60.0)
	else:
		core.read_top(top_buf)
		top_tex.update(Image.create_from_data(256 * scale_k, 192 * scale_k, false, Image.FORMAT_RGBA8, top_buf))
	core.read_bottom(bot_buf)
	if prof and in_match:
		var e := Time.get_ticks_usec() - t0
		prof_sum += e; prof_n += 1; prof_max = maxi(prof_max, e)
	bot_tex.update(Image.create_from_data(256, 192, false, Image.FORMAT_RGBA8, bot_buf))
	queue_redraw()
	for f in shots.keys():
		if frame_no < f:
			continue
		await RenderingServer.frame_post_draw
		get_viewport().get_texture().get_image().save_png(shots[f])
		shots.erase(f)
		if shots.is_empty():
			get_tree().quit()



func _exit_tree() -> void:
	if prof and prof_n > 0:
		print("PROF 평균 %.2fms 최악 %.2fms (%d프레임)" % [prof_sum / 1000.0 / prof_n, prof_max / 1000.0, prof_n])


func _draw() -> void:
	if gpu and top_vp:
		draw_texture_rect(top_vp.get_texture(), mobile_layout.top if mobile else Rect2(Vector2.ZERO, SCREEN), false)
	elif top_tex:
		draw_texture_rect(top_tex, mobile_layout.top if mobile else Rect2(Vector2.ZERO, SCREEN), false)
	if bot_tex:
		draw_texture_rect(bot_tex, mobile_layout.bottom if mobile else Rect2(Vector2(0, SCREEN.y), SCREEN), false)



func _update_mobile_layout() -> void:
	var area := get_viewport_rect()
	if OS.get_name() == "Android":
		var safe := DisplayServer.get_display_safe_area()
		var window_size := Vector2(get_window().size)
		if safe.size.x > 0 and safe.size.y > 0 and window_size.x > 0 and window_size.y > 0:
			var ratio := area.size / window_size
			area = Rect2(Vector2(safe.position) * ratio, Vector2(safe.size) * ratio).intersection(area)
	mobile_layout.update(area)
	queue_redraw()
