extends SceneTree
## 창 없이 PC판 본체를 돌려 화면을 PNG로 저장 (확인용)
##   Godot --headless --path . -s tools/core_shot.gd -- --out=/tmp/x --keys=A@100,DOWN@200 --frames=400
func _init() -> void:
	var out := "/tmp/spike_shot"
	var frames := 300
	var presses := {}
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="): out = a.split("=")[1]
		elif a.begins_with("--frames="): frames = int(a.split("=")[1])
		elif a.begins_with("--keys="):
			for kv in a.split("=")[1].split(","):
				var p = kv.split("@")
				presses[int(p[1])] = p[0]
	var K := {"A": 1, "B": 2, "SELECT": 4, "START": 8, "RIGHT": 16, "LEFT": 32, "UP": 64, "DOWN": 128, "R": 256, "L": 512, "X": 1024, "Y": 2048}
	var core = ClassDB.instantiate("SpikeCore")
	if core == null:
		print("SpikeCore 없음"); quit(1); return
	var s: int = core.init(3, 12345)
	var t0 := Time.get_ticks_msec()
	for f in frames:
		var d := 0
		var tx := -1
		var ty := -1
		var touch := 0
		if presses.has(f):
			var k: String = presses[f]
			if k.begins_with("T"):
				var xy = k.substr(1).split("_")
				tx = int(xy[0]); ty = int(xy[1]); touch = 1
			else:
				d = K[k]
		core.frame(d, d, tx, ty, touch)
	var ms := Time.get_ticks_msec() - t0
	var tb := PackedByteArray(); tb.resize(256 * s * 192 * s * 4)
	var bb := PackedByteArray(); bb.resize(256 * 192 * 4)
	core.read_top(tb); core.read_bottom(bb)
	Image.create_from_data(256 * s, 192 * s, false, Image.FORMAT_RGBA8, tb).save_png(out + "_top.png")
	Image.create_from_data(256, 192, false, Image.FORMAT_RGBA8, bb).save_png(out + "_bot.png")
	print("프레임 ", frames, " / ", ms, "ms  (프레임당 ", float(ms) / frames, "ms)")
	quit()
