extends RefCounted
## 랠리 단위 매치 시뮬레이터. 화면과 분리된 순수 로직 (나중에 NDS/C 포팅 기준).
##
## 판단 주체
##   선수(VBPlayer)  : rating() 으로 체력·자신감·압박·특성이 반영된 능력치, 공격 코스 성향, 기복
##   감독(VBCoach)   : 서브 전략·목표, 템포, 에이스 의존, 블로킹 전술, 작전타임, 교체, 상대 분석
##   코치진          : 팀 보너스 (VBTeam.staff_bonus)
##
## 좌표계 (미터)
##   x : 코트 길이 방향 -9 ~ 9. 팀0 = x<0 (화면 왼쪽), 팀1 = x>0 (화면 오른쪽), 네트는 x=0
##   z : 코트 폭 0 ~ 9 (0 = 카메라 쪽 사이드라인)
## 팀 프레임: d = 네트로부터 거리, zf = 그 팀 기준 오른쪽 사이드라인부터 거리
##
## sim_rally() 는 랠리를 '비트(beat)' 목록으로 만든다. 비트 하나 = 공이 한 번 날아가는 구간.

const SET_POINTS := 25
const LAST_SET_POINTS := 15
const NET_H := 2.24

const BASE := {
	1: Vector2(7.0, 1.5), 2: Vector2(1.6, 1.5), 3: Vector2(1.6, 4.5),
	4: Vector2(1.6, 7.5), 5: Vector2(7.0, 7.5), 6: Vector2(7.0, 4.5),
}
const SET_SPOT := Vector2(0.8, 3.2)
## 공격 타점 (d, zf, 기준 높이)
const ATTACK_SPOT := {
	"left": Vector3(0.9, 8.2, 3.0),
	"right": Vector3(0.9, 0.8, 3.0),
	"quick": Vector3(0.6, 4.0, 2.85),
	"pipe": Vector3(3.4, 4.5, 3.05),
	"back": Vector3(3.4, 1.3, 3.05),
	"dump": Vector3(0.5, 3.2, 2.6),
}
const KIND_NAME := {
	"left": "오픈 공격", "right": "라이트 공격", "quick": "속공",
	"pipe": "파이프 공격", "back": "후위 공격", "dump": "투 공격",
}
const SHOT_NAME := {"roll": "연타", "tip": "페인트"}
## 서브 종류: 비행시간, 궤적 최고점, 타점, 기본 범실·에이스율, 체력 소모
const SERVE_STYLE := {
	"spike": {"name": "스파이크 서브", "dur": 0.8, "peak": 3.3, "h": 3.0, "err": 0.08, "ace": 0.055, "cost": 2.0},
	"jfloat": {"name": "점프 플로터", "dur": 0.98, "peak": 3.4, "h": 2.85, "err": 0.05, "ace": 0.05, "cost": 1.4},
	"float": {"name": "플로터 서브", "dur": 1.12, "peak": 3.8, "h": 2.4, "err": 0.03, "ace": 0.025, "cost": 0.8},
}
## 서브 구역 (받는 팀 프레임 d, zf)
const SERVE_ZONE := {
	"1": Vector2(7.6, 1.3), "5": Vector2(7.6, 7.7), "6": Vector2(8.2, 4.5),
	"short": Vector2(3.4, 4.5), "seam": Vector2(6.8, 4.5),
}

var teams: Array               # VBTeam
var rng := RandomNumberGenerator.new()
var lineup: Array = [[], []]   # 현재 로테이션 (자리1~6 → 로스터 인덱스)
var serving := 0
var first_server := 0
var score: Array = [0, 0]
var sets: Array = [0, 0]
var set_scores: Array = []
var set_no := 1
var finished := false
var winner := -1
var run: Array = [0, 0]        # 연속 득점
var last_kill: Array = [-1, -1]  # 팀별 직전 공격 득점자

var _beats: Array = []
var _court: Array = []
var _hl_beat = null
var _hl_best := 0.0
var _avoid := -1               # 짧은 서브를 받아 공격 준비가 늦은 선수
var _scout_events: Array = []

# ── 감독 지시 (플레이어 개입)
var human := 0                 # 플레이어가 맡은 팀
var auto_human := false        # true면 플레이어 팀도 AI가 작전타임 (테스트용)
var orders: Array = [{}, {}]   # 지시 id → 카드 (+ "left" 남은 랠리)
var rally_no := 0
var _order_events: Array = []
var _offered := {}
var serve_plan: Array = [{}, {}]   # 작전판 서브 목표: {"zone": "5"} / {"pi": 상대 로스터 인덱스} / {} = 자동


func _init(t: Array, seed_val: int = 0) -> void:
	teams = t
	if seed_val != 0:
		rng.seed = seed_val
	else:
		rng.randomize()
	for team in teams:
		team.reset_match()
		team.reset_set()
	first_server = rng.randi_range(0, 1)
	serving = first_server
	_start_set_lineups()


static func world(team: int, d: float, zf: float, y: float = 0.0) -> Vector3:
	# 팀0은 +x를 보고 서므로 오른쪽 = 카메라 쪽(z 작음). 팀1은 반대.
	if team == 0:
		return Vector3(-d, y, zf)
	return Vector3(d, y, 9.0 - zf)


func T(team: int) -> VBTeam:
	return teams[team]


func P(team: int, pi: int) -> VBPlayer:
	return teams[team].roster[pi]


## 상황 반영 능력치 + 코치 보너스 + 기복
func R(team: int, pi: int, attr: String) -> float:
	var p := P(team, pi)
	return p.rating(attr, _pressure()) + T(team).staff_bonus(attr) + rng.randfn(0.0, p.noise())


func _pressure() -> float:
	var target := LAST_SET_POINTS if set_no == 5 else SET_POINTS
	var mx: int = maxi(score[0], score[1])
	var diff: int = absi(score[0] - score[1])
	if point_team() >= 0 or (mx >= target - 3 and diff <= 2):
		return 1.0
	if mx >= target - 6:
		return 0.5
	return 0.0


## 현재 코트 위 6명 (자리 1~6 → 로스터 인덱스). 후위 미들은 리베로로 교체.
func court_of(team: int) -> Dictionary:
	var res := {}
	var lib: int = T(team).libero
	for pos in range(1, 7):
		var pi: int = lineup[team][pos - 1]
		if lib >= 0 and P(team, pi).pos == "MB" and pos in [1, 5, 6] \
				and not (pos == 1 and team == serving):
			pi = lib
		res[pos] = pi
	return res


func pos_of(team: int, pi: int) -> int:
	var c: Dictionary = _court[team]
	for pos in c:
		if c[pos] == pi:
			return pos
	return 6


func point_team() -> int:
	var target := LAST_SET_POINTS if set_no == 5 else SET_POINTS
	for t in 2:
		if score[t] >= target - 1 and score[t] > score[1 - t]:
			return t
	return -1


func point_state() -> String:
	var t := point_team()
	if t < 0:
		return ""
	return "MATCH POINT" if sets[t] == 2 else "SET POINT"


func mvp() -> Array:
	var best := [0, 0]
	var best_pts := -1
	for t in 2:
		for i in T(t).roster.size():
			var pts: int = P(t, i).st["pts"]
			if t == winner:
				pts += 3
			if pts > best_pts:
				best_pts = pts
				best = [t, i]
	return best


# ─────────────────────────────── 랠리 ───────────────────────────────

