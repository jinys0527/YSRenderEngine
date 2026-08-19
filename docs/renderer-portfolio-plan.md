# 렌더러 포트폴리오 — 계획

- 작성일 : 2026-08-19
- 개정 : v2 (목표 재정의 — 독립 렌더러 제작 → 렌더러 하나로 결과물 둘)
- 진행 저장소 : `YSRenderEngine`
- 기간 : 저녁·주말 기준 3~6개월
- v1은 [renderer-portfolio-plan.v1.md](renderer-portfolio-plan.v1.md)

---

## 0. 무엇을 만드는가

**렌더러 하나를 만들고, 그걸로 결과물 두 개를 낸다.**

|  | **결과물 A — 학습 자산 복원** | **결과물 B — 게임 렌더** |
| --- | --- | --- |
| 대상 | Triworld (개인 과제) | 4QEngine (팀 프로젝트) |
| 하는 일 | 수업 단원 데모를 내 렌더러로 재현 | 팀원 렌더러(`MRenderer`)를 대체 |
| 비교 원본 | Triworld 데모 exe 출력 | `MRenderer` 출력 |
| 증명하는 것 | 배운 기법을 **내 구조로** 다시 구현할 수 있다 | 엔진–렌더러 경계가 **실제 인터페이스**였다 |
| 산출 형태 | 데모 뷰어 + 비교표 | 런타임 토글 데모 + 성능 비교표 |

핵심은 **하나의 렌더러에 소비자가 둘 붙는다**는 것이다. 이게 성립하면 "특정 프로젝트에 맞춰 짠 코드"가 아니라 "인터페이스를 정의하고 그 뒤에 구현을 넣었다"가 된다.

결과물이 둘이라 일이 두 배가 되는 게 아니다. **같은 렌더러의 증거가 두 개**가 되는 것이다. 실제로 A를 끝내면 B의 증분은 900줄 남짓이다(2.3 참고).

### 왜 이 두 개인가

A.P.T. 포폴을 정리하고 남은 구멍은 두 개였다.

| 구멍 | 지금 상태 | 어느 결과물이 메우나 |
| --- | --- | --- |
| **렌더링 파이프라인** | DX11 프로젝트인데 렌더러는 팀원 담당. 셰이더 프리컴파일과 UI 게이지 셰이더가 전부 | A (구현) + B (실증) |
| **런타임 성능** | `35배`는 전부 로딩 시간. 프레임 성능·드로우콜·프로파일링 내용이 없음 | B (실제 게임 씬에서 측정) |

추가로 A.P.T.에서 못 지킨 주장 하나를 갚는다.

> "엔진–렌더러 경계를 분리해 병렬 개발했다"
> — 주장만 있고 갈아끼워 본 적은 없었다.

결과물 B가 그 주장을 실증으로 바꾼다.

---

## 1. 증명해야 하는 것 — 네 문장

기능 개수보다 이게 우선이다. 이걸 증명 못 하면 만든 의미가 없다.

1. **렌더링 파이프라인을 직접 설계했다** — 남의 샘플 구조가 아니라 내가 고른 구조이고, 왜 그렇게 골랐는지 말할 수 있다
2. **기존 렌더러를 대체했다** — 같은 인터페이스 뒤에서 구현만 바꿔 게임이 그대로 돌아간다
3. **런타임 성능을 측정하고 개선했다** — 전/후 수치가 쌍으로 있고, 측정 조건이 명시돼 있다
4. **렌더링 결과가 맞다는 걸 자동으로 검증했다** — 눈으로 본 게 아니라 도구가 판정한다

**2번과 4번이 차별점이다.** 1·3번은 렌더러 포폴이면 대체로 갖고 있다.

4번은 A.P.T.에서 헤드리스 검증 도구로 `14 PASS / 1 FAIL`을 만든 것과 **같은 발상을 렌더링에 이식**하는 것이라, 두 포폴이 하나의 서사로 이어진다.

> 구현했다는 것과 동작한다는 것은 다르다 — 이 문장을 두 번째 포폴에서도 지키는 게 제일 강한 카드다.

---

## 2. 조사로 확인된 사실

계획의 근거다. 추정이 아니라 실제로 열어본 것들이다.

### 2.1 4QEngine의 교체 지점은 좁다

`Client/GameApplication.cpp`에서 렌더러를 건드리는 지점은 **6개뿐**이다.

```
Initialize(hwnd, w, h, device, dxdc)
RenderFrame(const RenderData::FrameData&)
RenderToBackBuffer()
GetRTView()       // ImGui/외부 RTV 바인딩
GetSwapChain()    // Flip
ResetRenderTarget(w, h)
```

그리고 `Engine/Engine.h:14`는 이렇다.

```cpp
Engine(ServiceRegistry& serviceRegistry, Renderer& renderer) : m_Services(serviceRegistry) { Initailize(); }
```

**`renderer`를 받기만 하고 저장도 사용도 하지 않는다.** 즉 Engine은 사실상 렌더러와 결합돼 있지 않고, 결합은 `GameApplication` / `EditorApplication`에만 있다.

→ v1이 "선행 리팩터링이 커서 비권장"이라 판단한 근거는 실제보다 비관적이었다. 위 6개를 `IRenderer`로 뽑는 건 하루 작업이다.

### 2.2 `FrameData`에 게임 로직이 새어 있다

`ResourceManager/RenderData.h:257`

