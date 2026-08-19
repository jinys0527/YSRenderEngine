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
	class Material
	{
	public:
		DirectX::XMFLOAT4 diffuse{ 1.0f, 1.0f, 1.0f, 1.0f };
		DirectX::XMFLOAT4 ambient{ 1.0f, 1.0f, 1.0f, 1.0f };
		DirectX::XMFLOAT4 specular{ 1.0f, 1.0f, 1.0f, 1.0f };
		DirectX::XMFLOAT4 emissive{ 0.0f, 0.0f, 0.0f, 0.0f };

		float alpha = 1.0f;
		float power = 16.0f;      // 거칠기(스페큘러 지수)

		// 텍스처는 다음 사다리(TextureMapping)에서 붙는다.
		ID3D11ShaderResourceView* diffuseTexture = nullptr;

		std::string name;

		bool HasTexture() const { return diffuseTexture != nullptr; }
	};
}
