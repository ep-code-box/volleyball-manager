extends SceneTree
## 감독 효과 실험: 같은 선수단에 감독만 바꿔서 승률 비교
## godot --headless --path . -s tools/coach_swap.gd

const TeamDB := preload("res://scripts/data/team_db.gd")
const MatchEngine := preload("res://scripts/sim/match_engine.gd")


func _run(swap: bool, N: int) -> Array:
	var wins := [0, 0]
	var ace_share := 0.0
	for m in N:
		var teams := TeamDB.build_teams()
		if swap:
			var c = teams[0].coach
			teams[0].coach = teams[1].coach
			teams[1].coach = c
		var e = MatchEngine.new(teams, m + 1)
		e.auto_human = true
		while not e.finished:
			var info: Dictionary = e.apply_point(e.sim_rally()["winner"])
			if not info["set_end"]:
				e.coach_decisions()
		wins[e.winner] += 1
		var tk := 0
		for p in teams[0].roster:
			tk += p.st["att"]
		ace_share += float(teams[0].roster[1].st["att"]) / maxf(1.0, tk)
	return [wins, ace_share / N]


func _init() -> void:
	var a := _run(false, 300)
	var b := _run(true, 300)
	print("PNK 선수단 + 권태호(에이스 의존·강서브)    : PNK 승 %d/300, 김서진 공격 점유율 %.0f%%" % [a[0][0], a[1] * 100])
	print("PNK 선수단 + 벨리니(빠른 배구·고른 분배)  : PNK 승 %d/300, 김서진 공격 점유율 %.0f%%" % [b[0][0], b[1] * 100])
	quit()
