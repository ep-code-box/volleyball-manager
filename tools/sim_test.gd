extends SceneTree
## 밸런스 점검: godot --headless --path . -s tools/sim_test.gd
## 실제 여자부 세트당 대략치(참고): 공격 득점 ~12, 블로킹 ~2, 서브 에이스 ~1, 상대 범실 ~6

const TeamDB := preload("res://scripts/data/team_db.gd")
const MatchEngine := preload("res://scripts/sim/match_engine.gd")


func _init() -> void:
	var N := 200
	var wins := [0, 0]
	var sets_total := 0
	var rallies := 0
	var ex_total := 0
	var hl := {}
	var kinds := {}
	var ev_count := {"timeout": 0, "sub": 0, "scout": 0}
	var habit_n := {}   # 습관 발동 → 간파 수
	var tot := {"kill": 0, "block": 0, "ace": 0, "err": 0}
	var five := 0
	var pstat := {}   # 이름 → [득점, 공격시도, 공격득점]
	for m in N:
		var teams := TeamDB.build_teams()
		var e = MatchEngine.new(teams, m + 1)
		e.auto_human = true
		while not e.finished:
			var r: Dictionary = e.sim_rally()
			rallies += 1
			ex_total += int(r["exchanges"])
			for b in r["beats"]:
				kinds[b["k"]] = kinds.get(b["k"], 0) + 1
				if b["hl"] != "" and float(b["hlp"]) >= 4.2:
					hl[b["hl"]] = hl.get(b["hl"], 0) + 1
			var info: Dictionary = e.apply_point(r["winner"])
			if not info["set_end"]:
				for ev in e.coach_decisions():
					ev_count[ev["type"]] += 1
		for t in teams:
			for k in t.coach.known:
				var hid: String = k.split(":")[1]
				habit_n[hid] = habit_n.get(hid, 0) + 1
		wins[e.winner] += 1
		sets_total += e.set_scores.size()
		if e.set_scores.size() == 5:
			five += 1
		for t in teams:
			for p in t.roster:
				for k in tot:
					tot[k] += int(p.st[k])
				var a: Array = pstat.get(p.name, [0, 0, 0])
				a[0] += p.st["pts"]
				a[1] += p.st["att"]
				a[2] += p.st["kill"]
				pstat[p.name] = a
	print("경기 %d  승리 PNK %d / GRN %d  풀세트 %d  평균 세트 %.2f" % [N, wins[0], wins[1], five, float(sets_total) / N])
	print("세트당 랠리 %.1f  랠리당 공수교대 %.2f" % [float(rallies) / sets_total, float(ex_total) / rallies])
	var per_set := float(sets_total * 2)
	print("팀·세트당  공격득점 %.1f  블로킹 %.1f  에이스 %.1f  범실 %.1f" % [tot["kill"] / per_set, tot["block"] / per_set, tot["ace"] / per_set, tot["err"] / per_set])
	print("경기당  작전타임 %.1f  교체 %.1f  습관 간파 %.1f" % [ev_count["timeout"] / float(N), ev_count["sub"] / float(N), ev_count["scout"] / float(N)])
	print("세트당 비트: ", kinds.keys().map(func(k): return "%s %.1f" % [k, kinds[k] / float(sets_total)]))
	print("세트당 컷신 후보: ", hl.keys().map(func(k): return "%s %.1f" % [k, hl[k] / float(sets_total)]))
	print("간파된 습관 (경기당): ", habit_n.keys().map(func(k): return "%s %.2f" % [VBPlayer.HABITS[k]["name"], habit_n[k] / float(N)]))
	var names := pstat.keys()
	names.sort_custom(func(a, b): return pstat[a][0] > pstat[b][0])
	print("경기당 득점 상위 (득점 / 공격성공률):")
	for i in mini(8, names.size()):
		var a: Array = pstat[names[i]]
		print("  %-10s %5.1f점  %4.1f%%" % [names[i], a[0] / float(N), 100.0 * a[2] / maxf(1.0, a[1])])
	quit()
