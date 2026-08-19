// PBR 불투명 셰이더 (사다리 7번).
//
// BRDF는 원본 둘에 있는 UE 근사식을 그대로 옮긴다 (F1).
//   Triworld  fx/Light.hlsl  UE_D_GGX / UE_G_Smith / UE_Fresnel_Schlick / ComputeF0
//   MRenderer fx/Lights.hlsl 같은 이름, 같은 식
// 두 원본의 코드가 사실상 동일해서 "어느 쪽을 따를까"가 아예 문제가 안 됐다.
//
// 계획서 4장 표에는 7번을 "Cook-Torrance"라고 적었는데, 실제 원본은 UE
// 근사식이다. 계획서 쪽이 부정확했고 F1에서 원본을 따르기로 정했다.
// (GGX/Smith/Schlick 조합 자체가 Cook-Torrance 미세면 모델의 한 구현이라
//  완전히 틀린 표현은 아니지만, k=(r+1)²/8 같은 상수는 UE 고유의 근사다)
//
// 원본과 다른 점 세 가지 — 전부 의도된 차이다.
//
//   1) 계산 공간이 **월드**다. 원본은 뷰 공간(nV, viewPos)이었다.
//      E1-c에서 조명을 월드로 옮겼고 그림자도 거기에 맞춰져 있다.
//      내적과 거리만 쓰므로 결과는 같아야 한다 (설계 노트 10.1).
//
//   2) 마지막 saturate 를 **제거**했다 (F4). 원본 UE_DirectionalLighting 은
//      saturate(color) 로 1을 넘는 값을 잘랐다. 그러면 톤매핑이 할 일이
//      없어지고 금속 하이라이트가 뭉개진다. 우리는 HDR로 넘긴다.
//
//   3) 앰비언트를 **한 번만** 더한다. 원본은 UE_DirectionalLighting 안에서
//      더하고 PS_Main 에서 또 더했다 (이중 가산). 버그로 판단해 고쳤다.
//
// 환경 반사는 큐브맵 없이 **상수 환경광**이다 (F3). MRenderer 가
// env = 0.3f * F * specOcc * envStrength 로 하던 형태다.

//----------------------------------------------------------------------
// 상수 버퍼 — Opaque.hlsl 과 같은 레이아웃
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
	float  Strength;       // 라디언스 배율 (F6). 원본 g_DirLit.Strength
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
	float4 g_MtrlDiffuse;      // PBR 에서는 baseColor 틴트
	float4 g_MtrlAmbient;
	float4 g_MtrlSpecular;
	float4 g_MtrlEmissive;

	float  g_MtrlAlpha;
	float  g_MtrlPower;
	uint   g_HasTexture;
	uint   g_HasNormalMap;

	uint   g_HasSpecularMap;
	float  g_DepthBias;

	float  g_Metallic;
	float  g_Roughness;

	float  g_SpecularParam;
	uint   g_HasMetallicMap;
	uint   g_HasRoughnessMap;
	uint   g_HasAOMap;
};

cbuffer cbShadow : register(b4)
{
	matrix g_LightViewProjTex;
	float2 g_ShadowTexSize;
	uint   g_PcfMode;
	uint   g_ShadowOn;
};

Texture2D        g_AlbedoTex    : register(t0);
Texture2D        g_NormalTex    : register(t1);
Texture2D        g_SpecularTex  : register(t2);
Texture2D<float> g_ShadowMap    : register(t3);
Texture2D        g_MetallicTex  : register(t4);
Texture2D        g_RoughnessTex : register(t5);
Texture2D        g_AOTex        : register(t6);

SamplerState           g_Sampler       : register(s0);
SamplerState           g_ShadowPoint   : register(s1);
SamplerComparisonState g_ShadowCompare : register(s2);

static const float PI = 3.14159265358979323846f;

// 상수 환경광의 세기 (F3). MRenderer 가 쓴 값 그대로다
// (fx/Demo_PBR_PS.hlsl : env = 0.3f * F * specOcc * envStrength).
//
// 머티리얼이 아니라 셰이더 상수인 이유 : 이건 "이 씬의 주변 밝기"라
// 원래는 씬이 정할 값이다. 다만 큐브맵으로 갈 때 통째로 대체될 임시
// 대용품이라, 지금 FrameData 에 필드를 만들어 두면 나중에 버려야 한다.
static const float kEnvIntensity = 0.3f;

