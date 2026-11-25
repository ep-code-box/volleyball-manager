# Safari 의 ChatGPT 대화에 요청 보내기 → 새 그림이 나오면 받아 저장
#   python3 gpt_ask.py "요청" 출력이름
import subprocess, json, sys, time, base64, os
def osa(js, t=60):
    scr = 'tell application "Safari" to do JavaScript ' + json.dumps(js, ensure_ascii=False) + ' in current tab of front window'
    r = subprocess.run(['osascript', '-e', scr], capture_output=True, text=True, timeout=t)
    if r.returncode: raise SystemExit('ERR ' + r.stderr[:300])
    return r.stdout.strip()
msg, name = sys.argv[1], sys.argv[2]
out = os.path.expanduser('~/Downloads/gpt_images')
before = set(json.loads(osa('JSON.stringify([...new Set([...document.querySelectorAll("img")].filter(i=>i.naturalWidth>300).map(i=>i.src))])')))
r = osa('(function(){var e=document.querySelector("#prompt-textarea")||document.querySelector("div.ProseMirror[contenteditable=true]");if(!e)return "no box";e.focus();document.execCommand("selectAll",false,null);document.execCommand("delete",false,null);'
        'document.execCommand("insertText",false,' + json.dumps(msg, ensure_ascii=False) + ');return "ok";})()')
print('입력', r, flush=True)
time.sleep(1.5)
r = osa('(function(){var b=document.querySelector("button[data-testid=send-button]")||document.querySelector("#composer-submit-button")||[...document.querySelectorAll("button")].find(x=>/보내|send/i.test(x.getAttribute("aria-label")||""));'
        'if(!b)return "no send";b.click();return "sent";})()')
print('보냄', r, flush=True)
t0 = time.time(); got = []
while time.time() - t0 < 420:
    time.sleep(10)
    now = json.loads(osa('JSON.stringify([...new Set([...document.querySelectorAll("img")].filter(i=>i.naturalWidth>300&&i.complete).map(i=>i.src))])'))
    new = [s for s in now if s not in before]
    busy = osa('!!document.querySelector("button[data-testid=stop-button]")')
    print(f'{int(time.time()-t0)}초 새 그림 {len(new)} 생성중 {busy}', flush=True)
    if new and busy == 'false':
        time.sleep(3)
        for k, s in enumerate(new):
            d = osa('(function(){var i=[...document.querySelectorAll("img")].find(x=>x.src==' + json.dumps(s) + ');'
                    'var c=document.createElement("canvas");c.width=i.naturalWidth;c.height=i.naturalHeight;'
                    'c.getContext("2d").drawImage(i,0,0);return c.toDataURL("image/png");})()', 120)
            p = f'{out}/{name}_{k+1}.png'
            open(p, 'wb').write(base64.b64decode(d.split(',', 1)[1])); got.append(p)
        break
print('받음', got)
