extends Node2D
## PC(Godot) 판: NDS 판 게임 코드(nds/source)를 GDExtension(bin/libspike.dylib)으로 그대로 돌린다.
## 이 스크립트는 화면 두 장을 보여 주고 키보드·마우스를 NDS 입력으로 바꿔 넘기기만 한다.
## 게임 내용을 고치려면 nds/source 를 고치고 `make -C native` (NDS 롬과 PC 판이 같이 바뀐다).
##
## 조작: 방향키 · Z=A · X=B · S=X · A=Y · Q=L · W=R · Enter=START · Shift=SELECT · 아래 화면 클릭=터치
## 타이틀의 "가로 화면/세로 화면" 단추나 V 키로 배치를 바꾼다 (PC 는 창 모양만 바꿔도 따라간다). 가로 경기는 중계만 보이고 화면을 누르거나 Tab 이면 감독 화면이 나온다
## 시험용 인자: --turn=1200,1500 (그 프레임에 돌리기) --tap=0.9:0.95@1300,… (창에서 그 비율 자리를 누르기) --size=1600x720 (가로 창 크기)
## 실행 인자: --land --port (저장된 배치 대신) --scale=3 (위 화면 해상도 배수 1~4) --seed=123 --soft (예전 소프트웨어 그리기) --flat (선수를 NDS 판과 같은 그림으로)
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
var scale_k := 0                      # 위 화면을 몇 배로 그리나. 0 이면 화면 크기에 맞춘다 (작게 그려 늘리면 외곽선이 계단처럼 깨진다)
const ACTOR_K := 3                    # 선수 칸은 이 배율이면 넉넉하다 (5배는 맥에서 한 장이 60% 느려졌다, 2026-12-28)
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
var land := false        # 가로 모드 (scripts/mobile_layout.gd)
var state := 0           # core.frame 이 돌려준 값
var hud_w := 256
var pad_open := false    # 가로 경기에서 감독 화면을 꺼냈나
var over_t := 0.0        # 경기가 끝난 지 몇 초: 결과를 먼저 보여 주고 메뉴를 꺼낸다
var pad_t := 0.0         # 나온 정도 0~1
var pad_close := false
var press := 0           # 누르고 있는 손가락: 0 없음 1 감독 화면 2 바깥 (떼기 전까지 감독 화면으로 넘기지 않는다)
var tab_prev := false
var v_prev := false
var test_turns: Array[int] = []
var test_taps := {}
var test_at := Vector2(-1, -1)
var land_size := Vector2(1280, 720)
var size_hold := 0       # 창 크기를 코드가 바꾼 직후에는 창 모양으로 배치를 고르지 않는다
const LAYOUT_FILE := "user://screen.cfg"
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
	var forced := 0      # --land 1, --port 2
	for a in OS.get_cmdline_user_args():
		if a == "--mobile-layout":
			mobile = true
		elif a.begins_with("--size="):
			land_size = Vector2(float(a.split("=")[1].split("x")[0]), float(a.split("x")[1]))
		elif a.begins_with("--tap="):
			for t in a.split("=")[1].split(","):
				test_taps[int(t.split("@")[1])] = Vector2(float(t.split(":")[0]), float(t.split("@")[0].split(":")[1]))
		elif a.begins_with("--turn="):
			for t in a.split("=")[1].split(","):
				test_turns.append(int(t))
		elif a == "--land":
			forced = 1
		elif a == "--port":
			forced = 2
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
			var names := {"A": NDS_A, "B": NDS_B, "X": NDS_X, "START": NDS_START, "DOWN": NDS_DOWN, "UP": NDS_UP, "SELECT": NDS_SELECT, "LEFT": NDS_LEFT, "RIGHT": NDS_RIGHT, "L": NDS_L, "Y": NDS_Y, "LY": NDS_L | NDS_Y, "LX": NDS_L | NDS_X}
			for kv in a.split("=")[1].split(","):
				var p := kv.split("@")
				test_keys[int(p[1])] = names.get(p[0], 0)
	core = ClassDB.instantiate("SpikeCore")
	if core == null:
		push_error("SpikeCore 를 못 불러왔다: make -C native 로 bin/libspike.dylib 를 만들어야 한다")
		return
	if OS.get_name() == "Android":
		var save_bytes := ProjectSettings.globalize_path("user://save.dat").to_utf8_buffer()
		save_bytes.append(0)
		core.save_path(save_bytes)
	land = gpu and (forced == 1 or (forced == 0 and _saved_land()))
	if scale_k < 1:
		var dot := DisplayServer.screen_get_size()
		scale_k = clampi(ceili(minf(dot.x, dot.y) / 192.0), 3, 6 if OS.get_name() != "Android" else 5) if gpu else 3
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
	get_viewport().size_changed.connect(_window_changed)
	_apply_layout()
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
	layer_buf.resize((256 + 456) * 192 * 4 + 20)
	if not flat:
		actors = preload("res://scripts/players3d.gd").new()
		add_child(actors)   # 위 화면보다 먼저 그려지게 먼저 붙인다
		if actors.setup(57.0 * ACTOR_K):
			core.models(1)
		else:
			push_warning("3D 선수 재료(assets/player3d)가 없어 그림으로 그린다")
			actors.queue_free()
			actors = null
	if actors:
		cut = preload("res://scripts/cut3d.gd").new()
		add_child(cut)
		if not cut.setup(core, actors, Vector2i(384 * maxi(ACTOR_K, scale_k - 1), 288 * maxi(ACTOR_K, scale_k - 1))):
			cut.queue_free()
			cut = null
	top_vp = SubViewport.new()
	top_vp.size = Vector2i(256 * scale_k, 192 * scale_k)
	top_vp.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	top_vp.disable_3d = true
	add_child(top_vp)
	var world := Node2D.new()
	world.scale = Vector2(scale_k, scale_k)
	world.name = "World"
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
	var hw := layer_buf.decode_s32(L + 16)
	var hud_img := Image.create_from_data(hw, 192, false, Image.FORMAT_RGBA8, layer_buf.slice(L + 20, L + 20 + hw * 192 * 4))
	if hw == hud_w:
		hud_tex.update(hud_img)
	else:
		hud_tex.set_image(hud_img)
		hud_w = hw
		# 관중석 그림은 256 폭이라 넓은 중계에서는 양옆을 거울처럼 이어 붙인다
		crowd_spr.region_enabled = hw > 256
		crowd_spr.region_rect = Rect2(-256, 0, 768, 192)
		crowd_spr.texture_repeat = CanvasItem.TEXTURE_REPEAT_MIRROR if hw > 256 else CanvasItem.TEXTURE_REPEAT_DISABLED
	# 감독 화면이 나와 있으면 중계를 왼쪽으로 밀어, 남은 자리 한가운데서 경기가 보이게 한다 (점수판은 제자리)
	var push := 0.0
	if land and hw > 256:
		push = roundf((mobile_layout.court.end.x - mobile_layout.bottom.position.x) / mobile_layout.court.size.x * hw * 0.5)
	(mesh_inst.get_parent() as Node2D).position.x = ((mobile_layout.wide - 256) * 0.5 - push) * scale_k
	hud_spr.position.x = (256 - hw) / 2.0 + push
	back_rect.color = Color8(layer_buf[L], layer_buf[L + 1], layer_buf[L + 2])
	var cz := layer_buf.decode_float(L + 4)
	var cx := layer_buf.decode_float(L + 8)
	var cy := layer_buf.decode_float(L + 12)
	crowd_spr.scale = Vector2(cz, cz)            # 관중석 텍셀 (x, y) 는 화면 (x - cx)·cz 에
	crowd_spr.position = Vector2((-cx - (256.0 if hw > 256 else 0.0)) * cz, -cy * cz)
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
		var m := get_local_mouse_position() if test_taps.is_empty() else test_at
		if land and _wide():
			if press == 0:
				press = 1 if pad_t > 0.95 and mobile_layout.bottom.has_point(m) else 2
				if press == 2 and pad_t == 0.0 and mobile_layout.turn.has_point(m):
					_turn()
				elif press == 2:
					_toggle_pad()
			if press == 1:
				tp = mobile_layout.touch(m)
				touching = tp.x >= 0
		elif mobile or land:
			if press == 0:
				press = 1
				if not land and _turn_shown() and mobile_layout.turn.has_point(m):
					press = 2
					_turn()
			if press == 1:
				tp = mobile_layout.touch(m)
				touching = tp.x >= 0
		elif press == 0 and _turn_shown() and mobile_layout.turn.has_point(m):
			press = 2
			_turn()
		elif press != 2 and Rect2(Vector2(0, SCREEN.y), SCREEN).has_point(m):
			press = 1
			touching = true
			tp = Vector2i(int(m.x * 256.0 / SCREEN.x), int((m.y - SCREEN.y) * 192.0 / SCREEN.y))
	else:
		press = 0
	if pad_close:      # 바깥을 눌러 닫을 때 열려 있던 작전판도 같이 닫는다
		down |= NDS_B
		pad_close = false
	state = core.frame(down, held, tp.x, tp.y, (1 if touching else 0) | (el << 1))
	in_match = (state & 1) != 0
	if state & 32:
		_turn()
	if land:
		_slide_pad(el / 60.0)


