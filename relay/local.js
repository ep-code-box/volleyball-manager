// 이 맥에서 시험할 때 쓰는 중계 서버 (규칙은 room.js 그대로): deno run --allow-net=127.0.0.1 relay/local.js [포트] [v9.9.9]
import { newCode, parse, Room } from "./room.js";
const VERSION = Deno.args[1];      // 새 버전 안내 시험: 이 번호를 답한다 (없으면 모른다고 답한다)

const rooms = new Map();
function at(code) {
  if (!rooms.has(code)) {
    const socks = new Set(); let rec;
    const r = { socks, used: () => !!rec };
    r.room = new Room({
      peer: (role) => [...socks].find((w) => w.live() && w.get().role === role) ?? null,
      load: async () => rec, save: async (x) => { rec = x; }, drop: async () => { rec = undefined; },
    });
    rooms.set(code, r);
  }
  return rooms.get(code);
}
export function serve(port) {
  return Deno.serve({ hostname: "127.0.0.1", port, onListen() {} }, (req) => {
    if (new URL(req.url).pathname === "/version") return new Response(VERSION ? VERSION + "\n" : "unknown\n", { status: VERSION ? 200 : 503 });
    const q = parse(req.url);
    if (!q || req.headers.get("upgrade") !== "websocket") return new Response("spike relay", { status: q ? 426 : 404 });
    if (!q.code) { q.code = newCode(); while (at(q.code).used()) q.code = newCode(); }
    const { socket, response } = Deno.upgradeWebSocket(req), r = at(q.code);
    socket.binaryType = "arraybuffer";
    let d = { role: "" }, turn = Promise.resolve();
    const ws = { send: (m) => { if (socket.readyState === 1) socket.send(m); }, close: () => { if (socket.readyState < 2) socket.close(1000); }, live: () => socket.readyState === 1, get: () => d, set: (x) => { d = x; } };
    const next = (f) => { turn = turn.then(f); };
    r.socks.add(ws);
    socket.onopen = () => next(() => r.room.open(ws, q));
    socket.onmessage = (e) => next(() => r.room.message(ws, e.data));
    socket.onerror = () => {};
    socket.onclose = () => { r.socks.delete(ws); next(() => r.room.close(ws)); };
    return response;
  });
}
if (import.meta.main) { serve(Number(Deno.args[0] ?? 47900)); console.log("중계 시험 서버를 켰다"); }
