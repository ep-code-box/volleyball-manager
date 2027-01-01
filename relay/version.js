// 새 버전 안내: 공개 배포 목록에서 가장 새 번호 하나만 글자로 알려 준다 ("v0.6.6\n"). 게임은 아무것도 보내지 않는다.
// DS 는 https 를 못 해서 배포 페이지를 직접 못 본다. API 대신 피드를 읽는 것은 시간당 횟수 제한이 없어서다 (미리 보기 배포도 들어 있다)
const FEED = "https://github.com/ep-code-box/volleyball-manager/releases.atom";
export function newest(feed) {
  let best = null;
  for (const m of feed.matchAll(/\/releases\/tag\/v(\d{1,3})\.(\d{1,3})\.(\d{1,3})"/g)) {
    const v = m.slice(1).map(Number);
    if (!best || (v[0] - best[0] || v[1] - best[1] || v[2] - best[2]) > 0) best = v;
  }
  return best && `v${best.join(".")}\n`;
}
export async function version(get = fetch) {
  try {
    const r = await get(FEED, { headers: { "user-agent": "spike-relay" }, cf: { cacheTtl: 600, cacheEverything: true } }), v = r.ok && newest(await r.text());
    if (v) return new Response(v, { headers: { "content-type": "text/plain", "cache-control": "max-age=600" } });
  } catch { /* 배포 목록에 닿지 못했다 */ }
  return new Response("unknown\n", { status: 503 });
}
