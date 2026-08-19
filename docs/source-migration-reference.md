# 소스 마이그레이션 레퍼런스 — Triworld / 4QEngine → YSRenderEngine

이 문서는 [2026-07-13-mvp-skeletal-demo-design.md](superpowers/specs/2026-07-13-mvp-skeletal-demo-design.md) 구현 시 참고할 파일별 출처/처리 방침 체크리스트다. "확인 필요"로 표시된 항목은 내용을 아직 상세히 검토하지 않은 것으로, 실제 이식 전에 다시 열어봐야 한다.

## 상태 표기 기준

- **이식** — 거의 그대로 가져옴 (경로/네임스페이스 조정 정도)
- **수정 이식** — 가져오되 일부 로직 변경(주로 Yena 참조 제거)
- **재작성** — 기존 코드를 사실상 새로 작성 (참고만)
- **추출 이식** — 특정 함수/로직만 뽑아서 의존성 제거 후 이식
- **폐기** — 가져오지 않음
- **미이식(로드맵)** — 이번 MVP엔 안 하지만 후속 스펙에서 이식 예정
- **미사용 참고** — 데모/예제용이라 이식 불필요, 구조만 참고

---

## Triworld (`C:\ys\Triworld\Src`)

### Core 프로젝트 대상

| 파일 | 상태 | 대상 | 비고 |
|---|---|---|---|
| Device.cpp/h | 재작성 | Core | Device 클래스로 재설계, Yena 완전 제거. 기존 파일은 구조 참고용으로만 |
| Shader.cpp/h | 재작성 | Core | 클래스 스타일로 통일 |
| main.cpp | 재작성 | App | 윈도우 진입점, Yena 참조 있음 |
| Math.cpp/h | 이식 | Core | Yena 미참조 확인됨 |
| Common.h | 수정 이식(축소) | Core | 텍스처 슬롯 인덱스 enum(`TEX0_/TEX1_/SPEC_/BUMP_/ENV_` 등). Material/Effect 텍스처 바인딩에서 사용해 MVP에도 필요. `METALLIC_/AO_/ROUGHNESS_/MAGICCIRCLE/SHADOWMAP_` 등 PBR·Shadow용 슬롯은 제외하고 기본 슬롯만 이식, 해당 로드맵 스펙에서 추가 |
| ConstBufferStruct.h | 수정 이식 | Core/Renderer | 스키닝용 본 팔레트 상수버퍼 구조체 신규 추가 필요 |
| IDeviceResource.cpp/h | 폐기 | — | DX9식 디바이스 로스트/리스토어(`OnDeviceLost/OnDeviceRestored`) 인터페이스. DX11엔 해당 개념 불필요 |
| Timer.cpp/h | 수정 이식 | Core | Yena 참조 있음, 제거 후 이식 |
| Projection.cpp/h | 미이식(로드맵) | Shadow/PostFX 스펙 | 투영행렬 유틸이 아니라 프로젝션 텍스처(매직서클 데칼)+그림자맵 업데이트용 전역 함수 모음. Core 대상에서 제외, `RenderTarget/FullScreen`과 함께 Shadow/PostFX 스펙으로 이동 |
| ResourceManager.cpp/h | 폐기 | — | `IDeviceResource*`/`XParser*`에 강결합된 디바이스 로스트 브로드캐스트 매니저. 의존 대상(`IDeviceResource`, `XParser`) 둘 다 폐기 확정이라 함께 폐기. Assets 캐시는 4QEngine `ResourceStore`로 대체 (이름 충돌 해소) |

### Renderer 프로젝트 대상 (MVP에서 실제 사용)

| 파일 | 상태 | 비고 |
|---|---|---|
| Camera.cpp/h | 이식 | Yena 미참조 확인됨 |
| Material.cpp/h | 이식 | |
| Texture.cpp/h | 이식 | |
| Effect.cpp/h | 이식 | 셰이더+상수버퍼 바인딩 래퍼, 스키닝 셰이더도 이걸로 바인딩 |
| Mesh.cpp/h | 수정 이식 | 스키닝용 본 인덱스/웨이트 필드 추가 필요 |
| Subset.cpp/h | 수정 이식 | 위와 동일 이유 |
| Model.cpp/h | 수정 이식 | 계층/드로우 로직 유지, ".X 로드" 부분을 Assets 로더 결과로 채우는 방식으로 교체 |
| ModelCommon.cpp/h | 이식 | |
| Node.cpp/h | 이식 | 씬 그래프 (로컬/월드 행렬, 부모-자식) |
| Unit.cpp/h | 수정 이식 | `_DBGMSG_CST_`/`ynLog` 디버그 매크로만 제거 |
| SceneUnit.cpp/h | 이식 | `SkeletalUnit`(신규)의 부모 클래스로 사용 |
| SceneModel.cpp/h | 이식 | |
| LightSource.cpp/h | 이식 | MVP엔 기본 라이트 1개 정도만 사용 |
| Mouse.cpp/h | 확인 필요 | 피킹 등, MVP 미사용 |