func sim_rally() -> Dictionary:
	rally_no += 1
	_beats = []
	_hl_beat = null
	_hl_best = 0.0
	_avoid = -1
	_court = [court_of(0), court_of(1)]
	var s := serving
	var r := 1 - s
	var server: int = _court[s][1]
	var sp := P(s, server)
	var coach := T(s).coach

	# ── 서브 종류 (습관: 범실 뒤엔 넣는 서브)
	var style: String = sp.serve_style
	var safe := sp.last_serve == "err" and sp.habits.has("safe_after_err")
	if safe:
		style = "float"
		_trigger(s, server, "safe_after_err")
	var sty: Dictionary = SERVE_STYLE[style]

	# ── 목표: 습관(에이스 뒤 같은 곳) > 감독 지시(약한 리시버) > 서버 본인의 구역 선호
	var receiver := -1
	var zone := ""
	var same: bool = sp.last_serve == "ace" and sp.habits.has("same_target") and sp.last_target in _court[r].values()
	if same:
		receiver = sp.last_target
		zone = "aim"
		_trigger(s, server, "same_target")
	elif serve_plan[s].has("pi") and int(serve_plan[s]["pi"]) in _court[r].values() \
			and rng.randf() < _serve_acc(s, server) + 0.2:
		receiver = serve_plan[s]["pi"]
		zone = "aim"
	elif serve_plan[s].has("zone") and rng.randf() < _serve_acc(s, server) + 0.25:
		zone = serve_plan[s]["zone"]
		receiver = _receiver_for_zone(r, zone)
	elif serve_plan[s].is_empty() and coach.serve_target == "weak" and rng.randf() < _serve_acc(s, server):
		receiver = _pick_receiver(r, s, server)
		zone = "aim"
	else:
		zone = _wpick(_zone_opts(sp))[0]
		receiver = _receiver_for_zone(r, zone)
	var so: Dictionary = orders[s]
	if so.has("serve_target") and not same and int(so["serve_target"]["pi"]) in _court[r].values():
		receiver = so["serve_target"]["pi"]
		zone = "aim"
	var rp := P(r, receiver)
	var hz := _rcv_spot(r, receiver)
	var spot: Vector2
	match zone:
		"aim":
			spot = Vector2(clampf(hz.x + rng.randf_range(-0.8, 1.0), 3.0, 8.6), clampf(hz.y + rng.randf_range(-1.0, 1.0), 0.5, 8.5))
		"short":
			spot = Vector2(rng.randf_range(2.6, 4.0), clampf(hz.y + rng.randf_range(-1.0, 1.0), 1.0, 8.0))
		"seam":
			var other := _seam_partner(r, receiver)
			var oz := _rcv_spot(r, other) if other >= 0 else hz
			spot = (hz + oz) * 0.5 + Vector2(rng.randf_range(-0.4, 0.4), rng.randf_range(-0.4, 0.4))
		_:
			var zv: Vector2 = SERVE_ZONE[zone]
			spot = zv + Vector2(rng.randf_range(-0.6, 0.5), rng.randf_range(-0.8, 0.8))

	var serve_z := rng.randf_range(1.2, 7.8)
	var start_d := sp.serve_spot + (2.2 if style == "spike" else (1.2 if style == "jfloat" else 0.0))
	var contact := world(s, sp.serve_spot, serve_z, sty["h"] + (sp.height - 180.0) * 0.01)
	var res := {
		"lineup": [_court[0].duplicate(), _court[1].duplicate()],
		"server": server, "serving": s, "serve_style": style, "routine": sp.routine,
		"serve_pos": world(s, start_d, serve_z, 0.0), "serve_contact": contact,
		"winner": -1, "summary": "", "exchanges": 0, "beats": _beats,
	}

	# ── 위력 vs 리시브
	var sv_pow := R(s, server, "serve_power")
	var sv_ctl := R(s, server, "serve_ctrl")
	var sv_flt := R(s, server, "float_move")
	var S: float
	match style:
		"spike":
			S = sv_pow * 0.75 + sv_ctl * 0.25
		"jfloat":
			S = sv_pow * 0.3 + sv_ctl * 0.35 + sv_flt * 0.35
		_:
			S = sv_pow * 0.15 + sv_ctl * 0.45 + sv_flt * 0.4 - 5.0
	var risk := coach.serve_risk + (0.15 if sp.has("파워서버") else 0.0)
	risk = clampf(risk - _pressure() * 0.15, 0.0, 1.0)   # 접전엔 일단 넣고 본다
	if safe:
		risk = 0.0
	if so.has("serve_hard"):
		risk = minf(1.0, risk + 0.3)
		S += 6.0
	var targeted: bool = so.has("serve_target") and so["serve_target"]["pi"] == receiver
	var Rr := R(r, receiver, "receive") - (10.0 if targeted else 0.0)
	if style == "spike" and rp.habits.has("jump_shy"):
		Rr -= 10.0
		_trigger(r, receiver, "jump_shy")
	if (safe and _known(r, server, "safe_after_err")) or (same and _known(r, server, "same_target")):
		Rr += 10.0
	var p_err := clampf(float(sty["err"]) + risk * 0.08 - (sv_ctl - 70.0) * 0.002 + (0.03 if zone == "short" else 0.0), 0.02, 0.22)
	var p_ace := clampf(float(sty["ace"]) + risk * 0.04 + (S - Rr) * 0.003 + (0.03 if zone == "seam" else 0.0), 0.01, 0.2)
	if so.has("serve_safe"):
		p_err *= 0.35
		p_ace *= 0.7
	var wob := 0.0 if style == "spike" else (sp.float_move / 100.0) * (0.35 if style == "float" else 0.28)
	var stxt := "%s %s" % [sp.name, sty["name"]]
	sp.spend(float(sty["cost"]), T(s).staff_bonus("stamina"))
	sp.last_target = receiver
	var dur: float = sty["dur"] + (0.1 if zone == "short" else 0.0)
	var peak: float = sty["peak"] - (0.4 if zone == "short" else 0.0)
	var roll := rng.randf()

	if roll < p_err:
		sp.st["err"] += 1
		sp.add_conf(-0.12)
		sp.last_serve = "err"
		var b: Dictionary
		if rng.randf() < (0.7 if zone == "short" else 0.45):
			var nz := clampf(serve_z + rng.randf_range(-1.5, 1.5), 0.5, 8.5)
			b = _beat("serve", s, server, world(s, 0.15, nz, 1.6), dur * 0.75, peak - 0.3, stxt, contact)
			_beat("land", -1, -1, world(s, 0.8, nz, 0.0), 0.4, 0.0)
		else:
			var oz := rng.randf_range(0.5, 8.5)
			var od := rng.randf_range(9.5, 11.0)
			if rng.randf() < 0.3:
				oz = -0.9 if rng.randf() < 0.5 else 9.9
				od = rng.randf_range(4.0, 8.5)
			b = _beat("serve", s, server, world(r, od, oz, 0.0), dur + 0.05, peak, stxt, contact)
		b["wobble"] = wob
		return _end(res, r, "%s 서브 범실" % sp.name)

	rp.st["rcv"] += 1
	if roll < p_err + p_ace:
		var land := world(r, spot.x, spot.y, 0.0)
		var b := _beat("serve", s, server, land, dur - 0.05, peak, stxt, contact)
		b["wobble"] = wob
		b["moves"].append([r, receiver, Vector3(land.x, 0.0, land.z)])
		var why := ""
		if zone == "seam":
			var other := _seam_partner(r, receiver)
			if other >= 0:
				b["moves"].append([r, other, Vector3(land.x, 0.0, land.z)])
			why = " (리시버 사이)"
		sp.st["ace"] += 1
		sp.st["pts"] += 1
		sp.add_conf(0.15)
		rp.add_conf(-0.15)
		sp.last_serve = "ace"
		var ace_p := 2.6 + (1.0 if style == "spike" else 0.0) + rng.randf() * 1.2
		if targeted:
			_order_hit(s, "serve_target", "%s 공략 — 서브 에이스" % rp.name)
			ace_p += 2.0
		elif so.has("serve_hard"):
			_order_hit(s, "serve_hard", "%s 강서브 에이스" % sp.name)
			ace_p += 2.0
		_mark_hl(b, "ACE", ace_p)
		return _end(res, s, "%s 서브 에이스%s" % [sp.name, why])

	sp.last_serve = "in"
	var rcv := world(r, spot.x, spot.y, 0.7)
	var sb := _beat("serve", s, server, rcv, dur, peak, stxt, contact)
	sb["wobble"] = wob
	var q := _quality(Rr * 0.6 - S * 0.35 - risk * 6.0 + rng.randf() * 50.0 - (6.0 if zone == "seam" else 0.0))
	if q == 3:
		rp.st["rcv_good"] += 1
	elif q == 1 and targeted:
		_order_hit(s, "serve_target", "%s 리시브를 흔들었다" % rp.name)
	rp.spend(0.6, T(r).staff_bonus("stamina"))
	# 짧은 서브를 받은 공격수는 공격 준비가 늦다
	if zone == "short" and (rp.pos == "OH" or rp.pos == "OP"):
		_avoid = receiver
	return _rally(res, r, receiver, q, "pass")


