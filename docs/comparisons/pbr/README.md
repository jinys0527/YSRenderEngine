# 사다리 7번 — PBR

- 날짜 : 2026-08-19
- 골든 케이스 5개
  - 절차적(저장소 커밋) : `pbr-metal` / `pbr-dielectric` / `pbr-rough`
  - 에셋(이 머신 전용) : `asset-pbr-sphere` / `asset-pbr-sphere-flat`
- 설계 근거 : 설계 노트 11장

---

## 사용자 결정 (F1~F7)

| # | 결정 | 내용 |
| --- | --- | --- |
| F1 | BRDF | **원본 UE 근사식 그대로** |
| F2 | 패스 분리 | **머티리얼 셰이딩 모델 플래그** |
| F3 | 환경 반사 | **상수 환경광**. 큐브맵 없음 |
| F4 | `saturate` | **제거** — 톤매핑이 처리 |
| F5 | 텍스처 배치 | **분리 3장** (metallic / roughness / AO) |
| F6 | 라이트 강도 | `LightData::strength` **추가** |
| F7 | 시연 자산 | **절차적 구 + `Data/PBR/Sphere` 텍스처** |

---

## 0. 조사가 결정을 대신했다 — 원본 둘의 BRDF가 같다

작업을 원본 대조로 시작했더니 질문 하나가 사라졌다.

```
Triworld  fx/Light.hlsl :544~   UE_Fresnel_Schlick / UE_D_GGX /
                                UE_G_SchlickGGX / UE_G_Smith / ComputeF0
MRenderer fx/Lights.hlsl:204~   같은 이름, 같은 식, 같은 상수
```

**함수 이름까지 같다.** 같은 수업 자료에서 온 것으로 보인다. 그래서 "어느
원본을 따를까"가 성립하지 않고, F1의 선택은 "원본이냐 교과서냐"만 남았다.

| 항목 | 식 |
| --- | --- |
| 법선 분포 D | GGX / Trowbridge-Reitz |
| 기하 감쇠 G | Smith × Schlick-GGX, **`k=(r+1)²/8`** |
| 프레넬 F | Schlick, `F0 + (1-F0)(1-v·h)⁵` |
| F0 | `lerp(0.08·specular, baseColor, metallic)` |
| 확산 | `(1-F)(1-metallic)·baseColor/π` |

### 계획서 정정

계획서 4장 사다리 표에 7번을 "Cook-Torrance"로 적어 뒀는데 원본은 UE 근사다.
GGX/Smith/Schlick 조합 자체가 Cook-Torrance 미세면 모델의 한 구현이라 완전히
틀린 말은 아니지만, **`k=(r+1)²/8` 은 UE 고유의 근사고 교과서 식이 아니다.**

Triworld에 교과서 버전 흔적도 남아 있다 — `Diffuse_BRDF` / `Specular_BRDF` /
`SchlickFresnel` / `Schlick_GGX` 가 `PBRSphere.fx` 에서 **주석 처리된 채로**
있다. 원본 저자도 그걸 먼저 쓰다가 UE 쪽으로 옮긴 것으로 보인다.

---

## 1. metallic 축 — 금속과 비금속

`pbr-metal` (metallic 1.0) vs `pbr-dielectric` (metallic 0.0). roughness 0.25 고정.

```
표본 102,400점 (3픽셀 간격)

  평균 채널 차이   19.295
  최대 채널 차이   105
  4 초과 픽셀      31.48%
```

| | 금속 | 비금속 |
| --- | --- | --- |
| 하이라이트 색 | **금빛으로 물든다** | **흰색** |
| 몸통 색 | 반사(F0)에서 온다 | 확산광(albedo)에서 온다 |
| 확산광 | 없다 | 있다 — 램버트 감쇠가 보인다 |
| 전체 밝기 | 어둡다 | 밝다 |

**이유가 F0 하나에 다 들어 있다.**

```
F0 = lerp(0.08·specular, baseColor, metallic)

metallic 0 :  F0 = 0.04 (무채색)  → 하이라이트가 흰색, 색은 확산광이 낸다
metallic 1 :  F0 = baseColor      → 하이라이트가 물들고, 확산광은 0
```

