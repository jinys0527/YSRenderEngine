#pragma once

// 상수 버퍼 레이아웃. HLSL 쪽 Common.hlsl 과 짝이다.
//
// Triworld는 월드 행렬까지 b0 한 덩어리에 넣어서, 오브젝트마다 뷰·투영까지
// 통째로 다시 올렸다. 여기서는 갱신 빈도로 나눈다.
//
//   b0 PerFrame    카메라. 프레임당 1회
//   b1 PerObject   월드 행렬. 드로우당 1회
//   b2 Lights      조명. 프레임당 1회
//   b3 PerMaterial 머티리얼. 머티리얼이 바뀔 때만
//
// 계획서 8장의 "상수 버퍼 업데이트 전략(per-frame/per-object/per-material
// 분리)" 항목을 처음부터 지키는 것이다. 0단계에서 MRenderer를 재보니
// 드로우콜당 CPU 9.6us 였고, 원인 후보 첫 번째가 드로우마다 상수 버퍼를
// 8개씩 재바인딩하는 것이었다.

#include <DirectXMath.h>

namespace ys
{
	// HLSL은 열 우선이 기본이므로 올릴 때 전치한다.
	struct cbPerFrame
	{
		DirectX::XMFLOAT4X4 view;
		DirectX::XMFLOAT4X4 proj;
		DirectX::XMFLOAT4X4 viewProj;

		DirectX::XMFLOAT3   eyePos;
		float               _pad0 = 0.0f;
	};

	struct cbPerObject
	{
		DirectX::XMFLOAT4X4 world;
		DirectX::XMFLOAT4X4 worldViewProj;

		// 비균등 스케일에서 노말을 올바르게 변환하려면 역전치가 필요하다.
		// 조명을 월드 공간에서 하므로 뷰가 아니라 월드 기준이다 (E1-c).
		DirectX::XMFLOAT4X4 worldInvTrans;
	};

	// Triworld LIGHT 구조와 같은 의미. 조명식을 유지하기 위해서다.
	struct cbLight
	{
		DirectX::XMFLOAT4 direction;    // 월드 공간 (E1-c). w는 사용 안 함
		DirectX::XMFLOAT4 position;     // 월드 공간 (E1-c)
		DirectX::XMFLOAT4 diffuse;
		DirectX::XMFLOAT4 ambient;
		DirectX::XMFLOAT4 specular;

		float range;
		float attenuation0;
		float attenuation1;
		float attenuation2;

		uint32_t type;
		uint32_t diffuseOn;
		uint32_t specularOn;
		uint32_t _pad0;
	};

	constexpr uint32_t kMaxLights = 2;   // Directional + Point. 원본과 동일

	struct cbLights
	{
		cbLight           lights[kMaxLights];
		DirectX::XMFLOAT4 globalAmbient;
	};

	struct cbPerMaterial
	{
		DirectX::XMFLOAT4 diffuse;
		DirectX::XMFLOAT4 ambient;
		DirectX::XMFLOAT4 specular;
		DirectX::XMFLOAT4 emissive;

		float    alpha;
		float    power;
		uint32_t hasTexture;
		uint32_t hasNormalMap;

		uint32_t hasSpecularMap;

		// 그림자 깊이 바이어스. 원본은 전역값 하나였다 (Triworld g_DepthBias).
		// 여기서는 머티리얼마다 따로 둔다 (E4) — 근거는 설계 노트 10.4.
		float    depthBias;

		float    _pad0[2];
	};

	// 그림자. 프레임당 1회. ShadowPass가 계산해서 채운다.
	struct cbShadow
	{
		// 월드 좌표 → 그림자 맵 UV + 비교용 깊이.
		// lightView * lightProj * (NDC→UV 보정) 을 CPU에서 미리 합쳐 올린다.
		DirectX::XMFLOAT4X4 lightViewProjTex;

		DirectX::XMFLOAT2   texSize;      // PCF 탭 간격 계산용
		uint32_t            pcfMode;      // 0 = 수동 비교, 1 = 하드웨어 PCF (E2)
		uint32_t            enabled;      // 0이면 셰이더가 그림자를 건너뛴다
	};

	enum ConstantSlot : uint32_t
	{
		CB_PerFrame = 0,
		CB_PerObject = 1,
		CB_Lights = 2,
		CB_PerMaterial = 3,
		CB_Shadow = 4,
	};

	// 픽셀 셰이더 텍스처 슬롯.
	//   t0~t2는 머티리얼이 쓴다 (Triworld TEX0_ / BUMP_ / SPEC_ 순서).
	//   그림자 맵은 머티리얼이 아니라 패스가 물리므로 그 뒤에 둔다.
	// 원본은 t10(Triworld) / t2(MRenderer)였다. 슬롯 번호를 원본과 맞출
	// 이유는 없다 — 셰이더도 같이 옮기기 때문이다.
	enum TextureSlot : uint32_t
	{
		TEX_Diffuse = 0,
		TEX_Normal = 1,
		TEX_Specular = 2,
		TEX_ShadowMap = 3,
	};

	// 샘플러 슬롯. s0는 머티리얼이 고른다 (Point/Linear/Aniso).
	enum SamplerSlot : uint32_t
	{
		SMP_Material = 0,
		SMP_ShadowClamp = 1,      // 수동 비교용 일반 샘플러
		SMP_ShadowCompare = 2,    // SampleCmpLevelZero 용 비교 샘플러
	};
}