func _rally(res: Dictionary, team: int, toucher: int, q: int, kind: String) -> Dictionary:
	var att := team
	var touch := toucher
	var quality := q
	var first_kind := kind
	var dig_hl := 0.0
	var dig_txt := ""
	for ex in range(40):
		res["exchanges"] = ex
		var def := 1 - att
		var tp := P(att, touch)
		var setter := _setter_for(att, touch)
		var spp := P(att, setter)
		var sbon := T(att).staff_bonus("stamina")

		# 1) 첫 터치 (리시브/디그) → 세터 쪽으로
		var st: Vector2 = SET_SPOT
		if quality == 2:
			st += Vector2(rng.randf_range(0.3, 1.4), rng.randf_range(-1.0, 1.0))
		elif quality == 1:
			st += Vector2(rng.randf_range(1.8, 3.4), rng.randf_range(-1.0, 3.0))
		var set_pos := world(att, st.x, st.y, 2.5)
		var t1 := dig_txt
		if t1 == "":
			if first_kind == "pass" and quality == 1:
				t1 = "%s 리시브가 흔들립니다" % tp.name
			elif first_kind == "dig" and quality >= 2:
				t1 = "%s 디그!" % tp.name
		dig_txt = ""
		var fb := _beat(first_kind, att, touch, set_pos,
			0.95 if quality >= 2 else 1.15, 4.6 if quality >= 2 else 5.6, t1)
		if dig_hl > 0.0:
			_mark_hl(fb, "DIG", dig_hl)
			dig_hl = 0.0
		spp.spend(0.5, sbon)

		# 1-b) 찬스볼: 크게 흔들리면 공격을 포기하고 넘긴다
		if quality == 1 and rng.randf() < 0.32 - R(att, setter, "setting") * 0.0015:
			var recv := _pick_digger(def, [], false)
			var dh := _home(def, recv)
			var fp := world(def, clampf(dh.x + rng.randf_range(-1.0, 1.0), 3.5, 8.0),
				clampf(dh.y + rng.randf_range(-1.0, 1.0), 0.8, 8.2), 0.7)
			_beat("free", att, setter, fp, 1.25, 5.6, "찬스볼")
			att = def
			touch = recv
			quality = 3
			first_kind = "pass"
			_avoid = -1
			continue

		# 2) 토스 — 세터 습관·감독 전술로 공격수 선택
		var h := _pick_hitter(att, setter, quality)
		_avoid = -1
		var hitter: int = h[0]
		var hkind: String = h[1]
		var set_habit: String = h[3]
		var hp := P(att, hitter)
		var set_r := R(att, setter, "setting")
		var sq := clampf((quality * 25.0 + set_r * 0.4 + rng.randf() * 20.0 - 50.0) / 80.0, 0.0, 1.0)
		var spot: Vector3 = ATTACK_SPOT[hkind]
		var noise := 1.0 - sq
		var a_d := spot.x + rng.randf_range(0.0, noise * 1.4)
		var a_z := clampf(spot.y + rng.randf_range(-noise, noise) * 1.2, 0.4, 8.6)
		var contact := world(att, a_d, a_z, spot.z + (hp.attack_reach() - 300.0) * 0.01)
		if hkind == "dump":
			contact = set_pos
		else:
			var sdur := 0.45
			var speak := 3.3
			if hkind == "pipe" or hkind == "back":
				sdur = 0.75
				speak = 4.4
			elif hkind != "quick":
				sdur = 0.95
				speak = 5.2
			if quality == 1:
				sdur += 0.15
			_beat("set", att, setter, contact, sdur, speak, "")

		# 3) 블로킹 — 상대 감독 전술, 집중 마크, 간파한 토스 습관, 블로커 습관
		var dord: Dictionary = orders[def]
		var aord: Dictionary = orders[att]
		var focus_order: bool = dord.has("focus") and dord["focus"]["pi"] == hitter
		var set_counter: bool = set_habit != "" and dord.has("counter") \
			and dord["counter"]["pi"] == setter and dord["counter"]["habit"] == set_habit
		var fed: bool = aord.has("feed") and aord["feed"]["pi"] == hitter
		var blockers := _pick_blockers(def, att, hitter, contact.z, hkind, sq, setter, set_habit)
		var nb := blockers.size()
		var bsum := 0.0
		var rsum := 0.0
		var reach := 0.0
		var quick_bonus := 0.0
		for bi in blockers:
			var bpl := P(def, bi)
			bsum += R(def, bi, "block")
			rsum += bpl.rating("read")
			reach += bpl.block_reach()
			bpl.spend(2.0, T(def).staff_bonus("stamina"))
			if bpl.habits.has("quick_jumper"):
				if hkind == "quick":
					quick_bonus += 10.0
					_trigger(def, bi, "quick_jumper")
				else:
					quick_bonus -= 6.0
		var B := bsum / nb + (nb - 1) * 8.0 + (reach / nb - 290.0) * 0.4 + quick_bonus
		if hkind == "quick":
			B += (rsum / nb - 65.0) * 0.2 + (8.0 if T(def).coach.block_scheme == "commit" else -4.0)
			if set_habit == "good_quick" and _known(def, setter, set_habit):
				B += 10.0
			if set_habit == "good_quick" and set_counter:
				B += 10.0

		# 4) 공격 — 코스(습관 포함)와 방향
		var A := R(att, hitter, "spike") + sq * 15.0 + (hp.attack_reach() - 300.0) * 0.4
		if hkind == "dump":
			A -= 12.0
		elif hkind == "pipe" or hkind == "back":
			A -= 4.0
		if hp.hand == "L" and (hkind == "right" or hkind == "back"):
			A += 4.0
		var D := _avg_dig(def)
		var tech := R(att, hitter, "technique")
		var sh := _pick_shot(hp, nb, sq, hkind, ex)
		var shot: String = sh[0]
		var dir: String = sh[1]
		var att_habit: String = sh[2]
		var read_it := false
		if att_habit != "":
			_trigger(att, hitter, att_habit)
			read_it = _known(def, hitter, att_habit)
		var atk_counter: bool = att_habit != "" and dord.has("counter") \
			and dord["counter"]["pi"] == hitter and dord["counter"]["habit"] == att_habit
		if atk_counter:
			read_it = true
			D += 20.0
		if read_it:
			D += 14.0
		if dord.has("dig_up"):
			D += 12.0
		hp.st["att"] += 1
		hp.spend(3.2 * (1.7 if fed else 1.0), sbon)
		var blk_list := []
		for bi in blockers:
			blk_list.append([def, bi])
		var atxt := "%s %s" % [hp.name, KIND_NAME[hkind]]
		if SHOT_NAME.has(shot) and hkind != "dump":
			atxt = "%s %s" % [hp.name, SHOT_NAME[shot]]
		elif shot == "power" and hkind != "quick" and hkind != "dump":
			atxt = "%s %s" % [hp.name, "크로스" if dir == "cross" else "직선"]
		var target := _attack_target(def, contact, shot, dir, hkind)

		var p_err: float
		var p_stuff: float
		var p_touch: float
		var p_kill: float
		match shot:
			"roll":
				p_err = 0.04
				p_stuff = 0.03
				p_touch = 0.05
				p_kill = clampf(0.22 + (tech - D) * 0.004 + (nb - 1) * 0.04, 0.1, 0.45)
			"tip":
				p_err = 0.03
				p_stuff = 0.02
				p_touch = 0.03
				p_kill = clampf(0.24 + (tech - D) * 0.004 + (nb - 1) * 0.05, 0.1, 0.5)
			"tool":
				p_err = clampf(0.16 - (tech - 70.0) * 0.003, 0.06, 0.25)
				p_stuff = 0.06
				p_touch = 0.0
				p_kill = clampf(0.36 + (tech - B) * 0.005, 0.15, 0.6)
			_:
				p_err = clampf(0.08 - sq * 0.04 + (B - A) * 0.001 + (0.015 if dir == "line" else 0.0), 0.03, 0.16)
				p_stuff = clampf(0.075 + (B - A) * 0.004 + (nb - 1) * 0.03 - (0.02 if dir == "line" else 0.0), 0.02, 0.22)
				p_touch = 0.1 + (nb - 1) * 0.03
				p_kill = clampf(0.29 + (A - B) * 0.005 + (A - D) * 0.002 + sq * 0.08, 0.15, 0.6)
		if read_it:
			p_kill -= 0.08
		if atk_counter:
			p_kill -= 0.12
		if fed:
			A += 12.0
		if focus_order:
			B += 12.0
		if aord.has("tempo") and (hkind == "quick" or hkind == "pipe"):
			A += 10.0
		if ex >= 6:
			p_kill += 0.1
		var bc := Vector3(0.25 if def == 1 else -0.25, NET_H + 0.7, contact.z)
		var adur := 0.6 if hkind == "dump" else 0.32
		var apeak := 3.0 if hkind == "dump" else 0.0
		var roll := rng.randf()

		# ── 범실
		if roll < p_err:
			hp.st["err"] += 1
			hp.add_conf(-0.18)
			var eb: Dictionary
			if shot != "power" or rng.randf() < 0.55:
				var oz := target.z + (rng.randf_range(-0.5, 0.5))
				var ox := target.x + signf(target.x) * rng.randf_range(2.0, 4.0)
				if dir == "line" or rng.randf() < 0.4:
					oz = -1.0 if target.z < 4.5 else 10.0
					ox = target.x
				eb = _beat("attack", att, hitter, Vector3(ox, 0.0, oz), 0.45, apeak, atxt)
			else:
				eb = _beat("attack", att, hitter, world(att, 0.15, a_z, 1.5), 0.25, 0.0, atxt)
				_beat("land", -1, -1, world(att, 0.7, a_z, 0.0), 0.4, 0.0)
			eb["blk"] = blk_list
			if focus_order:
				_order_hit(def, "focus", "%s 압박 — 공격 범실 유도" % hp.name)
			return _end(res, def, "%s 공격 범실" % hp.name)
		roll -= p_err

		# ── 블로킹 득점
		if roll < p_stuff:
			var mb: int = blockers[0]
			var bp := P(def, mb)
			var ab := _beat("attack", att, hitter, bc, 0.16, 0.0, atxt)
			ab["blk"] = blk_list
			var land := world(att, rng.randf_range(0.6, 3.5), clampf(a_z + rng.randf_range(-1.5, 1.5), 0.3, 8.7), 0.0)
			var lb := _beat("block", def, mb, land, 0.45, 3.2, "%s 블로킹!" % bp.name)
			bp.st["block"] += 1
			bp.st["pts"] += 1
			bp.add_conf(0.15)
			hp.add_conf(-0.1)
			_score_mood(def, bp)
			var bprio := 3.2 + rng.randf() * 1.5
			if focus_order:
				_order_hit(def, "focus", "%s 봉쇄 — %s 블로킹" % [hp.name, bp.name])
				bprio += 2.0
			elif set_counter:
				_order_hit(def, "counter", "토스를 읽었다 — %s 블로킹" % bp.name)
				bprio += 2.0
			_mark_hl(lb, "BLOCK", bprio)
			return _end(res, def, "%s 블로킹 득점" % bp.name)
		roll -= p_stuff

		# ── 득점
		if roll < p_kill:
			var kb: Dictionary
			var land := target
			match shot:
				"tip":
					kb = _beat("attack", att, hitter, land, 0.55, 3.1, atxt)
				"roll":
					kb = _beat("attack", att, hitter, land, 0.6, 3.7, atxt)
				"tool":
					kb = _beat("attack", att, hitter, bc, 0.16, 0.0, atxt)
					var side := -1.6 if rng.randf() < 0.5 else 10.6
					land = world(def, rng.randf_range(5.0, 11.0), side)
					_beat("deflect", -1, -1, land, 0.6, 3.6, "블로킹 맞고 아웃!")
				_:
					kb = _beat("attack", att, hitter, land, adur, apeak, atxt)
			kb["blk"] = blk_list
			var nd := _nearest(def, land, blockers)
			if nd >= 0 and shot != "tool":
				kb["moves"].append([def, nd, Vector3(land.x, 0.0, land.z)])
			hp.st["kill"] += 1
			hp.st["pts"] += 1
			hp.add_conf(0.12)
			last_kill[att] = hitter
			_score_mood(att, hp)
			T(def).coach.scout(hitter, rng)
			var prio := (3.0 if ex >= 2 else 0.0) + (2.0 if hp.spike >= 88 else 0.0) \
				+ (1.0 if sq > 0.8 else 0.0) + rng.randf() * 1.5
			if shot == "tool":
				prio = 2.5 + rng.randf() * 1.5
			elif shot != "power":
				prio = (3.0 if ex >= 2 else 0.0) + rng.randf() * 1.5
			if fed:
				_order_hit(att, "feed", "%s 해결!" % hp.name)
				prio += 2.5
			elif aord.has("tempo") and (hkind == "quick" or hkind == "pipe"):
				_order_hit(att, "tempo", "%s %s 성공" % [hp.name, KIND_NAME[hkind]])
				prio += 1.5
			_mark_hl(kb, "SPIKE", prio)
			var how := "블로킹 맞고 아웃" if shot == "tool" else str(SHOT_NAME.get(shot, KIND_NAME[hkind]))
			if shot == "power" and hkind != "quick" and hkind != "dump":
				how = "%s %s" % ["크로스" if dir == "cross" else "직선", KIND_NAME[hkind]]
			return _end(res, att, "%s %s 득점" % [hp.name, how])
		roll -= p_kill

		# ── 블로킹 터치 → 수비가 쉬워진다
		if roll < p_touch:
			var tb_i: int = blockers[0]
			var digger := _nearest(def, target, blockers)
			var dpt := Vector3(target.x, 0.6, target.z)
			var ab2 := _beat("attack", att, hitter, bc, 0.16, 0.0, atxt)
			ab2["blk"] = blk_list
			_beat("touch", def, tb_i, dpt, 0.65, 3.8, "블로킹 터치")
			P(def, digger).st["dig"] += 1
			att = def
			touch = digger
			quality = 3 if rng.randf() < 0.6 else 2
			first_kind = "dig"
			continue

		# ── 수비 성공 → 공수 교대 (코스에 가장 가까운 수비수가 받는다)
		var dg := _nearest(def, target, blockers)
		var dp := P(def, dg)
		var dig_pt := Vector3(target.x, 0.55, target.z)
		var db: Dictionary
		if shot == "power":
			db = _beat("attack", att, hitter, dig_pt, adur + 0.06, apeak, atxt)
		else:
			db = _beat("attack", att, hitter, dig_pt, 0.6, 3.3, atxt)
		db["blk"] = blk_list
		var heat := A if shot == "power" else tech * 0.7
		if read_it:
			heat -= 12.0
			dig_txt = "%s, 코스를 읽었다!" % dp.name
		if dord.has("dig_up"):
			heat -= 6.0
		var dq := _quality(R(def, dg, "dig") * 0.6 - heat * 0.3 + rng.randf() * 50.0 - 8.0)
		dp.st["dig"] += 1
		dp.spend(0.8, T(def).staff_bonus("stamina"))
		if shot == "power" and A >= 85.0 and dp.dig >= 78 and dq >= 2:
			dig_hl = 3.0 + rng.randf() * 1.6
			dp.add_conf(0.06)
		if atk_counter and dq >= 2:
			_order_hit(def, "counter", "%s의 '%s'을 읽었다" % [hp.name, VBPlayer.HABITS[att_habit]["name"]])
			dig_hl = maxf(dig_hl, 4.6)
		att = def
		touch = dg
		quality = dq
		first_kind = "dig"
	return _end(res, att, "랠리 종료")


