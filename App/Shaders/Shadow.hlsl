// 그림자 맵 생성 — 라이트 시점 깊이만 쓴다.
//
// 픽셀 셰이더가 없다. 깊이는 래스터라이저가 SV_POSITION.z/w 로 자동으로
// 쓰므로 색을 계산할 필요가 없다. ShadowPass가 PSSetShader(nullptr) 를 한다.
//
// 입력이 POSITION 하나뿐인 것이 요점이다. 정점 스트림을 나눠 뒀기 때문에
// 노말·UV·탄젠트 버퍼는 바인딩조차 하지 않는다 — 정점당 48바이트 중
// 12바이트만 읽는다 (설계 노트 2.3).
//
// 상수 버퍼는 OpaquePass 와 같은 b1 레이아웃을 쓴다. 뎁스 온리라 world 와
// worldInvTrans 는 읽지 않지만, 레이아웃을 하나로 두면 슬롯 의미가
// 패스마다 갈리지 않는다.

cbuffer cbPerObject : register(b1)
{
	matrix g_World;
	matrix g_WorldViewProj;    // 여기서는 world * lightView * lightProj
	matrix g_WorldInvTrans;
};

float4 VSMain(float3 pos : POSITION) : SV_POSITION
{
	return mul(float4(pos, 1.0f), g_WorldViewProj);
}