확산이 0이 되는 것은 `kd = (1-F)(1-metallic)` 때문이다. 금속은 흡수·재방출을
하지 않으니 확산 성분이 없다는 물리를 그대로 옮긴 항이다.

---

## 2. roughness 축 — GGX 로브가 퍼진다

`pbr-metal` (roughness 0.25) vs `pbr-rough` (roughness 0.85). metallic 1.0 고정.

```
  평균 채널 차이   9.593
  최대 채널 차이   200
  4 초과 픽셀      31.15%
```

매끈한 쪽은 하이라이트가 두 개의 작고 밝은 점(방향광 + 점광)이고, 거친 쪽은
그 점이 **사라지고 표면 전체에 퍼진 광택**으로 바뀐다.

에너지가 줄어든 게 아니라 **넓게 흩어진** 것이다. `D_GGX` 의 `a = roughness²`
가 분포 폭을 정하고, 폭이 넓어지면 정점 값이 그만큼 낮아진다.

최대 채널 차이 200은 하이라이트 중심에서 나온다 — 한쪽은 거의 흰색이고
다른 쪽은 몸통 색이다.

---

## 3. 원본에서 고친 것 세 가지

전부 의도된 차이고 근거가 있다.

### (1) 계산 공간을 뷰 → 월드

원본 PBR은 뷰 공간이었다 (`nV`, `viewPos`). 사다리 6번에서 조명을 월드로
옮겼으니(E1-c) PBR도 같은 공간이어야 한다. 안 그러면 렌더러 안에 규칙이
둘 생긴다. 내적과 거리만 쓰므로 결과는 같다.

### (2) 마지막 `saturate` 제거 (F4)

원본 `UE_DirectionalLighting` 은 `return saturate(color)` 로 끝난다.

```
유지하면 :  1을 넘는 값이 잘려 톤매핑이 할 일이 없어진다.
            금속 하이라이트가 흰 판으로 뭉개진다.
제거하면 :  HDR 값이 SceneColor(RGBA16F)로 넘어가고 ACES가 눕힌다.
```

사다리 1~6에서 이미 "여기서 자르지 않는다"로 정했다. 원본을 그대로 두면
같은 렌더러 안에서 규칙이 갈린다.

### (3) 앰비언트 이중 가산 수정

**원본 버그다.** `UE_DirectionalLighting` **안에서** `g_DirLit.Ambient` 를
더하고, `PS_Main` 에서 `g_GlobalAmbient * baseColor * (1-metallic) * ao` 를
**또** 더한다.

한 번만 더하도록 고쳤다. 재현할 가치가 없는 차이다.

---

## 4. 환경 반사가 없으면 금속이 검게 된다 (F3)

이건 결정 전에 미리 지적하고 사용자가 상수 쪽을 고른 항목이다.

```
금속(metallic=1) :  kd = (1-F)(1-metallic) = 0     → 확산광 0
                    ambient × (1-metallic)  = 0     → 앰비언트 0
                    남는 것은 방향광 하이라이트 한 점뿐
```

Triworld가 큐브맵을 넣은 이유가 정확히 이것이다.

| | 환경 반사 |
| --- | --- |
| Triworld | `texCubeEnv.Sample(smpLinear, reflect(eL, eN))` — 큐브맵 |
| MRenderer | `env = 0.3f * F * specOcc * envStrength` — **상수**. 그마저 `col = lit + amb; // +env` 로 **합성에서 빠져 있다** |

상수 쪽이 MRenderer 소스에 실제로 있는 형태라 "한쪽에라도 있으면 한다"
규칙에 걸린다. `pbr-metal` 의 금빛 몸통이 전부 이 항에서 나온다.

**부정확한 점을 남긴다.**

- 방향성이 없다. 어디서 봐도 같은 밝기다 — 주변 풍경이 비치지 않는다.
- 프레넬을 반사벡터가 아니라 정면(`n·v`)으로 계산한다. 큐브맵이 없어
  방향이 무의미해서 그렇게 뒀고, 원본도 같다.
- `pow(1-roughness, 2)` 는 거친 표면 반사가 약해지는 것을 흉내낸 근사다.
  실제로는 약해지는 게 아니라 **퍼지는** 것이다.