func apply_point(w: int) -> Dictionary:
	var info := {"set_end": false, "match_end": false, "set_winner": -1}
	score[w] += 1
	run[w] += 1
	run[1 - w] = 0
	# 흐름: 코트 위 선수 자신감, 벤치는 휴식
	for t in 2:
		var on: Array = lineup[t]
		for i in T(t).roster.size():
			var p := P(t, i)
			p.confidence *= 0.97
			if i in on or i == T(t).libero:
				p.add_conf(0.02 if t == w else -0.015)
			else:
				p.rest(1.5)
	for t in 2:
		for id in orders[t].keys():
			orders[t][id]["left"] -= 1
			if orders[t][id]["left"] <= 0:
				orders[t].erase(id)
	if w != serving:
		_rotate(w)
		serving = w
	var target := LAST_SET_POINTS if set_no == 5 else SET_POINTS
	if score[w] >= target and score[w] - score[1 - w] >= 2:
		sets[w] += 1
		set_scores.append([score[0], score[1]])
		info["set_end"] = true
		info["set_winner"] = w
		if sets[w] >= 3:
			finished = true
			winner = w
			info["match_end"] = true
		else:
			set_no += 1
			score = [0, 0]
			run = [0, 0]
			last_kill = [-1, -1]
			orders = [{}, {}]
			for t in 2:
				T(t).reset_set()
				for p in T(t).roster:
					p.rest(25.0)
			first_server = 1 - first_server
			serving = first_server
			_start_set_lineups()
	return info


