"""게임 프레임 이름(FR_*) ← Gemini 동작 클립의 프레임 번호
   (클립 이름, 프레임 번호, 손 위치 규칙: forward = 가장 오른쪽 손, up = 가장 위 손)
   여기에 없는 이름은 Blender(VRoid) 렌더로 대신한다 → 클립을 받는 대로 이 표를 채운다.
   번호는 art/anim 의 클립을 mkanim.convert_clip 으로 변환한 30프레임 중 고른 것 (미리보기 번호표 참고)
"""
ANIM = {
    # 대기·준비
    "IDLE0": ("set", 0, "forward"), "IDLE1": ("set", 1, "forward"),
    "READY0": ("receive", 0, "forward"), "READY1": ("receive", 2, "forward"),
    # 리시브·디그·언더 토스
    "PASS0": ("receive", 6, "forward"), "PASS1": ("receive", 15, "forward"), "PASSSIDE": ("receive", 12, "forward"),
    "UNDERSET": ("receive", 20, "forward"),
    "DIG0": ("dig", 4, "forward"), "DIG1": ("dig", 6, "forward"), "DIGKNEE": ("dig", 6, "forward"),
    "DIGLOW": ("dig", 7, "forward"), "DIGSIDE0": ("dig", 8, "forward"), "DIGSIDE1": ("dig", 17, "forward"),
    "DIGHIGH0": ("set", 23, "forward"), "DIGHIGH1": ("set", 24, "forward"),
    # 다이빙
    "DIVE0": ("dig", 8, "forward"), "DIVE1": ("dig", 10, "forward"), "DIVE2": ("dig", 13, "forward"),
    "ROLL0": ("dig", 18, "forward"), "ROLL1": ("dig", 20, "forward"), "PANCAKE": ("dig", 12, "forward"),
    # 토스
    "OVERPASS": ("set", 14, "up"), "SET0": ("set", 9, "up"), "SET1": ("set", 16, "up"), "BACKSET": ("set", 19, "up"),
    "JUMPSET0": ("set", 13, "up"), "JUMPSET1": ("set", 16, "up"),
    # 공격
    "APPR0": ("spike", 6, "forward"), "APPR1": ("spike", 9, "forward"), "JUMPUP": ("spike", 11, "up"),
    "BACKSWING": ("spike", 13, "up"), "HIT": ("spike", 18, "up"), "FOLLOW": ("spike", 20, "forward"),
    "LAND": ("spike", 22, "forward"), "TIP": ("spike", 12, "up"), "ROLLSHOT": ("spike", 12, "up"),
    "PUSH": ("block", 16, "up"),
    # 블로킹
    "BLOCKREADY": ("block", 0, "forward"), "BLOCK0": ("block", 13, "up"), "BLOCK1": ("block", 17, "up"),
    "SOFTBLOCK": ("block", 15, "up"),
    # 이동 (달리기 클립의 한 걸음 주기: 21~26). 걷기·옆걸음은 전용 클립을 받을 때까지 임시로 비슷한 프레임
    "RUN0": ("run", 21, "forward"), "RUN4": ("run", 22, "forward"), "RUN1": ("run", 23, "forward"),
    "RUN2": ("run", 24, "forward"), "RUN5": ("run", 25, "forward"), "RUN3": ("run", 26, "forward"),
    # 점프 서브 (이미지 시트 art/sheets/sheet_serve_jump.png, 8칸: 준비·토스·걸음·걸음·점프·백스윙·타격·착지)
    "STOSS": ("serve_jump", 1, "up"),
    "SJUMPBACK": ("serve_jump", 5, "up"),
    "SJUMPHIT": ("serve_jump", 6, "up"),
    # 걷기·옆걸음 (이미지 시트 art/sheets/sheet_walkside.png: 윗줄 걷기 4칸, 아랫줄 사이드스텝 4칸)
    "WALK0": ("walkside", 0, "forward"), "WALK1": ("walkside", 1, "forward"),
    "WALK2": ("walkside", 2, "forward"), "WALK3": ("walkside", 3, "forward"),
    "SIDE0": ("walkside", 4, "forward"), "SIDE1": ("walkside", 5, "forward"),
    "SIDE2": ("walkside", 6, "forward"), "SIDE3": ("walkside", 7, "forward"),
    # 환호·실망 (이미지 시트 art/sheets/sheet_cheersad.png: 윗줄 환호 4칸, 아랫줄 실망 4칸)
    "CHEER0": ("cheersad", 1, "up"), "CHEER1": ("cheersad", 0, "forward"), "CHEER2": ("cheersad", 3, "forward"),
    "SAD0": ("cheersad", 6, "forward"), "SAD1": ("cheersad", 4, "forward"),
    # 플로터 서브·공 튕기기·허들 (이미지 시트 art/sheets/sheet_floatmisc.png)
    "FTOSS": ("floatmisc", 1, "up"), "FHIT": ("floatmisc", 2, "forward"),
    "BOUNCE": ("floatmisc", 4, "forward"), "HUDDLE": ("floatmisc", 4, "forward"),
}

# ── 엔진이 부르는 자세 중 아직 그림이 없는 것 → 대신 쓸 프레임 (docs/POSE_CATALOG.md)
# mksprite.py 가 sprite_data.h 에 `#define FR_새이름 FR_대신` 으로 낸다. 그림이 생겨 FRAMES 에 들어오면 대체가 자동으로 빠진다
FALLBACK = {
    "RCVLOW": "DIGLOW",      # 무릎 아래 리시브 (공 < 0.6m)
    "RCVCHEST": "PASS1",     # 가슴 리시브 (1.1~1.6m)
    "BACK0": "WALK3", "BACK1": "WALK2", "BACK2": "WALK1", "BACK3": "WALK0",   # 뒷걸음 (네트를 본 채 뒤로): 걷기를 거꾸로
    "JOG0": "RUN0", "JOG1": "RUN4", "JOG2": "RUN1", "JOG3": "RUN2", "JOG4": "RUN5", "JOG5": "RUN3",  # 가볍게 뛰기
    "SHUF0": "SIDE0", "SHUF1": "SIDE2", "SHUF2": "SIDE1", "SHUF3": "SIDE3",   # 블로킹 옆 이동 (크로스 스텝)
}
# 방향 그림 이름: <프레임>_<방향> (예: PASS1_SE). 그리는 방향 NE·N·SE·S (E 가 기본, W 계열은 좌우 반전)
DRAW_DIRS = ("NE", "N", "SE", "S")
