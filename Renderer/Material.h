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

	// 어느 조명식으로 그릴 머티리얼인가 (F2).
	//
	// 패스를 가르는 기준이 이것이다. OpaquePass 는 BlinnPhong 만, PbrPass 는
	// Pbr 만 그린다. 둘 다 Opaque 레이어를 훑되 자기 것만 집는다.
	//
	// FrameData 에 레이어를 추가하지 않은 이유 : 셰이딩 모델은 **머티리얼의
	// 성질**이지 App이 정하는 그리기 순서가 아니다. 레이어로 만들면 App이
	// "이 물체는 PBR 목록에 넣어야 한다"를 알아야 하고, 머티리얼을 바꿀 때
	// 넣는 쪽 코드까지 같이 고쳐야 한다.
	enum class ShadingModel : uint32_t
	{
		BlinnPhong = 0,   // 사다리 1~6. Triworld Light.hlsl 의 DiffLight/SpecLight
		Pbr = 1,          // 사다리 7. 원본의 UE 근사식 (설계 노트 11장)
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

		//--------------------------------------------------------------
		// PBR (사다리 7번). BlinnPhong 머티리얼에서는 읽지 않는다.
		//
		// metallic / roughness 를 **분리된 텍스처 3장**으로 받는다 (F5).
		// 원본 둘 다 이 방식이었다. glTF 방식 패킹(G=rough, B=metal)은
		// MasterChief 자산에 있지만 지금은 지원하지 않는다.
		//--------------------------------------------------------------
		ShadingModel shadingModel = ShadingModel::BlinnPhong;

		// 텍스처가 없을 때 쓰는 상수값. 텍스처가 있으면 곱해진다.
		float metallic = 0.0f;
		float roughness = 0.5f;

		// UE 의 "Specular" 입력. 유전체 F0 = 0.08 * specularParam 이므로
		// 0.5면 F0 = 0.04 — 대부분의 비금속에 맞는 기본값이다.
		float specularParam = 0.5f;

		ID3D11ShaderResourceView* metallicTexture = nullptr;
		ID3D11ShaderResourceView* roughnessTexture = nullptr;
		ID3D11ShaderResourceView* aoTexture = nullptr;

		std::string name;

		bool HasTexture() const { return diffuseTexture != nullptr; }
		bool HasNormalMap() const { return normalTexture != nullptr; }
		bool HasSpecularMap() const { return specularTexture != nullptr; }

		bool IsPbr() const { return shadingModel == ShadingModel::Pbr; }
		bool HasMetallicMap() const { return metallicTexture != nullptr; }
		bool HasRoughnessMap() const { return roughnessTexture != nullptr; }
		bool HasAOMap() const { return aoTexture != nullptr; }
	};
}
