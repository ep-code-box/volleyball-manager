extends Node
## PC 판 소리: 게임 코드(nds/source/sound.h)가 부른 효과음을 낸다. 음원은 assets/sound/snd.bin (nds/tools/mksound.py)
## M 키: 소리 끄기·켜기, N 키: 해설만, B 키: 음악만 끄기·켜기

var streams: Array[AudioStreamWAV] = []
var pool: Array[AudioStreamPlayer] = []
var crowd := AudioStreamPlayer.new()
var voices: Array[AudioStreamWAV] = []      # 해설 (assets/sound/voice.bin, nds/tools/voice/pack.py)
var voice := AudioStreamPlayer.new()
var songs: Array[AudioStreamWAV] = []       # 배경 음악 (assets/sound/music.bin, nds/tools/mkmusic.py)
var music := AudioStreamPlayer.new()
var buf := PackedByteArray()
var next := 0
var muted := false


func _ready() -> void:
	buf.resize(4 * (2 + 24 * 3))
	var f := FileAccess.open("res://assets/sound/snd.bin", FileAccess.READ)
	if f == null:
		return
	var n := f.get_32()
	var rate := f.get_32()
	var ent := []
	for i in n:
		ent.append([f.get_32(), f.get_32(), f.get_32()])
	for e in ent:
		f.seek(e[0])
		var s := AudioStreamWAV.new()
		s.format = AudioStreamWAV.FORMAT_16_BITS
		s.mix_rate = rate
		s.data = f.get_buffer(e[1])
		if e[2]:
			s.loop_mode = AudioStreamWAV.LOOP_FORWARD
			s.loop_end = e[1] / 2
			crowd.stream = s
		streams.append(s)
	# 좌우 다섯 자리: 자리마다 버스 하나
	for k in 5:
		var b := AudioServer.bus_count
		AudioServer.add_bus()
		AudioServer.set_bus_name(b, "pan%d" % k)
		var p := AudioEffectPanner.new()
		p.pan = (k - 2) * 0.4
		AudioServer.add_bus_effect(b, p)
	var lim := AudioEffectHardLimiter.new()      # 환호·타격이 겹쳐도 찢어지지 않게
	lim.ceiling_db = -1.0
	AudioServer.add_bus_effect(0, lim)
	_load_voice()
	_load_music()
	for i in 20:
		var a := AudioStreamPlayer.new()
		add_child(a)
		pool.append(a)
	crowd.volume_db = -80
	add_child(crowd)
	crowd.play()


func _load_voice() -> void:
	if OS.has_environment("SPIKE_NOVOICE"):      # 검사용
		return
	var f := FileAccess.open("res://assets/sound/voice.bin", FileAccess.READ)
	if f == null:
		return
	var n := f.get_32()
	var rate := f.get_32()
	var ent := []
	for i in n:
		ent.append([f.get_32(), f.get_32()])
	for e in ent:
		f.seek(e[0])
		var s := AudioStreamWAV.new()
		s.format = AudioStreamWAV.FORMAT_IMA_ADPCM
		s.mix_rate = rate
		s.data = f.get_buffer(e[1])
		voices.append(s)
	var b := AudioServer.bus_count
	AudioServer.add_bus()
	AudioServer.set_bus_name(b, "voice")
	voice.bus = "voice"
	voice.volume_db = 1.0
	add_child(voice)
	for k in 5:      # 말하는 동안 환호·타격을 눌러 준다
		var c := AudioEffectCompressor.new()
		c.sidechain = "voice"
		c.threshold = -24.0
		c.ratio = 3.0
		c.attack_us = 8000.0
		c.release_ms = 260.0
		AudioServer.add_bus_effect(AudioServer.get_bus_index("pan%d" % k), c)


func _load_music() -> void:
	var f := FileAccess.open("res://assets/sound/music.bin", FileAccess.READ)
	if f == null:
		return
	var n := f.get_32()
	var rate := f.get_32()
	var ent := []
	for i in n:
		var e := [f.get_32(), f.get_32(), f.get_32(), f.get_32()]
		f.get_64()
		ent.append(e)
	for e in ent:
		f.seek(e[0])
		var s := AudioStreamWAV.new()
		s.format = AudioStreamWAV.FORMAT_IMA_ADPCM
		s.stereo = true
		s.mix_rate = rate
		s.data = f.get_buffer(e[1])
		if e[3] < 0x80000000:
			s.loop_mode = AudioStreamWAV.LOOP_FORWARD
			s.loop_begin = e[3]
			s.loop_end = e[2]
		songs.append(s)
	var b := AudioServer.bus_count
	AudioServer.add_bus()
	AudioServer.set_bus_name(b, "music")
	music.bus = "music"
	add_child(music)


func _unhandled_key_input(e: InputEvent) -> void:
	if e.pressed and not e.echo and e.physical_keycode == KEY_M:
		muted = not muted
		AudioServer.set_bus_mute(0, muted)
	if e.pressed and not e.echo and e.physical_keycode == KEY_N and not voices.is_empty():
		var b := AudioServer.get_bus_index("voice")
		AudioServer.set_bus_mute(b, not AudioServer.is_bus_mute(b))
	if e.pressed and not e.echo and e.physical_keycode == KEY_B and not songs.is_empty():
		var b := AudioServer.get_bus_index("music")
		AudioServer.set_bus_mute(b, not AudioServer.is_bus_mute(b))


func update(core) -> void:
	if streams.is_empty():
		return
	core.read_sounds(buf)
	var a := buf.to_float32_array()
	crowd.volume_db = linear_to_db(maxf(a[0], 0.0001))
	for i in int(a[1]):
		var id := int(a[2 + i * 3])
		if id >= 3000:
			music.volume_db = linear_to_db(maxf(a[3 + i * 3], 0.0001))
			continue
		if id >= 1999:
			if id == 1999 or id - 2000 >= songs.size():
				music.stop()
			else:
				music.stream = songs[id - 2000]
				music.volume_db = -80
				music.play()
			continue
		if id < 0 or (id >= streams.size() and id < 1000):
			continue
		if id >= 1000:
			if id - 1000 < voices.size():
				voice.stream = voices[id - 1000]
				voice.pitch_scale = clampf(a[3 + i * 3], 0.8, 1.3)      # 음성은 크기 자리에 빠르기가 온다
				voice.play()
			continue
		var p := pool[next]
		next = (next + 1) % pool.size()
		p.stream = streams[id]
		p.volume_db = linear_to_db(a[3 + i * 3])
		p.bus = "pan%d" % clampi(roundi(a[4 + i * 3] * 2.5) + 2, 0, 4)
		p.play()
