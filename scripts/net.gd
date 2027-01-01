extends Node
## 온라인 대전의 전송: 게임 코드(nds/source/net.c)가 시키는 대로 방을 열고·찾고·들어가고, 메시지를 나른다.
## 내용은 보지 않는다. 순서가 바뀌거나 빠지지 않는 길 둘 가운데 먼저 이어진 쪽을 쓴다:
##   같은 와이파이 = ENet 으로 바로, 멀리 있는 친구 = 중계 서버(relay/)에 웹소켓으로 (밖으로 나가는 443 만 쓰므로 공유기를 건드리지 않는다)
## 방 찾기: 손님이 같은 망에 "방 있나요"(UDP 방송)를 1초마다 묻고, 방 주인만 답한다.

const FIND_PORT := 47810        # 방 주인이 듣는 포트. 한 기기에서 여럿 띄우면 다음 번호를 쓴다
const FIND_PORTS := 4
const ASK := "SPIKE?"
const ANS := "SPIKE!"
const RELAY := "wss://spike-relay.spike-manager.workers.dev"      # 중계 서버 (relay/). 비우면 방 코드를 쓰지 않는다. 시험은 환경 변수 SPIKE_RELAY
const NO_NEWS := 12.0           # 이만큼 소식이 없으면 끊긴 것으로 본다
const PAGE_URL := "https://github.com/ep-code-box/volleyball-manager/releases"      # 새 버전을 받는 곳 (주소는 서버가 주지 않고 여기 박아 둔다)
enum { OFF, HOST, SEARCH, JOIN, CODE, PAGE }      # net.h NM_*
const WHY := {"none": -1, "full": -1, "same": -2, "ver": -3}      # net.h NC_*

var core
var mode := OFF
var team := 0
var enet: ENetConnection
var peer: ENetPacketPeer
var up := false
var udp: PacketPeerUDP
var rooms := []                 # {ip, port, team, tag, t}
var shown := []                 # 화면에 보인 순서 (들어갈 때 이 번호로 온다)
var ask_t := 0.0
var join_t := 0.0
var out_buf := PackedByteArray()
var relay := ""
var ws: WebSocketPeer
var ws_up := false              # 상대와 중계로 이어졌다 (up 도 참)
var ws_news := 0.0              # 마지막 소식 뒤로 지난 시간
var ws_ping := 0.0
var ws_retry := 0.0
var room := ""                  # 내 방: "코드 열쇠" (끊겼다 돌아올 때 쓴다)
var closing := []               # 인사를 마저 보내고 닫는 중인 소켓


func setup(c) -> void:
	core = c
	out_buf.resize(4 + 65536)
	relay = OS.get_environment("SPIKE_RELAY") if OS.has_environment("SPIKE_RELAY") else RELAY


# 켤 때 한 번 가장 새 버전 번호를 묻는다 (relay/version.js). 보내는 것은 없고, 인터넷이 안 되면 조용히 넘어간다
func _ready() -> void:
	if relay == "":
		return
	var web := HTTPRequest.new()
	web.timeout = 8.0
	web.body_size_limit = 256
	add_child(web)
	web.request_completed.connect(func(result: int, status: int, _head: PackedStringArray, body: PackedByteArray) -> void:
		var m := RegEx.create_from_string("^v(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})\\s*$").search(body.get_string_from_ascii())
		if result == HTTPRequest.RESULT_SUCCESS and status == 200 and m:
			core.net_latest(int(m.get_string(1)) * 1000000 + int(m.get_string(2)) * 1000 + int(m.get_string(3)))
		web.queue_free())
	if web.request("http" + relay.trim_prefix("ws").trim_suffix("/") + "/version") != OK:
		web.queue_free()


func _process(dt: float) -> void:
	if core == null:
		return
	if mode == OFF or up:
		_flush()                # 나가기 전 마지막 인사까지 보낸다
	var cmd: int = core.net_cmd()
	if cmd == PAGE:
		OS.shell_open(PAGE_URL)
	elif cmd >= 0:
		_start(cmd & 255, cmd >> 8)
	if udp:
		_find(dt)
	if enet:
		_service(dt)
	if mode == HOST or mode == CODE:
		_relay(minf(dt, 1.0))      # 휴대폰에서 다른 앱에 다녀오면 dt 가 크다
	for w in closing.duplicate():
		w.poll()
		if w.get_ready_state() == WebSocketPeer.STATE_CLOSED:
			closing.erase(w)