//----------------------------------------------------------------------
struct VSIn
{
	float3 pos : POSITION;
	float3 nrm : NORMAL;
	float2 uv  : TEXCOORD0;
	float4 tan : TANGENT;
};

struct VSOut
{
	float4 pos      : SV_POSITION;
	float3 worldPos : TEXCOORD0;
	float3 worldNrm : TEXCOORD1;
	float2 uv       : TEXCOORD2;
	float3 worldTan : TEXCOORD3;
	float3 worldBin : TEXCOORD4;
};

VSOut VSMain(VSIn i)
{
	VSOut o;

	o.pos = mul(float4(i.pos, 1.0f), g_WorldViewProj);
	o.worldPos = mul(float4(i.pos, 1.0f), g_World).xyz;

	o.worldNrm = mul(float4(i.nrm, 0.0f), g_WorldInvTrans).xyz;
	o.worldTan = mul(float4(i.tan.xyz, 0.0f), g_World).xyz;
	o.worldBin = cross(o.worldNrm, o.worldTan) * i.tan.w;

	o.uv = i.uv;
	return o;
}

//----------------------------------------------------------------------
// 노말맵 — Opaque.hlsl 과 같은 TBN
//----------------------------------------------------------------------
float3 ApplyNormalMap(float2 uv, float3 N, float3 T, float3 B)
{
	float3 tangentNormal = g_NormalTex.Sample(g_Sampler, uv).xyz * 2.0f - 1.0f;

	T = normalize(T - N * dot(N, T));
	B = normalize(B);

	const float3x3 TBN = float3x3(T, B, N);
	return normalize(mul(tangentNormal, TBN));
}

//----------------------------------------------------------------------
// 그림자 — Opaque.hlsl 과 같은 두 경로 (E2)
//----------------------------------------------------------------------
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
			sum += g_ShadowMap.SampleCmpLevelZero(
			           g_ShadowCompare, uv + float2(x, y) * texel, cur - bias);
		}
	}
	return sum * (1.0f / 16.0f);
}

float ShadowFactor(float3 worldPos)
{
	if (!g_ShadowOn) return 1.0f;

	const float4 lightClip = mul(float4(worldPos, 1.0f), g_LightViewProjTex);

	const float2 uv = lightClip.xy / lightClip.w;
	const float  cur = lightClip.z / lightClip.w;

	if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f) return 1.0f;
	if (cur < 0.0f || cur > 1.0f) return 1.0f;

	return (g_PcfMode == 1) ? ShadowHardware(uv, cur, g_DepthBias)
	                        : ShadowManual(uv, cur, g_DepthBias);
}

//----------------------------------------------------------------------
// UE 근사 BRDF — 원본 Light.hlsl / Lights.hlsl 과 같은 식
//----------------------------------------------------------------------
float Pow5(float x)
{
	const float x2 = x * x;
	return x2 * x2 * x;
}

// Schlick 근사. 정면에서는 F0, 스치는 각도에서는 1로 간다.
float3 Fresnel_Schlick(float3 F0, float vdoth)
{
	return F0 + (1.0f - F0) * Pow5(1.0f - vdoth);
}

// GGX / Trowbridge-Reitz 법선 분포. 미세면 중 H 방향을 향한 비율이다.
float D_GGX(float ndoth, float roughness)
{
	const float a = roughness * roughness;   // alpha
	const float a2 = a * a;
	const float d = (ndoth * ndoth) * (a2 - 1.0f) + 1.0f;
	return a2 / max(PI * d * d, 1e-7f);
}

float G_SchlickGGX(float ndotx, float k)
{
	return ndotx / (ndotx * (1.0f - k) + k);
}

// Smith 기하 감쇠. 미세면끼리 서로 가리는 정도다.
// k = (r+1)²/8 은 UE 고유의 직접광용 근사다 (IBL 쪽은 r²/2를 쓴다).
float G_Smith(float ndotv, float ndotl, float roughness)
{
	const float r = roughness + 1.0f;
	const float k = (r * r) * 0.125f;
	return G_SchlickGGX(ndotv, k) * G_SchlickGGX(ndotl, k);
}

