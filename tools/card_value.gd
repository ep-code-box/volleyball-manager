extends SceneTree
## 카드별 가치 (짝 비교): 같은 시드·같은 결정 순간에서 그 카드를 '쓴 경우' vs '안 쓴 경우'
## 이후 5랠리 득점률 차이. godot --headless --path . -s tools/card_value.gd

const TeamDB := preload("res://scripts/data/team_db.gd")
const MatchEngine := preload("res://scripts/sim/match_engine.gd")
const IDS := ["feed", "counter", "focus", "tempo", "dig_up", "serve_target", "serve_hard", "serve_safe"]


func _run(id: String, use: bool, N: int) -> Array:
	var win_r := 0
	var n_r := 0
	for m in N:
		var teams := TeamDB.build_teams()
		var e = MatchEngine.new(teams, m + 1)
		var window := 0
		while not e.finished:
			var r: Dictionary = e.sim_rally()
			if window > 0:
				n_r += 1
				win_r += 1 if r["winner"] == 0 else 0
				window -= 1
			var info: Dictionary = e.apply_point(r["winner"])
			if info["set_end"]:
				window = 0
				continue
			e.coach_decisions()
			var d: Dictionary = e.check_decision()
			if d.is_empty():
				continue
			for c in d["cards"]:
				if c["id"] == id:
					window = 5
					if use:
						e.apply_order(0, c)
	return [win_r, n_r]


func _init() -> void:
	var N := 200
	for id in IDS:
		var a := _run(id, false, N)
		var b := _run(id, true, N)
		var pa: float = 100.0 * a[0] / maxf(1.0, a[1])
		var pb: float = 100.0 * b[0] / maxf(1.0, b[1])
		print("%-13s 안 씀 %.1f%% → 씀 %.1f%%  (%+.1f%%p, 표본 %d랠리)" % [id, pa, pb, pb - pa, b[1]])
	quit()
