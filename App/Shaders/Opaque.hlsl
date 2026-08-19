// 불투명 지오메트리 셰이더.
//
// 조명식은 Triworld와 같다 —
//   램버트(Lambert) 확산광 + 앰비언트, 블린-퐁 정반사.
// 다만 계산 공간이 다르다. 원본은 뷰 공간, 여기는 **월드 공간**이다 (E1-c).
// 그림자는 라이트 시점 좌표가 필요하고 그건 월드 좌표에서 나온다.
// 뷰 공간을 유지하면 월드 좌표를 따로 넘겨 두 공간을 같이 들고 다녀야 한다.
// PBR로 가는 것은 사다리 7번에서 한꺼번에 한다.

//----------------------------------------------------------------------
// 상수 버퍼 — 갱신 빈도로 나눈다
//----------------------------------------------------------------------
cbuffer cbPerFrame : register(b0)
{
	matrix g_View;
	matrix g_Proj;
	matrix g_ViewProj;
	float3 g_EyePos;
	float  _pad0;
};

cbuffer cbPerObject : register(b1)
{
	matrix g_World;
	matrix g_WorldViewProj;
	matrix g_WorldInvTrans;
};

#define LIGHT_DIRECTIONAL 0
#define LIGHT_POINT       1

struct LIGHT
{
	float4 Direction;      // 월드 공간
	float4 Position;       // 월드 공간
	float4 Diffuse;
	float4 Ambient;
	float4 Specular;

	float  Range;
	float  Attenuation0;
	float  Attenuation1;
	float  Attenuation2;

	uint   Type;
	uint   DiffuseOn;
	uint   SpecularOn;
	uint   _pad;
};

cbuffer cbLights : register(b2)
{
	LIGHT  g_Lit[2];
	float4 g_GlobalAmbient;
};

#define g_DirLit   g_Lit[0]
#define g_PointLit g_Lit[1]

cbuffer cbPerMaterial : register(b3)
{
	float4 g_MtrlDiffuse;
	float4 g_MtrlAmbient;
	float4 g_MtrlSpecular;
	float4 g_MtrlEmissive;

	float  g_MtrlAlpha;
	float  g_MtrlPower;
	uint   g_HasTexture;
	uint   g_HasNormalMap;

	uint   g_HasSpecularMap;
	float  g_DepthBias;        // 그림자 바이어스. 머티리얼마다 다르다 (E4)
	float2 _pad1;
};

cbuffer cbShadow : register(b4)
{
	matrix g_LightViewProjTex;  // 월드 → 그림자 UV + 비교 깊이
	float2 g_ShadowTexSize;
	uint   g_PcfMode;           // 0 = 수동 비교, 1 = 하드웨어 PCF (E2)
	uint   g_ShadowOn;
};

// Triworld Common.h 의 슬롯 순서에 맞춘다 — TEX0_ / BUMP_ / SPEC_.
Texture2D        g_DiffuseTex  : register(t0);
Texture2D        g_NormalTex   : register(t1);
Texture2D        g_SpecularTex : register(t2);
Texture2D<float> g_ShadowMap   : register(t3);

SamplerState           g_Sampler       : register(s0);
SamplerState           g_ShadowPoint   : register(s1);   // 수동 비교용
SamplerComparisonState g_ShadowCompare : register(s2);   // 하드웨어 PCF용

//----------------------------------------------------------------------
struct VSIn
{
	float3 pos : POSITION;
	float3 nrm : NORMAL;
	float2 uv  : TEXCOORD0;
	float4 tan : TANGENT;    // w = handedness (+1 / -1)
};

struct VSOut
{
	float4 pos      : SV_POSITION;
	float3 worldPos : TEXCOORD0;   // 월드 공간 위치
	float3 worldNrm : TEXCOORD1;   // 월드 공간 노말
	float2 uv       : TEXCOORD2;
	float3 worldTan : TEXCOORD3;   // 월드 공간 탄젠트
	float3 worldBin : TEXCOORD4;   // 월드 공간 바이노말
};