func _turn_shown() -> bool:
	return gpu and in_match and not (state & 16)


## 가로에서 중계를 화면 가득 보여 주는 때
func _wide() -> bool:
	return in_match


## 감독 화면을 꺼내거나 넣는다. 지시 카드처럼 꼭 골라야 할 때는 넣지 않는다
func _toggle_pad() -> void:
	if state & 4 or state & 16 or over_t > 2.5:
		return
	if pad_open or state & 8:
		pad_open = false
		pad_close = (state & 8) != 0
	else:
		pad_open = true


func _slide_pad(dt: float) -> void:
	if not _wide():
		pad_open = false
		pad_t = 0.0
		mobile_layout.side_by_side()
		return
	over_t = over_t + dt if state & 64 else 0.0
	var on := (pad_open or over_t > 2.5 or (state & 12) != 0) and not (state & 16)
	pad_t = move_toward(pad_t, 1.0 if on else 0.0, dt / 0.18)
	mobile_layout.slide(1.0 - pow(1.0 - pad_t, 3.0))


func _saved_land() -> bool:
	if OS.get_name() == "iOS" or not shots.is_empty():
		return false
	var c := ConfigFile.new()
	c.load(LAYOUT_FILE)
	return c.get_value("screen", "land", not mobile)      # 처음에는 PC 는 가로, 휴대폰은 세로


