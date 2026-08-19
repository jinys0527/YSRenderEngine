#pragma once

// 머티리얼. Triworld의 cbMATERIAL 파라미터를 그대로 옮겼다.
//
// 조명식을 바꾸지 않기 위해서다 — 파라미터 의미가 달라지면 결과물 A의
// "의도된 차이 목록"에 설명할 항목이 늘어난다. PBR로 갈 때 한꺼번에 바꾼다.

#include <DirectXMath.h>
#include <string>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>

namespace ys
{
	// 샘플링 방식. 밉·이방성 필터링 차이를 눈으로 확인하기 위한 것이다.
	enum class SamplerMode : uint32_t
	{
		Point,          // 필터링 없음
		Linear,         // 이중선형 + 밉
		Anisotropic,    // 이방성. 비스듬한 면에서 차이가 크다
	};

	class Material
	{
	public:
		DirectX::XMFLOAT4 diffuse{ 1.0f, 1.0f, 1.0f, 1.0f };
		DirectX::XMFLOAT4 ambient{ 1.0f, 1.0f, 1.0f, 1.0f };
		DirectX::XMFLOAT4 specular{ 1.0f, 1.0f, 1.0f, 1.0f };
		DirectX::XMFLOAT4 emissive{ 0.0f, 0.0f, 0.0f, 0.0f };

		float alpha = 1.0f;
		float power = 16.0f;      // 거칠기(스페큘러 지수)

		ID3D11ShaderResourceView* diffuseTexture = nullptr;

		// 샘플링 방식. Triworld의 SS_ 슬롯 상수에 대응한다.
		// TextureMapping 사다리에서 확인하는 것이 이 부분이다.
		SamplerMode samplerMode = SamplerMode::Anisotropic;

		std::string name;

		bool HasTexture() const { return diffuseTexture != nullptr; }
	};
}
