extends Control
## 하단 화면 (256x192): 세트 스코어표, 문자중계, 컷신 중 선수 카드, 진행 버튼.

signal speed_changed(s: float)
signal skip_pressed
signal cut_toggled(on: bool)
signal restart_pressed
signal order_chosen(card: Dictionary)

const CAT_COLOR := {"공격": Color("e05a6a"), "수비": Color("4a8fe0"), "서브": Color("3fbf86"), "멘탈": Color("a77be0")}

const POS_KR := {"OH": "아웃사이드 히터", "OP": "아포짓", "MB": "미들 블로커", "S": "세터", "L": "리베로"}
const C_BG := Color("161a28")
const C_DIM := Color(0.75, 0.78, 0.88, 0.55)
const C_GOLD := Color("ffd166")
const STAT_ROWS := [["serve_power", "서브"], ["receive", "리시브"], ["setting", "토스"],
	["spike", "공격"], ["block", "블로킹"], ["dig", "디그"],
	["jump", "점프"], ["stamina", "체력"], ["composure", "클러치"]]

var font: Font
var font_b: Font
var engine
var teams: Array = []
var logs: Array = []
var card_t := -1
var card_pi := -1
var card_kind := ""
var match_over := false
var btn_speed: Array = []
var btn_skip: Button
var btn_cut: Button
var decision: Dictionary = {}
var hover := -1
var deco_t := 0.0


func setup(f: Font, fb: Font) -> void:
	font = f
	font_b = fb
	theme = _make_theme(f)
	var group := ButtonGroup.new()
	var labels := ["1x", "2x", "4x"]
	var speeds := [1.0, 2.0, 4.0]
	for i in 3:
		var b := Button.new()
		b.text = labels[i]
		b.toggle_mode = true
		b.button_group = group
		b.focus_mode = Control.FOCUS_NONE
		b.position = Vector2(4 + i * 33, 166)
		b.size = Vector2(31, 22)
		var sp: float = speeds[i]
		b.pressed.connect(func(): speed_changed.emit(sp))
		add_child(b)
		btn_speed.append(b)
	btn_speed[0].button_pressed = true
	btn_skip = Button.new()
	btn_skip.text = "세트 스킵"
	btn_skip.focus_mode = Control.FOCUS_NONE
	btn_skip.position = Vector2(104, 166)
	btn_skip.size = Vector2(76, 22)
	btn_skip.pressed.connect(_on_skip)
	add_child(btn_skip)
	btn_cut = Button.new()
	btn_cut.text = "컷신 ON"
	btn_cut.toggle_mode = true
	btn_cut.button_pressed = true
	btn_cut.focus_mode = Control.FOCUS_NONE
	btn_cut.position = Vector2(184, 166)
	btn_cut.size = Vector2(68, 22)
	btn_cut.toggled.connect(_on_cut)
	add_child(btn_cut)


func _make_theme(f: Font) -> Theme:
	var th := Theme.new()
	th.default_font = f
	th.default_font_size = 8
	var sb := StyleBoxFlat.new()
	sb.bg_color = Color("262b3f")
	sb.border_color = Color("3e4662")
	sb.set_border_width_all(1)
	sb.set_corner_radius_all(3)
	sb.set_content_margin_all(2)
	var sbh: StyleBoxFlat = sb.duplicate()
	sbh.bg_color = Color("323a55")
	var sbp: StyleBoxFlat = sb.duplicate()
	sbp.bg_color = C_GOLD
	sbp.border_color = C_GOLD.darkened(0.3)
	th.set_stylebox("normal", "Button", sb)
	th.set_stylebox("hover", "Button", sbh)
	th.set_stylebox("pressed", "Button", sbp)
	th.set_stylebox("hover_pressed", "Button", sbp)
	th.set_stylebox("focus", "Button", StyleBoxEmpty.new())
	th.set_color("font_color", "Button", Color("e9ecf5"))
	th.set_color("font_hover_color", "Button", Color.WHITE)
	th.set_color("font_pressed_color", "Button", Color("1b1d29"))
	th.set_color("font_hover_pressed_color", "Button", Color("1b1d29"))
	return th


func bind(e, t: Array) -> void:
	engine = e
	teams = t
	logs.clear()
	card_t = -1
	set_match_over(false)


func add_log(s: String) -> void:
	logs.append(s)
	if logs.size() > 80:
		logs.pop_front()


