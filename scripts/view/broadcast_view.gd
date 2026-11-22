extends Node2D
## TV 중계 화면 (상단 256x192).
## V리그 중계 메인 앵글: 관중석 쪽 사이드라인 높은 곳에서 코트를 내려다보는 카메라.
## 네트가 화면 가운데 세로로 서고, 팀0이 왼쪽·팀1이 오른쪽. 카메라는 공을 따라 좌우로 팬한다.
## 엔진이 만든 비트 목록을 재생만 한다.

const ME := preload("res://scripts/sim/match_engine.gd")

signal point_scored(text: String)
signal highlight(kind: String, team: int, pi: int)
signal match_over
signal decision_needed(d: Dictionary)

const W := 256.0
const H := 192.0
const CAM_Z := -10.7     # 가까운 사이드라인(z=0) 바깥 10.7m
const CAM_H := 11.9
const CAM_PITCH := 38.0  # 내려다보는 각도(도)
const FOCAL := 240.0
const CX := 128.0
const CY := 113.0
const JUMP_DUR := 0.62
const JUMP_H := 0.85

const C_BG := Color("121625")
const C_FLOOR := Color("1f5f86")
const C_COURT := Color("de7a3a")
const C_FRONT := Color("e88c4c")
const C_LINE := Color(1, 1, 1, 0.92)
const C_SKIN := Color("f1c7a5")
const C_SHORTS := Color("1c1c28")
const C_BALL := Color("f6d743")
const C_BALL2 := Color("2f6fd6")
const C_HUD := Color(0.04, 0.05, 0.09, 0.88)
const C_GOLD := Color("ffd166")

var engine
var teams: Array = []
var font: Font
var font_b: Font

var cos_t := 0.0
var sin_t := 0.0
var cam_x := 0.0
var time := 0.0
var speed := 1.0
var cut_enabled := true

var phase := "idle"   # setup / play / cut / after / setbreak / end
var phase_t := 0.0
var toss_t := -1.0
var rally: Dictionary = {}
var beats: Array = []
var bi := 0
var bt := 0.0
var ball := Vector3(0, 1, 4.5)
var ball_from := Vector3.ZERO
var bounce_from := Vector3.ZERO
var bounce_to := Vector3.ZERO
var trail: Array = []
var pl: Array = [{}, {}]
var caption := ""
var caption_team := -1
var caption_t := 99.0
var cheer := 0.0
var since_hl := 99
var pending: Dictionary = {}
var banner: Array = []
var crowd: Array = []
var crowd_col: Array = []
var point_tag := ""
var point_tag_team := -1
var timeout_team := -1
var decision: Dictionary = {}
var caption_gold := false
var timeout_text := ""


func setup(e, f: Font, fb: Font) -> void:
	engine = e
	teams = e.teams
	font = f
	font_b = fb
	var th := deg_to_rad(CAM_PITCH)
	cos_t = cos(th)
	sin_t = sin(th)
	_make_crowd()
	pl = [{}, {}]
	since_hl = 99
	banner = []
	pending = {}
	_prepare_rally(true)
	phase = "setup"
	phase_t = 0.0
	toss_t = -1.0


# ─────────────────────────────── 진행 ───────────────────────────────

func _process(delta: float) -> void:
	time += delta
	caption_t += delta
	cheer = maxf(0.0, cheer - delta * 0.6)
	if phase == "cut" or phase == "idle" or phase == "end":
		queue_redraw()
		return
	var dt := delta * speed
	phase_t += dt
	_update_players(dt)
	match phase:
		"setup":
			_update_setup(dt)
		"play":
			_update_play(dt)
		"after":
			ball = _arc(bounce_from, bounce_to, 0.9, clampf(phase_t / 0.55, 0.0, 1.0))
			if phase_t >= 1.5:
				_after_done()
		"timeout":
			if phase_t >= 3.4:
				_end_timeout()
		"setbreak":
			if phase_t >= 3.2:
				banner = []
				_prepare_rally(true)
				phase = "setup"
				phase_t = 0.0
				toss_t = -1.0
	var pb := proj(ball)
	trail.push_front(Vector2(pb.x, pb.y))
	if trail.size() > 6:
		trail.pop_back()
	cam_x = lerpf(cam_x, clampf(ball.x * 0.6, -4.5, 4.5), 1.0 - exp(-dt * 2.0))
	queue_redraw()


func resume_from_cut() -> void:
	if phase == "cut":
		phase = "play"