### Renderer 프로젝트 대상 (미이식·로드맵 — 후속 스펙)

| 파일 | 후속 스펙 |
|---|---|
| Terrain.cpp/h | Terrain 스펙 |
| Particle.cpp/h | Particle 스펙 |
| PBRMasterChief.cpp/h, PBRMasterChiefV3.cpp/h, PBRSphere.cpp/h | PBR 스펙 |
| CalcTBN.cpp/h | PBR/노멀맵 스펙 (TBN 계산) |
| CubeMapTexture.cpp/h | PBR/반사 스펙 |
| RenderTarget.cpp/h, FullScreen.cpp/h | Shadow/PostFX 스펙 (포스트프로세싱) |
| Projection.cpp/h | Shadow/PostFX 스펙 (프로젝션 텍스처 데칼 + 그림자맵 업데이트) |
| UI.cpp/h, Button.cpp/h, Sprite.cpp/h, Line.cpp/h | UI 스펙 |
| Gizmo.cpp/h | UI/에디터 스펙 |
| CCTV.cpp/h | 확인 필요 — 용도 파악 후 배치 |

### 이식 불필요 (수업용 데모 예제 오브젝트, 구조만 참고)

Airplane, Box, Circle, Hero, Lake, TeaPot, Tree, Trimill, Trimill2, Windmill, Wing — 전부 `Unit`/`SceneUnit`을 상속한 특정 데모 씬 전용 클래스. 리타겟팅/블렌딩 데모의 `SkeletalUnit` 설계 시 "SceneUnit을 어떻게 상속해서 쓰는지" 예시로만 참고.

### 완전 폐기

| 파일 | 이유 |
|---|---|
| XParser.cpp/h | .X 포맷 파서. Assets 로더(`.meshbin`/JSON 기반)가 완전히 대체 |
| Render.cpp/h | Yena 호출 다수 + 씬별 하드코딩 렌더루프. 일반 렌더루프 뼈대만 참고해서 App에 새로 작성하고, 이 파일 자체는 이식하지 않음 |

---

## 4QEngine (`C:\ys\4QEngine`)

| 파일/모듈 | 상태 | 대상 | 비고 |
|---|---|---|---|
| GameObject/AnimationComponent.cpp/h | 추출 이식 | Animation | 포즈 샘플링(`SampleTrack`, `SampleLocalPoses`), 블렌딩(`BlendLocalPoses`), 리타겟팅(`SetRetargetFromBindPose`, `SetRetargetFromSkeletonHandles`, `ApplyRetargetOffsets`), 본마스크(`EnsureAutoBoneMask`) 함수들만 추출. `Component` 상속·`ResourceStore` 의존 제거하고 Skeleton/AnimationClip을 인자로 받는 순수 클래스(`SkeletalAnimator` 등)로 재구성 |
| ResourceManager/RenderData.h | 추출 이식 | Animation/Renderer | Skeleton, AnimationClip, Mesh 등 데이터 구조 정의 참고. ECS 관련 필드 없이 순수 데이터 구조체로 |
| ResourceManager/AssetLoader.cpp/h | 추출 이식 | Assets | `.meshbin`/JSON 파싱 로직 참고해서 새로 작성. `ServiceLocator`/`Scene` 연동 부분 제거 |
| ResourceManager/ResourceStore.h, ResourceHandle.h | 이식 | Assets | 제네릭 핸들 기반 캐시(로드/언로드/생존판정), ECS 의존 없음. Triworld `ResourceManager` 폐기에 따라 Assets의 유일한 리소스 캐시로 채택 |
| Importer/Importer.cpp, AnimJson.cpp/h, SkeletonBin.cpp/h 등 | 이식 | Importer | Assimp 기반, ECS 의존 없음 — 최소 수정으로 그대로 이식 |
| Engine/ServiceRegistry.h | 폐기 | — | 이번 스코프엔 ECS/서비스로케이터 불필요 |

---

## 신규 작성 (기존 두 저장소에 없음)

| 대상 | 프로젝트 | 내용 |
|---|---|---|
| `SkeletalUnit` | Animation | `SceneUnit` 상속, 매 프레임 포즈 계산 → 스키닝 팔레트를 Renderer에 전달 |
| 스키닝 버텍스 셰이더 | Renderer(셰이더 에셋) | 본 팔레트 상수버퍼를 받아 GPU 스키닝 수행 |
| 본 팔레트 상수버퍼 구조체 | Core/Renderer | `ConstBufferStruct.h`에 추가 |

---

## 변경 이력

- 2026-07-13: 초안 작성. "확인 필요" 항목은 실제 이식 착수 시 다시 열어보고 확정할 것.
- 2026-07-13: Core "확인 필요" 4건 확정 — Common.h(수정 이식/축소), IDeviceResource(폐기), Projection(Shadow/PostFX 스펙으로 이동), ResourceManager(폐기, 4QEngine ResourceStore로 대체).