func show_card(t: int, pi: int, kind: String) -> void:
	card_t = t
	card_pi = pi
	card_kind = kind


func hide_card() -> void:
	card_t = -1


func set_match_over(v: bool) -> void:
	match_over = v
	if btn_skip:
		btn_skip.text = "새 경기" if v else "세트 스킵"


func _on_skip() -> void:
	if match_over:
		restart_pressed.emit()
	else:
		skip_pressed.emit()


func _on_cut(on: bool) -> void:
	btn_cut.text = "컷신 ON" if on else "컷신 OFF"
	cut_toggled.emit(on)


func show_decision(d: Dictionary) -> void:
	decision = d
	hover = -1
	deco_t = 0.0
	card_t = -1


func hide_decision() -> void:
	decision = {}


func _card_rect(i: int) -> Rect2:
	var n: int = decision["cards"].size()
	var w := 78.0
	var gap := 5.0
	var x0 := (256.0 - (n * w + (n - 1) * gap)) * 0.5
	return Rect2(x0 + i * (w + gap), 26, w, 134)


func _choose(i: int) -> void:
	if decision.is_empty() or i < 0 or i >= decision["cards"].size():
		return
	var card: Dictionary = decision["cards"][i]
	decision = {}
	order_chosen.emit(card)


func _gui_input(event: InputEvent) -> void:
	if decision.is_empty():
		return
	if event is InputEventMouseMotion:
		hover = -1
		for i in decision["cards"].size():
			if _card_rect(i).has_point(event.position):
				hover = i
	elif event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		for i in decision["cards"].size():
			if _card_rect(i).has_point(event.position):
				_choose(i)
				accept_event()
				return


func _input(event: InputEvent) -> void:
	if decision.is_empty() or not (event is InputEventKey) or not event.pressed:
		return
	if event.keycode >= KEY_1 and event.keycode <= KEY_3:
		_choose(event.keycode - KEY_1)


func _process(d: float) -> void:
	deco_t += d
	queue_redraw()


func _draw() -> void:
	draw_rect(Rect2(0, 0, 256, 192), C_BG)
	draw_rect(Rect2(0, 0, 256, 2), Color("07080d"))
	if engine == null:
		return
	if not decision.is_empty():
		_draw_decision()
		return
	_draw_table()
	if card_t >= 0:
		_draw_card()
	else:
		_draw_log()


func _draw_table() -> void:
	var cx := 72.0
	draw_string(font, Vector2(8, 14), "SET", HORIZONTAL_ALIGNMENT_LEFT, -1, 7, C_DIM)
	for i in 5:
		draw_string(font, Vector2(cx + i * 25, 14), str(i + 1), HORIZONTAL_ALIGNMENT_CENTER, 23, 7, C_DIM)
	draw_string(font, Vector2(cx + 126, 14), "세트", HORIZONTAL_ALIGNMENT_CENTER, 50, 7, C_DIM)
	for t in 2:
		var y := 18.0 + t * 13.0
		var tc: Color = teams[t].color
		draw_rect(Rect2(4, y, 248, 12), Color(1, 1, 1, 0.04))
		draw_rect(Rect2(4, y, 3, 12), tc)
		draw_string(font_b, Vector2(11, y + 9.5), teams[t].name, HORIZONTAL_ALIGNMENT_LEFT, 60, 8, Color.WHITE)
		if engine.serving == t and not engine.finished:
			draw_circle(Vector2(cx - 4, y + 6), 1.6, C_GOLD)
		for i in 5:
			var txt := ""
			var col := C_DIM
			if i < engine.set_scores.size():
				var ss: Array = engine.set_scores[i]
				txt = str(ss[t])
				col = Color.WHITE if ss[t] > ss[1 - t] else C_DIM
			elif i == engine.set_no - 1 and not engine.finished:
				txt = str(engine.score[t])
				col = C_GOLD
			draw_string(font_b, Vector2(cx + i * 25, y + 9.5), txt, HORIZONTAL_ALIGNMENT_CENTER, 23, 8, col)
		draw_string(font_b, Vector2(cx + 126, y + 10), str(engine.sets[t]), HORIZONTAL_ALIGNMENT_CENTER, 50, 10, C_GOLD)


