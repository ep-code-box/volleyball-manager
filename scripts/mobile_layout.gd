extends RefCounted
## 세로 화면의 안전 영역 안에서 두 4:3 화면을 비율 그대로 최대 확대한다.
var top := Rect2(0, 0, 512, 384)
var bottom := Rect2(0, 384, 512, 384)

func update(area: Rect2) -> void:
	var k := minf(area.size.x / 512.0, area.size.y / 768.0)
	var size := Vector2(512, 384) * k
	var origin := area.position + (area.size - Vector2(size.x, size.y * 2.0)) * 0.5
	top = Rect2(origin, size)
	bottom = Rect2(Vector2(origin.x, top.end.y), size)

func touch(position: Vector2) -> Vector2i:
	if not bottom.has_point(position):
		return Vector2i(-1, -1)
	var p := (position - bottom.position) / bottom.size * Vector2(256, 192)
	return Vector2i(p)