func _turn() -> void:
	if not gpu:
		return
	_set_land(not land)
	_apply_layout()


func _set_land(on: bool) -> void:
	land = on
	if not shots.is_empty():
		return
	var c := ConfigFile.new()
	c.set_value("screen", "land", land)
	c.save(LAYOUT_FILE)
	press = 2      # 단추를 누른 손가락이 바뀐 화면을 또 누르지 않게


## PC: 창을 길쭉하게 줄이면 세로, 넓히면 가로
func _window_changed() -> void:
	var s := get_window().size
	if not mobile and gpu and size_hold == 0 and s.x > 0 and (s.x > s.y * 1.15) != land:
		_set_land(s.x > s.y * 1.15)
		_scale_mode()
	_update_mobile_layout()


func _scale_mode() -> void:
	var w := get_window()
	w.content_scale_aspect = Window.CONTENT_SCALE_ASPECT_EXPAND if land or mobile else Window.CONTENT_SCALE_ASPECT_KEEP
	w.content_scale_size = Vector2i(1024, 576) if land else Vector2i(512, 768)


func _apply_layout() -> void:
	var w := get_window()
	size_hold = 30
	_scale_mode()
	if OS.get_name() == "Android":
		DisplayServer.screen_set_orientation(DisplayServer.SCREEN_SENSOR_LANDSCAPE if land else DisplayServer.SCREEN_PORTRAIT)
	elif w.mode == Window.MODE_WINDOWED and DisplayServer.get_name() != "headless":
		var use := DisplayServer.screen_get_usable_rect(w.current_screen)
		var dot := maxf(1.0, DisplayServer.screen_get_scale(w.current_screen)) if OS.get_name() == "macOS" else 1.0
		var want := (land_size if land else Vector2(512, 768)) * (dot if land else 1.0)
		want *= minf(1.0, minf(use.size.x * 0.95 / want.x, use.size.y * 0.92 / want.y))
		w.size = Vector2i(want)
		w.position = use.position + (use.size - Vector2i(want)) / 2
	_update_mobile_layout()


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
	for f in test_taps:
		if frame_no == f or frame_no == f + 6:
			var ev := InputEventMouseButton.new()
			ev.button_index = MOUSE_BUTTON_LEFT
			ev.pressed = frame_no == f
			ev.position = Vector2(get_window().size) * test_taps[f]
			ev.global_position = ev.position
			Input.parse_input_event(ev)
			test_at = get_viewport_rect().size * test_taps[f]
	var tab := Input.is_physical_key_pressed(KEY_TAB)
	if tab and not tab_prev and land and _wide():
		_toggle_pad()
	tab_prev = tab
	var v := Input.is_physical_key_pressed(KEY_V)
	if (v and not v_prev) or frame_no in test_turns:
		_turn()
	v_prev = v
	size_hold = maxi(size_hold - 1, 0)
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
	if land and gpu and top_vp and bot_tex:
		_draw_land()
		return
	if gpu and top_vp:
		draw_texture_rect(top_vp.get_texture(), mobile_layout.top if mobile else Rect2(Vector2.ZERO, SCREEN), false)
	elif top_tex:
		draw_texture_rect(top_tex, mobile_layout.top if mobile else Rect2(Vector2.ZERO, SCREEN), false)
	if bot_tex:
		draw_texture_rect(bot_tex, mobile_layout.bottom if mobile else Rect2(Vector2(0, SCREEN.y), SCREEN), false)
	if _turn_shown():
		_draw_turn()



