extends RefCounted
## 팀·선수·감독 데이터.
## 실존 여자부 선수들의 '플레이 스타일 모티브'만 빌린 가상 선수입니다. 이름·외모는 창작.
##
## 선수마다 서브 시그니처(종류·무회전·위치·선호 구역·루틴)와 행동 습관(VBPlayer.HABITS)이 다르다.
##
## 능력치 배열 순서 (VBPlayer.make):
##  [서브파워, 서브정확, 리시브, 토스, 스파이크, 테크닉, 블로킹, 리딩, 디그, 점프, 스피드, 체력, 판단, 클러치, 안정성]


static func P(n: String, num: int, pos: String, h: int, a: Array, tr: Array = [], extra: Dictionary = {}) -> VBPlayer:
	return VBPlayer.make(n, num, pos, h, a, tr, extra)


static func build_teams() -> Array:
	return [_pink(), _green()]


static func _pink() -> VBTeam:
	var t := VBTeam.new()
	t.name = "인천 핑크스톰"
	t.short = "PNK"
	t.color = Color("e64a83")
	t.color2 = Color("ffffff")
	t.libero_color = Color("2d3047")
	t.hair = Color("2a1d1a")
	t.roster = [
		P("이다온", 3, "S", 176, [62, 78, 55, 88, 48, 70, 58, 62, 66, 62, 70, 78, 88, 80, 82], ["투 공격"], {"tag": "야전사령관", "serve_style": "jfloat", "float_move": 74, "serve_zones": {"1": 0.5, "seam": 0.3, "short": 0.2}, "routine": 2, "habits": ["clutch_ace"]}),
		P("김서진", 10, "OH", 192, [84, 76, 84, 60, 95, 88, 72, 78, 80, 86, 74, 80, 90, 94, 88], ["클러치", "파워서버"], {"tag": "월드클래스 에이스", "age": 34, "serve_zones": {"1": 0.4, "5": 0.4, "6": 0.2}, "routine": 3, "habits": ["clutch_cross"], "cross": 0.7}),
		P("한채윤", 13, "MB", 187, [60, 70, 40, 45, 76, 60, 84, 82, 48, 78, 62, 76, 72, 70, 76], ["블로킹 리딩"], {"serve_style": "float", "float_move": 72, "serve_spot": 12.6, "serve_zones": {"5": 0.5, "6": 0.5}, "routine": 1, "habits": ["quick_jumper"]}),
		P("엘레나 보리소바", 11, "OP", 191, [86, 62, 45, 42, 91, 74, 70, 66, 52, 84, 66, 72, 74, 76, 68], ["파워서버", "백어택"], {"tag": "외국인 거포", "hand": "L", "foreign": true, "serve_zones": {"1": 0.3, "5": 0.3, "6": 0.4}, "routine": 4, "habits": ["first_line", "same_target"], "cross": 0.45}),
		P("정하율", 7, "OH", 179, [68, 74, 78, 52, 75, 72, 60, 62, 72, 74, 76, 82, 70, 58, 72], ["리시브 장인"], {"serve_style": "jfloat", "float_move": 70, "serve_zones": {"short": 0.35, "seam": 0.35, "1": 0.3}, "routine": 2, "habits": ["tired_roll"]}),
		P("윤소담", 1, "MB", 185, [64, 68, 42, 44, 72, 58, 81, 74, 50, 76, 60, 74, 66, 66, 72], [], {"serve_style": "float", "float_move": 66, "serve_zones": {"6": 0.5, "1": 0.5}, "routine": 0, "habits": ["safe_after_err"]}),
		P("신아름", 5, "L", 166, [40, 60, 87, 62, 30, 40, 30, 40, 89, 50, 84, 84, 82, 78, 86], ["수비 장인"], {"tag": "수비 전문"}),
		P("백지우", 17, "S", 173, [55, 70, 50, 76, 40, 60, 50, 55, 60, 58, 66, 70, 72, 62, 70], [], {"serve_style": "float", "routine": 1}),
		P("박하린", 14, "OH", 182, [64, 66, 66, 50, 76, 66, 62, 60, 64, 78, 72, 70, 62, 58, 64], [], {"age": 21, "tag": "신인", "serve_style": "jfloat", "routine": 3, "habits": ["jump_shy"]}),
		P("조아라", 19, "MB", 186, [58, 66, 40, 42, 70, 55, 78, 70, 46, 74, 58, 72, 60, 60, 66], [], {"serve_style": "float", "serve_spot": 11.8, "routine": 2}),
		P("송유나", 9, "OP", 180, [66, 70, 48, 44, 74, 66, 64, 60, 56, 74, 68, 72, 64, 60, 68], [], {"serve_style": "jfloat", "routine": 2, "habits": ["safe_after_err"]}),
		P("문서하", 20, "L", 164, [38, 58, 80, 58, 28, 38, 28, 38, 82, 48, 80, 80, 72, 66, 76]),
	]
	t.starters = [0, 1, 2, 3, 4, 5]
	t.libero = 6
	t.coach = VBCoach.head("권태호", 78, 80, {
		"serve_risk": 0.65, "serve_target": "weak", "tempo": 0.4, "ace_reliance": 0.75,
		"block_scheme": "read", "timeout_run": 3, "sub_energy": 32.0,
	})
	t.staff = [
		VBCoach.staff("서민재", "세터 코치", {"setting": 2}),
		VBCoach.staff("오경란", "수비 코치", {"dig": 2, "receive": 2}),
	]
	return t