VSOut VSMain(VSIn i)
{
	VSOut o;

	o.pos = mul(float4(i.pos, 1.0f), g_WorldViewProj);
	o.worldPos = mul(float4(i.pos, 1.0f), g_World).xyz;

	// 노말은 역전치로 변환한다. 비균등 스케일에서 틀어지지 않게.
	o.worldNrm = mul(float4(i.nrm, 0.0f), g_WorldInvTrans).xyz;

	// 탄젠트는 표면에 붙어 있는 방향 벡터라 노말과 달리 역전치가 아니라
	// 그냥 World 로 변환한다. (노말만 역전치가 필요한 이유는
	// "표면에 수직"이라는 성질을 유지해야 하기 때문이다)
	o.worldTan = mul(float4(i.tan.xyz, 0.0f), g_World).xyz;

	// 바이노말은 외적으로 만든다. 정점당 저장하지 않으면 대역폭이 줄고,
	// handedness(w) 하나만 있으면 방향을 복원할 수 있다.
	o.worldBin = cross(o.worldNrm, o.worldTan) * i.tan.w;

	o.uv = i.uv;
	return o;
}

//----------------------------------------------------------------------
// 조명 : Triworld Light.hlsl 의 DiffLight / SpecLight 와 같은 식
//----------------------------------------------------------------------
float3 DirectionalDiffuse(float3 N)
{
	if (!g_DirLit.DiffuseOn) return 0;

	// 빛이 나아가는 방향이 Direction 이므로 표면 -> 광원은 그 반대다.
	float3 L = normalize(-g_DirLit.Direction.xyz);
	float  intensity = max(dot(N, L), 0.0f);

	return intensity * g_DirLit.Diffuse.rgb * g_MtrlDiffuse.rgb;
}

float3 DirectionalSpecular(float3 N, float3 worldPos)
{
	if (!g_DirLit.SpecularOn) return 0;

	float3 L = normalize(-g_DirLit.Direction.xyz);
	if (dot(N, L) <= 0.0f) return 0;

	// 월드 공간이므로 카메라 위치를 명시적으로 받아 눈 방향을 만든다.
	// (뷰 공간이면 카메라가 원점이라 -viewPos 하나로 끝났다. 대가는
	//  상수 하나 더 읽는 것뿐이고, 그림자·IBL이 월드를 요구한다)
	float3 V = normalize(g_EyePos - worldPos);
	float3 H = normalize(L + V);

	float spec = pow(max(dot(N, H), 0.0f), max(g_MtrlPower, 1.0f));

	return spec * g_DirLit.Specular.rgb * g_MtrlSpecular.rgb;
}

float3 PointDiffuse(float3 N, float3 worldPos)
{
	if (!g_PointLit.DiffuseOn) return 0;

	// 거리는 회전·이동만 하는 변환에서 보존되므로 뷰 공간이든 월드 공간이든
	// 같은 값이 나온다. 감쇠식과 Range 판정은 그대로 유효하다.
	float3 toLight = g_PointLit.Position.xyz - worldPos;
	float  dist = length(toLight);

	if (dist > g_PointLit.Range) return 0;

	float3 L = toLight / max(dist, 1e-5f);
	float  intensity = max(dot(N, L), 0.0f);

	// 원본과 같은 2차 감쇠식
	float atten = g_PointLit.Attenuation0
	            + g_PointLit.Attenuation1 * dist
	            + g_PointLit.Attenuation2 * dist * dist;

	return intensity * g_PointLit.Diffuse.rgb * g_MtrlDiffuse.rgb / max(atten, 1e-5f);
}

//----------------------------------------------------------------------
// 노말맵 적용
//
// 노말맵은 접선 공간(tangent space)에 저장돼 있다. 그걸 월드 공간으로
// 옮겨야 조명 계산과 같은 공간이 된다. 그 변환 행렬이 TBN 이다.
//
// 텍스처는 비sRGB로 읽는다 (AssetLoader 에서 srgb=false). 노말맵은 색이
// 아니라 방향 데이터라, sRGB로 디코드하면 값이 왜곡돼 노말이 틀어진다.
// 원본도 그래서 함수 이름이 TextureLoad_with_out_sRGB 였다.
//----------------------------------------------------------------------
float3 ApplyNormalMap(float2 uv, float3 N, float3 T, float3 B)
{
	// [0,1] 저장값을 [-1,1] 방향으로 되돌린다.
	float3 tangentNormal = g_NormalTex.Sample(g_Sampler, uv).xyz * 2.0f - 1.0f;

	// 보간 후에는 직교성이 깨져 있다. 그람-슈미트로 T를 N에 대해 정규화한다.
	T = normalize(T - N * dot(N, T));
	B = normalize(B);

	const float3x3 TBN = float3x3(T, B, N);

	return normalize(mul(tangentNormal, TBN));
}

