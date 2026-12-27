# Mixamo 자료 (저장소에 없음)

> **2026-12-27 폐기.** 새 동작은 실제 경기 영상과 원화에서 만든다 (`docs/VOLLEYBALL_RESEARCH.md` 5·6절). 아래는 지나온 기록이다.

원본 FBX는 Mixamo 이용 조건상 재배포하지 않는다. 다시 렌더하려면 mixamo.com 에서 직접 받아 `nds/mixamo/` 에 아래 이름으로 넣는다.

- 캐릭터: **Jennifer** → `jennifer.fbx` (FBX Binary, T-pose, With Skin)
- 동작 (FBX Binary, Without Skin, 30fps, Jennifer에 적용한 상태로 받기)

| 파일 | Mixamo 동작 (설명) |
|---|---|
| gk_sidestep_r.fbx | Goalkeeper Sidestep (Right Sidestep) |
| gk_jump_miss.fbx | Goalkeeper Miss (Jump And Miss) |
| gk_dive_r.fbx | Goalkeeper Diving Save (Right Diving Save) |
| gk_overhand_throw.fbx | Goalkeeper Overhand Throw |
| gk_idle.fbx | Goalkeeper Idle (Without Ball) |
| gk_catch_mid.fbx | Goalkeeper Catch (Medium Height) |
| gk_catch_low.fbx | Goalkeeper Catch (Low Height) |
| gk_catch_jump_high.fbx | Goalkeeper Catch (Jump Catching Ball High Height) |
| gk_scoop.fbx | Goalkeeper Scoop |
| cheering.fbx | Cheering (Two Fists Pump) |
| clapping.fbx | Clapping (Clap While Standing) |
| excited.fbx | Excited (Super Excited) |
| fist_pump.fbx | Fist Pump (High Enthusiasm) |
| victory_celebrate.fbx | Victory (Celebrating After A Win) |
| victory_boxing.fbx | Victory (Victory From A Boxing Win) |
| defeated.fbx | Defeated (Showing Frustration After A Loss) |
| standing_jump.fbx | Standing Jump (Female Standing Jump In Place) |
| running_jump.fbx | Jump (Female Forward Running Jump) |
| joyful_jump.fbx | Joyful Jump |
| crouch_idle.fbx | Crouching Idle (Low Crouching Idle) |
| run_forward.fbx | Run Forward (Female Run Forward) |

렌더: `python3 tools/mksprite.py` (Blender 필요, 기본 `/Applications/Blender.app`). 생성된 `source/sprite_data.c` 는 저장소에 있으므로 Blender 없이도 롬은 빌드된다.