```cpp
struct FrameData
{
    FrameContext            context;
    std::unordered_map<RenderLayer, std::vector<RenderItem>> renderItems;
    std::vector<LightData>  lights;
    std::vector<XMFLOAT4X4> skinningPalettes;
    std::vector<XMFLOAT4X4> globalPoses;
    std::vector<UIElement>  uiElements;
    std::vector<UITextElement> uiTexts;
    XMFLOAT3              playerPosition;         // <- 게임 개념
    bool                  hasPlayerPosition;      // <- 게임 개념
    std::vector<XMFLOAT3> combatEnemyPositions;   // <- 게임 개념
    UINT                  currScene = 0;          // <- 게임 개념
};
```

앞부분은 렌더러 독립적인 프레임 서술로 잘 잡혀 있다. 뒤 4개가 경계를 넘어왔다.

**A.P.T.의 "경계 분리했다" 주장이 완전히 성립하지 않는 이유가 정확히 이것이다.** 추상적 반성이 아니라 필드 이름 4개로 지적할 수 있고, 교체 작업 중에 걷어내면 반성이 곧 개선 커밋이 된다.

### 2.3 `MRenderer` 7,149줄의 실제 내역

| 구분 | 줄 수 | 비고 |
| --- | --- | --- |
| `Renderer.cpp/h`, `DX11.cpp/h`, `Buffers.h` | 4,004 (56%) | DX11 초기화·스왑체인·RTV/DSV·상태 객체·ImGui RT·리사이즈. **보일러플레이트** — YSRenderEngine `Device`/`Shader`로 이미 대체됨 |
| `RenderPass` / `RenderPipeline` / `RenderTargetContext` | 700 | 패스 프레임워크. 패스 헤더가 전부 16~32줄 = 추상화가 얇다 |
| 디버그 패스 (`DebugLine` 243, `Frustum` 108) | 351 | parity 제외 가능 |
| `UIPass` | 173 | 렌더러 본질 아님 |
| **룩을 결정하는 패스 9개** | **1,517** | Opaque 261 / Shadow 227 / Emissive 224 / Refraction 183 / Transparent 149 / Wall 148 / Post 136 / Blur 103 / Depth 86 |

그리고 `MRenderer/fx/`에 **HLSL 원본이 남아 있다** (`Demo_PBR_PS.hlsl`, `Demo_Wall_PS.hlsl`, `Demo_VS.hlsl` …). 셰이더 로직을 읽을 수 있다는 뜻이고, 이게 6.2의 3-1 체크포인트 전략의 전제가 된다.

### 2.4 Triworld는 단원별 데모 시리즈다

실제 코드 **24,009줄** — `PBRSphere.cpp` 144k줄과 `PBRMasterChief.cpp` 92k줄은 임베드된 정점 데이터라 제외한 수치다.

`Triworld/` 루트에 단원별 exe가 그대로 있다.

```
Lighting / TextureMapping(+AF_AA) / MultiTexturing / BB+Bump / AlphaBlend
Fog / Stencil_Lake / Planar_Shadow / ShadowMapping_PCF / PBR / Particle
TorchLight / Windmill / Projectile / Picking / Animation / IndexBuffer
```

**원본 실행 파일이 남아 있다** — 결과물 A의 parity 사다리이자 골든 이미지 케이스가 이 목록에서 그대로 나온다. v1 5장에서 테스트 케이스를 지어냈던 것보다 훨씬 정직하다.

> 다만 프리빌드 exe 대부분은 실행되지 않는다. 실행 조건과 데모별 가용성은 2.7 참고.

`fx/`에 공용 HLSL 인클루드(`Light.hlsl`, `Material.hlsl`, `TBN.hlsl`, `Fog.hlsl`, `UVMap.hlsl`, `ProjTex.hlsl`, `ConstBuffer.hlsl`)가 있다.

**데모 전환은 파일 포함/제외 방식이다.** `Yena.vcxproj`에 `ExcludedFromBuild`가 90개. 한 프로젝트에서 단원별로 파일을 갈아 끼워 빌드한다(현재 활성 = PBR). 데모별 재빌드는 vcxproj 편집이 필요하지만, **exe가 전부 남아 있어 baseline 캡처에는 지장이 없다.**

### 2.5 빌드 상태 (2026-08-19 확인)

