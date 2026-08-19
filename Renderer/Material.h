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

		// Triworld Common.h 의 텍스처 슬롯에 대응한다 — TEX0_ / BUMP_ / SPEC_.
		//
		// 노말맵과 스페큘러맵은 **색이 아니라 데이터**라 sRGB로 읽으면 안 된다.
		// 원본도 그래서 함수 이름이 TextureLoad_with_out_sRGB 였다.
		ID3D11ShaderResourceView* diffuseTexture = nullptr;
		ID3D11ShaderResourceView* normalTexture = nullptr;
		ID3D11ShaderResourceView* specularTexture = nullptr;

		// 그림자 깊이 바이어스 (E4 — 오브젝트마다 다른 값).
		//
		// Triworld는 g_DepthBias 전역 하나였고 NumPad +/- 로 실행 중 조절했다.
		// 전역 하나면 어떤 면에서는 아크네가 남고 다른 면에서는 피터패닝이
		// 생기는 절충을 강요한다 — 필요한 바이어스가 면의 기울기와 스케일에
		// 따라 다르기 때문이다. 그래서 머티리얼로 내렸다 (설계 노트 10.4).
		//
		// 기본값은 원본 전역의 실측값이다 (Triworld/Src/Render.cpp:132).
		float depthBias = 0.000032f;

		// 샘플링 방식. Triworld의 SS_ 슬롯 상수에 대응한다.
		// TextureMapping 사다리에서 확인하는 것이 이 부분이다.
		SamplerMode samplerMode = SamplerMode::Anisotropic;

		std::string name;

		bool HasTexture() const { return diffuseTexture != nullptr; }
		bool HasNormalMap() const { return normalTexture != nullptr; }
		bool HasSpecularMap() const { return specularTexture != nullptr; }
	};
}