func _prepare_rally(teleport: bool) -> void:
	rally = engine.sim_rally()
	beats = rally["beats"]
	bi = 0
	bt = 0.0
	var s: int = rally["serving"]
	var newpl: Array = [{}, {}]
	for t in 2:
		var lineup: Dictionary = rally["lineup"][t]
		var homes := _formation(t, lineup, s)
		for pos in lineup:
			var pi: int = lineup[pos]
			var st: Dictionary
			if pl[t].has(pi) and not teleport:
				st = pl[t][pi]
			else:
				st = {"pos": homes[pi], "run": false, "to": Vector3.ZERO, "spd": 0.0, "hold": 0.0}
				if not teleport:
					st["pos"] = Vector3(homes[pi].x, 0.0, -1.5)   # 리베로 교대: 사이드에서 입장
			st["home"] = homes[pi]
			st["run"] = false
			st["jt"] = -1.0
			st["jd"] = -1.0
			newpl[t][pi] = st
	pl = newpl
	var server: int = rally["server"]
	var sp: Vector3 = rally["serve_pos"]
	pl[s][server]["home"] = sp
	if teleport:
		pl[s][server]["pos"] = sp
		ball = sp + Vector3(0, 1.1, 0)
	point_tag = engine.point_state()
	point_tag_team = engine.point_team()


func _formation(t: int, lineup: Dictionary, s: int) -> Dictionary:
	var homes := {}
	for pos in lineup:
		var pi: int = lineup[pos]
		var role: String = teams[t].roster[pi].pos
		var v: Vector2 = ME.BASE[pos]
		if t != s:   # 리시브 대형
			if pos in [2, 3, 4]:
				if role == "OH":
					v = Vector2(5.0, v.y)
				elif role == "S":
					v = Vector2(1.0, 2.2)
				else:
					v = Vector2(1.3, v.y)
			elif role == "S":
				v = Vector2(3.0, 1.8)
			else:
				v = Vector2(6.6, v.y)
		elif pos in [2, 3, 4]:
			v = Vector2(1.1, v.y)
		homes[pi] = ME.world(t, v.x, v.y)
	return homes


func _set_rally_homes() -> void:
	for t in 2:
		var lineup: Dictionary = rally["lineup"][t]
		for pos in lineup:
			var pi: int = lineup[pos]
			var v: Vector2 = ME.BASE[pos]
			pl[t][pi]["home"] = ME.world(t, v.x, v.y)


func _update_setup(dt: float) -> void:
	var s: int = rally["serving"]
	var server: int = rally["server"]
	var srv: Dictionary = pl[s][server]
	var sp: Vector3 = rally["serve_pos"]
	if toss_t < 0.0:
		ball = srv["pos"] + Vector3(0, 1.1, 0)
		var dist: float = srv["pos"].distance_to(sp)
		if phase_t > 0.5 and (dist < 0.25 or phase_t > 2.6):
			toss_t = 0.0
			srv["pos"] = sp
		return
	# 서브 루틴 (공 튕기기) → 토스 → 런업·점프 (스타일마다 다름)
	var style: String = rally["serve_style"]
	var c: Vector3 = rally["serve_contact"]
	var rt: float = int(rally["routine"]) * 0.42
	var tdur := 0.8 if style == "spike" else (0.62 if style == "jfloat" else 0.5)
	var prev := toss_t
	toss_t += dt
	if toss_t < rt:
		var u := fmod(toss_t, 0.42) / 0.42
		ball = sp + Vector3(0, 1.05 - 0.95 * sin(u * PI), 0)
		return
	var tpeak := 5.2 if style == "spike" else (3.9 if style == "jfloat" else 3.0)
	ball = _arc(sp + Vector3(0, 1.1, 0), c, tpeak, clampf((toss_t - rt) / tdur, 0.0, 1.0))
	if style != "float" and prev < rt and toss_t >= rt:
		_run(s, server, Vector3(c.x, 0.0, c.z), tdur * 0.8)
	var jump_at := rt + tdur - 0.32
	if style != "float" and prev < jump_at and toss_t >= jump_at:
		srv["jt"] = 0.0
	if toss_t >= rt + tdur:
		toss_t = -1.0
		phase = "play"
		phase_t = 0.0
		_set_rally_homes()
		_start_beat(0)


func _update_play(dt: float) -> void:
	var b: Dictionary = beats[bi]
	bt += dt
	var dur: float = b["dur"]
	var u := clampf(bt / dur, 0.0, 1.0)
	ball = _arc(ball_from, b["to"], b["peak"], u)
	var wob: float = b.get("wobble", 0.0)
	if wob > 0.0:   # 무회전 플로터: 공이 흔들리며 날아온다
		var env := 4.0 * u * (1.0 - u)
		ball.z += sin(u * 11.0) * wob * env
		ball.y += sin(u * 17.0) * wob * 0.5 * env
	if bt >= dur:
		bi += 1
		if bi >= beats.size():
			_finish_rally()
		else:
			_start_beat(bi)