제대로 하려면 큐브맵 + 거칠기별 프리필터 밉 + 분리합 근사 BRDF LUT가
필요하고, **그 셋 중 어느 것도 원본에 없다** — Triworld조차 밉 선택 없이
0번 밉을 그냥 샘플링한다. 알려진 구멍 6.8에 적었다.

---

## 5. 텍스처 세트 (F5) — 분리 3장

`Data/PBR/Sphere` 의 5장을 쓴다.

```
sphere_Base_Color.png   sRGB    → albedo
sphere_Normal.png       비sRGB  → 노말맵
sphere_Metallic.png     비sRGB  → r 채널
sphere_Roughness.png    비sRGB  → r 채널
sphere_Mixed_AO.png     비sRGB  → r 채널
```

**baseColor 만 sRGB 다.** 나머지는 색이 아니라 데이터라서, sRGB로 디코드하면
값이 왜곡된다. 사다리 3번에서 노말맵에 대해 같은 판단을 했다.

`Data/PBR/MasterChief` 는 glTF 방식으로 **패킹된** `metallicRoughness`(G=거칠기,
B=금속성)를 쓴다. 두 방식이 자산에 다 있지만 F5에서 분리형만 지원하기로
정했다 — 원본 둘이 그 방식이었기 때문이다.

`asset-pbr-sphere` 의 파란/검정 띠가 그 텍스처다. 검정 띠는 metallic 이 높은
구간이라 하이라이트가 날카롭고, 파란 띠는 비금속이라 확산광이 보인다.
**한 물체 안에서 metallic 축이 보이는 셈이다.**

### 노말맵 on/off — 효과가 작다

```
asset-pbr-sphere-flat  vs  asset-pbr-sphere

  평균 채널 차이   0.157
  최대 채널 차이   87
  4 초과 픽셀      0.82%
```

**0.82%는 작다.** 최대 87이니 국소적으로는 확실한 효과가 있지만 넓게 퍼지지
않는다. 매끄러운 구의 노말맵이라 대부분이 중립(128,128,255)에 가깝고 디테일이
몇 개 띠에만 있기 때문이다.

과장하지 않고 그대로 남긴다 — 노말맵이 안 먹은 게 아니라 **이 자산의 노말맵이
원래 완만하다.** 사다리 3번의 Dwarf 쪽이 노말맵 효과는 훨씬 크다.

---

## 6. 잡은 버그 — 절차적 구에 탄젠트가 없었다

**텍스처 케이스가 조용한 버그를 잡았다.**

`BuildSphere` 는 Position / Normal / UV 만 만들고 **Tangent 스트림을 만들지
않았다.** 사다리 3번까지는 에셋 모델(임포터가 탄젠트를 만들어 준다)만 노말맵을
썼기 때문에 드러나지 않았다.

이 구에 노말맵을 붙이자 표면이 죽었다.

```
탄젠트 버퍼 없음 → 입력 레이아웃이 0을 읽음 → tan = (0,0,0,0)
  T = normalize(0 - N·0) = normalize(0) = NaN
  B = cross(N, 0) · 0    = 0
  → TBN 퇴화 → 노말 NaN → 평평한 회색
```

**에러도 경고도 없다.** 그림만 이상하게 나온다.

`asset-pbr-sphere-flat`(노말맵 off)이 정상으로 나오는 것을 보고 원인이 갈렸다 —
조명식이 아니라 TBN 문제였다.

UV 구는 탄젠트가 해석적으로 나온다.

```
u = theta/2π 이므로  T = d(pos)/d(theta) 정규화 → (-sin θ, 0, cos θ)
handedness = +1  (검산 : cross(N,T) 가 d(pos)/d(phi) 와 정확히 같다 = v 증가 방향)
```

**추가해도 기존 골든 12개가 하나도 안 바뀌었다.** 노말맵이 꺼진 곳에서는
탄젠트를 읽지 않으니 당연하고, 그 확인이 곧 "다른 데를 건드리지 않았다"는
증거가 된다.

구조적 재발 방지는 구멍 6.9에 적었다 — `Compile()` 이 "노말맵 머티리얼 +
탄젠트 없는 메시" 조합을 거부할 수 있다.

