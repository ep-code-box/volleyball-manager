extends SceneTree
var failures := 0
func check(ok: bool, message: String) -> void:
	if not ok:
		push_error(message)
		failures += 1
func _initialize() -> void:
	var layout = load("res://scripts/mobile_layout.gd").new()
	for size in [Vector2(512,1138),Vector2(512,910),Vector2(512,768),Vector2(768,1024)]:
		var area := Rect2(Vector2.ZERO,size)
		layout.update(area)
		check(is_equal_approx(layout.top.size.x/layout.top.size.y,4.0/3.0),"위 화면 비율 유지")
		check(is_equal_approx(layout.bottom.size.x/layout.bottom.size.y,4.0/3.0),"아래 화면 비율 유지")
		check(area.encloses(layout.top) and area.encloses(layout.bottom),"게임 화면 잘림")
		check(layout.bottom.position.y == layout.top.end.y,"화면 연결")
		check(is_equal_approx(layout.top.size.x,area.size.x) or is_equal_approx(layout.top.size.y*2,area.size.y),"비율을 지킨 최대 크기")
		check((Rect2(layout.top.position,Vector2(layout.top.size.x,layout.top.size.y*2)).get_center()-area.get_center()).length()<0.01,"두 화면 중앙 정렬")
		check(layout.touch(layout.bottom.position+Vector2(1,1))==Vector2i(0,0),"아래 화면 시작 터치")
		check(layout.touch(layout.bottom.end-Vector2(1,1))==Vector2i(255,191),"아래 화면 끝 터치")
		check(layout.touch(layout.top.get_center())==Vector2i(-1,-1),"위 화면은 아래 화면 터치가 아님")
	print("세로 배치·비율 유지·터치 검사: ",failures,"개 실패")
	quit(1 if failures else 0)
