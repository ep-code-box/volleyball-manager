# PC(Godot) 판 본체: NDS 게임 코드(nds/source)를 그대로 macOS 동적 라이브러리로
#   make  →  ../bin/libspike.dylib  (Godot 이 spike.gdextension 으로 불러온다)
NDS := ../nds/source
# 검사가 사람의 저장 파일을 읽거나 덮어쓰지 않게
export SPIKE_SAVE := -
SRC := $(filter-out $(NDS)/main.c $(NDS)/r3d.c,$(wildcard $(NDS)/*.c)) r3d_host.c host.c gdext.c
OUT := ../bin/libspike.dylib
CFLAGS := -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -fPIC -fvisibility=hidden -arch arm64 -arch x86_64 -mmacosx-version-min=11.0 -w
# 3D 모델 동작 시험판: make -C native M3D=1 → /tmp/libspike_3d.dylib, make contact M3D=1
ifeq ($(M3D),1)
CFLAGS += -DM3D
OUT := /tmp/libspike_3d.dylib
X := -DM3D
endif

# PC 판은 언제나 3D 모델 동작으로 (2026-12-20 사용자 결정: PC 는 모델 그대로, NDS 만 모델에서 뽑은 그림)
$(OUT): $(SRC) $(wildcard $(NDS)/*.h) shim/nds.h host.h
	@mkdir -p ../bin
	cc $(CFLAGS) -DM3D -shared -o $@ $(SRC) -lm -lobjc

clean:
	rm -f $(OUT)

# 모든 검사를 한 번에, 지난 기준과 달라진 수치까지: make -C native check   (의도한 변화면 ACCEPT=1 로 기준을 새로 적는다)
check:
	@python3 -u check.py
.PHONY: check

# 밸런스 점검 (같은 C 엔진으로 300경기): make -C native sim
sim:
	cc -O2 -I$(NDS) ../nds/tools/host_test.c $(NDS)/engine.c $(NDS)/data.c -lm -o /tmp/spike_sim && /tmp/spike_sim
.PHONY: clean sim

# 윈도우판 확장 (mingw-w64 크로스 컴파일): make -C native win  →  ../bin/spike.dll
WIN_OUT := ../bin/spike.dll
win:
	x86_64-w64-mingw32-gcc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -shared -static-libgcc -o $(WIN_OUT) $(SRC) -lm
.PHONY: win

# 안드로이드: 설치된 NDK로 공통 C 본체를 빌드한다 (16KB 페이지 지원).
ANDROID_NDK ?= $(HOME)/Library/Android/sdk/ndk/28.2.13676358
ANDROID_ABI ?= arm64-v8a
ANDROID_TARGET_arm64-v8a := aarch64-linux-android24
ANDROID_TARGET_x86_64 := x86_64-linux-android24
ANDROID_CC = $(ANDROID_NDK)/toolchains/llvm/prebuilt/$(shell uname -s | tr '[:upper:]' '[:lower:]')-x86_64/bin/$(ANDROID_TARGET_$(ANDROID_ABI))-clang
ANDROID_OUT := ../bin/android/$(ANDROID_ABI)/libspike.so
android: $(ANDROID_OUT)
$(ANDROID_OUT): $(SRC) $(wildcard $(NDS)/*.h) shim/nds.h host.h Makefile
	@test -n "$(ANDROID_TARGET_$(ANDROID_ABI))" || (echo "지원하지 않는 안드로이드 ABI: $(ANDROID_ABI)"; exit 1)
	@mkdir -p $(dir $@)
	"$(ANDROID_CC)" -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -Wno-initializer-overrides -fPIC -fvisibility=hidden -shared -Wl,-z,max-page-size=16384 -Wl,--no-undefined -o $@ $(SRC) -lm
.PHONY: android

# 공이 손에 붙는지 (접촉 순간 손-공 거리): make -C native contact
contact:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w $(X) -arch arm64 -o /tmp/spike_contact $(filter-out gdext.c,$(SRC)) contact_test.c -lm && /tmp/spike_contact
.PHONY: contact

# 화면에 그려진 몸과 공이 한 장 사이에 순간이동하지 않는가: 여덟 번 나눠 돌린다
jump-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -arch arm64 -o /tmp/spike_jump $(filter-out gdext.c $(NDS)/view.c,$(SRC)) jump_test.c -lm
	@printf '%s\n' 17 27 37 47 57 67 77 87 | xargs -P 4 -I{} /tmp/spike_jump {}
.PHONY: jump-check

# 랠리 규칙 (docs/ENGINE_SPEC.md): 몸을 날리는 기준, 받은 자세로 안 미끄러짐, 제 코트, 여섯 명, 공 높이
rules-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -arch arm64 -o /tmp/spike_rules $(filter-out gdext.c $(NDS)/view.c,$(SRC)) rules_test.c -lm
	@printf '%s\n' 17 27 37 47 | xargs -P 4 -I{} /tmp/spike_rules {}
.PHONY: rules-check

# 막는 손이 때리는 손보다 조금 낮고 네트 위인지, 공이 화면 위로 안 나가는지: make -C native height
height:
	cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -arch arm64 -o /tmp/spike_height $(filter-out gdext.c $(NDS)/view.c,$(SRC)) height_test.c -lm && /tmp/spike_height
.PHONY: height

# 랠리 중 같은 팀 선수끼리 몸을 뚫고 지나가는지 (블로커 포함): make -C native pass
PASS_O := $(patsubst %.c,/tmp/spike_pass_o/%.o,$(notdir $(filter-out gdext.c $(NDS)/view.c,$(SRC))))
/tmp/spike_pass_o/%.o: %.c $(wildcard $(NDS)/*.h) host.h shim/nds.h
	@mkdir -p $(dir $@)
	@cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -arch arm64 -c -o $@ $<
vpath %.c $(NDS)
pass: $(PASS_O)
	@cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -arch arm64 -o /tmp/spike_pass $(PASS_O) pass_test.c -lm
	@printf '%s\n' 777 5 42 9 | xargs -P 4 -I{} /tmp/spike_pass 30000 {}
.PHONY: pass

# 시뮬레이션 통계 (엔진만, 화면 없음): make -C native stats [N=300]
N ?= 300
stats:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -arch arm64 -o /tmp/spike_stats $(NDS)/engine.c $(NDS)/data.c sim_stats.c -lm && /tmp/spike_stats $(N)
.PHONY: stats

# 자세마다 폭·높이가 달라도 원본 행 간격과 이웃 칸을 보존하는지 검사
# 속고 속이기가 결과를 얼마나 가르나
duel:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_duel $(NDS)/engine.c $(NDS)/data.c duel_stats.c -lm && /tmp/spike_duel $(or $(N),300)
.PHONY: duel

sprite-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. sprite_transfer_test.c -lm -o /tmp/spike_sprite_transfer && /tmp/spike_sprite_transfer
.PHONY: sprite-check

# 실제 기록 재생 중 경기 결과 보존과 건너뛰기 검사
replay-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_replay_test $(filter-out gdext.c,$(SRC)) replay_test.c -lm && /tmp/spike_replay_test
.PHONY: replay-check

# 화면에 선 선수 그림과 3차원 공의 투영 일치 검사
hand-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_hand_test $(filter-out gdext.c $(NDS)/view.c,$(SRC)) hand_projection_test.c -lm && /tmp/spike_hand_test
.PHONY: hand-check

# 확대·거리·높이가 달라도 낮은 공의 화면 여백 유지
camera-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_camera_test $(filter-out gdext.c $(NDS)/view.c,$(SRC)) camera_test.c -lm && /tmp/spike_camera_test
.PHONY: camera-check

# 랠리 중 카메라가 정신없지 않은지: 확대↔축소 뒤집힘, 화면이 움직이는 빠르기
camera-motion-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -DLIMIT=170 -Ishim -I$(NDS) -I. -w -o /tmp/spike_camera_motion $(filter-out gdext.c $(NDS)/view.c,$(SRC)) camera_motion_test.c -lm && /tmp/spike_camera_motion
.PHONY: camera-motion-check

# 공 표면이 회전하며 바뀌고 구면 밖으로 벗어나지 않는지 검사
ball-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_ball_test $(filter-out gdext.c $(NDS)/view.c,$(SRC)) ball_surface_test.c -lm && /tmp/spike_ball_test
.PHONY: ball-check

# 득점 뒤 바운드와 랠리 종료 후 하이라이트 순서
after-ball-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w $(X) -o /tmp/spike_after_ball $(filter-out gdext.c $(NDS)/view.c,$(SRC)) after_ball_test.c -lm && /tmp/spike_after_ball
.PHONY: after-ball-check

# 선수 이동 조건과 공의 전경 표시를 실제 코드·렌더러로 검사
presentation-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_presentation_test $(filter-out gdext.c $(NDS)/view.c,$(SRC)) presentation_test.c -lm && /tmp/spike_presentation_test
.PHONY: presentation-check

# 실제 경기에서 정지 수비 그림으로 이동하는 구간 검사
gait-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_gait_test $(filter-out gdext.c $(NDS)/view.c,$(SRC)) gait_integration_test.c -lm && /tmp/spike_gait_test
.PHONY: gait-check

# 머리 부품 실행 중 조립: 앞뒤 순서·가림·부착 변환·범위 검사
attachment-check:
	cc -O2 -std=gnu11 -I$(NDS) sprite_layers_test.c $(NDS)/sprite_layers.c -lm -o /tmp/spike_attachment_test && /tmp/spike_attachment_test
.PHONY: attachment-check

# 새 동작 키의 접촉 시각과 거리 기반 반복 주기 검사
motion-check:
	cc -O2 -std=gnu11 -I$(NDS) sprite_motion_test.c $(NDS)/sprite_motion.c -lm -o /tmp/spike_motion_test && /tmp/spike_motion_test
.PHONY: motion-check

# 키 차이가 있는 두 선수의 실제 손 투영 접촉 검사
# 동작별 게임 크기 GIF (v0.3 PLAN 축 E): 실제 경기에서 동작마다 2개씩 잘라 → nds/gfx/motion/*.gif
motion-gif:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_motion_gif $(filter-out gdext.c $(NDS)/view.c,$(SRC)) motion_gif.c -lm && rm -rf /tmp/spike_motion && /tmp/spike_motion_gif && python3 $(NDS)/../tools/motion_gif.py /tmp/spike_motion $(NDS)/../gfx/motion && rm -rf /tmp/spike_motion
.PHONY: motion-gif

highfive-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_highfive_test $(filter-out gdext.c $(NDS)/view.c,$(SRC)) highfive_test.c -lm && /tmp/spike_highfive_test
.PHONY: highfive-check

# 코트 밖으로 튄 공이 화면을 덮지 않는지
ball-near-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w $(X) -o /tmp/spike_ball_near $(filter-out gdext.c $(NDS)/view.c,$(SRC)) ball_near_test.c -lm && /tmp/spike_ball_near
.PHONY: ball-near-check

# 스토리 허브의 실제 조작과 상단 상태판을 공통 엔진으로 검사한다.
story-hub-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_story_hub_test $(filter-out gdext.c $(NDS)/story.c,$(SRC)) story_hub_test.c -lm && /tmp/spike_story_hub_test
.PHONY: story-hub-check

# 선수 교체 규칙(횟수·짝·리베로)과 예약 교체가 제때 들어가고 돌아오는지
sub-check:
	cc -O2 -std=gnu11 -I$(NDS) -I. -o /tmp/spike_sub_test sub_test.c $(NDS)/engine.c $(NDS)/data.c -lm && /tmp/spike_sub_test
.PHONY: sub-check

# 엔진 지문: 구조만 고쳤다면 경기 결과가 그대로인지. 일부러 고도화했으면 engine_print_test.c 의 EXPECT 를 새 숫자로 바꾼다
engine-print:
	cc -O2 -std=gnu11 -I$(NDS) -o /tmp/spike_engine_print engine_print_test.c $(NDS)/engine.c $(NDS)/data.c -lm && /tmp/spike_engine_print
.PHONY: engine-print

# 온라인 대전: 주고받는 자료 (빠진 칸·깨진 자료)
net-check:
	cc -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -std=gnu11 -DSPIKE_HOST -Ishim -I$(NDS) -I. -w -o /tmp/spike_net_test net_test.c $(NDS)/engine.c $(NDS)/data.c -lm && /tmp/spike_net_test
# 게임 두 개를 붙여 한 경기, 그리고 중간에 끊긴 두 경우 (셋을 동시에)
net-play-check:
	cc -O2 -g -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -o /tmp/spike_net_play $(filter-out gdext.c,$(SRC)) net_play_test.c -lm
	/tmp/spike_net_play 0 & a=$$!; /tmp/spike_net_play 1 & b=$$!; /tmp/spike_net_play 2 & c=$$!; wait $$a && wait $$b && wait $$c
.PHONY: net-check net-play-check

# 스토리 전체: 처음부터 엔딩까지 막힘 없이, 모든 대사가 나오고, 저장·이어하기가 맞는지
story-run-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -o /tmp/spike_story_run $(filter-out gdext.c $(NDS)/story.c,$(SRC)) story_run_test.c -lm && /tmp/spike_story_run
.PHONY: story-run-check

# 랠리 전 제자리로 걸을 때 서로 겹치지 않는지
walk-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w $(X) -o /tmp/spike_walk $(filter-out gdext.c $(NDS)/view.c,$(SRC)) walk_test.c -lm
	@printf '%s\n' 777 5 42 | xargs -P 3 -I{} /tmp/spike_walk {}
.PHONY: walk-check

# 공격 코스 지시(작전판 코스 탭)의 효과와 균형
tactic-check:
	cc -O2 -I$(NDS) -include string.h tactic_test.c $(NDS)/engine.c $(NDS)/data.c -lm -o /tmp/spike_tactic && /tmp/spike_tactic
.PHONY: tactic-check

# 버릇 읽기·대비·참기가 승부에 주는 영향
habit-check:
	cc -O2 -I$(NDS) -w habit_test.c $(NDS)/engine.c $(NDS)/data.c -lm -o /tmp/spike_habit && /tmp/spike_habit
.PHONY: habit-check

# 이름이 긴 선수가 나와도 문구가 잘리지 않는지
text-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -o /tmp/spike_text $(filter-out gdext.c $(NDS)/ui.c,$(SRC)) text_test.c -lm && /tmp/spike_text
.PHONY: text-check

# 랠리 결과가 점수가 나기 전에 아래 화면에 새지 않는지
leak-check:
	cc -O2 -std=gnu11 -DSPIKE_HOST -DM3D -Ishim -I$(NDS) -I. -w -o /tmp/spike_leak $(filter-out gdext.c $(NDS)/ui.c,$(SRC)) leak_test.c -lm && /tmp/spike_leak
.PHONY: leak-check

# 아이폰판 확장 (맥 + Xcode 필요): make -C native ios  →  ../bin/libspike_ios.a (정적 라이브러리)
ios:
	@mkdir -p ../bin /tmp/spike_ios_obj
	for f in $(SRC); do xcrun -sdk iphoneos clang -arch arm64 -miphoneos-version-min=14.0 -O2 -std=gnu11 -DSPIKE_HOST -DM3D -DSPIKE_IOS -Ishim -I$(NDS) -I. -fvisibility=hidden -w -c $$f -o /tmp/spike_ios_obj/$$(basename $$f .c).o || exit 1; done
	ar rcs ../bin/libspike_ios.a /tmp/spike_ios_obj/*.o
.PHONY: ios

# 중계 서버의 방 규칙 (deno 필요)
relay-check:
	deno test --allow-net=127.0.0.1 --allow-env=RELAY ../relay/
.PHONY: relay-check

# 게임이 부르는 스크립트가 맥·윈도우 내보내기 목록에 모두 있는지 (빠지면 완성된 앱이 켜지지 않는다)
export-check:
	python3 ../tools/export_check.py
.PHONY: export-check