func _draw_log() -> void:
	draw_string(font_b, Vector2(8, 54), "문자중계", HORIZONTAL_ALIGNMENT_LEFT, -1, 8, C_GOLD)
	draw_line(Vector2(50, 51), Vector2(250, 51), Color(1, 1, 1, 0.08), 1.0)
	var n := mini(logs.size(), 9)
	for i in n:
		var s: String = logs[logs.size() - n + i]
		var a := 0.45 + 0.55 * float(i + 1) / float(n)
		draw_string(font, Vector2(8, 67 + i * 10.6), s, HORIZONTAL_ALIGNMENT_LEFT, 242, 8, Color(0.92, 0.94, 1.0, a))


func _draw_card() -> void:
	var tm: VBTeam = teams[card_t]
	var p: VBPlayer = tm.roster[card_pi]
	var tc: Color = tm.color
	draw_rect(Rect2(6, 46, 244, 116), Color("20253a"))
	draw_rect(Rect2(6, 46, 4, 116), tc)
	draw_string(font_b, Vector2(15, 60), "#%d" % p.num, HORIZONTAL_ALIGNMENT_LEFT, -1, 11, tc.lightened(0.3))
	draw_string(font_b, Vector2(40, 60), p.name, HORIZONTAL_ALIGNMENT_LEFT, 140, 12, Color.WHITE)
	var sub := "%s · %s · %dcm%s · %s · 종합 %d" % [tm.short, POS_KR.get(p.pos, ""), p.height,
		" · 왼손" if p.hand == "L" else "", p.serve_name(), p.ovr()]
	draw_string(font, Vector2(15, 71), sub, HORIZONTAL_ALIGNMENT_LEFT, 230, 7, C_DIM)
	if p.tag != "":
		var tw := font_b.get_string_size(p.tag, HORIZONTAL_ALIGNMENT_LEFT, -1, 7).x + 8
		draw_rect(Rect2(244 - tw, 51, tw, 11), tc)
		draw_string(font_b, Vector2(244 - tw, 59.5), p.tag, HORIZONTAL_ALIGNMENT_CENTER, tw, 7, Color.WHITE)
	# 능력치 3x3
	for i in STAT_ROWS.size():
		var x := 15.0 + (i % 3) * 78.0
		var y := 76.0 + (i / 3) * 11.0
		var v: int = p.get(STAT_ROWS[i][0])
		draw_string(font, Vector2(x, y + 7.5), STAT_ROWS[i][1], HORIZONTAL_ALIGNMENT_LEFT, 30, 7, C_DIM)
		draw_rect(Rect2(x + 30, y + 2, 30, 6), Color(1, 1, 1, 0.08))
		draw_rect(Rect2(x + 30, y + 2, 30.0 * v / 100.0, 6), C_GOLD if v >= 85 else tc.lightened(0.15))
		draw_string(font_b, Vector2(x + 62, y + 8), str(v), HORIZONTAL_ALIGNMENT_LEFT, -1, 7, Color.WHITE)
	# 특성
	var tx := 15.0
	for t in p.traits:
		var tw := font_b.get_string_size(t, HORIZONTAL_ALIGNMENT_LEFT, -1, 7).x + 8
		draw_rect(Rect2(tx, 110, tw, 11), Color(1, 1, 1, 0.1))
		draw_string(font_b, Vector2(tx, 118.5), t, HORIZONTAL_ALIGNMENT_CENTER, tw, 7, C_GOLD)
		tx += tw + 3
	# 습관 (상대가 간파했으면 빨간 표시)
	var opp: VBCoach = teams[1 - card_t].coach
	for hid in p.habits:
		var h: Dictionary = VBPlayer.HABITS[hid]
		var read := opp.knows(card_pi, hid)
		var label: String = ("간파됨 " if read else "습관 ") + str(h["name"])
		var tw := font_b.get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, 7).x + 8
		if tx + tw > 248:
			break
		draw_rect(Rect2(tx, 110, tw, 11), Color("ff6b6b", 0.85) if read else Color(1, 1, 1, 0.16))
		draw_string(font_b, Vector2(tx, 118.5), label, HORIZONTAL_ALIGNMENT_CENTER, tw, 7, Color.WHITE)
		tx += tw + 3
	# 경기 중 상태: 체력 / 자신감
	draw_string(font, Vector2(15, 135), "체력", HORIZONTAL_ALIGNMENT_LEFT, -1, 7, C_DIM)
	draw_rect(Rect2(38, 129, 70, 6), Color(1, 1, 1, 0.08))
	var ec := Color("6fd08c") if p.energy > 60 else (C_GOLD if p.energy > 35 else Color("ff6b6b"))
	draw_rect(Rect2(38, 129, 70.0 * p.energy / 100.0, 6), ec)
	draw_string(font, Vector2(128, 135), "자신감", HORIZONTAL_ALIGNMENT_LEFT, -1, 7, C_DIM)
	draw_rect(Rect2(160, 129, 80, 6), Color(1, 1, 1, 0.08))
	draw_line(Vector2(200, 128), Vector2(200, 136), Color(1, 1, 1, 0.3), 1.0)
	var cw := 40.0 * p.confidence
	var cc := Color("6fd08c") if cw >= 0.0 else Color("ff6b6b")
	draw_rect(Rect2(200 + minf(cw, 0.0), 129, absf(cw), 6), cc)
	var st: Dictionary = p.st
	var line := "오늘  %d득점 · 공격 %d/%d · 블로킹 %d · 서브 %d · 디그 %d" % [st["pts"], st["kill"], st["att"], st["block"], st["ace"], st["dig"]]
	draw_string(font, Vector2(15, 154), line, HORIZONTAL_ALIGNMENT_LEFT, 230, 8, Color(1, 1, 1, 0.85))


