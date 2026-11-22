extends SceneTree
## 감독 지시 효과 실험: godot --headless --path . -s tools/order_test.gd
##  A: 지시 없음 (작전타임만 AI)  B: 무작위 카드  C: '대비'>'에이스'>나머지 순으로 고르기

const TeamDB := preload("res://scripts/data/team_db.gd")
const MatchEngine := preload("res://scripts/sim/match_engine.gd")


func _run(policy: String, N: int) -> Dictionary:
	var wins := 0
	var decisions := 0
	var hits := 0
	var rng := RandomNumberGenerator.new()
	rng.seed = 99
	for m in N:
		var teams := TeamDB.build_teams()
		var e = MatchEngine.new(teams, m + 1)
		e.auto_human = policy == "none"
		while not e.finished:
			var info: Dictionary = e.apply_point(e.sim_rally()["winner"])
			if info["set_end"]:
				continue
			for ev in e.coach_decisions():
				if ev["type"] == "order" and ev["team"] == 0:
					hits += 1
			var d: Dictionary = e.check_decision()
			if d.is_empty():
				continue
			decisions += 1
			var cards: Array = d["cards"]
			var pick: Dictionary = cards[rng.randi_range(0, cards.size() - 1)]
			if policy == "smart":
				var pref := ["counter", "feed", "focus", "serve_target"]
				var best := 99
				for c in cards:
					var i := pref.find(c["id"])
					if i >= 0 and i < best:
						best = i
						pick = c
			e.apply_order(0, pick)
		if e.winner == 0:
			wins += 1
	return {"win": 100.0 * wins / N, "dec": float(decisions) / N, "hit": float(hits) / N}


func _init() -> void:
	var N := 150
	for pol in ["none", "random", "smart"]:
		var r := _run(pol, N)
		print("%-7s PNK 승률 %.0f%%  결정 %.1f회/경기  지시 적중 %.1f회/경기" % [pol, r["win"], r["dec"], r["hit"]])
	quit()