func _start(m: int, arg: int) -> void:
	_stop()
	mode = m
	if m == HOST:
		team = arg
		enet = ENetConnection.new()
		if enet.create_host_bound("*", 0, 1, 1) != OK:      # 빈 포트 아무거나, 손님은 한 명
			_lost()
			return
		udp = PacketPeerUDP.new()
		for i in FIND_PORTS:
			if udp.bind(FIND_PORT + i) == OK:
				break
		if relay == "":
			core.net_code(-4)
		else:
			_dial("/host?")
	elif m == CODE:
		team = arg >> 20
		if relay == "":
			core.net_code(-4)
		else:
			_dial("/join/%06d?" % (arg & 0xfffff))
	elif m == SEARCH:
		rooms.clear()
		ask_t = 0.0
		udp = PacketPeerUDP.new()
		udp.bind(0)
		udp.set_broadcast_enabled(true)
		_show_rooms()
	elif m == JOIN:
		if arg >= shown.size():
			_lost()
			return
		enet = ENetConnection.new()
		if enet.create_host(1, 1) != OK:
			_lost()
			return
		peer = enet.connect_to_host(shown[arg].ip, shown[arg].port, 1)
		join_t = 0.0
		if peer == null:
			_lost()


func _stop() -> void:
	if ws and mode == HOST and not ws_up and ws.get_ready_state() == WebSocketPeer.STATE_OPEN:
		ws.send_text("bye")
	_hang_up()
	room = ""
	if peer and up:
		peer.peer_disconnect_later()
		enet.flush()
	if enet:
		enet.destroy()
	if udp:
		udp.close()
	enet = null
	peer = null
	udp = null
	up = false
	mode = OFF


func _lost() -> void:
	_stop()
	core.net_link(0)


func _find(dt: float) -> void:
	while udp.get_available_packet_count() > 0:
		var p := udp.get_packet()
		var ip := udp.get_packet_ip()
		var port := udp.get_packet_port()
		if mode == HOST and p == ASK.to_ascii_buffer() and not up:
			var a := ANS.to_ascii_buffer()
			a.resize(13)
			a.encode_u16(6, enet.get_local_port())
			a.encode_u8(8, team)
			a.encode_u32(9, core.net_tag())
			udp.set_dest_address(ip, port)
			udp.put_packet(a)
		elif mode == SEARCH and p.size() == 13 and p.slice(0, 6) == ANS.to_ascii_buffer():
			_add_room(ip, p.decode_u16(6), p.decode_u8(8), p.decode_u32(9))
	if mode != SEARCH:
		return
	ask_t -= dt
	if ask_t <= 0.0:
		ask_t = 1.0
		for to in ["255.255.255.255", "127.0.0.1"]:
			for i in FIND_PORTS:
				udp.set_dest_address(to, FIND_PORT + i)
				udp.put_packet(ASK.to_ascii_buffer())
	var now := Time.get_ticks_msec()
	rooms = rooms.filter(func(r): return now - r.t < 3500)
	_show_rooms()


func _add_room(ip: String, port: int, t: int, tag: int) -> void:
	for r in rooms:
		if r.port == port and r.tag == tag and (r.ip == ip or ip == "127.0.0.1" or r.ip == "127.0.0.1"):      # 같은 방이 두 길로 답했다
			r.t = Time.get_ticks_msec()
			r.team = t
			return
	if rooms.size() < 4:
		rooms.append({"ip": ip, "port": port, "team": t, "tag": tag, "t": Time.get_ticks_msec()})


func _show_rooms() -> void:
	shown = rooms.duplicate()
	var b := PackedByteArray([shown.size()])
	for r in shown:
		b.append(r.team)
		b.append(1 if r.tag == core.net_tag() else 0)
	core.net_rooms(b)