## 랠리 사이 감독 판단: 작전타임, 교체. 이벤트 목록을 돌려준다.
func coach_decisions() -> Array:
	var ev := _scout_events + _order_events
	_scout_events.clear()
	_order_events.clear()
	if finished:
		return ev
	for t in 2:
		var tm := T(t)
		var c := tm.coach
		# 작전타임 — 상대 연속 득점 끊기
		if (t != human or auto_human) and run[1 - t] >= c.timeout_run and tm.timeouts_left > 0 and score[t] - score[1 - t] < 5:
			tm.timeouts_left -= 1
			run[1 - t] = 0
			_timeout_effect(t)
			ev.append({"type": "timeout", "team": t, "text": "작전타임 · %s 감독" % c.name})
		# 교체 — 지쳤거나 부진한 선수 (한 번에 한 명)
		if tm.subs_left > 0:
			for i in 6:
				var cur: int = lineup[t][i]
				var p := P(t, cur)
				var tired := p.energy < c.sub_energy
				var slump := p.confidence < -0.55
				if not (tired or slump):
					continue
				var alt := tm.best_bench(p.pos, lineup[t])
				if alt < 0 or tm.value_now(alt) < tm.value_now(cur) * 1.02:
					continue
				lineup[t][i] = alt
				tm.subs_left -= 1
				ev.append({"type": "sub", "team": t, "out": cur, "in": alt,
					"text": "교체(%s) · %s → %s" % ["체력" if tired else "부진", p.name, P(t, alt).name]})
				break
	return ev


# ─────────────────────────────── 감독 지시 ───────────────────────────────

func _timeout_effect(t: int) -> void:
	var tm := T(t)
	for i in lineup[t] + [tm.libero]:
		var p := P(t, i)
		p.add_conf(-p.confidence * 0.6 + tm.coach.motivation * 0.002)
		p.rest(4.0)
	for i in lineup[1 - t]:
		P(1 - t, i).confidence *= 0.7


func _order_hit(t: int, id: String, text: String) -> void:
	var o: Dictionary = orders[t].get(id, {})
	if o.is_empty() or o.get("hit_rally", -1) == rally_no:
		return
	o["hit_rally"] = rally_no
	o["hits"] = o.get("hits", 0) + 1
	_order_events.append({"type": "order", "team": t, "text": "지시 적중! %s" % text})


## 플레이어 결정 순간: 상대 3연속 득점 → 작전타임 / 세트포인트 → 벤치 사인. 없으면 {}
func check_decision() -> Dictionary:
	if finished or auto_human:
		return {}
	var h := human
	var tm := T(h)
	if run[1 - h] >= 3 and tm.timeouts_left > 0:
		var n: int = run[1 - h]
		tm.timeouts_left -= 1
		run[1 - h] = 0
		_timeout_effect(h)
		return {"kind": "timeout", "title": "작전타임 — 상대 %d연속 득점" % n, "cards": _make_cards(h, "timeout")}
	var pt := point_team()
	if pt >= 0 and not _offered.has("clutch:%d" % set_no):
		_offered["clutch:%d" % set_no] = true
		var who := "우리" if pt == h else "상대"
		return {"kind": "clutch", "title": "%s %s — 벤치 사인" % [who, point_state()], "cards": _make_cards(h, "clutch")}
	return {}