const NAVY := Color(0.043, 0.063, 0.133)


## 가로: 중계(또는 나란한 두 장) 위에 감독 화면과 단추
func _draw_land() -> void:
	var tex := top_vp.get_texture()
	var k := float(scale_k)
	var mid := Rect2((mobile_layout.wide - 256) * 0.5 * k, 0, 256 * k, 192 * k)      # 256 폭으로 그린 가운데
	var court: Rect2 = mobile_layout.court
	if not _wide():
		draw_rect(get_viewport_rect(), NAVY)      # 글이 많은 화면이라 뒤에는 아무것도 깔지 않는다
		draw_texture_rect_region(tex, mobile_layout.top, mid)
		draw_texture_rect(bot_tex, mobile_layout.bottom, false)
		return
	if state & 16 or hud_w == 256:      # 컷신은 원래 비율로
		_backdrop(tex, mid)
		var size := Vector2(256, 192) * (court.size.y / 192.0)
		draw_texture_rect_region(tex, Rect2(court.position + Vector2((court.size.x - size.x) * 0.5, 0), size), mid)
		return
	draw_texture_rect(tex, court, false)
	var pad: Rect2 = mobile_layout.bottom
	if pad_t > 0.0:
		draw_rect(court, Color(NAVY, 0.35 * pad_t))      # 고르는 동안 코트는 한 걸음 물러난다
		draw_rect(Rect2(pad.position - Vector2(2, 2), pad.size + Vector2(2, 2)), Color.WHITE)
		draw_texture_rect(bot_tex, pad, false)
		if not (state & 4) and over_t <= 2.5:      # 꼭 골라야 할 때는 닫을 수 없다
			var c: Rect2 = mobile_layout.close
			_plate(c)
			for d in [Vector2(1, 1), Vector2(1, -1)]:
				draw_line(c.get_center() - d * c.size * 0.16, c.get_center() + d * c.size * 0.16, Color.WHITE, c.size.x * 0.07, true)
		return
	var tw := state >> 8      # 숨어 있어도 알림 글은 보여 준다 (아래 화면의 그 상자만 떼어 온다)
	if tw > 0:
		var u := court.size.y / 192.0
		draw_texture_rect_region(bot_tex, Rect2(court.position + Vector2(court.size.x * 0.5 - tw * 0.5 * u, 26 * u), Vector2(tw, 14) * u), Rect2(128 - tw / 2, 150, tw, 14))
	var b: Rect2 = mobile_layout.button
	var ink := _plate(b)
	for i in 3:
		draw_rect(Rect2(b.position + b.size * Vector2(0.27, 0.29 + 0.175 * i), b.size * Vector2(0.46, 0.07)), ink)
	_draw_turn()


