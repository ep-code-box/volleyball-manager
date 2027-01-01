// 검사: deno test --allow-net=127.0.0.1 --allow-env=RELAY relay/
// 켜 둔 서버에 대고: RELAY=ws://127.0.0.1:8787 (wrangler dev) 처럼 주소를 준다
import { serve } from "./local.js";
import { newest, version } from "./version.js";
const OUT = Deno.env.get("RELAY"), PORT = 47911, U = OUT ?? `ws://127.0.0.1:${PORT}`;
const eq = (a, b) => { if (a !== b) throw new Error(`${a} ≠ ${b}`); };
function dial(path) {
  const s = new WebSocket(U + path), box = [], wait = [];
  s.binaryType = "arraybuffer";
  const put = (m) => { const w = wait.shift(); w ? w(m) : box.push(m); };
  s.onmessage = (e) => put(typeof e.data === "string" ? e.data : new Uint8Array(e.data));
  s.onclose = () => put(null); s.onerror = () => {};
  return { s, send: (m) => s.send(m), close: () => s.close(), next: () => box.length ? Promise.resolve(box.shift()) : new Promise((r, no) => { const t = setTimeout(() => no(new Error("답이 없다")), 3000); wait.push((m) => { clearTimeout(t); r(m); }); }) };
}
async function host(q = "team=1&tag=9") { const h = dial("/host?" + q), [w, code, key] = (await h.next()).split(" "); eq(w, "room"); return { ...h, code, key }; }
async function pair() { const h = await host(), g = dial(`/join/${h.code}?team=2&tag=9`); eq(await g.next(), "wait"); eq(await h.next(), "knock"); h.send("ok"); eq(await h.next(), "up"); eq(await g.next(), "up"); return [h, g]; }

Deno.test({ name: "중계 방", sanitizeOps: false, sanitizeResources: false }, async (t) => {
  const srv = OUT ? null : serve(PORT);
  await t.step("이어지고 순서대로 넘긴다", async () => {
    const [h, g] = await pair();
    for (let i = 0; i < 300; i++) { const m = new Uint8Array(1 + i * 37 % 9000).fill(i); (i & 1 ? h : g).send(m); }
    for (let i = 0; i < 300; i++) { const m = await (i & 1 ? g : h).next(); eq(m.length, 1 + i * 37 % 9000); eq(m[0], i & 255); }
    g.send("p"); eq(await h.next(), "p");
    eq(await dial(`/join/${h.code}?team=3&tag=9`).next(), "full");
    g.close(); eq(await g.next(), null); eq(await h.next(), "gone"); eq(await h.next(), null);
    eq(await dial(`/join/${h.code}?team=2&tag=9`).next(), "none");      // 끝난 방의 코드는 못 쓴다
  });
  await t.step("거절해도 방은 그대로다", async () => {
    const h = await host();
    eq(await dial(`/join/${h.code}?team=1&tag=9`).next(), "same");
    eq(await dial(`/join/${h.code}?team=2&tag=8`).next(), "ver");
    eq(await dial(`/join/${h.code === "123456" ? "123457" : "123456"}?team=2&tag=9`).next(), "none");
    h.send("p"); eq(await h.next(), "p");
    const g = dial(`/join/${h.code}?team=2&tag=9`); eq(await g.next(), "wait"); eq(await h.next(), "knock");
    h.send("bye"); eq(await g.next(), "none");
  });
  await t.step("주인이 끊겼다 돌아와도 같은 코드다", async () => {
    const h = await host(); h.close(); eq(await h.next(), null);
    const g = dial(`/join/${h.code}?team=2&tag=9`); eq(await g.next(), "wait");
    eq(await dial(`/host?team=1&tag=9&code=${h.code}&key=${"0".repeat(32)}`).next(), "none");      // 열쇠가 틀리면 남이다
    const b = dial(`/host?team=1&tag=9&code=${h.code}&key=${h.key}`);
    eq(await b.next(), `room ${h.code} ${h.key}`); eq(await b.next(), "knock"); b.send("ok"); eq(await b.next(), "up"); eq(await g.next(), "up");
    b.send(new Uint8Array(65537)); eq(await g.next(), null);      // 너무 큰 자료면 방을 닫는다
  });
  await t.step("이상한 요청은 받지 않는다", async () => {
    for (const p of ["/", "/host", "/join/12?team=1&tag=1", "/join/012345?team=1&tag=1", "/host?team=1&tag=1&code=123456&key=x"]) { const r = await fetch(U.replace(/^ws/, "http") + p); await r.body?.cancel(); eq(r.status, 404); }
  });
  await srv?.shutdown().catch(() => {});
});

Deno.test("새 버전 번호", async () => {
  const f = (...v) => v.map((x) => `<link href="https://github.com/a/b/releases/tag/${x}"/>`).join("\n");
  eq(newest(f("v0.6.6", "v0.6.10", "v0.6.9")), "v0.6.10\n"); eq(newest(f("v0.9.9", "v1.0.0")), "v1.0.0\n"); eq(newest(f("v0.6", "beta")), null);
  eq(await (await version(async () => new Response(f("v0.7.0")))).text(), "v0.7.0\n");
  eq((await version(async () => { throw new Error(); })).status, 503); eq((await version(async () => new Response("", { status: 500 }))).status, 503);
});
