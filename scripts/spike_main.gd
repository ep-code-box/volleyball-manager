extends Node2D
## PC(Godot) 판: NDS 판 게임 코드(nds/source)를 GDExtension(bin/libspike.dylib)으로 그대로 돌린다.
## 이 스크립트는 화면 두 장을 보여 주고 키보드·마우스를 NDS 입력으로 바꿔 넘기기만 한다.
## 게임 내용을 고치려면 nds/source 를 고치고 `make -C native` (NDS 롬과 PC 판이 같이 바뀐다).
##
## 조작: 방향키 · Z=A · X=B · S=X · A=Y · Q=L · W=R · Enter=START · Shift=SELECT · 아래 화면 클릭=터치
## 실행 인자: --scale=3 (위 화면 3D 해상도 배수 1~4) --seed=123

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

var core
var scale_k := 3
var top_buf := PackedByteArray()
var bot_buf := PackedByteArray()
var top_tex: ImageTexture
var bot_tex: ImageTexture
var held := 0
var prev := 0
var acc := 0.0


func _ready() -> void:
	get_window().title = "스파이크 매니저"   # 앱 파일 이름은 영문(한글이면 맥 서명이 깨진다), 창 제목만 한글
	var seed_val := randi()
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--scale="):
			scale_k = int(a.split("=")[1])
		elif a.begins_with("--seed="):
			seed_val = int(a.split("=")[1])
	core = ClassDB.instantiate("SpikeCore")
	if core == null:
		push_error("SpikeCore 를 못 불러왔다: make -C native 로 bin/libspike.dylib 를 만들어야 한다")
		return
	scale_k = core.init(scale_k, seed_val)
	top_buf.resize(256 * scale_k * 192 * scale_k * 4)
	bot_buf.resize(256 * 192 * 4)
	_step(0)
	top_tex = ImageTexture.create_from_image(Image.create_from_data(256 * scale_k, 192 * scale_k, false, Image.FORMAT_RGBA8, top_buf))
	bot_tex = ImageTexture.create_from_image(Image.create_from_data(256, 192, false, Image.FORMAT_RGBA8, bot_buf))
	texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR


func _step(down: int) -> void:
	var touching := false
	var tp := Vector2i(-1, -1)
	if Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT):
		var m := get_local_mouse_position()
		if m.y >= SCREEN.y and m.x >= 0 and m.x < SCREEN.x:
			touching = true
			tp = Vector2i(int(m.x * 256.0 / SCREEN.x), int((m.y - SCREEN.y) * 192.0 / SCREEN.y))
	core.frame(down, held, tp.x, tp.y, 1 if touching else 0)


func _process(delta: float) -> void:
	if core == null:
		return
	held = 0
	for k in KEYMAP:
		if Input.is_physical_key_pressed(k):
			held |= KEYMAP[k]
	# NDS 처럼 1/60초 단위로 진행 (창 주사율이 달라도 게임 속도는 같다)
	acc = minf(acc + delta, 4.0 / 60.0)
	var stepped := false
	while acc >= 1.0 / 60.0:
		acc -= 1.0 / 60.0
		_step(held & ~prev)
		prev = held
		stepped = true
	if not stepped:
		return
	core.read_top(top_buf)
	core.read_bottom(bot_buf)
	top_tex.update(Image.create_from_data(256 * scale_k, 192 * scale_k, false, Image.FORMAT_RGBA8, top_buf))
	bot_tex.update(Image.create_from_data(256, 192, false, Image.FORMAT_RGBA8, bot_buf))
	queue_redraw()


func _draw() -> void:
	if top_tex:
		draw_texture_rect(top_tex, Rect2(Vector2.ZERO, SCREEN), false)
	if bot_tex:
		draw_texture_rect(bot_tex, Rect2(Vector2(0, SCREEN.y), SCREEN), false)