---

## 7. 프레이밍이 검증 범위를 정한다

PBR 케이스는 전용 카메라를 쓴다. 처음엔 절차적 씬 카메라를 그대로 썼는데,
그건 바닥을 담기 위해 물러나 있어서 구가 화면의 1/4밖에 안 됐다.

```
              노말맵 off/on        metallic 0/1
기존 카메라       0.23%               7.03%
전용 카메라       0.82%              31.48%
```

**효과가 없는 게 아니라 화면에 담기지 않았던 것이다.** 골든 이미지는 화면에
담긴 것만 검증하므로, 프레이밍이 곧 검증 범위다. 사다리 4번에서 정렬 오류가
보이게 패널을 겹쳐 놓은 것과 같은 종류의 판단이다.

---

## 8. 구조 — 셰이딩 모델 플래그 (F2)

`PbrPass : OpaquePass`. 다른 것은 셰이더와 어느 머티리얼을 집는가 둘뿐이다.

```cpp
bool OpaquePass::Accepts(const Material& m) const { return !m.IsPbr(); }
bool PbrPass::Accepts(const Material& m) const    { return  m.IsPbr(); }
```

두 패스가 같은 `Opaque` 레이어를 훑되 서로 겹치지 않는다.

**`RenderLayer::PbrOpaque` 를 추가하지 않은 이유** — 셰이딩 모델은 **머티리얼의
성질**이지 App이 정하는 그리기 순서가 아니다. 레이어로 만들면 App이 "이 물체는
PBR 목록에 넣어야 한다"를 알아야 하고, 머티리얼을 PBR로 바꿀 때 넣는 쪽 코드까지
같이 고쳐야 한다. 설계 노트 2.2("렌더러가 해석할 수 있는 것만 넣는다")와 같은
계열의 판단이다.

**대가는 순회다.** 아이템 N개를 두 패스가 각각 훑으니 `2N` 번이다. 지금 규모에선
무시할 수준이고, 수천 개가 되면 한 번 훑어 두 목록으로 나누는 편이 낫다.

상수 버퍼는 `b3` 하나를 공유한다(112바이트). PBR 전용 CB를 따로 두면 드로우마다
어느 쪽을 올릴지 갈라야 하고, 그게 설계 노트 2.5의 "호출 횟수를 줄인다"와
반대로 간다.

> **슬롯 함정** — PBR 텍스처는 `t4~t6` 이다. `t3` 은 파이프라인이 물린 그림자
> 맵이라, `PSSetShaderResources(0, 7, ...)` 로 한 번에 쓰면 머티리얼이 그림자
> 맵을 널로 덮어 그림자가 조용히 사라진다. `0~2` 와 `4~6` 을 나눠 호출한다.

---

## 9. 라이트 강도 (F6)

`LightData::strength` 를 추가했다. 기본값 1.0.

원본에 `g_DirLit.Strength` 가 있고, PBR에 실제로 필요하다 — GGX 스페큘러 로브는
거칠기가 낮으면 매우 좁아서 그 영역을 밝히려면 라이트가 1을 넘어야 한다.
색에 밝기를 녹이면 "이 색으로 보이길 원한다"는 sRGB 감각(설계 노트 9.4)이
무너진다.

`cbLight` 는 `specularOn` 뒤 패딩 자리에 들어가 **크기가 안 변했다.**
사다리 1~6은 기본값 1.0이라 결과도 안 바뀌었다 (골든 12개 PASS).

---

## 최종 상태

```
19 PASS / 0 FAIL

lighting  texturemapping  alphablend-unsorted  alphablend
shadow-off  shadow-pcf-manual  shadow-pcf-hw
shadow-bias-low  shadow-bias-ok  shadow-bias-high
shadow-res-2048  shadow-res-4096
pbr-metal  pbr-dielectric  pbr-rough
asset-dwarf-flat  asset-dwarf
asset-pbr-sphere  asset-pbr-sphere-flat
```

스테이트 캐시 : 생성 12 / 재사용 19, 바인드 1,820 중 **1,132 건너뜀 (62%)**

패스가 5개로 늘었다 — `Shadow → Opaque → Pbr → Transparent → Tonemap`.
