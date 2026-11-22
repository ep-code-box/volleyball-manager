extends Node2D
## 듀얼 스크린 (NDS 레이아웃): 위 256x192 = TV 중계, 아래 256x192 = 정보·조작.
##
## 실행 인자 (godot ... -- <인자>)
##   --speed=4          시작 배속
##   --demo-cut=SPIKE   시작 0.5초 뒤 컷신 하나 재생 (SPIKE / ACE / BLOCK / DIG)
##   --seed=123         고정 시드

const TeamDB := preload("res://scripts/data/team_db.gd")
const MatchEngine := preload("res://scripts/sim/match_engine.gd")
const BroadcastView := preload("res://scripts/view/broadcast_view.gd")
const Cutscene := preload("res://scripts/view/cutscene.gd")
const BottomPanel := preload("res://scripts/ui/bottom_panel.gd")

var font: SystemFont
var font_b: SystemFont
var view
var cut
var panel
var engine
var teams: Array = []
var seed_val := 0
var auto_order := false   # 테스트용: 결정 순간이 오면 1.5초 뒤 첫 카드 선택


func _ready() -> void:
	var names := PackedStringArray(["Apple SD Gothic Neo", "AppleGothic", "Noto Sans CJK KR", "Noto Sans KR", "Malgun Gothic", "sans-serif"])
	font = SystemFont.new()
	font.font_names = names
	font_b = SystemFont.new()
	font_b.font_names = names
	font_b.font_weight = 800

	view = BroadcastView.new()
	add_child(view)
	cut = Cutscene.new()
	cut.z_index = 10
	cut.visible = false
	cut.font = font
	cut.font_b = font_b
	add_child(cut)
	panel = BottomPanel.new()
	panel.position = Vector2(0, 192)
	panel.size = Vector2(256, 192)
	panel.z_index = 20
	add_child(panel)
	panel.setup(font, font_b)

	view.point_scored.connect(panel.add_log)
	view.highlight.connect(_on_highlight)
	view.match_over.connect(func(): panel.set_match_over(true))
	cut.finished.connect(_on_cut_finished)
	panel.speed_changed.connect(func(s): view.speed = s)
	panel.cut_toggled.connect(func(on): view.cut_enabled = on)
	panel.skip_pressed.connect(_on_skip)
	panel.restart_pressed.connect(_new_match)
	view.decision_needed.connect(_on_decision)
	panel.order_chosen.connect(func(card): view.resolve_decision(card))

	var demo := ""
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--seed="):
			seed_val = int(a.substr(7))
		elif a.begins_with("--demo-cut="):
			demo = a.substr(11)
		elif a == "--auto-order":
			auto_order = true
	_new_match()
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--speed="):
			view.speed = float(a.substr(8))
	if demo != "":
		get_tree().create_timer(0.5).timeout.connect(func(): _on_highlight(demo, 0, 1))


func _new_match() -> void:
	if cut.active:
		cut.stop()
	teams = TeamDB.build_teams()
	engine = MatchEngine.new(teams, seed_val)
	panel.bind(engine, teams)
	panel.add_log("경기 시작  %s vs %s" % [teams[0].name, teams[1].name])
	for t in teams:
		panel.add_log("  %s %s 감독 — %s" % [t.short, t.coach.name, t.coach.style_text()])
	view.setup(engine, font, font_b)


func _on_highlight(kind: String, t: int, pi: int) -> void:
	cut.play(kind, teams[t], teams[t].roster[pi])
	panel.show_card(t, pi, kind)


func _on_decision(d: Dictionary) -> void:
	if cut.active:
		cut.stop()
	panel.hide_card()
	panel.show_decision(d)
	if auto_order:
		get_tree().create_timer(1.5).timeout.connect(func(): panel._choose(0))


func _on_cut_finished() -> void:
	panel.hide_card()
	view.resume_from_cut()


func _on_skip() -> void:
	if cut.active:
		cut.stop()
		panel.hide_card()
	panel.hide_decision()
	view.skip_set()
