// 풀스크린 블릿.
//
// 정점 버퍼 없이 SV_VertexID로 화면을 덮는 삼각형 하나를 만든다.
// 쿼드(삼각형 2개)보다 대각선 이음매가 없고 픽셀 중복 호출이 없다.

Texture2D    g_Source : register(t0);
SamplerState g_Sampler : register(s0);

struct VSOut
{
	float4 pos : SV_POSITION;
	float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint vid : SV_VertexID)
{
	VSOut o;

	// vid 0,1,2 -> (-1,-1), (-1,3), (3,-1) 의 큰 삼각형
	o.uv = float2((vid << 1) & 2, vid & 2);
	o.pos = float4(o.uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);

	return o;
}

float4 PSMain(VSOut i) : SV_TARGET
{
	return g_Source.Sample(g_Sampler, i.uv);
}
