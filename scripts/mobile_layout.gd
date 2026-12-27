extends RefCounted
## 화면 두 장을 놓는 자리.
## 세로: 두 4:3 화면을 위아래로, 안전 영역 안에서 비율 그대로 최대 확대한다.
## 가로 (2026-12-27 사용자 결정): 경기는 중계만 화면 가득, 누르면 감독 화면(아래 화면)이 오른쪽에서 나온다.
##   스토리·메뉴는 고르려면 아래 화면이 있어야 하므로 두 장을 나란히 놓는다.
const WIDE_MAX := 456   # C 의 VIEW_W_MAX
const PAD_H := 0.8      # 감독 화면의 높이 (화면 높이에 대한 비율). 위에 남는 자리로 점수판이 언제나 보인다
const PAD_W := 0.66     # 정사각형에 가까운 창에서 코트를 다 덮지 않게

var top := Rect2(0, 0, 512, 384)
var bottom := Rect2(0, 384, 512, 384)
var land := false
var area := Rect2(0, 0, 1024, 576)
var wide := 256         # 중계 폭 (NDS 픽셀, 높이 192)
var court := Rect2()    # 가로 경기의 중계 자리
var button := Rect2()   # 가로 경기의 메뉴 단추
var close := Rect2()    # 감독 화면 왼쪽에 붙은 닫기 손잡이
var turn := Rect2()     # 경기 중 세로 ↔ 가로 단추 (가로: 메뉴 단추 옆, 세로: 중계 오른쪽)


func update(a: Rect2, landscape := false) -> void:
	area = a
	land = landscape
	if land:
		var ratio := clampf(area.size.x / area.size.y, 256.0 / 192.0, WIDE_MAX / 192.0)
		wide = int(192.0 * ratio) & ~1
		var kc := minf(area.size.x / wide, area.size.y / 192.0)
		court = Rect2(area.position + (area.size - Vector2(wide, 192) * kc) * 0.5, Vector2(wide, 192) * kc)
		var b := area.size.y * 0.1
		button = Rect2(court.end - Vector2(b * 1.25, b * 1.25), Vector2(b, b))
		turn = Rect2(button.position - Vector2(b * 1.2, 0), button.size)
		side_by_side()
		return
	wide = 256
	var k := minf(area.size.x / 512.0, area.size.y / 768.0)
	var size := Vector2(512, 384) * k
	var origin := area.position + (area.size - Vector2(size.x, size.y * 2.0)) * 0.5
	top = Rect2(origin, size)
	bottom = Rect2(Vector2(origin.x, top.end.y), size)
	turn = Rect2(top.position + size * Vector2(0.885, 0.2), Vector2(size.x, size.x) * 0.1)


## 가로 · 스토리와 메뉴: 같은 크기로 나란히
func side_by_side() -> void:
	var size := Vector2(256, 192) * minf(area.size.x / 512.0, area.size.y / 192.0)
	top = Rect2(area.position + (area.size - Vector2(size.x * 2.0, size.y)) * 0.5, size)
	bottom = Rect2(Vector2(top.end.x, top.position.y), size)


## 가로 · 경기: 감독 화면을 오른쪽에서 꺼낸다 (open 0 숨음 ~ 1 다 나옴)
func slide(open: float) -> void:
	var size := Vector2(256, 192) * minf(court.size.y * PAD_H / 192.0, court.size.x * PAD_W / 256.0)
	top = court
	bottom = Rect2(Vector2(court.end.x - size.x * open, court.end.y - size.y), size)
	var b := button.size.x
	close = Rect2(bottom.position - Vector2(b, 0), Vector2(b, b))


func touch(position: Vector2) -> Vector2i:
	if not bottom.has_point(position):
		return Vector2i(-1, -1)
	var p := (position - bottom.position) / bottom.size * Vector2(256, 192)
	return Vector2i(p)
