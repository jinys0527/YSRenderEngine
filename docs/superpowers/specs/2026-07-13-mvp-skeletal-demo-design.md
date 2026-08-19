# YSRenderEngine — MVP 설계: 스켈레탈 데모 (리타겟팅 + 상하체 블렌딩)

- 날짜: 2026-07-13
- 상태: 승인됨 (구현 계획 대기)

## 배경

이 프로젝트는 두 개의 기존 저작물을 기반으로, 완전히 독립적인 개인 DirectX11 렌더링 엔진으로 재구성하는 프로젝트다.

- **Triworld** — 학기 중 진행한 DirectX11 그래픽스 학습 프로젝트. Device/Shader/main 뼈대는 수업에서 제공된 절차적 프레임워크(Yena 라이브러리 포함)에서 시작했고, Model/Mesh/Material/Camera/LightSource/Terrain/Particle/PBR/Unit·SceneUnit·Node 계층 등은 학기 동안 본인이 새 파일로 설계·구현했다.
- **4QEngine** — 팀 프로젝트에서 본인이 담당한 스켈레탈 애니메이션 파이프라인(상태머신, 블렌딩, 리타겟팅, 본 마스크)과 Assimp 기반 Importer.

YSRenderEngine은 Triworld의 렌더링 자산은 살리되 Yena 의존이 있는 뼈대(Device/Shader/main)는 새로 작성하고, 4QEngine의 애니메이션·임포트 로직은 ECS/ServiceLocator 의존을 제거한 순수 형태로 이식한다. 결과물은 교수님 제공 코드가 전혀 포함되지 않는, 처음부터 개인 소유가 명확한 저장소가 된다.

상세 파일별 출처/처리 방침은 [source-migration-reference.md](../source-migration-reference.md) 참고.

## 목표 (이번 MVP)

1. Yena 의존이 없는 새 Device/Shader 뼈대로 삼각형 렌더링 확인
2. Importer로 서로 다른 리그(A/B) FBX를 `.meshbin`/JSON으로 변환
3. Assets 로더로 런타임에 Mesh/Skeleton/AnimationClip 복원
4. **리타겟팅 데모**: 동일 애니메이션 클립을 리그 A/B 양쪽에 적용해 나란히 재생
5. **상하체 블렌딩 데모**: 하체 Walk + 상체 Attack 동시 재생, 블렌드 종료 시 스냅 없이 전환

## 아키텍처

### 프로젝트 구성 및 의존 관계

```
Importer ──(오프라인 생성)──> .meshbin / .json
                                    │
App ──depends on──> Renderer, Animation, Assets
Assets ──depends on──> Renderer(Mesh/Material/Skeleton 구조), Animation(Skeleton/AnimationClip 구조)
Animation ──depends on──> Core(수학 유틸만)
Renderer ──depends on──> Core(Device/Shader)
Core ──depends on──> (없음, 최하위 레이어)
```

| 프로젝트 | 책임 | 비고 |
|---|---|---|
| `Core` | Device(SwapChain/버퍼/상태객체), Shader(컴파일/로드), 공용 수학·타이머 | Triworld 뼈대를 대체, Device를 클래스로 재설계 |
| `Renderer` | Camera, Material, Texture, CubeMapTexture, Effect, Model/Mesh/Subset, Node, Unit/SceneUnit | Triworld 이식, Yena 호출부 제거 |
| `Animation` | Skeleton, AnimationClip, Pose(Local/Global), 샘플링·블렌딩·리타겟팅 수식, `SkeletalUnit` | 4QEngine `AnimationComponent`에서 ECS 의존 제거 후 이식 |
| `Assets` | `.meshbin`/JSON → Mesh/Material/Skeleton/AnimationClip 런타임 복원 | 4QEngine `AssetLoader`에서 ServiceLocator/Scene 의존 제거 |
| `Importer` | Assimp 기반 오프라인 변환 툴 | 4QEngine Importer 이식 (최소 수정) |
| `App` | main, 윈도우 루프, 데모 씬 조립 | 신규 |

### 데이터 흐름 (데모 시나리오)

```
[오프라인] Importer: 리그 A FBX, 리그 B FBX(리타겟팅용) → .meshbin + skeleton.json + animation.json
                            │
[런타임]  Assets 로더 → Renderer::Mesh/Material, Animation::Skeleton/AnimationClip 복원
                            │
App: SkeletalUnit 생성(Model+Skeleton 연결) → 데모별 세팅
   ├─ 리타겟팅 데모: 같은 클립을 리그A/B 스켈레톤에 각각 적용, 나란히 렌더
   └─ 상하체 블렌딩 데모: 하체=Walk, 상체=Attack, 본마스크로 블렌딩
                            │
Animation: 매 프레임 LocalPose→GlobalPose→스키닝 팔레트 계산
                            │
SkeletalUnit::Draw: 팔레트를 상수버퍼로 바인딩, 스키닝 버텍스 셰이더 호출 (Renderer/Core)
```

## 테스트 방식

렌더러 특성상 자동화 유닛테스트보다 **시각적 확인 중심**으로 진행한다. "목표" 섹션의 5개 항목을 각각 스크린샷/GIF로 확인하고 다음 단계로 넘어간다.

## 이번 스펙의 범위 (Out of Scope)

다음 항목들은 로드맵에는 있으나 이번 MVP 구현 대상이 아니며, 각각 후속 스펙에서 다룬다:

- Terrain, Particle, PBR(PBRMasterChief 계열), Shadow(섀도우매핑/플레이너섀도우/스텐실 반사), CalcTBN(노멀맵)
- UI(Button/Sprite/Line), Gizmo, Grid(디버그 방향축/격자)
- 멀티플랫폼, 런타임 씬 에디터 (App은 데모 씬 하드코딩으로 시작)

**완전 폐기 (이월 아님)**: `XParser`(.X 포맷 파서)는 Assets 로더로 완전히 대체되어 더 이상 사용하지 않는다.

## 변경 이력

- 2026-07-13: 초안 작성 및 승인. 세부 사항은 구현 중 필요 시 갱신 가능 (완성본이 아닌 살아있는 문서로 취급).