func _start_beat(i: int) -> void:
	var b: Dictionary = beats[i]
	bt = 0.0
	if b.has("from"):
		ball = b["from"]
	ball_from = ball
	var dur: float = b["dur"]
	var to: Vector3 = b["to"]
	if i + 1 < beats.size():
		var nb: Dictionary = beats[i + 1]
		var nt: int = nb["t"]
		var np: int = nb["p"]
		# 다음에 공을 만질 선수가 낙하지점으로 달려간다
		if np >= 0 and nb["k"] != "block" and nb["k"] != "touch" and pl[nt].has(np):
			_run(nt, np, Vector3(to.x, 0.0, to.z), dur)
			if nb["k"] == "attack" and to.y > 2.0:
				pl[nt][np]["jd"] = maxf(0.0, dur - 0.34)
		# 블로커가 네트 앞으로 붙어서 점프
		if nb["k"] == "attack":
			var blk: Array = nb["blk"]
			var n := blk.size()
			for k in n:
				var bteam: int = blk[k][0]
				var bpi: int = blk[k][1]
				if not pl[bteam].has(bpi):
					continue
				var bx := -0.45 if bteam == 0 else 0.45
				var bz := clampf(to.z + (k - (n - 1) * 0.5) * 0.8, 0.3, 8.7)
				_run(bteam, bpi, Vector3(bx, 0.0, bz), dur * 0.9)
				pl[bteam][bpi]["jd"] = maxf(0.0, dur - 0.22)
	for m in b["moves"]:
		if pl[m[0]].has(m[1]):
			_run(m[0], m[1], m[2], dur * 1.3)
	var txt: String = b["txt"]
	if txt != "":
		_caption(txt, b["t"])
	if b["hl"] != "" and cut_enabled and _hl_ok(b):
		since_hl = 0
		phase = "cut"
		highlight.emit(b["hl"], b["t"], b["p"])


func _hl_ok(b: Dictionary) -> bool:
	var prio: float = b["hlp"]
	var clutch := point_tag != ""
	if clutch:
		prio += 2.0
	if prio < 4.2:
		return false
	return since_hl >= 4 or clutch


func _finish_rally() -> void:
	var last: Dictionary = beats[beats.size() - 1]
	var dir: Vector3 = last["to"] - ball_from
	dir.y = 0.0
	if dir.length() < 0.01:
		dir = Vector3(1, 0, 0)
	bounce_from = Vector3(ball.x, 0.0, ball.z)
	bounce_to = bounce_from + dir.normalized() * 2.2
	var w: int = rally["winner"]
	var info: Dictionary = engine.apply_point(w)
	pending = info
	cheer = 1.0
	_caption("%s 득점 · %s" % [teams[w].short, rally["summary"]], w)
	point_scored.emit(_log_text(rally, info))
	timeout_team = -1
	decision = {}
	if not info["set_end"]:
		_handle_events(engine.coach_decisions())
		decision = engine.check_decision()
		if decision.is_empty():
			_prepare_rally(false)   # 결정이 걸려 있으면 다음 랠리는 지시를 받은 뒤 계산
	phase = "after"
	phase_t = 0.0
	since_hl += 1


func _after_done() -> void:
	if pending.get("match_end", false):
		_to_end()
	elif pending.get("set_end", false):
		_to_setbreak()
	elif not decision.is_empty():
		_to_decide()
	elif timeout_team >= 0:
		_to_timeout()
	else:
		phase = "setup"
		phase_t = 0.0
		toss_t = -1.0
	pending = {}


func _handle_events(ev: Array) -> void:
	for e in ev:
		point_scored.emit("  ▷ %s %s" % [teams[e["team"]].short, e["text"]])
		if e["type"] == "timeout":
			timeout_team = e["team"]
			timeout_text = e["text"]
		elif e["type"] == "sub" or e["type"] == "scout":
			_caption("%s %s" % [teams[e["team"]].short, e["text"]], e["team"])
		elif e["type"] == "order":
			_caption(e["text"], e["team"])
			caption_gold = true
			cheer = 1.0


func _huddle(t: int) -> void:
	var i := 0
	for pi in pl[t]:
		var ang := i * TAU / 7.0
		pl[t][pi]["home"] = Vector3((-6.0 if t == 0 else 6.0) + cos(ang) * 0.9, 0.0, -2.6 + sin(ang) * 0.6)
		pl[t][pi]["run"] = false
		i += 1