//----------------------------------------------------------------------
// 그림자 — PCF (Percentage Closer Filtering)
//
// 그림자 맵은 "라이트에서 본 가장 가까운 표면의 깊이"다. 어떤 픽셀이
// 그림자인지 판정하려면 그 픽셀의 라이트 기준 깊이를 맵의 값과 비교한다.
//
// 한 텍셀만 비교하면 경계가 그림자 맵의 해상도 그대로 계단이 된다.
// 주변 여러 텍셀을 비교해 **비율**을 내면 경계가 부드러워진다. 그게 PCF다.
//
// 두 방식을 다 둔다 (E2). Triworld에 둘 다 있었다 —
//   ProjTex.hlsl SampleShadowProjTex           (수동 비교)
//   ProjTex.hlsl SampleShadowProjTex_HW_PCF_4x4 (하드웨어)
// 탭 범위도 원본과 같게 -2..+1 (4x4 = 16탭) 로 맞춘다.
//----------------------------------------------------------------------

// 수동 비교 : 깊이를 읽어 와서 셰이더가 직접 비교한다.
//
// 샘플러는 **포인트**여야 한다. 선형 보간을 걸면 두 깊이의 평균이 나오고,
// 그건 어느 표면의 깊이도 아니다. 그래서 g_ShadowPoint 를 쓴다.
float ShadowManual(float2 uv, float cur, float bias)
{
	const float2 texel = rcp(g_ShadowTexSize);

	float sum = 0.0f;

	[unroll]
	for (int y = -2; y <= 1; ++y)
	{
		[unroll]
		for (int x = -2; x <= 1; ++x)
		{
			const float2 uvo = uv + float2(x, y) * texel;

			// 맵 밖은 그림자 없음으로 본다. 클램프에 맡기면 가장자리
			// 깊이가 밖으로 늘어나 지평선까지 그림자가 끌린다.
			if (uvo.x < 0.0f || uvo.x > 1.0f || uvo.y < 0.0f || uvo.y > 1.0f)
			{
				sum += 1.0f;
				continue;
			}

			const float depthSM = g_ShadowMap.Sample(g_ShadowPoint, uvo).r;
			sum += (cur > depthSM + bias) ? 0.0f : 1.0f;
		}
	}

	return sum * (1.0f / 16.0f);
}

// 하드웨어 PCF : SampleCmpLevelZero 가 비교와 보간을 같이 한다.
//
// 순서가 뒤집힌 것이 요점이다 — 수동은 "샘플 → 비교"라 보간을 걸 수 없지만
// 이쪽은 "비교 → 보간"이라 한 번 호출로 2x2 비교 결과의 이중선형 평균이
// 나온다. 그래서 같은 16탭이어도 경계가 더 매끄럽고, 텍스처 유닛이 비교를
// 처리하므로 보통 더 싸다.
float ShadowHardware(float2 uv, float cur, float bias)
{
	const float2 texel = rcp(g_ShadowTexSize);

	float sum = 0.0f;

	[unroll]
	for (int y = -2; y <= 1; ++y)
	{
		[unroll]
		for (int x = -2; x <= 1; ++x)
		{
			// 경계 밖은 샘플러의 BORDER(흰색=1) 가 처리한다. 수동 경로처럼
			// 분기를 쓰지 않아도 된다.
			sum += g_ShadowMap.SampleCmpLevelZero(
			           g_ShadowCompare, uv + float2(x, y) * texel, cur - bias);
		}
	}

	return sum * (1.0f / 16.0f);
}

