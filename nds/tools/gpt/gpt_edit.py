# Safari ChatGPT 에 그림 한 장을 첨부해 "머리만 바꾸기" 같은 편집 요청 → 새 그림 저장
#   python3 gpt_edit.py 원본.png "요청" 출력경로.png
# 자세·몸 크기·손 위치는 원본 그대로 두고 일부만 바꿀 때 쓴다 (헤어 세트 등)
import subprocess, json, sys, time, base64, os, io, tempfile
from PIL import Image
# SAFARI_WIN=창번호: 그 창의 ChatGPT 탭만 쓴다 (뒤쪽 탭이어도 된다. 사용자가 보는 탭을 건드리지 않는다)
TAB = f'(first tab of window id {os.environ["SAFARI_WIN"]} whose URL starts with "https://chatgpt.com")' if os.environ.get('SAFARI_WIN') else 'current tab of front window'
def osa(js, t=90):
    scr = 'tell application "Safari" to do JavaScript ' + json.dumps(js, ensure_ascii=False) + ' in ' + TAB
    with tempfile.NamedTemporaryFile('w', suffix='.applescript', delete=False, encoding='utf-8') as f: f.write(scr)
    r = subprocess.run(['osascript', f.name], capture_output=True, text=True, timeout=t); os.unlink(f.name)
    if r.returncode: raise SystemExit('ERR ' + r.stderr[:300])
    return r.stdout.strip()
src, msg, dst = sys.argv[1], sys.argv[2], sys.argv[3]
srcs = src.split(',')   # 첨부 여러 장: "a.png,b.png"
def b64of(f):
    buf = io.BytesIO(); Image.open(f).convert('RGB').save(buf, 'PNG', optimize=True); return base64.b64encode(buf.getvalue()).decode()
files_js = '[' + ','.join('[' + json.dumps(b64of(f)) + ',' + json.dumps(os.path.basename(f)) + ']' for f in srcs) + ']'
if os.environ.get('NEWCHAT') == '1':   # 새 대화에서 (같은 대화의 앞 그림을 섞어 그리는 일을 막는다)
    osa('location.href="https://chatgpt.com/";"ok"'); time.sleep(10)
    for _ in range(15):
        if osa('!!(document.querySelector("#prompt-textarea")||document.querySelector("div.ProseMirror[contenteditable=true]"))+""') == 'true': break
        time.sleep(2)
for _ in range(30):   # 글상자가 먼저 뜨고 첨부 칸은 몇 초 늦게 생긴다
    if osa('(document.querySelectorAll("input[type=file]").length>0)+""') == 'true': break
    time.sleep(2)
before = set(json.loads(osa('JSON.stringify([...new Set([...document.querySelectorAll("img")].filter(i=>i.naturalWidth>300).map(i=>i.src))])')))
r = osa('(function(){var inp=[...document.querySelectorAll("input[type=file]")].find(x=>/image/.test(x.accept||"")||!x.accept);if(!inp)return "no input";'
        'var dt=new DataTransfer();' + files_js + '.forEach(function(p){var bin=atob(p[0]);var a=new Uint8Array(bin.length);for(var i=0;i<bin.length;i++)a[i]=bin.charCodeAt(i);'
        'dt.items.add(new File([a],p[1],{type:"image/png"}));});inp.files=dt.files;'
        'inp.dispatchEvent(new Event("change",{bubbles:true}));return "attached";})()', 180)
print('첨부', r, flush=True)
if r != 'attached': sys.exit(2)
time.sleep(6 + 4 * len(srcs))
r = osa('(function(){var e=document.querySelector("#prompt-textarea")||document.querySelector("div.ProseMirror[contenteditable=true]");if(!e)return "no box";e.focus();document.execCommand("selectAll",false,null);document.execCommand("delete",false,null);'
        'document.execCommand("insertText",false,' + json.dumps(msg, ensure_ascii=False) + ');return "ok";})()')
print('입력', r, flush=True)
for _ in range(20):   # 첨부 올리기가 끝나야 보내기 버튼이 켜진다
    time.sleep(2)
    r = osa('(function(){var b=document.querySelector("button[data-testid=send-button]")||document.querySelector("#composer-submit-button")||[...document.querySelectorAll("button")].find(x=>/^(보내기|Send prompt|Send)$/.test(x.getAttribute("aria-label")||""));'
            'if(!b||b.disabled)return "wait";b.click();return "sent";})()')
    if r == 'sent': break
print('보냄', r, flush=True)
if r != 'sent': sys.exit(3)
time.sleep(5)
key = ''.join(msg.split())[-20:]
mine = osa('(function(){var us=document.querySelectorAll("[data-message-author-role=user]");var u=us[us.length-1];return u&&u.innerText.replace(/\\s/g,"").includes(' + json.dumps(key, ensure_ascii=False) + ')?"yes":"no";})()')
print('내 메시지 확인', mine, flush=True)
t0 = time.time()
while time.time() - t0 < 480:
    time.sleep(10)
    # 내가 방금 보낸 메시지(마지막 사용자 메시지) 뒤에 있는 생성 그림만 (이전 대화·앞 응답 그림을 잘못 받지 않게)
    now = json.loads(osa('(function(){var us=[...document.querySelectorAll("[data-message-author-role=user], img")].filter(x=>x.tagName!="IMG"||/사용자 첨부|\\.png$/.test(x.alt||""));var u=us[us.length-1];'
                         'return JSON.stringify([...new Set([...document.querySelectorAll("img")].filter(i=>i.naturalWidth>300&&i.complete&&/생성된 이미지|Generated image/.test(i.alt||"")'
                         '&&u&&(u.compareDocumentPosition(i)&Node.DOCUMENT_POSITION_FOLLOWING)).map(i=>i.src))]);})()'))
    new = [s for s in now if s not in before]
    # 첨부한 원본은 "사용자 첨부 파일" 이라 제외된다. 시안을 그리는 중("만드는 중")엔 기다린다
    tail = osa('document.body.innerText.slice(-900)')
    if '생성할 수 없' in tail and '한도' in tail:   # "남은 사용 한도가 부족해 이미지를 생성할 수 없지만 …"
        print('ERR 이미지 생성 한도', flush=True); sys.exit(9)
    if '한도에 도달' in osa('document.body.innerText.slice(-600)') or 'limit' in osa('document.body.innerText.slice(-300)').lower():
        print('ERR 이미지 생성 한도', flush=True); sys.exit(9)
    busy = osa('(!!document.querySelector("button[data-testid=stop-button]")||/만드는 중|생성 중|Creating image/.test(document.body.innerText.slice(-400)))+""')
    if new and busy == 'false':
        time.sleep(3)
        d = osa('(function(){var i=[...document.querySelectorAll("img")].reverse().find(x=>x.src==' + json.dumps(new[-1]) + ');'
                'var c=document.createElement("canvas");c.width=i.naturalWidth;c.height=i.naturalHeight;'
                'c.getContext("2d").drawImage(i,0,0);return c.toDataURL("image/png");})()', 120)
        if len(d) < 20000: continue      # 그림이 다 뜨기 전이면 빈 그림이 온다 (2026-12-22 서하늘 표정 시트가 0바이트로 저장됐다)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        open(dst, 'wb').write(base64.b64decode(d.split(',', 1)[1]))
        print('받음', dst, flush=True); sys.exit(0)
print('시간 초과', flush=True); sys.exit(4)