## 작전판용: 상대가 서브를 받을 때의 대형 (로스터 인덱스 → 팀 프레임 d, zf)
func formation_spots(team: int) -> Dictionary:
	var c := court_of(team)
	var out := {}
	for pos in c:
		var pi: int = c[pos]
		var role := P(team, pi).pos
		var v: Vector2 = BASE[pos]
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
		out[pi] = v
	return out


func apply_order(t: int, card: Dictionary) -> void:
	var c := card.duplicate()
	if c["id"] == "mood":
		for i in lineup[t] + [T(t).libero]:
			P(t, i).add_conf(0.25)
		return
	if c["id"] == "feed":
		P(t, c["pi"]).add_conf(0.15)
	c["left"] = c["dur"]
	orders[t][c["id"]] = c


## 지금 경기 상황에서 고를 수 있는 지시 카드 3장
func _make_cards(t: int, kind: String) -> Array:
	var o := 1 - t
	var c := court_of(t)
	var oc := court_of(o)
	var coach := T(t).coach
	var pool := {}
	# 공격
	var best := -1
	var bv := -1.0
	for pos in c:
		var pi: int = c[pos]
		var p := P(t, pi)
		if p.pos == "L" or p.pos == "S":
			continue
		var v := p.rating("spike") * (1.0 + p.confidence * 0.3)
		if v > bv:
			bv = v
			best = pi
	if best >= 0:
		var bp := P(t, best)
		pool["feed"] = {"id": "feed", "cat": "공격", "pi": best, "dur": 6 if kind == "clutch" else 5,
			"title": "%s에게 맡겨라" % bp.name, "desc": "토스를 %s에게 몰아준다. 공격력·자신감 상승" % bp.name,
			"risk": "%s의 체력이 빠르게 떨어진다" % bp.name}
	pool["tempo"] = {"id": "tempo", "cat": "공격", "dur": 5, "title": "빠른 배구로 흔들어라",
		"desc": "속공·파이프 비중을 높여 블로커를 떼어낸다", "risk": "리시브가 흔들리면 무리"}
	# 서브
	var weak := -1
	var wv := 999.0
	for pos in oc:
		var pi: int = oc[pos]
		var p := P(o, pi)
		if not (p.pos == "L" or p.pos == "OH" or (p.pos == "OP" and pos in [1, 5, 6])):
			continue
		var v := p.rating("receive")
		if p.habits.has("jump_shy") and coach.knows(pi, "jump_shy"):
			v -= 15.0
		if v < wv:
			wv = v
			weak = pi
	if weak >= 0:
		var wp := P(o, weak)
		var note := " ('강서브에 위축' 간파)" if wp.habits.has("jump_shy") and coach.knows(weak, "jump_shy") else ""
		pool["serve_target"] = {"id": "serve_target", "cat": "서브", "pi": weak, "dur": 5,
			"title": "목적타: %s" % wp.name, "desc": "서브를 %s에게 집중한다%s" % [wp.name, note],
			"risk": "서브 코스가 읽힐 수 있다"}
	pool["serve_safe"] = {"id": "serve_safe", "cat": "서브", "dur": 5, "title": "서브는 넣고 보자",
		"desc": "서브 범실을 크게 줄인다", "risk": "서브 에이스가 줄어든다"}
	pool["serve_hard"] = {"id": "serve_hard", "cat": "서브", "dur": 5, "title": "강서브로 밀어붙여라",
		"desc": "서브 에이스와 리시브 흔들기를 노린다", "risk": "서브 범실이 늘어난다"}
	# 수비: 간파했거나 징후가 보인 상대 습관
	var cands := []
	for pos in oc:
		var pi: int = oc[pos]
		for hid in P(o, pi).habits:
			var role: String = VBPlayer.HABITS[hid]["role"]
			if role != "공격" and role != "토스":
				continue
			var key := "%d:%s" % [pi, hid]
			if coach.known.has(key) or int(coach.evidence.get(key, 0)) >= 1:
				cands.append([pi, hid, coach.known.has(key)])
	cands.sort_custom(func(a, b): return a[2] and not b[2])
	if cands.size() > 0:
		var cc: Array = cands[0]
		var hp := P(o, cc[0])
		var h: Dictionary = VBPlayer.HABITS[cc[1]]
		pool["counter"] = {"id": "counter", "cat": "수비", "pi": cc[0], "habit": cc[1], "dur": 99,
			"title": "%s '%s' 대비" % [hp.name, h["name"]],
			"desc": "%s — %s" % ["분석 완료" if cc[2] else "징후 포착, 확신은 없다", h["counter"]],
			"risk": "다른 공격엔 대비가 느슨해진다"}
	var top := -1
	var tk := 0
	for k in coach.opp_kills:
		if coach.opp_kills[k] > tk and k in oc.values():
			tk = coach.opp_kills[k]
			top = k
	if top >= 0:
		pool["focus"] = {"id": "focus", "cat": "수비", "pi": top, "dur": 5,
			"title": "%s 집중 마크" % P(o, top).name, "desc": "이번 세트 %d득점. 블로커가 먼저 따라간다" % tk,
			"risk": "다른 공격수가 비기 쉽다"}
	pool["dig_up"] = {"id": "dig_up", "cat": "수비", "dur": 5, "title": "끝까지 걷어 올려라",
		"desc": "수비 집중. 디그 성공률 상승", "risk": "속공을 덜 쓰게 된다"}
	if kind == "timeout":
		pool["mood"] = {"id": "mood", "cat": "멘탈", "dur": 0, "title": "괜찮아, 하나씩 가자",
			"desc": "선수들 자신감 회복 (즉시)", "risk": "전술 변화는 없다"}
	# 분류별로 한 장씩: 앞쪽일수록 우선, 가끔 다음 후보로
	var groups: Array
	if kind == "clutch":
		groups = [["feed", "tempo"], ["counter", "focus", "dig_up"], ["serve_safe", "serve_target", "serve_hard"]]
	else:
		groups = [["counter", "focus", "dig_up"], ["feed", "tempo"], ["serve_target", "serve_hard", "mood"]]
	var out := []
	for g in groups:
		var avail := []
		for id in g:
			if pool.has(id):
				avail.append(id)
		if avail.is_empty():
			continue
		var i := 0
		while i < avail.size() - 1 and rng.randf() < 0.3:
			i += 1
		out.append(pool[avail[i]])
	return out


# ─────────────────────────────── 내부 ───────────────────────────────

func _start_set_lineups() -> void:
	for t in 2:
		var tm := T(t)
		var lu := []
		for i in 6:
			var s: int = tm.starters[i]
			var alt := tm.best_bench(P(t, s).pos, tm.starters + lu)
			if alt >= 0 and tm.value_now(alt) > tm.value_now(s) * 1.08:
				lu.append(alt)
			else:
				lu.append(s)
		lineup[t] = lu


func _rotate(t: int) -> void:
	var r: Array = lineup[t]
	lineup[t] = [r[1], r[2], r[3], r[4], r[5], r[0]]


func _score_mood(t: int, scorer: VBPlayer) -> void:
	if scorer.has("분위기 메이커"):
		for i in lineup[t]:
			P(t, i).add_conf(0.05)


func _home(team: int, pi: int) -> Vector2:
	return BASE[pos_of(team, pi)]


func _quality(x: float) -> int:
	if x >= 45.0:
		return 3
	if x >= 30.0:
		return 2
	return 1