| 대상 | 상태 | 비고 |
| --- | --- | --- |
| Triworld (`Yena.sln`) | **빌드 성공** | `C:\ys\Yena\` 복구 후. Release x64 → `TriWorld_PBR64.exe` |
| 4QEngine `Client` | **빌드 성공** | Release x64 → `x64\Client.exe` |
| 4QEngine `Importer` | **실패** | `assimp/Importer.hpp` 없음. vcpkg에 assimp는 설치돼 있고 **MSBuild 통합만 안 걸린 상태** (`vcpkg integrate install`) |
| 4QEngine `Editor` | 미빌드 | Importer 의존 |

Importer는 오프라인 에셋 변환 툴이라 0단계를 막지 않는다. 에셋을 다시 임포트해야 할 때 고치면 된다.

### 2.6 `MRenderer`에는 계측이 전혀 없다

GPU 쿼리, 드로우콜 카운터, 프레임 타이머, FPS 표시 — **하나도 없다.** 검색해서 확인했다.

**즉 지금 상태로는 baseline 수치를 낼 방법이 없다.** 이게 계획 순서를 바꾼다 → 9장 0단계 참고.

### 2.7 Triworld 실행 조건과 데모별 가용성

**실행 조건 (확정)**

```
작업 폴더   C:\ys\Triworld
셰이더      ./fx/          -> C:\ys\Triworld\fx      (소스에서 39곳)
에셋        ../Data/       -> C:\ys\Data             (소스에서 56곳)
런타임      C:\ys\Yena\    (Yena.props가 ..\Yena\ 를 참조)
```

**에셋은 `Triworld/Data`가 아니라 `C:\ys\Data`다.** 소스가 전부 `../Data/`로 참조한다(`Src/Projection.cpp:14` 등). 저장소 안이 아니라 옆에 두는 구조라, git에 `Data/`가 없는 것도 정상이다. 용량 935MB.

**데모별 실행 가능 여부 (13개 확인)**

| 데모 | 상태 |
| --- | --- |
| **PBR** (재빌드) | **OK** |
| **ShadowMapping_PCF** | **OK** |
| Lighting / TextureMapping(+AF_AA) / MultiTexturing / BB+Bump | ERROR |
| AlphaBlend / Fog / Planar_Shadow / Particle / TorchLight / Animation | ERROR |

동작하는 두 개의 참조 캡처는 `docs/captures/triworld/`에 있다 (1920×1080).

실패하는 11개는 전부 2026-07-13자 프리빌드다. 동작하는 `ShadowMapping_PCF`도 같은 날짜이므로 **빌드 시점 문제는 아니고 데모별 요구 리소스 차이**로 보인다. 원인은 데모별로 따로 봐야 한다.

**그런데 대부분은 재빌드 없이도 커버된다.** PBR 데모 하나에 토글이 다 들어 있다.

```
2 안개   3 스텐실   4 그림자   6 라이트   7 시간대   8 계절   9 Ortho
F5 노말  F6 텍스처  F8 DirLight  M DirSpec
NumPad 0 BB필터   NumPad 1,2 디버깅 렌더타겟
R/G SwapChain 전환   Z 카메라 초점   X 해상도
```

즉 4장 사다리의 Lighting / TextureMapping / Fog / Shadow / PBR / 노말맵은 **PBR 데모의 토글 조합**으로 참조 이미지를 만들 수 있다. 개별 exe를 되살리는 것보다 이쪽이 빠르고, 조건(어떤 토글이 켜졌는지)도 명시하기 쉽다.

> **정정** : 처음에 "Yena 내장 셰이더가 include 핸들러를 안 넘겨서 `Demo.fx`가 컴파일되지 않는다"고 적었으나 **틀렸다.**
> 그 오류 화면은 구형 `TriWorld_21_Lighting64.exe`의 것이었고, 재빌드한 PBR 데모는 `#include`가 있는 원본 `Demo.fx` 그대로 정상 컴파일된다.
> `Src/Shader.cpp:223`이 `D3D_COMPILE_STANDARD_FILE_INCLUDE`를 제대로 넘기고 있다.

---

## 3. 범위 결정

### API — DX11 확정

증명해야 하는 네 가지(1장) 중 API에 의존하는 건 없다. 그리고 결과물 B의 대상인 4QEngine이 DX11이므로 **선택의 여지가 없다.** DX12로 갔다면 결과물 B가 성립하지 않는다.

DX12는 5단계 여유분. 거기까지 가면 "DX12를 할 줄 안다"보다 **"API에 의존하지 않는 구조로 짰다"** 가 더 강한 신호가 된다.

> DX11이라 얕아 보일까 하는 걱정은, 자체 프로파일러와 회귀 테스트가 있으면 사라진다.
> 반대로 DX12로 만들었지만 수치도 검증도 없으면 그게 더 얕아 보인다.

### 저장소 — YSRenderEngine

이미 6개 프로젝트 뼈대(Core/Renderer/Animation/Assets/Importer/App)가 있고, `Device`/`Shader` 재작성과 삼각형 렌더링이 끝나 있다. **새 저장소를 파지 않는다.**

기존 [MVP 스펙(스켈레탈 데모)](superpowers/specs/2026-07-13-mvp-skeletal-demo-design.md)과의 관계:

- 스켈레탈 애니메이션은 **결과물 B에 필요하다** (`FrameData::skinningPalettes`를 소비해야 함). 버리지 않는다.
- 다만 [이식 레퍼런스](source-migration-reference.md)에서 `Effect` / `Unit::Draw` / `Model::Draw`를 "이식"으로 표시한 부분은 **재작성으로 내려야 한다.** Triworld의 immediate-draw 구조는 패스 추상화와 맞지 않고, 그대로 두면 11장의 "튜토리얼 구조 그대로" 실패 패턴에 정면으로 걸린다.

| 살아남는 것 | 재작성 |
| --- | --- |
| `Camera`, `Texture`, `Node` | `Effect` (셰이더+상수버퍼 바인딩 래퍼) |
| `Mesh` / `Subset` 데이터 구조 | `Unit::Draw`, `Model::Draw` |
| 수학 유틸, `Timer` | 패스 구성 전반 |
| `Skeleton`, `AnimationClip` | 리소스 바인딩 경로 |

---

## 4. 결과물 A — Triworld 데모 복원

### 목표

Triworld 단원 데모를 내 렌더러로 다시 렌더한다. **원본 코드를 옮기는 게 아니라, 같은 그림을 내 구조로 다시 만든다.**