// metallic 워크플로의 F0.
//   비금속은 반사율이 거의 일정(~0.04)하고 색은 확산광이 낸다.
//   금속은 확산광이 없고 baseColor 가 곧 반사색이다.
// UE 의 Specular 입력은 0~1이고 유전체 F0를 0.08 근처로 스케일한다.
float3 ComputeF0(float3 baseColor, float metallic, float specularParam)
{
	const float3 dielectricF0 = 0.08f * specularParam;
	return lerp(dielectricF0, baseColor, metallic);
}

struct BRDFResult
{
	float3 diffuse;
	float3 specular;
};

BRDFResult BRDF_Direct(float3 N, float3 V, float3 L,
                       float3 baseColor, float metallic, float roughness, float ao,
                       float specularParam)
{
	BRDFResult o;
	o.diffuse = 0.0f;
	o.specular = 0.0f;

	const float3 H = normalize(V + L);

	float ndotl = saturate(dot(N, L));
	float ndotv = saturate(dot(N, V));
	const float ndoth = saturate(dot(N, H));
	const float vdoth = saturate(dot(V, H));

	// 0으로 나누는 것을 막는다. 원본과 같은 처리다.
	ndotl = max(ndotl, 1e-4f);
	ndotv = max(ndotv, 1e-4f);

	const float3 F0 = ComputeF0(baseColor, metallic, specularParam);

	const float  D = D_GGX(ndoth, roughness);
	const float  G = G_Smith(ndotv, ndotl, roughness);
	const float3 F = Fresnel_Schlick(F0, vdoth);

	o.specular = (D * G) * F / (4.0f * ndotv * ndotl);

	// 에너지 보존 — 반사된 몫(F)은 확산으로 갈 수 없고,
	// 금속은 확산광이 아예 없다.
	const float3 kd = (1.0f - F) * (1.0f - metallic);
	o.diffuse = kd * baseColor / PI;

	// AO를 직접광 확산에도 곱한다. 원본이 그렇게 해놨고 주석에
	// "UE는 보통 indirect에만 곱한다"고 스스로 적어 뒀다.
	// 조명식을 유지하려고 원본을 따른다.
	o.diffuse *= ao;

	return o;
}

