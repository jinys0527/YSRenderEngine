# 사다리 3번 — 노말맵 (TBN)

- 날짜 : 2026-08-19
- 이미지 : `dwarf-flat.png` (노말맵 off) / `dwarf-normalmap.png` (on)
- 골든 케이스 : `asset-dwarf-flat` / `asset-dwarf`

---

## 두 장을 찍는 이유

한 장만 있으면 **"노말맵이 실제로 먹었나"를 알 수 없다.** 노말맵은 효과가 은근해서
눈으로는 "붙은 것 같다" 수준이고, 셰이더가 텍스처를 읽기만 하고 결과에 반영하지
않아도 그림이 그럴듯하게 나온다.

그래서 같은 모델을 off/on 두 장 찍고 차이를 수치로 확인한다.

```
노말맵 off vs on (1280x720 전체, 2픽셀 간격 표본 230,400개)

  평균 채널 차이   0.302
  최대 채널 차이   121
  4 초과 픽셀      1.72%
```

**평균 0.302 / 최대 121** 이 이 검증의 요점이다. 화면 대부분은 배경이라 평균은
작지만, 모델 표면에서는 최대 121만큼 달라진다. 모델 영역만 표본하면 평균 2.42,
13.8% 픽셀이 바뀐다.

이건 골든 이미지 문서(4.2)에서 지적한 것과 같은 구조다 — **평균만 보면 국소적
변화를 놓친다.**

---

## 노말맵을 어디서 가져왔나

`.x` 파일 머티리얼에 **노말맵 참조가 없다.** Assimp가 못 잡아서 `.matbin`의
Normal 슬롯이 0으로 비어 있다. 그런데 파일은 있다.

```
C:\ys\Data\Dwarf\
  Armor.dds        174,904      Armor_bumpmap.dds       1,398,228
  Body.dds         174,904      Body_bumpmap.dds        1,398,228
  Weapons.dds      174,904      Weapons_bumpmap.dds     1,398,228
  DwarfHead.dds     43,832      DwarfHead_bumpmap.dds     349,652
  Headgear.dds      43,832      Headgear_bumpmap.dds      349,652
  Pack.dds          43,832      Pack_bumpmap.dds          349,652
```

**원본도 같은 문제를 명명 규칙으로 풀었다.** `Triworld/Src/Render.cpp:765`:

```cpp
// 디퓨즈 텍스처 이름에서 확장자를 떼고
TCHAR* dot = _tcsrchr(filename, _T('.'));
_tcsncpy_s(nameOnly, filename, dot - filename);

// 접미사를 붙여 찾는다
_tcscat(specpath, _T("_spec.BMP"));
curMat->TextureLoad_with_out_sRGB(specpath, SPEC_);
_tcscat(bumppath, _T("_bumpmap.dds"));
curMat->TextureLoad_with_out_sRGB(bumppath, BUMP_);
```

`AssetLoader::ResolveDerivedMaps()`가 같은 일을 한다. `.matbin`의 Normal 슬롯이
비어 있으면 디퓨즈 이름 기준으로 접미사 후보를 순서대로 찾는다.

| 슬롯 | 접미사 후보 | 출처 |
| --- | --- | --- |
| Normal | `_bumpmap.dds` | Triworld Dwarf / JN-4 |
| | `_normal.png`, `_n.png` | Triworld Box / Terrain / Tree |
| | `_normal-map.jpg` | Triworld Brick |
| Specular | `_spec.BMP` | Triworld Dwarf |

임포터가 채워준 Normal 슬롯이 있으면 **그쪽이 우선**이다 (glTF 등 정상적으로
참조가 들어 있는 포맷 대비).

---

## sRGB로 읽지 않는다

노말맵과 스페큘러맵은 **색이 아니라 데이터**다. sRGB로 디코드하면 값이 왜곡돼
노말 방향이 틀어진다.

원본 함수 이름이 그걸 그대로 말하고 있다 — **`TextureLoad_with_out_sRGB`**.
`AssetLoader`는 `LoadTextureCached(path, /*srgb*/ false)` 로 넘긴다.

디퓨즈만 `srgb = true` 다.

---

## TBN 구성

노말맵은 접선 공간에 저장돼 있어서 뷰 공간으로 옮겨야 조명과 같은 공간이 된다.

```hlsl
// 정점 셰이더
o.viewNrm = mul(float4(i.nrm, 0), g_WorldViewInvTrans).xyz;  // 역전치
o.viewTan = mul(float4(i.tan.xyz, 0), g_WorldView).xyz;      // 그냥 WorldView
o.viewBin = cross(o.viewNrm, o.viewTan) * i.tan.w;           // 외적 + handedness
```

**노말만 역전치를 쓰고 탄젠트는 안 쓴다.** 탄젠트는 표면에 붙어 있는 방향 벡터라
정점과 같이 변환되면 되고, 노말만 "표면에 수직"이라는 성질을 유지해야 한다.

```hlsl
// 픽셀 셰이더
float3 tangentNormal = g_NormalTex.Sample(g_Sampler, uv).xyz * 2 - 1;

// 보간 후에는 직교성이 깨져 있다. 그람-슈미트로 T를 N에 대해 정규화한다.
T = normalize(T - N * dot(N, T));

const float3x3 TBN = float3x3(T, B, N);
return normalize(mul(tangentNormal, TBN));
```

바이노말을 정점당 저장하지 않고 외적으로 만든다. `handedness`(탄젠트의 w) 하나만
있으면 방향을 복원할 수 있어서 정점 크기가 12바이트 줄어든다.

---

## 탄젠트는 오프라인 생성 (B1)

`.meshbin`의 정점에 탄젠트가 이미 들어 있다. 4QEngine Importer가
`aiProcess_CalcTangentSpace` 로 임포트 시점에 계산한다.

사용자 결정 B1(오프라인 계산)이 임포터에 이미 구현돼 있어서 추가 작업이 없었다.

---

## 의도된 차이 목록에 추가되는 항목

| 항목 | 원본 | 지금 | 왜 |
| --- | --- | --- | --- |
| 없음 | — | — | 노말맵은 Triworld에 있던 기능이고 같은 명명 규칙, 같은 비sRGB 로딩을 쓴다 |

TBN 계산 방식(그람-슈미트 재정규화, 바이노말 외적)은 원본 `CalcTBN.cpp`와
세부가 다를 수 있다. 원본 데모가 실행되면 비교해서 확인할 항목이다.