### parity 사다리

위에서부터 순서대로. 각 단계가 골든 이미지 케이스가 된다.

| # | 데모 | 확인하는 것 | 필요한 패스/기능 |
| --- | --- | --- | --- |
| 1 | Lighting | 라이팅 기본식, 노멀 | Opaque |
| 2 | TextureMapping (+AF/AA) | 샘플러 상태, 밉·이방성 필터링 | Opaque |
| 3 | MultiTexturing / BB+Bump | TBN, 노멀맵 | Opaque |
| 4 | AlphaBlend | 블렌드 상태, 투명 정렬 | Transparent |
| 5 | Fog | 깊이 기반 합성 | Opaque |
| 6 | ShadowMapping_PCF | 셰도우 맵, 아크네·피터패닝, PCF | Depth + Shadow |
| 7 | PBR | **UE 근사 BRDF**(GGX/Smith/Schlick), 금속/거칠기 | 전용 PbrPass |
| 8 | Particle | 인스턴싱, 소트, 가산 블렌딩 | Transparent |
| 9 | Stencil_Lake | 스텐실 반사 | Opaque + 스텐실 |

**1~7까지가 최소선.** 8·9는 여유분.

> **7번 정정 (2026-08-19)** — 원래 "Cook-Torrance"라고 적었지만, 원본 둘
> (Triworld `fx/Light.hlsl` / MRenderer `fx/Lights.hlsl`)은 **UE 근사식**을
> 쓴다. 함수 이름까지 같아서 같은 자료에서 온 것으로 보인다. GGX/Smith/Schlick
> 조합 자체가 Cook-Torrance 미세면 모델의 한 구현이지만 `k=(r+1)²/8` 같은
> 상수는 UE 고유라 교과서 식이 아니다. F1에서 원본을 따르기로 정했다.
> 자세한 대조는 [comparisons/pbr](comparisons/pbr/) 참고.

제외 : Picking, Projectile, Windmill, IndexBuffer, Device_Restore — 게임 로직·입문용이라 렌더러 증명에 기여하지 않는다.

### 판정 기준

셰이더도 내 걸로 쓰므로(6.2의 3-2) **픽셀 동일은 목표가 아니다.** 판정은 이렇게 한다.

- 각 데모마다 **의도된 차이 목록**을 적는다
  - 예: "톤매핑을 추가해서 하이라이트가 덜 탄다"
  - 예: "라이트 감쇠를 역제곱으로 바꿈 — 원본은 선형"
  - 예: "PCF 커널을 3×3에서 5×5로 — 경계가 부드러움"
- **목록에 없는 차이가 보이면 버그다**
- 나란히 스크린샷 + 차이 설명이 결과물

> 차이가 없는 것보다, 차이를 전부 설명할 수 있는 게 강하다.

---

## 5. 결과물 B — 4QEngine 렌더러 대체

### 목표

`MRenderer`를 YSRenderEngine 렌더러로 갈아끼우고, 게임이 그대로 돌아가는 것을 보인다.

### 인터페이스

2.1의 콜사이트 6개를 그대로 인터페이스로 뽑는다.

```cpp
class IRenderer
{
public:
    virtual ~IRenderer() = default;
    virtual void Initialize(HWND, int w, int h, ID3D11Device*, ID3D11DeviceContext*) = 0;
    virtual void RenderFrame(const RenderData::FrameData&) = 0;
    virtual void RenderToBackBuffer() = 0;
    virtual HRESULT ResetRenderTarget(int w, int h) = 0;
    virtual ID3D11RenderTargetView* GetRTView() = 0;
    virtual IDXGISwapChain* GetSwapChain() = 0;
};
```

`MRenderer::Renderer`가 이걸 구현하게 만드는 커밋이 **먼저**다. 이 시점에 게임 동작은 아무것도 바뀌지 않아야 한다. 바뀌면 인터페이스를 잘못 뽑은 것이다.

`GetRTView` / `GetSwapChain`이 노출돼 있는 건 ImGui/Editor 통합 때문이다. 이상적이진 않지만 지금 고칠 대상이 아니다 — **기존 렌더러가 통과하는 인터페이스를 만드는 게 우선**이고, 정리는 교체 이후에 한다. (교체 후 `Present()` 하나로 접는 것이 목표. 그 리팩터링 자체가 문서 소재가 된다.)

### parity 대상

전체 게임이 아니라 **대표 씬 1~2개**로 시작한다. 이유는 전체 parity가 불가능해서가 아니라, **토글을 빨리 띄워서 측정·검증 단계에 시간을 남기기 위해서**다. 전체 parity는 4단계 이후에 확장한다.

결과물 A를 마치면 이미 확보돼 있는 것 : **Depth / Shadow / Opaque / Transparent + PBR 머티리얼**

결과물 B에서 추가로 필요한 것 :

| 패스 | 원본 줄 수 | 비고 |
| --- | --- | --- |
| Wall | 148 | |
| Refraction | 183 | |
| Emissive | 224 | |
| Blur | 103 | Emissive와 세트 |
| Post | 136 | |
| UI | 173 | 게임 UI. 대표 씬에 필요하면 |
| DebugLine / Frustum | 351 | parity 대상 아님 |

**증분 약 900줄.** 결과물 A가 끝나 있으면 B는 생각보다 짧다.

### 런타임 토글

