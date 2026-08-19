// 톤매핑 + 감마 인코딩. HDR SceneColor 를 LDR 백버퍼로 옮긴다.
//
// 계획서 3장 Must의 "톤매핑 (HDR -> LDR, ACES 정도면 충분)" 항목이다.
//
// 원본(Triworld)에는 톤매핑이 없다. 렌더 타겟이 LDR이라 애초에 필요가
// 없었다. 즉 이건 순수하게 추가되는 것이고, 결과물 A의
// "의도된 차이 목록" 첫 항목이 된다.
//
// 감마는 여기서 직접 인코딩한다. 원본은 백버퍼를 _SRGB 로 만들어
// 하드웨어에 맡겼는데, 톤매핑과 같은 자리에서 관리하는 쪽을 골랐다.

Texture2D    g_Source  : register(t0);
SamplerState g_Sampler : register(s0);

cbuffer cbTonemap : register(b0)
{
	float g_Exposure;      // 톤매핑 전에 곱한다. 씬이 정한다
	float _pad0;
	float _pad1;
	float _pad2;
};

struct VSOut
{
	float4 pos : SV_POSITION;
	float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint vid : SV_VertexID)
{
	VSOut o;

	// 정점 버퍼 없이 화면을 덮는 삼각형 하나.
	// 쿼드보다 대각선 이음매가 없고 픽셀 중복 호출이 없다.
	o.uv = float2((vid << 1) & 2, vid & 2);
	o.pos = float4(o.uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);

	return o;
}

//----------------------------------------------------------------------
// ACES 필믹 근사 (Krzysztof Narkowicz)
//
// 정식 ACES는 행렬 변환 + 스플라인이라 무겁다. 이 근사는 곱셈·나눗셈
// 몇 개로 하이라이트 롤오프의 성격을 잡는다. 계획서가 "ACES 정도면
// 충분"이라 한 수준에 맞는다.
//
// Reinhard(c/(1+c))를 안 쓴 이유 : 전체가 균일하게 흐려져서
// 중간톤 대비가 죽는다. 필믹 곡선은 어두운 쪽을 살리고 밝은 쪽만 누른다.
//----------------------------------------------------------------------
float3 TonemapACES(float3 x)
{
	const float a = 2.51f;
	const float b = 0.03f;
	const float c = 2.43f;
	const float d = 0.59f;
	const float e = 0.14f;

	return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

//----------------------------------------------------------------------
// 선형 -> sRGB 인코딩
//
// pow(x, 1/2.2) 근사가 아니라 정확한 sRGB 곡선을 쓴다.
// 어두운 쪽에 선형 구간이 있어서, 근사식과 0에 가까운 값에서 눈에 보일
// 만큼 차이가 난다. 하드웨어 _SRGB 가 하는 것과 같은 식이라
// 원본(백버퍼 _SRGB)과 비교할 때 이 항목이 차이 목록에서 빠진다.
//----------------------------------------------------------------------
float3 LinearToSRGB(float3 linearColor)
{
	const float3 lo = linearColor * 12.92f;
	const float3 hi = 1.055f * pow(abs(linearColor), 1.0f / 2.4f) - 0.055f;

	return (linearColor <= 0.0031308f) ? lo : hi;
}

float4 PSMain(VSOut i) : SV_TARGET
{
	float3 hdr = g_Source.Sample(g_Sampler, i.uv).rgb;

	hdr *= g_Exposure;

	const float3 mapped = TonemapACES(hdr);

	return float4(LinearToSRGB(mapped), 1.0f);
}
