# VRoid 모델 (저장소에 없음, CC0)

선수 스프라이트는 VRoid 공식 CC0 샘플 모델을 렌더한다. 출처: https://opengameart.org/content/vroid-studio-cc0-models
(조건: https://vroid.pixiv.help/hc/en-us/articles/4402614652569 — 알파 버전 샘플은 CC0)

받는 법: `hairsample_female.zip` 을 받아 풀고 `HairSample_Female.vrm` 을 `nds/vroid/hairsample_female.glb` 로 복사 (VRM = glTF).
없으면 `tools/blender/build.py` 는 Mixamo 모델(jennifer)로 렌더한다.

렌더 방식: Mixamo 캐릭터는 보이지 않는 포즈 조종용, 그 관절 방향을 VRoid 뼈에 옮겨 VRoid 모델만 렌더 (`render.py` transfer_pose).
교복·넥타이는 지우고 맨몸을 뼈 기준으로 유니폼 색(상의·반바지·무릎보호대)으로 칠한다.