`IRenderer` 구현을 키 하나로 바꿀 수 있게 만든다.

같은 실행에서 두 렌더러를 왔다 갔다 하는 화면이 **"갈아끼웠다"의 가장 강한 증거**다. 영상 한 컷이면 설명이 끝나고, 비교 스크린샷도 자동으로 정렬되고, 성능 비교도 같은 프레임·같은 카메라에서 잰 값이 된다.

### 정리 항목

교체하면서 2.2의 게임 로직 필드(`playerPosition`, `hasPlayerPosition`, `combatEnemyPositions`, `currScene`)를 `FrameData`에서 걷어낸다. 렌더러가 그 정보를 실제로 쓰고 있다면, **렌더러가 이해할 수 있는 형태**(라이트, 렌더 아이템, 파라미터)로 번역해서 넣는다.

---

## 6. 검증 요건

### 6.1 두 종류의 검증을 섞지 않는다

이걸 구분 못 하면 첫날부터 전부 FAIL 나고 계획이 멈춘다.

|  | **회귀 검증** | **등가 검증** |
| --- | --- | --- |
| 비교 대상 | 내 렌더러 vs 내 이전 빌드 | 내 렌더러 vs 원본 (Triworld / MRenderer) |
| 기준 | **픽셀 동일** (임계값 이내) | 기능 체크리스트 + 의도된 차이 목록 |
| 자동화 | 완전 자동 | 반자동 (나란히 렌더까지 자동, 판정은 사람) |
| 목적 | 리팩터링·최적화가 결과를 안 바꿨음을 증명 | 대체가 성립함을 보임 |

**픽셀 동일이 정당한 곳은 회귀 검증뿐이다.** 독립적으로 작성한 두 렌더러는 감마 처리, 라이트 감쇠식, 스페큘러 항, 필터링 정밀도가 미묘하게 다르다. 등가 검증에 픽셀 동일을 요구하면 안 된다.

### 6.2 3-1 → 3-2 체크포인트

결과물 B에서 셰이더까지 내 걸로 가되(**3-2가 최종 목표**), 중간에 체크포인트를 하나 둔다.

```
3-1  셰이더는 MRenderer 것 그대로 + 내 C++ 파이프라인
     -> 같은 입력, 같은 셰이더 = 그림이 같아야 한다
     -> 차이가 나면 100% 내 파이프라인 버그. 원인 분리가 완벽하다
     -> 여기서는 픽셀 비교가 정당하다

3-2  셰이더도 내 걸로 교체   <- 최종 목표
     -> 이제 차이는 전부 의도된 것
     -> 3-1을 통과했으므로 "파이프라인은 이미 검증됐고,
        이 차이는 셰이더 때문"이라고 말할 수 있다
```

3-1을 건너뛰면 3-2에서 그림이 다를 때 **파이프라인 버그인지 셰이더 차이인지 구분할 방법이 없다.** 짧게 지나가더라도 반드시 거친다.

### 6.3 골든 이미지 하네스

```
1. 고정 카메라 + 고정 씬 + 고정 프레임 번호로 렌더
2. 결과를 기준 이미지(golden)로 저장
3. 이후 빌드마다 같은 조건으로 렌더
4. 픽셀 차이 계산
5. 임계값 초과 시 FAIL, diff 이미지 출력
```

**하네스는 포폴용 회귀 테스트이기 전에 이식 작업의 도구다.** 결과물 A를 만드는 동안 diff 이미지가 그대로 버그 목록이 된다. 그래서 단계상 앞(1단계)에 온다.

**지표는 두 개를 같이 쓴다.**

- 평균 절대 오차 — 전체적 밝기·색조 어긋남
- **최대 오차 + 임계값 초과 픽셀 비율** — 국소적 실패

평균만 쓰면 그림자 경계 한 줄이 어긋나도 통과한다. 국소 지표가 반드시 필요하다.

**재현성 전제를 문서에 박아둔다.**

GPU/드라이버가 바뀌면 부동소수 재결합과 텍스처 필터링 정밀도 때문에 픽셀이 미묘하게 달라진다. 골든 이미지는 **같은 머신·같은 드라이버에서만 유효**하다. 대안으로 WARP(소프트웨어 래스터라이저)로 골든을 생성하면 재현 가능해지지만 느리다. **이 트레이드오프 자체가 좋은 설명 소재다.**

(TAA 같은 시간적 누적 기법은 골든 이미지와 상성이 나쁘다 — 프레임 N을 고정해야 한다. 5단계에서 손댈 때 알고 있을 것.)

---

## 7. 측정 요건

지금 포폴에 없는 축이라 **여기가 제일 중요하다.** 기능 하나 덜 만들더라도 이건 채운다.

### 무엇을 재는가

| 지표 | 단위 | 왜 |
| --- | --- | --- |
| 프레임 타임 (CPU) | ms | 병목이 CPU인지 GPU인지 가르는 첫 번째 질문 |
| 프레임 타임 (GPU) | ms | 위와 쌍으로 |
| **패스별 GPU 시간** | ms | 어느 패스가 비싼지. 이게 있어야 "최적화했다"가 말이 됨 |
| 드로우콜 수 | 개 | 컬링·배칭 효과의 직접 지표 |
| 삼각형 수 | 개 | 씬 규모 근거 |
| VRAM 사용량 | MB | 리소스 관리 얘기의 근거 |

### 어떻게 재는가

