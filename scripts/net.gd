extends Node
## 온라인 대전의 전송: 게임 코드(nds/source/net.c)가 시키는 대로 방을 열고·찾고·들어가고, 메시지를 나른다.
## 내용은 보지 않는다. 신뢰 채널 하나(ENet)라 순서가 바뀌거나 빠지지 않는다.
## 방 찾기: 손님이 같은 망에 "방 있나요"(UDP 방송)를 1초마다 묻고, 방 주인만 답한다.

const FIND_PORT := 47810        # 방 주인이 듣는 포트. 한 기기에서 여럿 띄우면 다음 번호를 쓴다
const FIND_PORTS := 4
const ASK := "SPIKE?"
const ANS := "SPIKE!"
enum { OFF, HOST, SEARCH, JOIN }      # net.h NM_*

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


func setup(c) -> void:
	core = c
	out_buf.resize(4 + 65536)


func _process(dt: float) -> void:
	if core == null:
		return
	if mode == OFF or up:
		_flush()                # 나가기 전 마지막 인사까지 보낸다
	var cmd: int = core.net_cmd()
	if cmd >= 0:
		_start(cmd & 255, cmd >> 8)
	if udp:
		_find(dt)
	if enet:
		_service(dt)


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
					var m := PackedByteArray()
					m.resize(4)
					m.encode_u32(0, d.size())
					m.append_array(d)
					core.net_in(m)
			ENetConnection.EVENT_ERROR:
				_lost()
				return
			_:
				return


func _flush() -> void:
	while true:
		var n: int = core.net_out(out_buf)
		if n <= 4:
			return
		if peer and up:
			peer.send(0, out_buf.slice(4, n), ENetPacketPeer.FLAG_RELIABLE)


func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST or what == NOTIFICATION_EXIT_TREE:
		_stop()
