// 중계 방 하나의 규칙. 두 감독을 이어 주고 받은 것을 그대로 넘긴다. 내용은 보지도 남기지도 않는다.
// 실행 환경(Cloudflare = worker.js, 이 맥 시험 = local.js)은 소켓과 저장만 맡는다.
//
// 글자 메시지 = 약속, 바이너리 = 게임 자료 (방이 이어진 뒤에만 넘긴다)
//   서버 → 주인: "room 코드 열쇠", "knock"(손님이 왔다. 살아 있으면 "ok" 로 답한다)
//   서버 → 손님: "wait"(방은 있고 주인을 부르는 중) 또는 거절 "none" "full" "same" "ver"
//   서버 → 둘 다: "up"(이어졌다), "gone"(상대가 끊겼다)
//   누구나 "p": 이어진 뒤에는 상대에게, 그 전에는 보낸 사람에게 돌아간다 (살아 있는지 확인)
//   주인 "bye": 방을 닫는다
// 휴대폰은 카톡으로 넘어가면 게임이 멈추고 연결이 끊길 수 있다. 그래서 주인이 사라져도 방은 남고, 열쇠로 다시 들어온다.
export const MAX = 65536;
const CODE = /^[1-9]\d{5}$/, NUM = /^\d{1,10}$/, KEY = /^[0-9a-f]{32}$/;
export const newCode = () => String(100000 + crypto.getRandomValues(new Uint32Array(1))[0] % 900000);
const newKey = () => [...crypto.getRandomValues(new Uint8Array(16))].map((b) => b.toString(16).padStart(2, "0")).join("");

export function parse(url) {      // 이상한 요청이면 null
  const u = new URL(url), q = u.searchParams, team = q.get("team") ?? "", tag = q.get("tag") ?? "";
  if (!NUM.test(team) || !NUM.test(tag)) return null;
  if (u.pathname === "/host") {
    const code = q.get("code"), key = q.get("key");
    if (code === null && key === null) return { role: "host", team, tag };
    return CODE.test(code ?? "") && KEY.test(key ?? "") ? { role: "host", team, tag, code, key } : null;
  }
  const m = u.pathname.match(/^\/join\/(\d{6})$/);
  return m && CODE.test(m[1]) ? { role: "guest", team, tag, code: m[1] } : null;
}

// io: peer(role) → 소켓 또는 null, load() / save(rec) / drop()   소켓: send, close, get(), set(data)
export class Room {
  constructor(io) { this.io = io; }

  async open(ws, q) {
    const rec = await this.io.load();
    const no = (why) => { ws.set({ role: "" }); ws.send(why); ws.close(); };
    if (q.role === "host") {
      if (rec && (rec.up || rec.key !== q.key)) return no("none");
      const old = this.io.peer("host");
      if (old) { old.set({ role: "" }); old.close(); }
      const key = rec ? rec.key : newKey();
      if (!rec) await this.io.save({ key, team: q.team, tag: q.tag, up: false });      // 방이 만료된 뒤 돌아온 주인은 같은 코드로 새로 연다
      ws.set({ role: "host" });
      ws.send(`room ${q.code} ${key}`);
      if (this.io.peer("guest")) ws.send("knock");
      return;
    }
    if (!rec) return no("none");
    if (rec.up || this.io.peer("guest")) return no("full");
    if (rec.tag !== q.tag) return no("ver");
    if (rec.team === q.team) return no("same");
    ws.set({ role: "guest" });
    ws.send("wait");
    this.io.peer("host")?.send("knock");
  }

  async message(ws, msg) {
    const d = ws.get();
    if (!d.role) return;
    const other = this.io.peer(d.role === "host" ? "guest" : "host");
    if (typeof msg !== "string") {
      if (msg.byteLength > MAX || !d.up) return this.end();
      other?.send(msg);
    } else if (msg === "p") (d.up && other ? other : ws).send("p");
    else if (msg === "ok" && d.role === "host" && !d.up && other) {
      ws.set({ role: "host", up: true }); other.set({ role: "guest", up: true });
      ws.send("up"); other.send("up");
      await this.io.save({ ...(await this.io.load()), up: true });
    } else if (msg === "bye" && d.role === "host" && !d.up) { other?.send("none"); await this.end(); }
  }

  async close(ws) {
    const d = ws.get();
    if (!d.role || !d.up) return;      // 이어지기 전에 끊긴 주인은 돌아올 수 있다
    this.io.peer(d.role === "host" ? "guest" : "host")?.send("gone");
    await this.end();
  }

  async end() {
    for (const r of ["host", "guest"]) { const w = this.io.peer(r); if (w) { w.set({ role: "" }); w.close(); } }
    await this.io.drop();
  }
}