- **GPU 타임스탬프 쿼리를 직접 구현한다.** PIX/RenderDoc 캡처는 보조 자료로만
  - 이유 : 외부 툴 스크린샷은 "툴을 켤 줄 안다"까지만 증명한다. 자체 계측은 "GPU 파이프라인을 이해했다"를 증명한다
  - `ID3D11Query`로 `TIMESTAMP` + `TIMESTAMP_DISJOINT` 쌍. 결과가 1~2프레임 뒤에 나오므로 링 버퍼로 받는다
- 프레임당 값이 아니라 **N프레임 중앙값** (A.P.T. 벤치마크와 같은 방식)
- 워밍업 프레임을 버린다

**주의 — 패스별 GPU 시간의 합은 프레임 GPU 시간과 안 맞는다.** DX11은 드라이버가 커맨드를 재정렬·병합할 수 있어서 짧은 패스일수록 오차가 크다. 미리 알고 있으면 당황하지 않고, 그 차이를 설명할 수 있으면 오히려 강한 카드다.

### 측정 조건은 반드시 명시한다

```
해상도       1920x1080
GPU          (모델명) / 드라이버 (버전)
빌드         Release, x64
씬           삼각형 N개 / 드로우콜 M개 / 라이트 K개
측정         워밍업 30프레임 후 300프레임 중앙값
```

### 전/후 쌍이 없으면 수치가 아니다

```
프러스텀 컬링 적용 전 -> 후
  드로우콜      2,400 -> 380
  GPU 프레임    14.2ms -> 6.8ms
  조건          카메라가 씬 중앙, 시야각 60도
```

**숫자 하나만 있으면 비교 대상이 없어서 아무 의미가 없다.** A.P.T. 벤치마크에서 표본을 8개에서 202개로 늘렸더니 결론이 뒤집혔던 것과 같은 맥락이다 — 조건을 밝히지 않은 수치는 언제든 뒤집힌다.

### 더 빠르다는 보장은 없다 — 그래도 괜찮다

`MRenderer`는 실제 게임을 돌린 12패스 렌더러다. 내 렌더러가 **더 느릴 가능성이 실질적으로 있다.**

목표는 "내 게 더 빠르다"가 아니라 **"측정했고, 병목을 찾았고, 개선했다"** 다.

> 붙였더니 40% 느렸다 -> 프로파일러로 재보니 상수 버퍼 업데이트가 60% -> 개선해서 따라잡았다

이게 "내 게 더 빨랐다"보다 강한 서사다. **결과를 모르는 채 시작해도 이야기가 성립하도록** 목표를 세워둔다.

그리고 서술 톤에 주의한다. **"팀원 렌더러보다 내 게 낫다"로 읽히면 면접에서 마이너스다.** 프레임은 "같은 인터페이스 뒤에서 다른 구현이 성립함을 보였다"이다. 팀 저장소를 포폴에 쓰는 것에 대한 팀원 동의도 미리 확인한다.

---

## 8. 최적화 항목

전/후 쌍을 만들 수 있는 것들. **결과물 B가 붙은 뒤**(= 실제 게임 씬이 생긴 뒤)에 손대야 수치가 산다.

- [ ] **프러스텀 컬링** — 드로우콜 수 + 프레임 타임
- [ ] **드로우콜 배칭 or 인스턴싱** — 드로우콜 수 + 프레임 타임
- [~] **상수 버퍼 업데이트 전략** — per-frame / per-object / per-material 분리는 **구현 완료**
      (b0~b4, 설계 노트 2.5). `Map(DISCARD)` vs `UpdateSubresource` 비교와 **전/후 측정은 미완**
- [~] **스테이트 오브젝트 캐싱** — **구현 완료** (`StateCache`, 설계 노트 3장).
      현재 수치 : 생성 12 / 재사용 11, 바인드 1,140 중 **592 건너뜀 (52%)**.
      **전/후 프레임 타임 측정은 미완** — 캐시를 끄는 경로를 만들어야 비교가 된다
- [ ] **패스 순서·렌더타겟 전환 횟수** — 프로파일러가 알려주는 대로

각 항목마다 골든 이미지 회귀 테스트를 통과해야 한다.

> 최적화해서 빨라졌다는 주장은, 결과가 그대로라는 증명이 같이 있을 때만 성립한다.

---

## 9. 단계별 진행

기간보다 **순서**가 중요하다.

### 0단계 — 기준선 확보 (1~2주) — 지금

- [x] **Triworld / 4QEngine 빌드 확인** — 2.5 참고. Triworld ✓, 4QEngine Client ✓, Importer ✗(비차단)
- [x] **프로파일러를 `MRenderer`에 먼저 붙인다** ← 아래 이유
- [x] 4QEngine 대표 씬 확정 + `MRenderer` baseline 수치 → [benchmark-mrenderer-baseline.md](benchmark-mrenderer-baseline.md)
- [x] `IRenderer` 추출 — `MRenderer::Renderer`가 구현. **게임 동작 무변화 확인 완료**
- [x] 캡처 도구 — F9로 PNG + 카메라 행렬(JSON) 동시 저장 (`MRenderer/FrameCapture`)
- [x] Triworld 실행 복구 + 참조 캡처 — 2.7. `docs/captures/triworld/` (PBR, ShadowMapping_PCF)
- [ ] 4QEngine 플레이스루 1회 — 재측정(패스별 삼각형 수) + 고정 카메라 캡처를 한 번에

