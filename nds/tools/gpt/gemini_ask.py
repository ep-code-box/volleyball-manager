# Chrome 의 Gemini 대화에 요청 보내기 → 새 GIF(또는 그림)가 나오면 원본을 받아 저장 (다운로드 버튼·크롬 다운로드 차단을 거치지 않는다)
#   python3 gemini_ask.py "요청" 이름        → ~/Downloads/gemini_gifs/이름.gif
# 완성 판정은 'GIF 다운로드' 버튼 수, 받기는 다운로드 버튼이 부른 원본 주소(performance 기록)를 탭 안에서 쿠키 포함 fetch → base64 (Claude 없이 혼자 끝까지 돈다)
# 준비: Chrome 메뉴 보기 → 개발자 → "Apple Events의 JavaScript 허용", Gemini 대화 탭이 열려 있을 것 (CONV)
# Gemini 는 "동영상 만들기" 도구를 켜지 않는다 — 일반 대화에 요청하면 GIF 가 나온다 (동영상 할당량을 쓰지 않는다)
import subprocess, json, sys, time, base64, os, re
CONV = os.environ.get('CONV', '3968a08e5206ef4a')   # "외부 이미지 링크 확인 불가" 대화 (기본 캐릭터·GIF 들이 있는 곳)
OUT = os.path.expanduser(os.environ.get('OUT', '~/Downloads/gemini_gifs'))
ATTACH = [f for f in os.environ.get('ATTACH', '').split(',') if f]   # 첨부할 그림 (입력창에 붙여넣기)

def js(code, t=120):
    scr = ('tell application "Google Chrome"\n'
           ' repeat with w in windows\n  repeat with tb in tabs of w\n'
           f'   if URL of tb contains "{CONV}" then return execute tb javascript ' + json.dumps(code, ensure_ascii=False) + '\n'
           '  end repeat\n end repeat\n return "NOTAB"\nend tell')
    r = subprocess.run(['osascript', '-e', scr], capture_output=True, text=True, timeout=t)
    if r.returncode: raise SystemExit('ERR ' + r.stderr[:300])
    out = r.stdout.strip()
    if out == 'NOTAB': raise SystemExit('Gemini 대화 탭이 없다: https://gemini.google.com/app/' + CONV)
    return out