// 1.0 = 빛을 받는다, 0.0 = 완전히 그림자
float ShadowFactor(float3 worldPos)
{
	if (!g_ShadowOn) return 1.0f;

	const float4 lightClip = mul(float4(worldPos, 1.0f), g_LightViewProjTex);

	// 직교 투영이라 w는 1이지만, 투시 그림자(스포트라이트)로 확장할 때를
	// 위해 나눗셈을 남긴다. 원본도 그렇게 두고 있었다.
	const float2 uv = lightClip.xy / lightClip.w;
	const float  cur = lightClip.z / lightClip.w;

	// 그림자 맵 범위 밖 = 그림자 정보가 없음. 어둡게 하지 않는다.
	if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f) return 1.0f;

	// 라이트보다 뒤(near 앞)면 판정 대상이 아니다.
	if (cur < 0.0f || cur > 1.0f) return 1.0f;

	return (g_PcfMode == 1) ? ShadowHardware(uv, cur, g_DepthBias)
	                        : ShadowManual(uv, cur, g_DepthBias);
}

float4 PSMain(VSOut i) : SV_TARGET
{
	float3 N = normalize(i.worldNrm);

	if (g_HasNormalMap)
	{
		N = ApplyNormalMap(i.uv, N, i.worldTan, i.worldBin);
	}

	// 확산광 + 앰비언트를 머티리얼 파라미터까지 포함해 먼저 구하고,
	// 거기에 텍스처를 곱한다. Triworld의 합성 순서와 같다.
	// 정반사는 표면색과 무관하므로 곱하지 않고 더한다.
	float3 ambient = (g_DirLit.Ambient.rgb + g_GlobalAmbient.rgb) * g_MtrlAmbient.rgb;
	float3 diffuse = DirectionalDiffuse(N) + PointDiffuse(N, i.worldPos);

	float3 albedo = 1.0f;
	if (g_HasTexture)
	{
		// sRGB 포맷이라 샘플 결과는 이미 선형이다.
		albedo = g_DiffuseTex.Sample(g_Sampler, i.uv).rgb;
	}

	float3 specular = DirectionalSpecular(N, i.worldPos);

	if (g_HasSpecularMap)
	{
		// 스페큘러맵은 반사 강도를 조절한다. 원본도 SPEC_ 슬롯을 같은 용도로 썼다.
		specular *= g_SpecularTex.Sample(g_Sampler, i.uv).rgb;
	}

	//------------------------------------------------------------------
	// 그림자 합성 — Triworld XDemo.fx 와 같은 식
	//
	//   col = ambient + lerp(0.05, 1.0, shadowFactor) * (직접광)
	//
	// 앰비언트는 그림자를 받지 않는다. 앰비언트는 간접광의 대역이라
	// 직사광이 막혀도 남아 있어야 한다 — 곱하면 그림자가 완전한 검정이 되고
	// 그림자 안의 형태가 전부 사라진다.
	//
	// 0.05 하한도 원본과 같다. 물리적으로는 근거가 없지만, 그림자 안이
	// 순수 앰비언트만 남으면 너무 평평해 보인다. MRenderer도 같은
	// lerp(0.05, 1.0, ...) 를 쓰고 있었다(주석 처리된 상태로).
	//
	// **알려진 부정확** : 그림자 맵은 방향광 하나에서 만든 것인데 이 식은
	// 점광원의 기여까지 같이 어둡게 한다. 원본이 그랬고, 조명식을 바꾸면
	// 결과물 A의 "의도된 차이 목록"이 늘어나므로 그대로 뒀다.
	// 바르게 하려면 라이트별로 그림자 항을 따로 곱해야 한다.
	//------------------------------------------------------------------
	const float shadow = lerp(0.05f, 1.0f, ShadowFactor(i.worldPos));

	float3 lit = ambient * albedo + shadow * (diffuse * albedo + specular);

	// 톤매핑이 CompositePass 에서 하이라이트를 눕히므로 여기서 자르지 않는다.
	// saturate 를 하면 1을 넘는 값이 잘려서 톤매핑이 할 일이 없어진다.
	return float4(max(lit + g_MtrlEmissive.rgb, 0.0f), g_MtrlAlpha);
}