func _draw_decision() -> void:
	var h: int = engine.human
	draw_rect(Rect2(0, 2, 256, 20), Color("0d1020"))
	draw_rect(Rect2(0, 2, 4, 20), teams[h].color)
	draw_string(font_b, Vector2(10, 16), decision["title"], HORIZONTAL_ALIGNMENT_LEFT, 170, 9, C_GOLD)
	var left := "작전타임 %d회 남음" % teams[h].timeouts_left if decision["kind"] == "timeout" else "1~3 키 / 탭"
	draw_string(font, Vector2(150, 16), left, HORIZONTAL_ALIGNMENT_RIGHT, 100, 7, C_DIM)
	for i in decision["cards"].size():
		var c: Dictionary = decision["cards"][i]
		var r := _card_rect(i)
		var appear := clampf((deco_t - i * 0.08) / 0.18, 0.0, 1.0)
		r.position.y += (1.0 - appear) * 30.0
		var col: Color = CAT_COLOR.get(c["cat"], Color.GRAY)
		var hot: bool = i == hover
		draw_rect(r, Color("1d2234"))
		draw_rect(Rect2(r.position, Vector2(r.size.x, 14)), col.darkened(0.15))
		draw_string(font_b, r.position + Vector2(5, 10.5), "%d  %s" % [i + 1, c["cat"]], HORIZONTAL_ALIGNMENT_LEFT, -1, 8, Color.WHITE)
		var dur: int = c["dur"]
		draw_string(font, r.position + Vector2(0, 10.5), "즉시" if dur == 0 else ("세트 끝까지" if dur >= 99 else "%d랠리" % dur), HORIZONTAL_ALIGNMENT_RIGHT, r.size.x - 5, 7, Color(1, 1, 1, 0.8))
		_text_block(font_b, r.position + Vector2(5, 28), c["title"], r.size.x - 10, 9, 11.0, 3, Color.WHITE)
		_text_block(font, r.position + Vector2(5, 66), c["desc"], r.size.x - 10, 7, 9.0, 4, Color(0.88, 0.9, 1.0))
		draw_line(r.position + Vector2(5, 106), r.position + Vector2(r.size.x - 5, 106), Color(1, 1, 1, 0.12), 1.0)
		_text_block(font, r.position + Vector2(5, 116), "대신 " + str(c["risk"]), r.size.x - 10, 7, 9.0, 2, Color(1, 0.62, 0.55, 0.9))
		var bc := C_GOLD if hot else col
		draw_rect(r, bc, false, 2.0 if hot else 1.0)


## 한글을 띄어쓰기 단위로 줄바꿈 (기본 줄바꿈은 음절 중간에서 끊는다)
func _text_block(f: Font, pos: Vector2, text: String, width: float, size: int, line_h: float, max_lines: int, col: Color) -> void:
	var lines := []
	var cur := ""
	for w in text.split(" "):
		var t := w if cur == "" else cur + " " + w
		if cur != "" and f.get_string_size(t, HORIZONTAL_ALIGNMENT_LEFT, -1, size).x > width:
			lines.append(cur)
			cur = w
		else:
			cur = t
	if cur != "":
		lines.append(cur)
	for i in mini(lines.size(), max_lines):
		draw_string(f, pos + Vector2(0, i * line_h), lines[i], HORIZONTAL_ALIGNMENT_LEFT, width, size, col)