## 플레이어 결정 순간: 중계를 멈추고 아래 화면에 지시 카드
func _to_decide() -> void:
	phase = "decide"
	phase_t = 0.0
	var h: int = engine.human
	if decision["kind"] == "timeout":
		_huddle(h)
		banner = ["작전 타임", "%s · %s 감독" % [teams[h].name, teams[h].coach.name], "아래 화면에서 지시를 고르세요"]
	else:
		banner = [str(decision["title"]).split(" — ")[0], "벤치 사인을 보낼 때", "아래 화면에서 지시를 고르세요"]
	decision_needed.emit(decision)


func resolve_decision(card: Dictionary) -> void:
	if phase != "decide":
		return
	engine.apply_order(engine.human, card)
	point_scored.emit("  ▶ 지시 · %s" % card["title"])
	_caption("지시 · %s" % card["title"], engine.human)
	caption_gold = true
	banner = []
	decision = {}
	_prepare_rally(false)
	phase = "setup"
	phase_t = 0.0
	toss_t = -1.0


## 작전타임: 해당 팀이 벤치 앞에 모인다
func _to_timeout() -> void:
	phase = "timeout"
	phase_t = 0.0
	var t := timeout_team
	_huddle(t)
	var c: VBCoach = teams[t].coach
	banner = ["작전 타임", "%s · %s 감독" % [teams[t].name, c.name], c.style_text()]


func _end_timeout() -> void:
	banner = []
	var s: int = rally["serving"]
	for t in 2:
		var homes := _formation(t, rally["lineup"][t], s)
		for pi in homes:
			if pl[t].has(pi):
				pl[t][pi]["home"] = homes[pi]
	pl[s][rally["server"]]["home"] = rally["serve_pos"]
	timeout_team = -1
	phase = "setup"
	phase_t = 0.0
	toss_t = -1.0


func _to_setbreak() -> void:
	phase = "setbreak"
	phase_t = 0.0
	var n: int = engine.set_scores.size()
	var last: Array = engine.set_scores[n - 1]
	banner = [
		"%d세트 종료" % n,
		"%s  %d : %d  %s" % [teams[0].short, last[0], last[1], teams[1].short],
		"세트 스코어 %d : %d" % [engine.sets[0], engine.sets[1]],
	]


func _to_end() -> void:
	phase = "end"
	var w: int = engine.winner
	var m: Array = engine.mvp()
	var mp: VBPlayer = teams[m[0]].roster[m[1]]
	banner = [
		"경기 종료",
		"%s 승리" % teams[w].name,
		"세트 스코어 %d : %d" % [engine.sets[0], engine.sets[1]],
		"MVP  %s  %d득점" % [mp.name, mp.st["pts"]],
	]
	match_over.emit()


## 남은 세트를 즉시 계산
func skip_set() -> void:
	if phase == "end" or phase == "idle":
		return
	if phase == "after" and pending.get("set_end", false):
		_after_done()
		return
	timeout_team = -1
	if phase == "decide":
		decision = {}
		banner = []
	if phase in ["setup", "play", "cut"]:
		_apply_quick(rally)
	var cur: int = engine.set_no
	while not engine.finished and engine.set_no == cur:
		_apply_quick(engine.sim_rally())
	pending = {}
	if engine.finished:
		_to_end()
	else:
		_to_setbreak()


func _apply_quick(r: Dictionary) -> void:
	var info: Dictionary = engine.apply_point(r["winner"])
	point_scored.emit(_log_text(r, info))
	if not info["set_end"]:
		for e in engine.coach_decisions():
			point_scored.emit("  ▷ %s %s" % [teams[e["team"]].short, e["text"]])


func _log_text(r: Dictionary, info: Dictionary) -> String:
	var a: int
	var b: int
	if info["set_end"]:
		var last: Array = engine.set_scores[engine.set_scores.size() - 1]
		a = last[0]
		b = last[1]
	else:
		a = engine.score[0]
		b = engine.score[1]
	var w: int = r["winner"]
	var summ: String = r["summary"]
	var s := "%2d:%-2d %s %s" % [a, b, teams[w].short, summ]
	if summ.ends_with("범실"):
		s = "%2d:%-2d %s 득점 (상대 %s)" % [a, b, teams[w].short, summ]
	if info["set_end"]:
		s += "  ▶%d세트 끝" % engine.set_scores.size()
	return s


func _caption(text: String, team: int) -> void:
	caption_gold = false
	caption = text
	caption_team = team
	caption_t = 0.0


func _run(t: int, pi: int, target: Vector3, dur: float) -> void:
	var st: Dictionary = pl[t][pi]
	var d: float = st["pos"].distance_to(target)
	st["to"] = target
	st["run"] = true
	st["spd"] = clampf(d / maxf(dur * 0.85, 0.12), 2.5, 14.0)
	st["hold"] = 0.7


