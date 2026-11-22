class_name VBPlayer
extends RefCounted
## 선수. 능력치(고정) + 특성 + 공격 성향 + 경기 중 상태(체력·자신감·기록).
## 엔진은 능력치를 직접 읽지 않고 rating() 을 거친다 — 체력·자신감·압박·특성이 여기서 한 번에 반영된다.

## 특성 → 능력치 보너스
const TRAIT_BONUS := {
	"파워서버": {"serve_power": 8},
	"목적타": {"serve_ctrl": 8},
	"철벽": {"block": 8},
	"블로킹 리딩": {"read": 10},
	"연타 장인": {"technique": 10},
	"블록 아웃": {"technique": 5},
	"빠른 토스": {"setting": 4},
	"수비 장인": {"dig": 8},
	"리시브 장인": {"receive": 8},
}
const TRAIT_DESC := {
	"클러치": "접전·세트포인트에서 더 강해진다",
	"새가슴": "접전에서 위축된다",
	"파워서버": "강한 서브, 에이스와 범실 모두 증가",
	"목적타": "노린 선수에게 정확히 서브",
	"철벽": "블로킹 득점 증가",
	"블로킹 리딩": "속공·토스 방향을 먼저 읽는다",
	"연타 장인": "블로킹이 붙으면 연타·페인트로 득점",
	"블록 아웃": "블로커 손을 노려 밖으로 쳐낸다",
	"빠른 토스": "빠른 토스로 블로커를 떼어낸다",
	"투 공격": "세터가 직접 넘기는 공격을 자주 쓴다",
	"수비 장인": "강타도 받아 올린다",
	"리시브 장인": "서브 리시브가 안정적",
	"백어택": "후위 공격 비중 증가",
	"분위기 메이커": "득점하면 팀 전체 자신감 상승",
	"강철 체력": "체력 소모가 적다",
}
## 행동 습관: 조건이 맞으면 높은 확률로 정해진 행동을 한다. 상대가 간파하면 역이용당한다.
const HABITS := {
	"clutch_cross": {"name": "위기엔 크로스", "role": "공격", "desc": "접전에서 강타를 크로스로 때린다", "counter": "수비가 크로스 코스를 미리 잡는다"},
	"first_line": {"name": "첫 공격은 직선", "role": "공격", "desc": "랠리 첫 공격은 라인 강타", "counter": "라인 수비를 세워 둔다"},
	"double_tip": {"name": "2인 블록엔 페인트", "role": "공격", "desc": "블로커가 둘 붙으면 페인트", "counter": "전위 수비가 앞으로 나온다"},
	"tired_roll": {"name": "지치면 연타", "role": "공격", "desc": "체력이 떨어지면 연타로 넘긴다", "counter": "후위가 연타를 기다린다"},
	"clutch_ace": {"name": "위기엔 에이스에게", "role": "토스", "desc": "접전에서 팀 최고 공격수에게 올린다", "counter": "에이스에게 블로커를 붙인다"},
	"good_quick": {"name": "좋은 리시브엔 속공", "role": "토스", "desc": "리시브가 정확하면 속공을 쓴다", "counter": "미들 블로커가 속공을 먼저 막는다"},
	"hot_hand": {"name": "잘 되는 쪽에 또", "role": "토스", "desc": "방금 득점한 공격수에게 다시 올린다", "counter": "그 공격수에게 블로커를 붙인다"},
	"quick_jumper": {"name": "속공부터 뜬다", "role": "블로킹", "desc": "속공에 먼저 반응해 날개 블로킹이 늦다", "counter": "속공 대신 날개 공격으로 흔든다"},
	"jump_shy": {"name": "강서브에 위축", "role": "리시브", "desc": "스파이크 서브를 받으면 흔들린다", "counter": "스파이크 서브로 집중 공략한다"},
	"safe_after_err": {"name": "범실 뒤엔 넣는 서브", "role": "서브", "desc": "서브 범실 다음엔 약하게 넣는다", "counter": "리시브가 편하게 받는다"},
	"same_target": {"name": "에이스 뒤 같은 곳", "role": "서브", "desc": "서브 에이스 다음엔 같은 선수를 노린다", "counter": "그 리시버를 미리 대비시킨다"},
}
const PHYSICAL := ["spike", "jump", "block", "serve_power", "dig", "speed"]

var name := ""
var num := 0
var pos := "OH"          # S / OH / MB / OP / L
var height := 180        # cm
var age := 25
var hand := "R"          # "L" = 왼손잡이 (라이트 공격 각도 유리)
var foreign := false
var tag := ""            # 칭호
var serve_style := ""     # spike 스파이크 서브 / jfloat 점프 플로터 / float 스탠딩 플로터
var float_move := -1      # 무회전 변화량 (플로터 위력)
var serve_spot := -1.0    # 서브 위치: 네트로부터 거리(m). 롱 플로터는 멀리서
var serve_zones := {}     # 선호 구역 가중치: "1" "5" "6" "short" "seam"
var routine := 2          # 서브 전 공 튕기는 횟수

# 기술
var serve_power := 50
var serve_ctrl := 50
var receive := 50
var setting := 50
var spike := 50
var technique := 50      # 코스·연타·블록아웃 기술
var block := 50
var read := 50           # 블로킹 리딩
var dig := 50
# 신체
var jump := 50
var speed := 50
var stamina := 50
# 멘탈
var iq := 50             # 판단력 (세터 배분·코스 선택)
var composure := 50      # 압박 상황 대처
var consistency := 50    # 높을수록 기복이 적다

