# 패스 추상화 설계

- 작성일 : 2026-08-19
- 대상 : [계획서](renderer-portfolio-plan.md) 1단계
- 요건 : "렌더 그래프까지 안 가도 좋지만, **패스가 리소스 의존성을 선언하는 구조**는 있어야 함" (계획서 3장 Must)

---

## 1. 왜 이 구조인가

패스 추상화의 값어치는 "패스를 클래스로 나눴다"가 아니다. **의존성을 선언하게 만들면 파이프라인이 대신 해줄 수 있는 일이 생긴다**는 데 있다.

기존 두 렌더러가 그걸 못 해서 치르는 비용이 실제로 있다.

### `MRenderer`의 경우

`RenderPipeline::Execute`는 패스마다 이렇게 한다.

```cpp
pass->Setup(frame);
ID3D11ShaderResourceView* nullSRVs[128] = { nullptr };
dxdc->PSSetShaderResources(0, 128, nullSRVs);   // 슬롯 128개를 무조건 널로
pass->Execute(frame);
```

이전 패스가 렌더 타겟으로 쓴 텍스처가 다음 패스에 SRV로 남아 있으면 D3D 경고가 나고 바인딩이 무시된다. 어느 슬롯이 문제인지 모르니 **전부 미는 것**으로 해결했다.

패스가 "나는 X를 읽고 Y에 쓴다"를 선언하면, 파이프라인이 **충돌하는 슬롯만** 풀 수 있다.

### Triworld의 경우

렌더 타겟 전환이 호출부에 흩어져 있다.

```cpp
LPRTVIEW rtv = g_pRT[RT_FULLSCREEN]->GetRTV();
LPDSVIEW dsv = g_pRT[RT_FULLSCREEN]->GetDSV();
g_pCurDSView = &dsv;
g_pDXDC->OMSetRenderTargets(1, &rtv, dsv);
SIZE vp = g_pRT[RT_FULLSCREEN]->GetViewportSize();
SetViewPort(vp.cx, vp.cy);
g_pDXDC->ClearRenderTargetView(rtv, (float*)&g_BkColor);
g_pDXDC->ClearDepthStencilView(dsv, ...);
```

이 6줄이 렌더 타겟을 바꾸는 곳마다 반복된다. `g_pCurDSView` 같은 전역이 "지금 무엇이 바인딩돼 있는가"를 들고 다닌다.

선언 방식이면 이 6줄이 **`builder.Write(handle)` 한 줄**이 된다.

> 그래서 이 구조를 고른 이유는 "요즘 렌더 그래프를 쓰니까"가 아니다.
> 두 렌더러에서 실제로 겪은 문제 두 개 — 무차별 SRV 언바인드, 흩어진 렌더 타겟 전환 — 를 없애기 때문이다.

**렌더 그래프까지는 가지 않는다.** 자동 리소스 aliasing, 비동기 컴퓨트 스케줄링, 컬링은 이 규모에서 얻는 것보다 드는 게 크다. 선언 → 검증 → 자동 바인딩까지만 한다.

---

## 2. 구성 요소

```
ResourceRegistry   렌더 타겟/뎁스/텍스처를 핸들로 소유. 화면 크기 비례 생성, 리사이즈 대응
PassBuilder        패스가 Read/Write를 선언하는 곳
RenderPass         Name / Setup(선언) / Execute(그리기)
RenderPipeline     패스 보관, Compile(검증), Execute(자동 바인딩 + 계측)
PassContext        Execute가 받는 것 — 컨텍스트, 해석된 리소스, 프레임 데이터
```

### 흐름

```
[초기화]  각 패스 Setup(builder)  ->  읽기/쓰기 목록 수집
          RenderPipeline::Compile ->  검증 (쓰지 않은 리소스를 읽는가, 순환은 없는가)
          ResourceRegistry::Realize -> 실제 D3D 리소스 생성

[매 프레임] 패스마다
          1. 이 패스가 Write하는 리소스가 SRV로 바인딩돼 있으면 그 슬롯만 언바인드
          2. Write 선언대로 OMSetRenderTargets + 뷰포트 + Clear
          3. Read 선언대로 SRV 바인딩
          4. GPU 타임스탬프 스코프 진입
          5. pass->Execute()
```

4번이 공짜로 붙는 게 중요하다. **패스 경계가 명시적이면 계측 지점도 명시적**이라, 프로파일러를 나중에 끼워 넣느라 구조를 뜯을 일이 없다. (0단계에서 `MRenderer`에 붙일 때 확인한 것 — 패스 순회가 한 곳에 있으니 한 줄로 끝났다)

---

## 3. Triworld 프레임을 패스로 옮기기

기존 `SceneRender()`의 실제 순서를 그대로 분해한 것이다. **기능을 빼지 않는다.**