func _wpick(opts: Array) -> Array:
	var total := 0.0
	for o in opts:
		total += float(o[o.size() - 1])
	var r := rng.randf() * total
	for o in opts:
		r -= float(o[o.size() - 1])
		if r <= 0.0:
			return o
	return opts[opts.size() - 1]


## 습관이 나왔다 → 상대 감독이 목격. 근거가 쌓이면 간파 이벤트
func _trigger(team: int, pi: int, habit: String) -> void:
	if T(1 - team).coach.observe(pi, habit):
		var h: Dictionary = VBPlayer.HABITS[habit]
		_scout_events.append({"type": "scout", "team": 1 - team,
			"text": "분석 · %s의 '%s' 간파" % [P(team, pi).name, h["name"]]})


## by_team 감독이 상대(1-by_team) 선수 pi 의 습관을 알고 있나
func _known(by_team: int, pi: int, habit: String) -> bool:
	return T(by_team).coach.knows(pi, habit)


func _serve_acc(s: int, server: int) -> float:
	var sp := P(s, server)
	return clampf(sp.serve_ctrl / 100.0 * (0.5 + T(s).coach.tactics / 200.0) + (0.2 if sp.has("목적타") else 0.0), 0.0, 1.0)


func _zone_opts(sp: VBPlayer) -> Array:
	var opts := []
	for k in sp.serve_zones:
		opts.append([k, float(sp.serve_zones[k])])
	return opts


## 리시브 대형에서의 위치 (팀 프레임 d, zf)
func _rcv_spot(team: int, pi: int) -> Vector2:
	var pos := pos_of(team, pi)
	var v: Vector2 = BASE[pos]
	var role := P(team, pi).pos
	if pos in [2, 3, 4]:
		return Vector2(5.0 if role == "OH" else 1.3, v.y)
	return Vector2(6.6, v.y)


func _receivers(team: int) -> Array:
	var c: Dictionary = _court[team]
	var out := []
	for pos in c:
		var pi: int = c[pos]
		var role := P(team, pi).pos
		if role == "L" or role == "OH" or (role == "OP" and pos in [1, 5, 6]):
			out.append(pi)
	return out


func _receiver_for_zone(team: int, zone: String) -> int:
	var zv: Vector2 = SERVE_ZONE[zone] if SERVE_ZONE.has(zone) else Vector2(6.5, 4.5)
	var best := -1
	var bd := 1e9
	for pi in _receivers(team):
		var d := _rcv_spot(team, pi).distance_to(zv) + rng.randf() * 1.2
		if d < bd:
			bd = d
			best = pi
	return best if best >= 0 else _court[team][6]


func _seam_partner(team: int, pi: int) -> int:
	var me := _rcv_spot(team, pi)
	var best := -1
	var bd := 1e9
	for o in _receivers(team):
		if o == pi:
			continue
		var d := _rcv_spot(team, o).distance_to(me)
		if d < bd:
			bd = d
			best = o
	return best


## 서브 목표 (감독 목적타): 리시브가 약한 선수 + 간파한 '강서브에 위축' 습관
func _pick_receiver(team: int, srv_team: int, server: int) -> int:
	var sp := P(srv_team, server)
	var acc := _serve_acc(srv_team, server)
	var opts := []
	for pi in _receivers(team):
		var p := P(team, pi)
		var w := 3.0 if p.pos == "L" else (2.2 if p.pos == "OH" else 0.4)
		var weak := pow(clampf((100.0 - p.rating("receive")) / 25.0, 0.3, 3.0), 2.0)
		w = lerpf(w, w * weak, acc)
		if p.habits.has("jump_shy") and sp.serve_style == "spike" and _known(srv_team, pi, "jump_shy"):
			w *= 3.0
		opts.append([pi, w])
	if opts.is_empty():
		return _court[team][6]
	return _wpick(opts)[0]


func _setter_for(team: int, toucher: int) -> int:
	var c: Dictionary = _court[team]
	for pos in c:
		var pi: int = c[pos]
		if pi != toucher and P(team, pi).pos == "S":
			return pi
	var lib: int = T(team).libero
	if lib != toucher and lib in c.values():
		return lib
	for pos in [6, 5, 1, 2, 4, 3]:
		var pi: int = c[pos]
		if pi != toucher:
			return pi
	return toucher


## 세터의 공격수 선택 → [선수, 공격종류, 가중치, 발동한 세터 습관]
## 포지션·리시브 질 × 감독 템포/에이스 의존 × 컨디션 × 세터 습관 × 상대 마크 회피
func _pick_hitter(team: int, setter: int, q: int) -> Array:
	var c: Dictionary = _court[team]
	var coach := T(team).coach
	var sp := P(team, setter)
	var opp_focus: int = T(1 - team).coach.focus
	var fast := 0.5 + coach.tempo
	var opts := []
	for pos in [2, 3, 4]:
		var pi: int = c[pos]
		var role: String = P(team, pi).pos
		if pi == setter:
			if role == "S" and q == 3:
				opts.append([pi, "dump", 0.18 * (3.0 if sp.has("투 공격") else 1.0)])
			continue
		if role == "OH":
			opts.append([pi, "left", 3.0 + (1.5 if q == 1 else 0.0)])
		elif role == "OP":
			opts.append([pi, "right", 3.0 + (1.0 if q == 1 else 0.0)])
		elif role == "MB":
			opts.append([pi, "quick", [0.15, 1.2, 2.6][q - 1] * fast])
	if q >= 2:
		for pos in [1, 5, 6]:
			var pi: int = c[pos]
			if pi == setter:
				continue
			var p := P(team, pi)
			var bonus := 2.0 if p.has("백어택") else 1.0
			if p.pos == "OH":
				opts.append([pi, "pipe", (0.5 if q == 3 else 0.25) * fast * bonus])
			elif p.pos == "OP":
				opts.append([pi, "back", (0.9 if q == 3 else 0.5) * bonus])
	if opts.is_empty():
		return [c[4], "left", 1.0, ""]
	# 세터 습관
	var clutch := _pressure() >= 1.0 and sp.habits.has("clutch_ace")
	var gq := q == 3 and sp.habits.has("good_quick")
	var hh: bool = sp.habits.has("hot_hand") and last_kill[team] >= 0
	var best := -1
	var bs := -1
	for o in opts:
		if P(team, o[0]).spike > bs:
			bs = P(team, o[0]).spike
			best = o[0]
	# 상대 미들의 '속공부터 뜬다'를 간파했으면 날개로 흔든다
	var qj := false
	for pos in [2, 3, 4]:
		var bpi: int = _court[1 - team][pos]
		if P(1 - team, bpi).habits.has("quick_jumper") and _known(team, bpi, "quick_jumper"):
			qj = true
	var ace_pow := 1.0 + coach.ace_reliance * 3.0 + _pressure() * 1.5
	for o in opts:
		var p := P(team, o[0])
		var w: float = float(o[2]) * pow(p.spike / 80.0, ace_pow)
		w *= 1.0 + p.confidence * 0.5
		w *= p.fatigue()
		if o[0] == opp_focus:
			w *= lerpf(1.0, 0.55, sp.iq / 100.0)
		if o[0] == _avoid:
			w *= 0.5
		if clutch and o[0] == best:
			w *= 4.0
		if gq and o[1] == "quick":
			w *= 3.0
		if hh and o[0] == last_kill[team]:
			w *= 2.5
		if qj:
			w *= 0.4 if o[1] == "quick" else 1.2
		var od: Dictionary = orders[team]
		if od.has("feed") and o[0] == od["feed"]["pi"]:
			w *= 3.0
		if od.has("tempo"):
			w *= 2.5 if o[1] == "quick" else (1.6 if o[1] == "pipe" else 1.0)
		if od.has("dig_up") and o[1] == "quick":
			w *= 0.6
		o[2] = w
	var pick: Array = _wpick(opts)
	var used := ""
	if clutch and pick[0] == best:
		used = "clutch_ace"
	elif gq and pick[1] == "quick":
		used = "good_quick"
	elif hh and pick[0] == last_kill[team]:
		used = "hot_hand"
	if used != "":
		_trigger(team, setter, used)
	return [pick[0], pick[1], pick[2], used]


