// 불투명 지오메트리 셰이더.
//
// 조명은 Triworld와 같은 방식으로 계산한다 —
//   뷰 공간 램버트(Lambert) 확산광 + 앰비언트, 블린-퐁 정반사.
// 조명식을 바꾸지 않아야 결과물 A의 "의도된 차이 목록"이 짧아진다.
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
	matrix g_WorldView;
	matrix g_WorldViewProj;
	matrix g_WorldViewInvTrans;
};

#define LIGHT_DIRECTIONAL 0
#define LIGHT_POINT       1

struct LIGHT
{
	float4 Direction;      // 뷰 공간
	float4 Position;       // 뷰 공간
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
	float3 _pad1;
};

// Triworld Common.h 의 슬롯 순서에 맞춘다 — TEX0_ / BUMP_ / SPEC_.
Texture2D    g_DiffuseTex  : register(t0);
Texture2D    g_NormalTex   : register(t1);
Texture2D    g_SpecularTex : register(t2);
SamplerState g_Sampler     : register(s0);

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
	float4 pos     : SV_POSITION;
	float3 viewPos : TEXCOORD0;   // 뷰 공간 위치
	float3 viewNrm : TEXCOORD1;   // 뷰 공간 노말
	float2 uv      : TEXCOORD2;
	float3 viewTan : TEXCOORD3;   // 뷰 공간 탄젠트
	float3 viewBin : TEXCOORD4;   // 뷰 공간 바이노말
};

VSOut VSMain(VSIn i)
{
	VSOut o;

	o.pos = mul(float4(i.pos, 1.0f), g_WorldViewProj);
	o.viewPos = mul(float4(i.pos, 1.0f), g_WorldView).xyz;

	// 노말은 역전치로 변환한다. 비균등 스케일에서 틀어지지 않게.
	o.viewNrm = mul(float4(i.nrm, 0.0f), g_WorldViewInvTrans).xyz;

	// 탄젠트는 표면에 붙어 있는 방향 벡터라 노말과 달리 역전치가 아니라
	// 그냥 WorldView 로 변환한다. (노말만 역전치가 필요한 이유는
	// "표면에 수직"이라는 성질을 유지해야 하기 때문이다)
	o.viewTan = mul(float4(i.tan.xyz, 0.0f), g_WorldView).xyz;

	// 바이노말은 외적으로 만든다. 정점당 저장하지 않으면 대역폭이 줄고,
	// handedness(w) 하나만 있으면 방향을 복원할 수 있다.
	o.viewBin = cross(o.viewNrm, o.viewTan) * i.tan.w;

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

float3 DirectionalSpecular(float3 N, float3 viewPos)
{
	if (!g_DirLit.SpecularOn) return 0;

	float3 L = normalize(-g_DirLit.Direction.xyz);
	if (dot(N, L) <= 0.0f) return 0;

	// 뷰 공간이라 카메라는 원점. 표면 -> 눈 방향은 -viewPos.
	float3 V = normalize(-viewPos);
	float3 H = normalize(L + V);

	float spec = pow(max(dot(N, H), 0.0f), max(g_MtrlPower, 1.0f));

	return spec * g_DirLit.Specular.rgb * g_MtrlSpecular.rgb;
}

float3 PointDiffuse(float3 N, float3 viewPos)
{
	if (!g_PointLit.DiffuseOn) return 0;

	float3 toLight = g_PointLit.Position.xyz - viewPos;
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
// 노말맵은 접선 공간(tangent space)에 저장돼 있다. 그걸 뷰 공간으로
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

float4 PSMain(VSOut i) : SV_TARGET
{
	float3 N = normalize(i.viewNrm);

	if (g_HasNormalMap)
	{
		N = ApplyNormalMap(i.uv, N, i.viewTan, i.viewBin);
	}

	// 확산광 + 앰비언트를 머티리얼 파라미터까지 포함해 먼저 구하고,
	// 거기에 텍스처를 곱한다. Triworld의 합성 순서와 같다.
	// 정반사는 표면색과 무관하므로 곱하지 않고 더한다.
	float3 ambient = (g_DirLit.Ambient.rgb + g_GlobalAmbient.rgb) * g_MtrlAmbient.rgb;
	float3 diffuse = DirectionalDiffuse(N) + PointDiffuse(N, i.viewPos);

	float3 lit = ambient + diffuse;

	if (g_HasTexture)
	{
		// sRGB 포맷이라 샘플 결과는 이미 선형이다.
		lit *= g_DiffuseTex.Sample(g_Sampler, i.uv).rgb;
	}

	float3 specular = DirectionalSpecular(N, i.viewPos);

	if (g_HasSpecularMap)
	{
		// 스페큘러맵은 반사 강도를 조절한다. 원본도 SPEC_ 슬롯을 같은 용도로 썼다.
		specular *= g_SpecularTex.Sample(g_Sampler, i.uv).rgb;
	}

	// 톤매핑이 CompositePass 에서 하이라이트를 눕히므로 여기서 자르지 않는다.
	// saturate 를 하면 1을 넘는 값이 잘려서 톤매핑이 할 일이 없어진다.
	return float4(max(lit + specular + g_MtrlEmissive.rgb, 0.0f), g_MtrlAlpha);
}
