"""게임 프레임 이름(FR_*) ← Gemini 동작 클립의 프레임 번호
   (클립 이름, 프레임 번호, 손 위치 규칙: forward = 가장 오른쪽 손, up = 가장 위 손)
   여기에 없는 이름은 Blender(VRoid) 렌더로 대신한다 → 클립을 받는 대로 이 표를 채운다.
   번호는 art/anim 의 클립을 mkanim.convert_clip 으로 변환한 30프레임 중 고른 것 (미리보기 번호표 참고)
"""
ANIM = {
    # 대기·준비
    "IDLE0": ("set", 0, "forward"), "IDLE1": ("set", 1, "forward"),
    "READY0": ("receive", 0, "forward"), "READY1": ("receive", 2, "forward"),
    "BOUNCE": ("receive", 0, "forward"), "HUDDLE": ("receive", 3, "forward"),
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
    "WALK0": ("run", 4, "forward"), "WALK1": ("run", 5, "forward"), "WALK2": ("run", 4, "forward"), "WALK3": ("run", 3, "forward"),
    "SIDE0": ("receive", 4, "forward"), "SIDE1": ("receive", 5, "forward"), "SIDE2": ("receive", 6, "forward"), "SIDE3": ("receive", 5, "forward"),
}