## 남는 자리: 검게 비우지 않고 지금 그림을 크게, 아주 어둡게 깐다
func _backdrop(tex: Texture2D, src: Rect2) -> void:
	var a := get_viewport_rect()
	var s := Rect2(src.position + Vector2(0, src.size.y * 0.2), Vector2(src.size.x, src.size.x * a.size.y / a.size.x))
	draw_texture_rect_region(tex, a, s, Color(0.2, 0.22, 0.32))


## 단추 판: 점수판과 같은 사선. 평소에는 흐리고 마우스를 올리면 또렷해진다. 그 위에 그릴 색을 돌려준다
func _plate(r: Rect2) -> Color:
	var on := not mobile and r.has_point(get_local_mouse_position())
	var e := r.size.x * 0.14
	draw_colored_polygon(PackedVector2Array([r.position + Vector2(e, 0), Vector2(r.end.x, r.position.y), r.end - Vector2(e, 0), Vector2(r.position.x, r.end.y)]), Color(0.17, 0.2, 0.38, 0.95) if on else Color(NAVY, 0.7))
	return Color(1, 1, 1, 1.0 if on else 0.8)


## 돌리기 단추: 누르면 될 모양을 그린다 (세로는 위아래 두 장, 가로는 넓은 한 장)
func _draw_turn() -> void:
	var t: Rect2 = mobile_layout.turn
	var ink := _plate(t)
	var w := t.size.x * 0.055
	if land:
		draw_rect(Rect2(t.position + t.size * Vector2(0.34, 0.2), t.size * Vector2(0.32, 0.6)), ink, false, w)
		draw_line(t.position + t.size * Vector2(0.34, 0.5), t.position + t.size * Vector2(0.66, 0.5), ink, w)
	else:
		draw_rect(Rect2(t.position + t.size * Vector2(0.2, 0.31), t.size * Vector2(0.6, 0.38)), ink, false, w)


func _update_mobile_layout() -> void:
	var area := get_viewport_rect()
	if OS.get_name() == "Android":
		var safe := DisplayServer.get_display_safe_area()
		var window_size := Vector2(get_window().size)
		if safe.size.x > 0 and safe.size.y > 0 and window_size.x > 0 and window_size.y > 0:
			var ratio := area.size / window_size
			area = Rect2(Vector2(safe.position) * ratio, Vector2(safe.size) * ratio).intersection(area)
	if not mobile and not land:
		area = Rect2(0, 0, 512, 768)
	mobile_layout.update(area, land)
	core.wide(mobile_layout.wide, 1 if land else 0)
	if top_vp:
		top_vp.size = Vector2i(mobile_layout.wide * scale_k, 192 * scale_k)
		var pad: float = (mobile_layout.wide - 256) * 0.5
		top_vp.get_node("World").position.x = pad * scale_k
		back_rect.position.x = -pad
		back_rect.size.x = mobile_layout.wide * 2      # 왼쪽으로 밀릴 때도 비지 않게
	queue_redraw()