var traits: Array = []
## 공격 성향 가중치: 강타 / 연타(롤샷) / 페인트(팁) / 블록아웃
var habits: Array = []    # HABITS 키
var cross := 0.6          # 강타 중 크로스 비율 (나머지 라인)
var tend := {"power": 0.76, "roll": 0.1, "tip": 0.08, "tool": 0.06}

# 경기 중 상태
var energy := 100.0      # 0~100
var confidence := 0.0    # -1 ~ 1
var st := {}
var last_serve := ""      # 직전 서브 결과: err / ace / in
var last_target := -1     # 직전 서브 목표 (상대 로스터 인덱스)


static func make(n: String, number: int, position: String, h: int, a: Array, tr: Array = [], extra: Dictionary = {}) -> VBPlayer:
	## a = [serve_power, serve_ctrl, receive, setting, spike, technique, block, read, dig, jump, speed, stamina, iq, composure, consistency]
	var p := VBPlayer.new()
	p.name = n
	p.num = number
	p.pos = position
	p.height = h
	var keys := ["serve_power", "serve_ctrl", "receive", "setting", "spike", "technique", "block", "read",
		"dig", "jump", "speed", "stamina", "iq", "composure", "consistency"]
	for i in keys.size():
		p.set(keys[i], a[i])
	p.traits = tr
	for k in extra:
		p.set(k, extra[k])
	if p.serve_style == "":
		if p.serve_power >= 80 or p.has("파워서버"):
			p.serve_style = "spike"
		elif p.serve_power >= 68:
			p.serve_style = "jfloat"
		else:
			p.serve_style = "float"
	if p.float_move < 0:
		p.float_move = maxi(30, p.serve_ctrl - 6)
	if p.serve_spot < 0.0:
		p.serve_spot = {"spike": 9.6, "jfloat": 10.4, "float": 10.8}[p.serve_style]
	if p.serve_zones.is_empty():
		p.serve_zones = {"1": 0.3, "5": 0.35, "6": 0.25, "seam": 0.1}
	if p.has("연타 장인"):
		p.tend = {"power": 0.54, "roll": 0.2, "tip": 0.2, "tool": 0.06}
	if p.has("블록 아웃"):
		p.tend["tool"] = 0.16
	if p.pos == "MB":
		p.tend = {"power": 0.85, "roll": 0.05, "tip": 0.08, "tool": 0.02}
	p.reset_match()
	return p


func has(t: String) -> bool:
	return t in traits


func reset_match() -> void:
	energy = 100.0
	confidence = 0.0
	last_serve = ""
	last_target = -1
	st = {"kill": 0, "ace": 0, "block": 0, "err": 0, "dig": 0, "pts": 0, "att": 0, "rcv": 0, "rcv_good": 0}


const SERVE_NAME := {"spike": "스파이크 서브", "jfloat": "점프 플로터", "float": "플로터 서브"}


func serve_name() -> String:
	return SERVE_NAME.get(serve_style, "")


## 체력 계수 (체력 0 → 0.75)
func fatigue() -> float:
	return 1.0 - (100.0 - energy) * 0.0025


## 상황이 반영된 능력치. pressure 0~1 (접전·세트포인트)
func rating(attr: String, pressure: float = 0.0) -> float:
	var v := float(get(attr))
	if attr in PHYSICAL:
		v *= fatigue()
	else:
		v *= lerpf(1.0, fatigue(), 0.4)
	v += confidence * 5.0
	if pressure > 0.0:
		var c := (composure - 60.0) * 0.12 * pressure
		if has("클러치"):
			c += 4.0 * pressure
		if has("새가슴"):
			c -= 5.0 * pressure
		v += c
	for t in traits:
		if TRAIT_BONUS.has(t):
			v += float(TRAIT_BONUS[t].get(attr, 0))
	return v


## 기복 (표준편차)
func noise() -> float:
	return (100.0 - consistency) * 0.12


## 스파이크 타점 (cm)
func attack_reach() -> float:
	return height + 55.0 + (30.0 + jump * 0.35) * fatigue()


func block_reach() -> float:
	return height + 50.0 + (25.0 + jump * 0.3) * fatigue()


func spend(amount: float, team_bonus: float = 0.0) -> void:
	var k := 1.3 - stamina * 0.006 - team_bonus * 0.01
	if has("강철 체력"):
		k *= 0.75
	energy = maxf(0.0, energy - amount * k)


func rest(amount: float) -> void:
	energy = minf(100.0, energy + amount)


func add_conf(v: float) -> void:
	confidence = clampf(confidence + v, -1.0, 1.0)


## 포지션별 종합 능력치
func ovr() -> int:
	var w := {}
	match pos:
		"S": w = {"setting": 4, "iq": 2, "serve_ctrl": 1, "block": 1, "dig": 1}
		"OH": w = {"spike": 3, "receive": 2, "technique": 1, "dig": 1, "serve_power": 1, "jump": 1}
		"MB": w = {"block": 3, "read": 2, "spike": 2, "jump": 1}
		"OP": w = {"spike": 4, "jump": 1, "serve_power": 1, "block": 1, "technique": 1}
		"L": w = {"receive": 3, "dig": 3, "speed": 1, "iq": 1}
	var s := 0.0
	var tw := 0.0
	for k in w:
		s += float(get(k)) * w[k]
		tw += w[k]
	return int(round(s / tw))