| # | 패스 | Triworld 원본 | 읽기 | 쓰기 |
| --- | --- | --- | --- | --- |
| 1 | `ShadowPass` | `DrawShadowMapToRenderTarget` | — | `ShadowMap`(D) |
| 2 | `SkyBoxPass` | `SkyBoxDraw` | — | `SceneColor`, `SceneDepth` |
| 3 | `WaterStencilPass` | `StencilON` → `Lake::DrawStencil` → `ObjLakeDrawStencil` → `StencilOFF` → `Lake::DrawAB` | `ShadowMap` | `SceneColor`, `SceneDepth` |
| 4 | `OpaquePass` | `Terrain::Draw`, `TeaPot`/`PBRSphere`/`PBRMasterChief`/`Box`/`SceneBox`/`SceneDwarf`/`SceneAirplane`/`PBRMasterChiefV3` | `ShadowMap` | `SceneColor`, `SceneDepth` |
| 5 | `DebugLinePass` | `Line::Draw`, `HeroWayPointsLineDraw`, `DrawLightBB`, `HeroBB`, `ProjectileBB`, `ynGridAxisDraw` | — | `SceneColor`, `SceneDepth` |
| 6 | `TransparentPass` | `TransparentSort` + `transparentList` 순회 | `ShadowMap` | `SceneColor`, `SceneDepth` |
| 7 | `ParticlePass` | `UITorchParticleDraw3D`, `UIBonFireParticleDraw3D`, `UITVDraw3D`, `UIHeroEffectDraw3D` | — | `SceneColor`, `SceneDepth` |
| 8 | `BrightPass` | `BrightExtraction` (`BloomFilter.fx`) | `SceneColor` | `HalfScreen` |
| 9 | `BlurPass` | `BBFilter` 내부 (`KawaseBlur.fx`, `BBFilter.fx`) | `HalfScreen` | `HalfScreen2` |
| 10 | `CompositePass` | `BBFilter` 합성 (`FullScreen.fx`) | `SceneColor`, `HalfScreen2` | `Backbuffer` |
| 11 | `UIPass` | `Mode_25D`/`Mode_2D` 구간 — `UIDashBoard`, `UICharInfo`, `UIRadar`, `UIButton`, `UIMsgBoard2`, `UITV` | — | `Backbuffer` |
| 12 | `DebugOverlayPass` | `RenderTargetDedugging`, `ShowInfo` | 전부 | `Backbuffer` |

### 리소스

| 핸들 | 크기 | 포맷 | 비고 |
| --- | --- | --- | --- |
| `ShadowMap` | 고정 (2048² 등) | 뎁스 | Triworld `RT_SHADOWMAP` |
| `SceneColor` | 화면 ×1.0 | RGBA16F | Triworld `RT_FULLSCREEN` |
| `SceneDepth` | 화면 ×1.0 | 뎁스+스텐실 | 스텐실 필요 (호수 반사) |
| `HalfScreen` | 화면 ×0.5 | RGBA16F | Triworld `RT_HALFSCREEN` |
| `HalfScreen2` | 화면 ×0.5 | RGBA16F | 블러 핑퐁용 |
| `Backbuffer` | 화면 | 스왑체인 | |

`scale` 값으로 화면 비례를 표현하면 리사이즈가 자동으로 따라간다. Triworld는 `Resize()`를 수동 호출했다.

### 살려야 하는 것 중 패스가 아닌 것

패스로 안 나뉘지만 반드시 유지되는 것들이다. 2단계에서 각 패스 안으로 들어간다.

- **Fog** — `FogUpdate` / `SetFog`. 상수 버퍼로 Opaque·Transparent·Terrain에 공급
- **시간대 / 계절** — `curSeason`, 시간대별 조명. 라이트 상수에 반영
- **투영 그림자 / 매직서클 데칼** — `ProjShadowON/OFF`, `ProjMapMagicCircleUpdate`
- **DepthBias** — `SetCBDepthBias` (Dwarf에 0.00027f)
- **디버그 토글** — 안개/스텐실/그림자/라이트/노말/텍스처 on-off. 패스 `SetEnabled` + 머티리얼 플래그로

---

## 4. `MRenderer` 패스와의 대응

결과물 B에서 같은 파이프라인이 4QEngine도 받아야 한다.

| MRenderer | 이 설계 |
| --- | --- |
| Shadow | `ShadowPass` |
| Opaque | `OpaquePass` |
| Wall | `OpaquePass` (머티리얼 분기) 또는 별도 패스 |
| Transparent | `TransparentPass` |
| Emissive + Blur | `BrightPass` + `BlurPass` |
| Refraction | `TransparentPass` 계열 신규 |
| Post | `CompositePass` |
| UI | `UIPass` |
| DebugLine / Frustum | `DebugLinePass` |

Triworld 쪽 패스 목록이 `MRenderer`를 거의 덮는다. **한 파이프라인으로 두 소비자를 받는다**는 계획서 0장의 전제가 설계 수준에서 성립한다.

---

## 5. 이번 단계에서 하지 않는 것

- 자동 리소스 aliasing (메모리 재사용)
- 패스 컬링 (출력이 안 쓰이면 스킵)
- 멀티스레드 커맨드 리스트
- 비동기 컴퓨트

전부 렌더 그래프의 영역이고, 이 규모에서는 얻는 것보다 드는 게 크다. 필요해지면 `Compile()` 안에 넣을 수 있게 자리는 남겨둔다.