static func _green() -> VBTeam:
	var t := VBTeam.new()
	t.name = "수원 그린웨이브"
	t.short = "GRN"
	t.color = Color("1f9e6e")
	t.color2 = Color("fff6d6")
	t.libero_color = Color("f2b134")
	t.hair = Color("3b2414")
	t.roster = [
		P("오유진", 8, "S", 174, [64, 74, 52, 87, 46, 66, 55, 60, 64, 60, 72, 76, 84, 72, 80], ["빠른 토스"], {"serve_style": "float", "float_move": 82, "serve_spot": 12.4, "serve_zones": {"seam": 0.5, "5": 0.3, "short": 0.2}, "routine": 1, "habits": ["good_quick", "hot_hand"]}),
		P("모니카 로하스", 9, "OH", 189, [82, 66, 72, 50, 92, 80, 74, 70, 68, 88, 74, 74, 76, 80, 70], ["파워서버", "블록 아웃"], {"tag": "외국인 해결사", "foreign": true, "serve_zones": {"5": 0.5, "6": 0.3, "1": 0.2}, "routine": 3, "habits": ["double_tip"], "cross": 0.65}),
		P("양효주", 12, "MB", 190, [72, 70, 45, 48, 82, 66, 92, 86, 52, 80, 62, 72, 82, 84, 84], ["철벽", "클러치"], {"tag": "철벽 미들", "age": 35, "serve_style": "jfloat", "float_move": 76, "serve_zones": {"1": 0.6, "seam": 0.4}, "routine": 2}),
		P("서예린", 4, "OP", 183, [74, 72, 50, 46, 84, 74, 70, 64, 55, 80, 70, 76, 70, 64, 72], ["백어택"], {"serve_style": "jfloat", "float_move": 68, "serve_zones": {"short": 0.3, "5": 0.4, "6": 0.3}, "routine": 0, "habits": ["safe_after_err", "first_line"], "cross": 0.5}),
		P("고은비", 15, "OH", 180, [70, 76, 80, 55, 78, 78, 64, 66, 76, 72, 78, 80, 78, 70, 80], ["연타 장인", "분위기 메이커"], {"serve_style": "jfloat", "float_move": 72, "serve_zones": {"seam": 0.4, "1": 0.3, "5": 0.3}, "routine": 4, "habits": ["jump_shy"]}),
		P("최다빈", 16, "MB", 184, [60, 66, 40, 42, 70, 56, 78, 72, 46, 74, 60, 74, 62, 60, 70], [], {"serve_style": "float", "routine": 1, "habits": ["quick_jumper"]}),
		P("임가온", 2, "L", 164, [42, 60, 84, 60, 30, 40, 30, 40, 86, 50, 82, 82, 78, 72, 82], ["리시브 장인"]),
		P("남궁린", 18, "S", 172, [56, 72, 48, 78, 40, 58, 50, 54, 60, 56, 66, 72, 70, 60, 70], [], {"serve_style": "float", "routine": 2}),
		P("하예슬", 6, "OH", 178, [66, 70, 72, 50, 74, 70, 60, 58, 68, 72, 74, 78, 66, 56, 66], ["강철 체력"], {"serve_style": "jfloat", "routine": 1, "habits": ["first_line"]}),
		P("류지안", 21, "MB", 183, [58, 64, 40, 42, 68, 54, 76, 74, 46, 72, 58, 74, 64, 62, 68], [], {"age": 20, "tag": "신인", "serve_style": "float", "routine": 3}),
		P("장민서", 11, "OP", 179, [70, 66, 48, 44, 76, 64, 62, 58, 54, 76, 68, 70, 60, 54, 62], ["새가슴"], {"serve_style": "spike", "routine": 2, "habits": ["tired_roll"]}),
		P("나윤", 22, "L", 162, [40, 58, 78, 56, 28, 38, 28, 38, 80, 48, 80, 78, 70, 64, 74]),
	]
	t.starters = [0, 1, 2, 3, 4, 5]
	t.libero = 6
	t.coach = VBCoach.head("마르코 벨리니", 88, 68, {
		"serve_risk": 0.4, "serve_target": "spread", "tempo": 0.75, "ace_reliance": 0.4,
		"block_scheme": "commit", "timeout_run": 4, "sub_energy": 38.0,
	})
	t.staff = [
		VBCoach.staff("김도현", "수석 코치", {"block": 2}),
		VBCoach.staff("이수진", "트레이너", {"stamina": 10}),
	]
	return t