func _update_players(dt: float) -> void:
	for t in 2:
		for pi in pl[t]:
			var st: Dictionary = pl[t][pi]
			if st["jd"] > -0.5:
				st["jd"] -= dt
				if st["jd"] <= 0.0:
					st["jt"] = 0.0
					st["jd"] = -1.0
			if st["jt"] >= 0.0:
				st["jt"] += dt
				if st["jt"] >= JUMP_DUR:
					st["jt"] = -1.0
			var pos: Vector3 = st["pos"]
			var target: Vector3 = st["to"] if st["run"] else st["home"]
			var spd: float = st["spd"] if st["run"] else 3.2
			var diff := target - pos
			diff.y = 0.0
			var dist := diff.length()
			var step := spd * dt
			if dist <= step:
				pos = Vector3(target.x, 0.0, target.z)
				if st["run"]:
					st["hold"] -= dt
					if st["hold"] <= 0.0:
						st["run"] = false
			else:
				pos += diff / dist * step
			st["pos"] = pos


func _arc(a: Vector3, c: Vector3, peak: float, t: float) -> Vector3:
	var p := a.lerp(c, t)
	var h := maxf(0.0, peak - (a.y + c.y) * 0.5)
	p.y = lerpf(a.y, c.y, t) + 4.0 * h * t * (1.0 - t)
	return p


# ─────────────────────────────── 투영 ───────────────────────────────

func _depth(p: Vector3) -> float:
	return (p.z - CAM_Z) * cos_t - (p.y - CAM_H) * sin_t


## 월드 → 화면. 반환 (sx, sy, 1m당 픽셀)
func proj(p: Vector3) -> Vector3:
	var dz := p.z - CAM_Z
	var dy := p.y - CAM_H
	var depth := maxf(dz * cos_t - dy * sin_t, 0.5)
	var vert := dz * sin_t + dy * cos_t
	var k := FOCAL / depth
	return Vector3(CX + (p.x - cam_x) * k, CY - vert * k, k)


func _p2(p: Vector3) -> Vector2:
	var v := proj(p)
	return Vector2(v.x, v.y)


func _line3(a: Vector3, b: Vector3, col: Color, w: float = 1.0) -> void:
	draw_line(_p2(a), _p2(b), col, w)


func _quad(a: Vector3, b: Vector3, c: Vector3, d: Vector3, col: Color) -> void:
	draw_colored_polygon(PackedVector2Array([_p2(a), _p2(b), _p2(c), _p2(d)]), col)


# ─────────────────────────────── 그리기 ───────────────────────────────

func _make_crowd() -> void:
	crowd.clear()
	crowd_col.clear()
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var palette := [teams[0].color, teams[1].color, Color("e8e8ee"), Color("3a3f55"),
		Color("c99a7a"), Color("23263a"), teams[0].color]
	var y := 0.0
	var row := 0
	while y < H:
		var x := 1.6 if row % 2 == 1 else 0.0
		while x < W:
			crowd.append(Vector3(x + rng.randf_range(-0.5, 0.5), y + rng.randf_range(-0.4, 0.4), rng.randf() * TAU))
			var col: Color = palette[rng.randi_range(0, palette.size() - 1)]
			crowd_col.append(col.darkened(rng.randf_range(0.15, 0.55)))
			x += 3.2
		y += 3.3
		row += 1


func _draw() -> void:
	if engine == null:
		return
	draw_rect(Rect2(0, 0, W, H), C_BG)
	_draw_crowd()
	_draw_floor()
	_draw_shadows()
	_draw_objects()
	_draw_hud()


func _draw_crowd() -> void:
	var amp := 0.3 + cheer * 1.4
	var freq := 4.0 + cheer * 7.0
	for i in crowd.size():
		var c: Vector3 = crowd[i]
		var y := c.y - absf(sin(time * freq + c.z)) * amp
		draw_rect(Rect2(c.x, y, 2.3, 2.5), crowd_col[i])


