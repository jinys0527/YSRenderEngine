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
	float  _pad1;
};

Texture2D    g_DiffuseTex : register(t0);
SamplerState g_Sampler    : register(s0);

//----------------------------------------------------------------------
struct VSIn
{
	float3 pos : POSITION;
	float3 nrm : NORMAL;
	float2 uv  : TEXCOORD0;
};

struct VSOut
{
	float4 pos     : SV_POSITION;
	float3 viewPos : TEXCOORD0;   // 뷰 공간 위치
	float3 viewNrm : TEXCOORD1;   // 뷰 공간 노말
	float2 uv      : TEXCOORD2;
};

VSOut VSMain(VSIn i)
{
	VSOut o;

	o.pos = mul(float4(i.pos, 1.0f), g_WorldViewProj);
	o.viewPos = mul(float4(i.pos, 1.0f), g_WorldView).xyz;

	// 노말은 역전치로 변환한다. 비균등 스케일에서 틀어지지 않게.
	o.viewNrm = mul(float4(i.nrm, 0.0f), g_WorldViewInvTrans).xyz;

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

float4 PSMain(VSOut i) : SV_TARGET
{
	float3 N = normalize(i.viewNrm);

	float3 albedo = g_MtrlDiffuse.rgb;
	if (g_HasTexture)
	{
		albedo *= g_DiffuseTex.Sample(g_Sampler, i.uv).rgb;
	}

	float3 ambient = g_DirLit.Ambient.rgb * g_MtrlAmbient.rgb
	               + g_GlobalAmbient.rgb * g_MtrlAmbient.rgb;

	float3 diffuse = DirectionalDiffuse(N) + PointDiffuse(N, i.viewPos);
	float3 specular = DirectionalSpecular(N, i.viewPos);

	// 텍스처는 확산광 항에만 곱한다. 원본과 같다.
	float3 color = ambient * albedo
	             + diffuse * (g_HasTexture ? albedo / max(g_MtrlDiffuse.rgb, 1e-5f) : 1.0f)
	             + specular
	             + g_MtrlEmissive.rgb;

	return float4(saturate(color), g_MtrlAlpha);
}
