class_name VBTeam
extends RefCounted
## 팀: 로스터, 주전 라인업, 리베로, 감독·코치진, 경기 중 작전타임·교체 횟수.

var name := ""
var short := ""
var color := Color.WHITE
var color2 := Color.WHITE
var libero_color := Color.BLACK
var hair := Color("2a1d1a")

var roster: Array = []          # VBPlayer
## 주전 6명 (로스터 인덱스) — 5-1 로테이션 순서 [S, OH1, MB1, OP, OH2, MB2]
var starters: Array = []
var libero := -1
var coach: VBCoach
var staff: Array = []           # VBCoach (코치진)

var timeouts_left := 2
var subs_left := 6


func staff_bonus(attr: String) -> float:
	var s := 0.0
	for c in staff:
		s += float(c.bonus.get(attr, 0))
	return s


func reset_match() -> void:
	for p in roster:
		p.reset_match()
	coach.focus = -1
	coach.evidence = {}
	coach.known = {}
	coach.reset_set()


func reset_set() -> void:
	timeouts_left = 2
	subs_left = 6
	coach.reset_set()


## 같은 포지션 벤치 선수 중 지금 가장 쓸 만한 선수 (없으면 -1)
func best_bench(position: String, on_court: Array) -> int:
	var best := -1
	var bv := -1.0
	for i in roster.size():
		if i in on_court or i == libero:
			continue
		var p: VBPlayer = roster[i]
		if p.pos != position:
			continue
		var v := p.ovr() * p.fatigue() * (1.0 + p.confidence * 0.1)
		if v > bv:
			bv = v
			best = i
	return best


func value_now(i: int) -> float:
	var p: VBPlayer = roster[i]
	return p.ovr() * p.fatigue() * (1.0 + p.confidence * 0.1)