msg, name = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)
FETCH_ONLY = msg == '--fetch'   # 요청 없이 대화의 마지막 GIF 만 받기
# 완성 판정: 응답 수가 늘고, 마지막 응답 안에 다운로드 버튼이 생김 (화면 밖 옛 응답은 버튼이 사라져 전체 버튼 수로는 못 센다)
COUNT = '(()=>document.querySelectorAll("model-response").length)()'
LASTBTN = '(()=>{var rs=document.querySelectorAll("model-response");var r=rs[rs.length-1];if(!r)return "0";r.scrollIntoView();return String([...r.querySelectorAll("button")].filter(b=>/GIF 다운로드|이미지 다운로드|원본 크기 이미지 다운로드|다운로드/.test(b.getAttribute("aria-label")||"")).length);})()'
URLS = 'JSON.stringify(performance.getEntriesByType("resource").filter(e=>/googleusercontent.com\\/rd-gg/.test(e.name)&&e.transferSize>50000).map(e=>e.name))'
before = int(js(COUNT))
if not FETCH_ONLY:
  if js('String([...document.querySelectorAll("button")].some(b=>/대답 생성 중지|Stop response/.test(b.getAttribute("aria-label")||"")))') == 'true':
      print('생성 중 표시가 멈춰 있어 새로고침', flush=True)
      js('location.reload();"ok"'); time.sleep(15)
  if ATTACH:   # 그림 첨부: 입력창에 붙여넣기 이벤트 (파일 선택 창 없이)
      import io
      from PIL import Image
      fl = []
      for f in ATTACH:
          buf = io.BytesIO(); Image.open(f).convert('RGB').save(buf, 'PNG', optimize=True); fl.append([base64.b64encode(buf.getvalue()).decode(), os.path.basename(f)])
      r = js('(()=>{var e=document.querySelector("rich-textarea .ql-editor");if(!e)return "no box";e.focus();var dt=new DataTransfer();' + json.dumps(fl) +
             '.forEach(function(p){var b=atob(p[0]);var a=new Uint8Array(b.length);for(var i=0;i<b.length;i++)a[i]=b.charCodeAt(i);dt.items.add(new File([a],p[1],{type:"image/png"}));});'
             'e.dispatchEvent(new ClipboardEvent("paste",{clipboardData:dt,bubbles:true,cancelable:true}));return "ok";})()')
      print('첨부', r, flush=True); time.sleep(8 + 4 * len(ATTACH))
  r = js('(()=>{var e=document.querySelector("rich-textarea .ql-editor")||document.querySelector("div[contenteditable=true]");'
         'if(!e)return "no box";e.focus();document.execCommand("selectAll",false,null);document.execCommand("delete",false,null);'
         'document.execCommand("insertText",false,' + json.dumps(msg, ensure_ascii=False) + ');return "ok";})()')
  print('입력', r, flush=True)
  if r != 'ok': print('실패: 입력칸 없음', flush=True); sys.exit(2)
  time.sleep(1.5)
  r = js('(()=>{var b=[...document.querySelectorAll("button")].find(x=>/보내기|Send message/.test(x.getAttribute("aria-label")||""));'
         'if(!b)return "no send";b.click();return "sent";})()')
  print('보냄', r, flush=True)
  t0 = time.time()
  while True:
      time.sleep(10)
      # 완성: 마지막 질문이 이번 요청이고, 그 뒤 마지막 응답에 "준비되었습니다"(GIF 완성 문구)
      key = re.sub(r'\s', '', msg)[-20:]
      done = js('(()=>{var qs=document.querySelectorAll("user-query");var q=qs[qs.length-1];var rs=document.querySelectorAll("model-response");var r=rs[rs.length-1];'
                'if(!q||!r||!q.innerText.replace(/\\s/g,"").includes(' + json.dumps(key, ensure_ascii=False) + '))return "no";'
                'if(!(q.compareDocumentPosition(r)&Node.DOCUMENT_POSITION_FOLLOWING))return "no";'
                'var busy=[...document.querySelectorAll("button")].some(b=>/대답 생성 중지|Stop response/.test(b.getAttribute("aria-label")||""));'
                'var btn=[...r.querySelectorAll("button")].some(b=>/다운로드/.test(b.getAttribute("aria-label")||""));'
                'return (/준비되었습니다|GIF가 준비|is ready/.test(r.innerText)||(btn&&!busy))?"yes":"no";})()')
      if done == 'yes': time.sleep(8)
      n = before + 1 if done == 'yes' else before
      tail = js('(()=>{var t=(document.querySelector("main")||document.body).innerText;return t.slice(-400);})()')
      print(f'{int(time.time()-t0)}초 GIF {n - before}', flush=True)
      if n > before: time.sleep(3); break
      if re.search(r'문제가 발생|어려움이 있|한도|limit|traffic|용량|만들 수 없', tail) and time.time() - t0 > 30:
          print('실패: Gemini 오류·한도 —', tail[-120:].replace('\n', ' '), flush=True); sys.exit(2)
      if time.time() - t0 > 900: print('시간 초과', flush=True); sys.exit(3)
js('performance.setResourceTimingBufferSize(5000);performance.clearResourceTimings();"ok"')   # 기록 칸(기본 250)이 차면 새 주소가 안 남는다
seen = set(json.loads(js(URLS)))
NTH = int(os.environ.get('NTH', '1'))   # 뒤에서 몇 번째 응답 (놓친 앞 GIF 받기)
CLICK = ('(()=>{var rs=document.querySelectorAll("model-response");var r=rs[rs.length-' + str(NTH) + '];if(!r)return "none";r.scrollIntoView({block:"center"});'
         'var bs=[...r.querySelectorAll("button")].filter(b=>/GIF 다운로드|이미지 다운로드|원본 크기 이미지 다운로드|다운로드/.test(b.getAttribute("aria-label")||""));if(!bs.length)return "nobtn";bs[bs.length-1].click();return "clicked";})()')
for _ in range(15):
    if js(CLICK) == 'clicked': break
    time.sleep(2)
url = None
for _ in range(30):
    time.sleep(1)
    new = [u for u in json.loads(js(URLS)) if u not in seen]
    if new: url = new[-1]; break
if not url: print('실패: 원본 주소 못 찾음', flush=True); sys.exit(4)
js('window.__b="";fetch(' + json.dumps(url) + ',{credentials:"include"}).then(r=>r.blob()).then(b=>{var f=new FileReader();f.onload=()=>{window.__b=f.result};f.readAsDataURL(b)}).catch(e=>{window.__b="ERR "+e});"ok"')
b64 = ''
for _ in range(40):
    time.sleep(1)
    if js('String(window.__b.length)') != '0':
        b64 = js('window.__b', 180); break
if not b64.startswith('data:'): print('실패: 원본 못 받음', b64[:80], flush=True); sys.exit(4)
mime, data = b64.split(',', 1)
p = os.path.join(OUT, name + ('.gif' if 'gif' in mime else '.png'))
open(p, 'wb').write(base64.b64decode(data))
print('받음', p, os.path.getsize(p), flush=True)