func _draw_floor() -> void:
	# 프리존 바닥
	_quad(Vector3(-40, 0, -5), Vector3(40, 0, -5), Vector3(40, 0, 13), Vector3(-40, 0, 13), C_FLOOR)
	# 건너편 광고 보드 (엔드 쪽 관중석은 화면 밖)
	var board := Color("0d1020")
	_quad(Vector3(-40, 0, 13), Vector3(40, 0, 13), Vector3(40, 0.9, 13), Vector3(-40, 0.9, 13), board)
	var bp := proj(Vector3(0, 0.62, 13))
	var bcol: Color = (teams[int(time / 4.0) % 2].color as Color).lightened(0.25)
	draw_string(font_b, Vector2(bp.x - 60, bp.y), "V-STAR LEAGUE  ·  여자부", HORIZONTAL_ALIGNMENT_CENTER, 120, 6, bcol)
	# 코트
	_quad(Vector3(-9, 0, 0), Vector3(9, 0, 0), Vector3(9, 0, 9), Vector3(-9, 0, 9), C_COURT)
	_quad(Vector3(-3, 0, 0), Vector3(3, 0, 0), Vector3(3, 0, 9), Vector3(-3, 0, 9), C_FRONT)
	# 라인
	_line3(Vector3(-9, 0, 0), Vector3(9, 0, 0), C_LINE)
	_line3(Vector3(-9, 0, 9), Vector3(9, 0, 9), C_LINE)
	_line3(Vector3(-9, 0, 0), Vector3(-9, 0, 9), C_LINE)
	_line3(Vector3(9, 0, 0), Vector3(9, 0, 9), C_LINE)
	_line3(Vector3(0, 0, -0.3), Vector3(0, 0, 9.3), C_LINE)
	_line3(Vector3(-3, 0, 0), Vector3(-3, 0, 9), C_LINE, 0.8)
	_line3(Vector3(3, 0, 0), Vector3(3, 0, 9), C_LINE, 0.8)


func _ellipse(center: Vector2, rx: float, ry: float, col: Color) -> void:
	draw_set_transform(center, 0.0, Vector2(1.0, ry / rx))
	draw_circle(Vector2.ZERO, rx, col)
	draw_set_transform_matrix(Transform2D.IDENTITY)


func _draw_shadows() -> void:
	for t in 2:
		for pi in pl[t]:
			var pos: Vector3 = pl[t][pi]["pos"]
			var f := proj(Vector3(pos.x, 0, pos.z))
			_ellipse(Vector2(f.x, f.y), 0.36 * f.z, 0.13 * f.z, Color(0, 0, 0, 0.32))
	if phase != "setbreak":
		var g := proj(Vector3(ball.x, 0, ball.z))
		var a := clampf(0.45 - ball.y * 0.06, 0.12, 0.45)
		_ellipse(Vector2(g.x, g.y), 0.16 * g.z, 0.06 * g.z, Color(0, 0, 0, a))


func _draw_objects() -> void:
	# 카메라 반대편(네트 너머) 물체 → 네트 → 카메라 쪽 물체 순서. 각 그룹 안은 먼 것부터.
	var items := []
	var cam_side := -1.0 if cam_x < 0.0 else 1.0
	for t in 2:
		for pi in pl[t]:
			var pp: Vector3 = pl[t][pi]["pos"]
			items.append([_side_key(pp.x, cam_side), _depth(pp), 0, t, pi])
	items.append([1, 0.0, 2, 0, 0])
	if phase != "setbreak":
		items.append([_side_key(ball.x, cam_side), _depth(ball) - 0.05, 1, 0, 0])
	items.sort_custom(func(a, b): return a[0] < b[0] if a[0] != b[0] else a[1] > b[1])
	for it in items:
		match it[2]:
			0:
				_draw_player(it[3], it[4])
			1:
				_draw_ball()
			2:
				_draw_net()


func _side_key(x: float, cam_side: float) -> int:
	return 2 if x * cam_side > 0.0 else 0


func _draw_net() -> void:
	var nh: float = ME.NET_H
	for z in [-0.7, 9.7]:
		_line3(Vector3(0, 0, z), Vector3(0, nh + 0.2, z), Color("c9ccd6"), 1.6)
	_quad(Vector3(0, nh, 0), Vector3(0, nh, 9), Vector3(0, nh - 1, 9), Vector3(0, nh - 1, 0), Color(0.04, 0.05, 0.08, 0.5))
	for i in range(1, 30):
		var z := i * 0.3
		_line3(Vector3(0, nh, z), Vector3(0, nh - 1, z), Color(1, 1, 1, 0.13), 0.5)
	_line3(Vector3(0, nh - 0.5, 0), Vector3(0, nh - 0.5, 9), Color(1, 1, 1, 0.13), 0.5)
	_line3(Vector3(0, nh, -0.7), Vector3(0, nh, 9.7), Color.WHITE, 1.7)
	_line3(Vector3(0, nh - 1, 0), Vector3(0, nh - 1, 9), Color(1, 1, 1, 0.6), 0.8)
	for z in [0.0, 9.0]:
		for s in 8:
			var y0 := nh - 0.2 + s * 0.13
			var col := Color("e63946") if s % 2 == 0 else Color.WHITE
			_line3(Vector3(0, y0, z), Vector3(0, y0 + 0.13, z), col, 1.1)