func _service(dt: float) -> void:
	if mode == JOIN and not up:
		join_t += dt
		if join_t > 6.0:
			_lost()
			return
	while enet:
		var ev: Array = enet.service(0)
		match ev[0]:
			ENetConnection.EVENT_CONNECT:
				peer = ev[1]
				if ws:                                     # 같은 와이파이로 먼저 이어졌다: 코드는 접는다
					if ws.get_ready_state() == WebSocketPeer.STATE_OPEN:
						ws.send_text("bye")
					_hang_up()
				peer.set_timeout(0, 8000, 12000)      # 12초 소식이 없으면 끊긴 것으로 본다
				up = true
				core.net_link(1)
			ENetConnection.EVENT_DISCONNECT:
				up = false                                 # 이미 끊긴 상대에게 인사하지 않는다
				_lost()
				return
			ENetConnection.EVENT_RECEIVE:
				var d := peer.get_packet()
				if d.size() > 0 and d.size() <= 65536:
					_take(d)
			ENetConnection.EVENT_ERROR:
				_lost()
				return
			_:
				return


func _take(d: PackedByteArray) -> void:
	var m := PackedByteArray()
	m.resize(4)
	m.encode_u32(0, d.size())
	m.append_array(d)
	core.net_in(m)


# ── 중계 (약속은 relay/room.js 머리말)

func _dial(path: String) -> void:
	_hang_up()
	ws = WebSocketPeer.new()
	ws.inbound_buffer_size = 1 << 18
	ws.outbound_buffer_size = 1 << 18
	ws_news = 0.0
	ws_ping = 0.0
	if ws.connect_to_url("%s%steam=%d&tag=%d" % [relay, path, team, core.net_tag()]) != OK:
		ws = null


func _hang_up() -> void:
	if ws and ws.get_ready_state() != WebSocketPeer.STATE_CLOSED:
		ws.close()
		closing.append(ws)
	ws = null
	ws_up = false


func _relay(dt: float) -> void:
	if up and not ws_up:
		return
	if ws == null:
		if mode == CODE:
			core.net_code(-4)
			return
		ws_retry -= dt                      # 방 주인: 같은 코드로 다시 들어간다
		if ws_retry <= 0.0 and relay != "":
			ws_retry = 3.0
			_dial("/host?" if room == "" else "/host?code=%s&key=%s&" % Array(room.split(" ")))
		return
	ws.poll()
	var st := ws.get_ready_state()
	while ws and ws.get_available_packet_count() > 0:
		ws_news = 0.0
		var d := ws.get_packet()
		if not ws.was_string_packet():
			if ws_up and d.size() > 0 and d.size() <= 65536:
				_take(d)
			continue
		var w := d.get_string_from_ascii().split(" ")
		if w[0] == "room" and w.size() == 3:
			room = w[1] + " " + w[2]
			core.net_code(int(w[1]))
		elif w[0] == "knock":
			ws.send_text("ok")
		elif w[0] == "wait":
			core.net_code(0)
		elif w[0] == "up":
			if enet:                            # 같은 와이파이 쪽 문은 닫는다
				enet.destroy()
				enet = null
				peer = null
			if udp:
				udp.close()
				udp = null
			ws_up = true
			up = true
			core.net_link(1)
		elif w[0] == "gone":
			_lost()
			return
		elif WHY.has(w[0]):
			if mode == CODE:
				core.net_code(WHY[w[0]])
				return
			room = ""                           # 내 방이 만료됐다: 새 코드를 받는다
			_hang_up()
			return
	if ws == null:
		return
	ws_news += dt
	ws_ping += dt
	if st == WebSocketPeer.STATE_OPEN and ws_ping > 4.0:
		ws_ping = 0.0
		ws.send_text("p")
	if st == WebSocketPeer.STATE_CLOSED or ws_news > NO_NEWS:
		if ws_up:
			_lost()
		elif mode == CODE:
			core.net_code(-4)
		else:
			_hang_up()
			ws_retry = 1.0
			if room == "":
				core.net_code(-4)


func _flush() -> void:
	while true:
		var n: int = core.net_out(out_buf)
		if n <= 4:
			return
		if ws_up and ws:
			ws.send(out_buf.slice(4, n))
		elif peer and up:
			peer.send(0, out_buf.slice(4, n), ENetPacketPeer.FLAG_RELIABLE)


func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST or what == NOTIFICATION_EXIT_TREE:
		_stop()