func _pick_blockers(def: int, att: int, hitter: int, az: float, hkind: String, sq: float,
		setter: int, set_habit: String) -> Array:
	var c: Dictionary = _court[def]
	var coach := T(def).coach
	var focused := hitter == coach.focus
	# 간파한 토스 습관이면 블로커가 먼저 따라간다
	if (set_habit == "clutch_ace" or set_habit == "hot_hand") and _known(def, setter, set_habit):
		focused = true
	var od: Dictionary = orders[def]
	if od.has("focus") and od["focus"]["pi"] == hitter:
		focused = true
	if set_habit != "" and od.has("counter") and od["counter"]["pi"] == setter and od["counter"]["habit"] == set_habit:
		focused = true
	var n := 1
	var p2 := (1.0 - sq) * 0.9 + (0.0 if hkind == "quick" else 0.35)
	if orders[att].has("tempo"):
		p2 -= 0.25
	if hkind != "quick":
		p2 += 0.12 if coach.block_scheme == "read" else -0.1
	if P(att, setter).has("빠른 토스"):
		p2 -= 0.12
	if focused:
		p2 += 0.35
	if rng.randf() < p2:
		n += 1
		if rng.randf() < (1.0 - sq) * 0.5 + (0.25 if focused else 0.0):
			n += 1
	var lanes := []
	for pos in [2, 3, 4]:
		var pi: int = c[pos]
		var role: String = P(def, pi).pos
		var zf := 4.5
		if role == "OP" or role == "S":
			zf = 1.0
		elif role == "OH":
			zf = 8.0
		lanes.append([pi, absf(world(def, 0.4, zf).z - az)])
	lanes.sort_custom(func(a, b): return a[1] < b[1])
	var out := []
	for i in range(mini(n, lanes.size())):
		out.append(lanes[i][0])
	return out


## 공격 코스 → [shot, 방향(cross/line/""), 발동한 습관]
## 습관 조건이 맞으면 습관대로, 아니면 성향 × 상황 (블로커 수, 토스 질) × 판단력
func _pick_shot(hp: VBPlayer, nb: int, sq: float, hkind: String, ex: int) -> Array:
	if hkind == "dump":
		return ["tip", "", ""]
	if hp.habits.has("clutch_cross") and _pressure() >= 1.0 and rng.randf() < 0.9:
		return ["power", "cross", "clutch_cross"]
	if hp.habits.has("first_line") and ex == 0 and hkind != "quick" and rng.randf() < 0.75:
		return ["power", "line", "first_line"]
	if hp.habits.has("double_tip") and nb >= 2 and rng.randf() < 0.5:
		return ["tip", "", "double_tip"]
	if hp.habits.has("tired_roll") and hp.energy < 55.0 and rng.randf() < 0.6:
		return ["roll", "", "tired_roll"]
	var t: Dictionary = hp.tend
	var smart := hp.iq / 100.0
	var opts := [
		["power", float(t["power"]) * (1.0 + sq * 0.3)],
		["roll", float(t["roll"]) * (1.0 + (1.0 - sq) * 1.2)],
		["tip", float(t["tip"]) * (1.0 + (nb - 1) * 0.6 * smart)],
		["tool", float(t["tool"]) * (0.3 if nb < 2 else 1.0 + smart)],
	]
	var shot: String = _wpick(opts)[0]
	var dir := ""
	if shot == "power" and hkind != "quick":
		dir = "cross" if rng.randf() < hp.cross else "line"
	return [shot, dir, ""]


## 공이 향하는 지점 (월드 좌표, 바닥)
func _attack_target(def: int, contact: Vector3, shot: String, dir: String, hkind: String) -> Vector3:
	var sx := -1.0 if def == 0 else 1.0
	var z := contact.z
	match shot:
		"tip":
			return Vector3(sx * rng.randf_range(0.8, 2.6), 0.0, clampf(z + rng.randf_range(-1.5, 1.5), 0.4, 8.6))
		"roll":
			return Vector3(sx * rng.randf_range(5.0, 8.7), 0.0, rng.randf_range(0.4, 8.6))
	if hkind == "quick":
		return Vector3(sx * rng.randf_range(0.8, 4.0), 0.0, clampf(z + rng.randf_range(-2.5, 2.5), 0.3, 8.7))
	if dir == "line":
		return Vector3(sx * rng.randf_range(4.0, 8.7), 0.0, clampf(z + rng.randf_range(-0.9, 0.9), 0.3, 8.7))
	return Vector3(sx * rng.randf_range(2.5, 7.8), 0.0, clampf(9.0 - z + rng.randf_range(-1.5, 1.5), 0.3, 8.7))


func _pick_digger(def: int, blockers: Array, tip: bool) -> int:
	var c: Dictionary = _court[def]
	var opts := []
	for pos in c:
		var pi: int = c[pos]
		if pi in blockers:
			continue
		var role: String = P(def, pi).pos
		var w: float
		if tip:
			w = 2.0 if pos in [2, 3, 4] else 0.8
			if role == "S":
				w = 1.5
		else:
			w = 1.5 if pos in [1, 5, 6] else 0.6
			if role == "L":
				w = 3.0
			elif role == "S":
				w *= 0.4
		opts.append([pi, w])
	if opts.is_empty():
		return c[6]
	return _wpick(opts)[0]


func _nearest(team: int, p: Vector3, exclude: Array) -> int:
	var c: Dictionary = _court[team]
	var best := -1
	var bd := 1e9
	for pos in c:
		var pi: int = c[pos]
		if pi in exclude:
			continue
		var v: Vector2 = BASE[pos]
		var d := world(team, v.x, v.y).distance_to(Vector3(p.x, 0.0, p.z))
		if d < bd:
			bd = d
			best = pi
	return best


func _avg_dig(team: int) -> float:
	var c: Dictionary = _court[team]
	var s := 0.0
	for pos in [1, 5, 6]:
		s += P(team, c[pos]).rating("dig") + T(team).staff_bonus("dig")
	return s / 3.0


func _beat(kind: String, team: int, pi: int, to: Vector3, dur: float, peak: float,
		txt: String = "", from = null) -> Dictionary:
	var b := {
		"k": kind, "t": team, "p": pi, "to": to, "dur": dur, "peak": peak, "txt": txt,
		"hl": "", "hlp": 0.0, "moves": [], "blk": [],
	}
	if from != null:
		b["from"] = from
	_beats.append(b)
	return b


func _mark_hl(b: Dictionary, kind: String, prio: float) -> void:
	if prio <= _hl_best:
		return
	if _hl_beat != null:
		_hl_beat["hl"] = ""
	b["hl"] = kind
	b["hlp"] = prio
	_hl_beat = b
	_hl_best = prio


func _end(res: Dictionary, w: int, summary: String) -> Dictionary:
	res["winner"] = w
	res["summary"] = summary
	res["beats"] = _beats
	return res