func _draw_player(t: int, pi: int) -> void:
	var st: Dictionary = pl[t][pi]
	var pos: Vector3 = st["pos"]
	var jt: float = st["jt"]
	var jy := 0.0
	if jt >= 0.0:
		jy = sin(jt / JUMP_DUR * PI) * JUMP_H
	var f := proj(Vector3(pos.x, jy, pos.z))
	var k := f.z
	var x := f.x
	var y := f.y
	var data: VBPlayer = teams[t].roster[pi]
	var hgt := 1.72 * k * float(data.height) / 180.0
	var w := 0.44 * k
	var lib: bool = data.pos == "L"
	var jersey: Color = teams[t].libero_color if lib else teams[t].color
	var trim: Color = teams[t].color2
	var hair: Color = teams[t].hair
	var hip := y - hgt * 0.46
	var leg_w := maxf(1.0, w * 0.3)
	# 다리 · 무릎보호대 · 신발
	draw_line(Vector2(x - w * 0.22, y), Vector2(x - w * 0.2, hip), C_SKIN, leg_w)
	draw_line(Vector2(x + w * 0.22, y), Vector2(x + w * 0.2, hip), C_SKIN, leg_w)
	var knee := y - hgt * 0.25
	draw_line(Vector2(x - w * 0.22, knee - hgt * 0.035), Vector2(x - w * 0.21, knee + hgt * 0.035), C_SHORTS, leg_w * 1.15)
	draw_line(Vector2(x + w * 0.22, knee - hgt * 0.035), Vector2(x + w * 0.21, knee + hgt * 0.035), C_SHORTS, leg_w * 1.15)
	draw_rect(Rect2(x - w * 0.42, y - hgt * 0.035, w * 0.84, hgt * 0.04), Color("f2f2f2"))
	# 반바지 · 유니폼
	draw_rect(Rect2(x - w * 0.5, hip - hgt * 0.1, w, hgt * 0.13), C_SHORTS)
	var top := y - hgt * 0.8
	draw_rect(Rect2(x - w * 0.55, top, w * 1.1, hip - hgt * 0.08 - top), jersey)
	draw_rect(Rect2(x - w * 0.55, top, w * 1.1, maxf(0.6, hgt * 0.03)), trim)
	# 팔
	var sh := top + hgt * 0.04
	var arm_w := maxf(1.0, w * 0.24)
	if jt >= 0.0:
		draw_line(Vector2(x - w * 0.55, sh), Vector2(x - w * 0.72, sh - hgt * 0.36), C_SKIN, arm_w)
		draw_line(Vector2(x + w * 0.55, sh), Vector2(x + w * 0.72, sh - hgt * 0.36), C_SKIN, arm_w)
	else:
		draw_line(Vector2(x - w * 0.55, sh), Vector2(x - w * 0.7, sh + hgt * 0.3), C_SKIN, arm_w)
		draw_line(Vector2(x + w * 0.55, sh), Vector2(x + w * 0.7, sh + hgt * 0.3), C_SKIN, arm_w)
	# 머리 (옆모습: 팀0은 오른쪽, 팀1은 왼쪽을 본다)
	var face := 1.0 if t == 0 else -1.0
	var hr := hgt * 0.085
	var hc := Vector2(x, top - hr * 0.9)
	draw_circle(hc + Vector2(-face * hr * 1.0, hr * 0.1), hr * 0.5, hair)
	draw_circle(hc, hr, hair)
	draw_circle(hc + Vector2(face * hr * 0.3, hr * 0.2), hr * 0.72, C_SKIN)
	# 번호
	if k > 10.0:
		var fs := int(clampf(k * 0.45, 5.0, 11.0))
		draw_string(font_b, Vector2(x - w * 0.55, top + (hip - top) * 0.66), str(data.num),
			HORIZONTAL_ALIGNMENT_CENTER, w * 1.1, fs, trim)


func _draw_ball() -> void:
	var b: Dictionary = beats[bi] if (phase == "play" and bi < beats.size()) else {}
	if b.get("k", "") == "attack":
		for i in range(1, trail.size()):
			var a := 0.35 - i * 0.06
			draw_circle(trail[i], maxf(1.0, 2.2 - i * 0.3), Color(1, 0.95, 0.6, a))
	var f := proj(ball)
	var r := maxf(1.7, 0.17 * f.z)
	var c := Vector2(f.x, f.y)
	draw_circle(c, r, C_BALL)
	var spin := time * 9.0
	draw_arc(c, r * 0.62, spin, spin + 2.2, 8, C_BALL2, maxf(0.6, r * 0.38))
	draw_arc(c, r, 0.0, TAU, 14, Color(0, 0, 0, 0.4), 0.6)


