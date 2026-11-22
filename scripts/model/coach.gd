class_name VBCoach
extends RefCounted
## 감독 / 코치. 감독은 전술(스타일)과 경기 중 판단을 갖고, 코치는 역할별 팀 보너스를 준다.

var name := ""
var role := "감독"          # 감독 / 수석코치 / 수비코치 / 트레이너 ...
var tactics := 60           # 분석력: 상대 주포 파악, 블로킹 집중 정확도
var motivation := 60        # 작전타임 효과
var bonus := {}             # 코치: 능력치 보너스 {"dig": 2} / 트레이너: {"stamina": 10}

# 감독 스타일
var serve_risk := 0.5       # 0 안전 ~ 1 강서브
var serve_target := "weak"  # weak = 약한 리시버 집중 / spread = 분산
var tempo := 0.5            # 속공·파이프 비중
var ace_reliance := 0.5     # 에이스 몰빵 정도
var block_scheme := "read"  # read = 보고 따라가기 / commit = 속공 먼저 막기
var timeout_run := 3        # 상대 연속 득점이 이만큼이면 작전타임
var sub_energy := 35.0      # 체력이 이 아래면 교체

# 경기 중 분석
var focus := -1             # 블로킹을 집중할 상대 선수 인덱스
var focus_manual := false   # 감독(플레이어)이 직접 지정했으면 분석으로 바꾸지 않는다
var opp_kills := {}         # 이번 세트 상대 선수별 공격 득점
var evidence := {}          # "상대선수:습관" → 목격 횟수
var known := {}             # 간파한 상대 습관


static func head(n: String, tac: int, mot: int, style: Dictionary) -> VBCoach:
	var c := VBCoach.new()
	c.name = n
	c.tactics = tac
	c.motivation = mot
	for k in style:
		c.set(k, style[k])
	return c


static func staff(n: String, r: String, b: Dictionary) -> VBCoach:
	var c := VBCoach.new()
	c.name = n
	c.role = r
	c.bonus = b
	return c


func reset_set() -> void:
	opp_kills = {}


## 상대 득점 기록 → 집중 마크 대상 갱신 (분석력이 높을수록 빨리, 정확히)
func scout(opp_hitter: int, rng: RandomNumberGenerator) -> void:
	opp_kills[opp_hitter] = opp_kills.get(opp_hitter, 0) + 1
	if focus_manual or rng.randf() * 100.0 > tactics:
		return
	var best := -1
	var bk := 2
	for k in opp_kills:
		if opp_kills[k] > bk:
			bk = opp_kills[k]
			best = k
	if best >= 0:
		focus = best


## 상대 습관 목격. 근거가 충분히 쌓이면 간파 (분석력이 높을수록 빨리). 새로 간파하면 true
func observe(opp_pi: int, habit: String) -> bool:
	var key := "%d:%s" % [opp_pi, habit]
	if known.has(key):
		return false
	evidence[key] = evidence.get(key, 0) + 1
	var need := 2 + int((100 - tactics) / 12.0)
	if evidence[key] >= need:
		known[key] = true
		return true
	return false


func knows(opp_pi: int, habit: String) -> bool:
	return known.has("%d:%s" % [opp_pi, habit])


func style_text() -> String:
	var a := []
	a.append("강서브" if serve_risk >= 0.6 else ("안정 서브" if serve_risk <= 0.35 else "중간 서브"))
	a.append("목적타" if serve_target == "weak" else "분산 서브")
	a.append("빠른 배구" if tempo >= 0.6 else "높은 배구")
	a.append("에이스 의존" if ace_reliance >= 0.6 else "고른 분배")
	return " · ".join(a)
