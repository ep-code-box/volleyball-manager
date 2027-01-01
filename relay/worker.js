// Cloudflare Workers 에서 도는 중계 서버. 방 하나가 Durable Object 하나다 (규칙은 room.js)
import { DurableObject } from "cloudflare:workers";
import { Room, newCode, parse } from "./room.js";
import { version } from "./version.js";

const LIFE = 3 * 3600 * 1000;      // 방은 길어야 세 시간

const wrap = (ws) => ({
  send: (m) => { try { ws.send(m); } catch { /* 이미 끊겼다 */ } },
  close: () => { try { ws.close(1000); } catch { /* 이미 닫혔다 */ } },
  get: () => ws.deserializeAttachment() ?? { role: "" },
  set: (d) => ws.serializeAttachment(d),
});

export class SpikeRoom extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.room = new Room({
      peer: (role) => ctx.getWebSockets().filter((w) => w.readyState === 1).map(wrap).find((w) => w.get().role === role) ?? null,
      load: () => ctx.storage.get("room"),
      save: async (rec) => { await ctx.storage.put("room", rec); if (!rec.up) await ctx.storage.setAlarm(Date.now() + LIFE); },
      drop: async () => { await ctx.storage.deleteAlarm(); await ctx.storage.deleteAll(); },
    });
  }
  async fetch(req) {
    const q = parse(req.url);
    if (new URL(req.url).searchParams.has("fresh")) {      // 새 방: 이미 쓰는 코드면 다른 코드를 뽑게 한다
      if (await this.ctx.storage.get("room")) return new Response(null, { status: 409 });
    }
    const [mine, theirs] = Object.values(new WebSocketPair());
    this.ctx.acceptWebSocket(theirs);
    await this.room.open(wrap(theirs), { ...q, code: q.code ?? req.headers.get("x-code") });
    return new Response(null, { status: 101, webSocket: mine });
  }
  webSocketMessage(ws, msg) { return this.room.message(wrap(ws), msg); }
  async webSocketClose(ws) { await this.room.close(wrap(ws)); wrap(ws).close(); }      // 여기서 마주 닫아야 나간 쪽도 닫힌다
  webSocketError(ws) { return this.room.close(wrap(ws)); }
  alarm() { return this.room.end(); }
}

export default {
  async fetch(req, env) {
    if (new URL(req.url).pathname === "/version") return version();
    const q = parse(req.url);
    if (!q || req.headers.get("upgrade")?.toLowerCase() !== "websocket") return new Response("spike relay", { status: q ? 426 : 404 });
    const at = (code) => env.ROOM.get(env.ROOM.idFromName(code));
    if (q.code) return at(q.code).fetch(req);
    for (let i = 0; i < 5; i++) {
      const code = newCode(), h = new Headers(req.headers), u = new URL(req.url);
      h.set("x-code", code); u.searchParams.set("fresh", "1");
      const r = await at(code).fetch(new Request(u, { headers: h }));
      if (r.status !== 409) return r;
    }
    return new Response("busy", { status: 503 });
  },
};