func _draw_hud() -> void:
	# 스코어 버그
	var x0 := 4.0
	var y0 := 4.0
	draw_rect(Rect2(x0, y0, 98, 27), C_HUD)
	for t in 2:
		var yy := y0 + 2.0 + t * 12.5
		var tm: VBTeam = teams[t]
		draw_rect(Rect2(x0 + 2, yy, 3, 10.5), tm.color)
		draw_string(font_b, Vector2(x0 + 8, yy + 9), tm.short, HORIZONTAL_ALIGNMENT_LEFT, -1, 9, Color.WHITE)
		if engine.serving == t and phase != "end":
			draw_circle(Vector2(x0 + 40, yy + 5.2), 1.8, C_BALL)
		draw_rect(Rect2(x0 + 46, yy, 13, 10.5), Color(1, 1, 1, 0.12))
		draw_string(font_b, Vector2(x0 + 46, yy + 9), str(engine.sets[t]), HORIZONTAL_ALIGNMENT_CENTER, 13, 9, C_GOLD)
		draw_string(font_b, Vector2(x0 + 62, yy + 9.5), str(engine.score[t]), HORIZONTAL_ALIGNMENT_RIGHT, 32, 11, Color.WHITE)
	var set_label := "%d세트" % engine.set_no if not engine.finished else "경기 종료"
	draw_rect(Rect2(x0, y0 + 27, 98, 9), Color(1, 1, 1, 0.9))
	draw_string(font_b, Vector2(x0, y0 + 34.5), set_label, HORIZONTAL_ALIGNMENT_CENTER, 98, 7, Color("10131f"))
	if point_tag != "" and phase in ["setup", "play", "cut"] and point_tag_team >= 0:
		var pc: Color = teams[point_tag_team].color
		draw_rect(Rect2(x0, y0 + 37, 98, 10), pc)
		draw_string(font_b, Vector2(x0, y0 + 45), "%s  %s" % [teams[point_tag_team].short, point_tag],
			HORIZONTAL_ALIGNMENT_CENTER, 98, 7, Color.WHITE)
	# LIVE
	draw_rect(Rect2(W - 44, 4, 40, 11), C_HUD)
	var blink := 0.55 + 0.45 * sin(time * 4.0)
	draw_circle(Vector2(W - 37, 9.5), 2.2, Color(1, 0.23, 0.23, blink))
	draw_string(font_b, Vector2(W - 32, 13), "LIVE", HORIZONTAL_ALIGNMENT_LEFT, -1, 8, Color.WHITE)
	if speed > 1.0:
		draw_string(font_b, Vector2(W - 44, 25), "▶▶ x%d" % int(speed), HORIZONTAL_ALIGNMENT_RIGHT, 40, 7, C_GOLD)
	# 하단 자막
	if caption != "" and caption_t < 2.6 and phase != "setbreak" and phase != "end":
		var a := clampf((2.6 - caption_t) / 0.3, 0.0, 1.0)
		var slide := clampf(caption_t / 0.15, 0.0, 1.0)
		var cw := minf(font_b.get_string_size(caption, HORIZONTAL_ALIGNMENT_LEFT, -1, 9).x + 18.0, W)
		var cx := lerpf(-cw, 0.0, slide)
		draw_rect(Rect2(cx, 172, cw, 15), Color(0.04, 0.05, 0.09, 0.82 * a))
		if caption_team >= 0:
			var cc: Color = C_GOLD if caption_gold else teams[caption_team].color
			cc.a = a
			draw_rect(Rect2(cx, 172, 4, 15), cc)
		var tc := C_GOLD if caption_gold else Color.WHITE
		tc.a = a
		draw_string(font_b, Vector2(cx + 9, 183), caption, HORIZONTAL_ALIGNMENT_LEFT, cw - 10, 9, tc)
	# 세트/경기 종료 패널
	if banner.size() > 0:
		var bh := 26.0 + banner.size() * 17.0
		var by := (H - bh) * 0.5
		draw_rect(Rect2(24, by, 208, bh), Color(0.04, 0.05, 0.09, 0.92))
		draw_rect(Rect2(24, by, 104, 3), teams[0].color)
		draw_rect(Rect2(128, by, 104, 3), teams[1].color)
		for i in banner.size():
			var fs := 14 if i == 0 else 10
			var col := C_GOLD if i == 0 else Color.WHITE
			draw_string(font_b, Vector2(24, by + 24 + i * 17), banner[i], HORIZONTAL_ALIGNMENT_CENTER, 208, fs, col)