//----------------------------------------------------------------------
float4 PSMain(VSOut i) : SV_TARGET
{
	//------------------------------------------------------------------
	// 머티리얼 입력
	//
	// 텍스처가 없으면 상수를 쓴다. 절차적 케이스(텍스처 없음)와 에셋
	// 케이스(텍스처 있음)를 같은 셰이더로 돌리기 위한 것이다.
	//------------------------------------------------------------------
	float3 baseColor = g_MtrlDiffuse.rgb;
	if (g_HasTexture)
	{
		// sRGB 포맷이라 샘플 결과는 이미 선형이다.
		baseColor *= g_AlbedoTex.Sample(g_Sampler, i.uv).rgb;
	}

	// metallic / roughness / AO 는 색이 아니라 데이터다. 비sRGB로 읽는다.
	// 분리된 3장으로 받는다 (F5 — 원본 방식). r 채널만 쓴다.
	float metallic = g_Metallic;
	if (g_HasMetallicMap) metallic *= g_MetallicTex.Sample(g_Sampler, i.uv).r;

	float roughness = g_Roughness;
	if (g_HasRoughnessMap) roughness *= g_RoughnessTex.Sample(g_Sampler, i.uv).r;

	// roughness 0은 D_GGX 가 델타 함수가 되어 하이라이트가 사라진다.
	// 원본에는 이 하한이 없어서 완전 매끈한 표면이 검게 나올 수 있었다.
	roughness = clamp(roughness, 0.04f, 1.0f);

	float ao = 1.0f;
	if (g_HasAOMap) ao = g_AOTex.Sample(g_Sampler, i.uv).r;

	float3 N = normalize(i.worldNrm);
	if (g_HasNormalMap)
	{
		N = ApplyNormalMap(i.uv, N, i.worldTan, i.worldBin);
	}

	const float3 V = normalize(g_EyePos - i.worldPos);

	//------------------------------------------------------------------
	// 방향광
	//------------------------------------------------------------------
	float3 lit = 0.0f;

	if (g_DirLit.DiffuseOn)
	{
		const float3 L = normalize(-g_DirLit.Direction.xyz);

		const BRDFResult brdf = BRDF_Direct(N, V, L, baseColor, metallic,
		                                    roughness, ao, g_SpecularParam);

		const float3 radiance = g_DirLit.Diffuse.rgb * g_DirLit.Strength;
		const float  ndotl = saturate(dot(N, L));

		// 그림자는 방향광에만 곱한다. 그림자 맵이 그 라이트에서 나왔으므로
		// 이게 맞다. (Blinn-Phong 쪽은 원본을 따라 점광까지 같이 어둡게
		//  하지만, PBR 쪽 원본은 dirLit 에만 곱했다 — PBRSphere.fx 참고)
		const float shadow = lerp(0.05f, 1.0f, ShadowFactor(i.worldPos));

		lit += shadow * (brdf.diffuse + brdf.specular) * radiance * ndotl;
	}

	//------------------------------------------------------------------
	// 점광 — 같은 BRDF에 거리 감쇠만 더한다
	//------------------------------------------------------------------
	if (g_PointLit.DiffuseOn)
	{
		const float3 toLight = g_PointLit.Position.xyz - i.worldPos;
		const float  dist = length(toLight);

		if (dist <= g_PointLit.Range)
		{
			const float3 L = toLight / max(dist, 1e-5f);

			const BRDFResult brdf = BRDF_Direct(N, V, L, baseColor, metallic,
			                                    roughness, ao, g_SpecularParam);

			// 원본과 같은 2차 감쇠식
			const float atten = g_PointLit.Attenuation0
			                  + g_PointLit.Attenuation1 * dist
			                  + g_PointLit.Attenuation2 * dist * dist;

			const float3 radiance =
				g_PointLit.Diffuse.rgb * g_PointLit.Strength / max(atten, 1e-5f);

			const float ndotl = saturate(dot(N, L));

			lit += (brdf.diffuse + brdf.specular) * radiance * ndotl;
		}
	}

	//------------------------------------------------------------------
	// 앰비언트 — **한 번만** 더한다
	//
	// 원본은 UE_DirectionalLighting 안에서 g_DirLit.Ambient 를 더하고
	// PS_Main 에서 g_GlobalAmbient 를 또 더했다. 이중 가산이고 버그로 봤다.
	//
	// (1 - metallic) 이 붙는 이유 : 금속은 확산 반사가 없어서 확산 성격의
	// 앰비언트를 받지 않는다. 그래서 환경 반사가 없으면 금속이 검게 된다 —
	// 아래 상수 환경광이 그 자리를 메운다.
	//------------------------------------------------------------------
	const float3 ambientLight = g_DirLit.Ambient.rgb * g_DirLit.Strength
	                          + g_GlobalAmbient.rgb;

	const float3 ambient = ambientLight * baseColor * (1.0f - metallic) * ao;

	//------------------------------------------------------------------
	// 환경 반사 — 큐브맵 없이 상수 (F3)
	//
	// MRenderer 가 env = 0.3f * F * specOcc * envStrength 로 하던 형태다
	// (그쪽은 계산만 하고 합성에서 빼놨다).
	//
	// 방향성이 없으므로 반사에 주변 풍경이 비치지는 않는다. **금속이
	// 형태를 가질 정도로만 밝혀 주는 대용품이다.** 제대로 하려면
	// 큐브맵 + 거칠기별 밉 + BRDF LUT(split-sum)이 필요하고,
	// 그건 원본 둘에도 없다 (설계 노트 11.4).
	//
	// 정면(ndotv)으로 Fresnel 을 계산하는 것도 원본과 같다. 엄밀히는
	// 반사벡터 기준이어야 하지만 큐브맵이 없으니 방향이 무의미하다.
	//------------------------------------------------------------------
	const float3 F0 = ComputeF0(baseColor, metallic, g_SpecularParam);
	const float  ndotv = saturate(dot(N, V));
	const float3 F = Fresnel_Schlick(F0, ndotv);

	// 거친 표면은 환경 반사가 약해진다. 원본과 같은 근사다.
	const float  envStrength = pow(saturate(1.0f - roughness), 2.0f);

	// AO를 거칠기로 보간해 스페큘러 차폐에 쓴다. 원본과 같다.
	const float  specOcc = lerp(1.0f, ao, roughness);

	const float3 env = kEnvIntensity * F * specOcc * envStrength;

	//------------------------------------------------------------------
	// 합성. saturate 하지 않는다 (F4) — 톤매핑이 하이라이트를 눕힌다.
	//------------------------------------------------------------------
	const float3 color = lit + ambient + env + g_MtrlEmissive.rgb;

	return float4(max(color, 0.0f), g_MtrlAlpha * g_MtrlDiffuse.a);
}