**캡처에 카메라 행렬을 같이 저장하는 이유.** 스크린샷만 있으면 나중에 다른 렌더러로 "같은 그림"을 다시 만들 수 없다. `view`/`proj`/`viewProj`와 카메라 위치·near·far가 같이 있어야 재현이 되고, 그래야 6.3의 골든 이미지 비교가 성립한다. 캡처 도구를 0단계에 만들어두면 2·3단계에서 그대로 쓴다.

**왜 프로파일러가 0단계로 올라왔나.** 2.6에서 확인했듯 `MRenderer`에는 계측이 하나도 없다. 계측 없이는 baseline 수치가 안 나오고, baseline이 없으면 결과물 B의 성능 축이 통째로 사라진다.

그리고 이 순서가 오히려 낫다 :

- **남의 렌더러에 먼저 붙이면 렌더러 독립적으로 설계된다.** 내 렌더러에 먼저 붙이면 내 구조에 얽힌 프로파일러가 나오기 쉽다
- 붙이는 과정에서 `MRenderer`의 패스 구성을 강제로 읽게 된다 = parity 준비가 같이 된다
- 계측 코드가 그대로 내 렌더러로 넘어간다. 버리는 작업이 아니다

> baseline은 지금 만들어야 한다. 시간이 지나면 빌드 환경이 썩고, 그러면 비교 기준을 영영 못 만든다.

### 1단계 — 바닥

이미 있는 것 : `Device`, `Shader`, 삼각형 렌더링

- [x] **패스 추상화** — `RenderPass` / `PassBuilder` / `RenderPipeline::Compile`.
      설계 근거는 [design-notes.md](design-notes.md) 1장
- [x] 0단계에서 만든 **프로파일러를 내 렌더러에 연결** — `pipeline.SetProfiler()` 한 줄
- [x] **골든 이미지 하네스 뼈대** — 6.3. `App.exe --golden [--warp] [--update]`
- [x] 핸들 기반 `ResourceRegistry` + 화면 비례 크기 + 절대 크기 리사이즈

### 2단계 — 결과물 A

**진행 상황 (2026-08-19) — 골든 19 케이스 PASS / 0 FAIL**

| 사다리 | 상태 | 골든 케이스 | 비교 문서 |
| --- | --- | --- | --- |
| 1 Lighting | **완료** | `lighting` | — |
| 2 TextureMapping | **완료** | `texturemapping` | — |
| 3 노말맵 (TBN) | **완료** | `asset-dwarf-flat` / `asset-dwarf` | [normalmap](comparisons/normalmap/) |
| 4 AlphaBlend | **완료** | `alphablend-unsorted` / `alphablend` | [alphablend](comparisons/alphablend/) |
| 5 Fog | 미착수 | — | — |
| 6 ShadowMapping_PCF | **완료** | `shadow-off` / `shadow-pcf-manual` / `shadow-pcf-hw` / `shadow-bias-low` / `shadow-bias-ok` / `shadow-bias-high` / `shadow-res-2048` / `shadow-res-4096` | [shadow](comparisons/shadow/) |
| 7 PBR | **완료** | `pbr-metal` / `pbr-dielectric` / `pbr-rough` / `asset-pbr-sphere` / `asset-pbr-sphere-flat` | [pbr](comparisons/pbr/) |

**남은 것은 5번(Fog) 하나다.**

사다리 순서를 그대로 따르지 않았다. 6번을 5번보다 먼저 한 이유는 **조명 계산 공간**
때문이다 — 그림자가 월드 공간을 요구해서 조명식을 옮겨야 했고, 그건 뒤로 미룰수록
갱신할 골든이 늘어난다. (실제로는 전환 후에도 골든이 안 바뀌었다. 설계 노트 10.1)

7번도 같은 이유로 5번보다 앞섰다 — PBR 역시 월드 공간 노말을 쓰므로 6번 직후가
가장 싼 자리였다.

사다리 외에 같이 들어간 것

- [x] 톤매핑 + 감마 인코딩 (`TonemapPass`) — [gamma-tonemap](comparisons/gamma-tonemap/)
- [x] 에셋 파이프라인 — Triworld Dwarf 로딩 (설계 노트 8장)
- [x] 각 단계마다 골든 이미지 등록 + 원본 대비 차이 목록 — 비교 문서마다 "의도된 차이 목록"
- [ ] 디버그 뷰 토글 (노멀 / 깊이 / 셰도우 맵 / 라이트)
- [ ] 사다리 5번(Fog), 7번(PBR)
- **여기까지가 최소 완성.** 이 시점에 포폴로 쓸 수 있다

### 3단계 — 결과물 B

- [ ] **3-1** : MRenderer 셰이더 그대로 + 내 파이프라인 -> 픽셀 비교
- [ ] Wall / Refraction / Emissive / Blur / Post 패스 추가
- [ ] `FrameData` 게임 로직 필드 정리
- [ ] **3-2** : 셰이더 교체 -> 의도된 차이 목록 작성
- [ ] 런타임 토글

### 4단계 — 성능

- [ ] 씬 규모 키우기
- [ ] 8장 항목 순서대로, 각각 전/후 측정
- [ ] 문서화

### 5단계 — 여유분

- 전체 씬 parity 확장
- IBL / SSAO / TAA / 컴퓨트 라이트 컬링 중 관심 가는 것
- 디퍼드 or 포워드+ 전환 — 여기 와서 하면 "왜 처음엔 안 했는지"까지 설명할 수 있다
- **DX12 백엔드** — 같은 씬을 두 API로. "API에 의존하지 않는 구조"의 증명. 안 해도 포폴은 성립한다

---

## 10. 산출물 체크리스트

| 산출물 | 내용 | 참고 |
| --- | --- | --- |
| [ ] **실행 데모 (A)** | Triworld 데모 뷰어, 단원 전환 | 영상 2분 내외 |
| [ ] **실행 데모 (B)** | 게임 + 런타임 렌더러 토글 | 제일 강한 컷 |
| [ ] **디버그 뷰** | 노멀·깊이·셰도우 맵·라이트 히트맵 | 이해도를 보여주는 가장 싼 방법 |
| [ ] **복원 문서** | `docs/parity-triworld.md` — 데모별 나란히 + 차이 목록 | |
| [ ] **대체 문서** | `docs/parity-4qengine.md` — 3-1 픽셀 비교 + 3-2 차이 목록 | |
| [ ] **성능 문서** | `docs/benchmark-renderer.md` | A.P.T. 벤치마크 md 형식 재사용 |
| [ ] **검증 문서** | `docs/verification-golden-image.md` — PASS/FAIL 표 + diff 이미지 | |
| [ ] **설계 문서** | 패스 구성도, 리소스 흐름, `IRenderer` 경계 | 다이어그램 1장이면 충분 |
| [ ] **README** | 빌드 방법, 조작키, 스크린샷, 1장의 네 문장 | |
| [ ] **커밋 이력** | 기능 단위로 정리 | A.P.T. 회고의 반성 항목 |

---

## 11. 흔한 실패 패턴

| 패턴 | 왜 문제인가 |
| --- | --- |
| **튜토리얼 구조 그대로** | Frank Luna 책·DirectX-SDK 샘플·LearnOpenGL의 클래스 이름과 구조가 남아 있으면 바로 보인다. **Triworld 이식에서 특히 위험하다** — 수업 프레임워크 구조가 그대로 넘어오면 정확히 이 패턴이다. `Effect`/`Unit::Draw`를 재작성으로 내린 이유가 이것 |
| **스크린샷만 있고 수치 없음** | "예쁘게 나왔다"는 아트 포폴이다. 프로그래머 포폴은 숫자가 있어야 한다 |
| **씬이 큐브 하나** | 삼각형 500개짜리 씬에서 최적화 얘기는 설득력이 없다. 결과물 B의 게임 씬이 이 문제를 해결해준다 |
| **전/후 없이 "최적화했습니다"** | 비교 대상이 없으면 검증 불가능한 주장이다 |
| **기능 나열형 목차** | `그림자 / SSAO / TAA 구현`은 체크리스트지 포폴이 아니다. 각각 왜 그 방식을 골랐고 뭐가 문제였는지가 본문이어야 한다 |
| **등가 검증에 픽셀 동일을 요구** | 첫날부터 전부 FAIL 난다. 6.1 표를 다시 볼 것 |
| **3-1을 건너뛰고 3-2로 직행** | 그림이 다를 때 파이프라인 버그인지 셰이더 차이인지 구분 못 한다 |
| **5단계를 먼저 하기** | SSAO보다 프로파일러가 먼저다. SSAO 있는 렌더러는 많지만, 자체 프로파일러와 회귀 테스트가 있는 신입 렌더러는 드물다 |

---

## 12. A.P.T. 포폴과 이어붙일 지점

두 포폴을 따로 두지 말고 하나의 이야기로 만든다.

| A.P.T.에서 | 렌더러 포폴에서 |
| --- | --- |
| 헤드리스 검증 도구 (14 PASS / 1 FAIL) | 골든 이미지 회귀 테스트 |
| 에셋 로딩 벤치마크 (202개, 35배) | 프레임 성능 벤치마크 (패스별) |
| "런타임에 무엇을 남기고 무엇을 툴로 뺄 것인가" | "CPU가 할 일과 GPU가 할 일을 어디서 가르는가" |
| `RenderData` 인터페이스로 경계 분리 (**주장**) | `IRenderer`로 실제 교체 + 게임 로직 필드 제거 (**실증**) |

면접에서 "왜 렌더러도 만들었나요"에 대한 답이 이걸로 준비된다.

> 게임을 만들다 보니 엔진이 필요했고, 엔진을 만들다 보니 렌더러 경계를 정의해야 했다.
> 경계를 정의만 하고 검증은 못 했던 게 아쉬워서, 반대편을 직접 만들어 실제로 갈아끼워 봤다.
> 그러면서 예전에 배웠던 것들도 내 구조로 다시 세워봤다.

---

## 13. 지금 당장 할 것

0단계의 앞 세 개다. 순서대로.

1. **Triworld / 4QEngine 빌드 확인** — 이게 안 되면 나머지가 전부 무의미하다
2. **baseline 캡처** — Triworld 데모 스크린샷, 4QEngine 대표 씬 + `MRenderer` 수치
3. **`IRenderer` 추출 커밋** — 기존 렌더러가 그대로 구현. 게임 동작 무변화

1단계 바닥 작업은 지루하고 오래 걸린다. 그 구간에서 방향을 잃지 않으려면 **1장의 네 문장이 README에 먼저 적혀 있어야 한다.**
