#pragma once

// OpaquePass 확인용 씬.
//
// 사다리 1번(Lighting)이 확인해야 하는 것은 "라이팅 기본식과 노말"이다.
// 그러려면 곡면과 평면이 같이 있어야 한다 — 구는 노말 보간을, 바닥은
// 평면 음영과 감쇠를 보여준다.
//
// Triworld 에셋을 붙이기 전 단계라 지오메트리는 절차적으로 만든다.
// 에셋 로딩이 들어오면 이 파일은 로더 호출로 바뀐다.

#include <memory>
#include <vector>

#include "Camera.h"
#include "FrameData.h"
#include "Material.h"
#include "Mesh.h"
#include "Texture.h"

#include "AssetLoader.h"

class Device;

class DemoScene
{
public:
	HRESULT Init(Device& device, uint32_t width, uint32_t height);

	// 프레임 서술을 채운다. time을 쓰지 않으면 매 프레임 같은 그림이 나온다
	// (골든 이미지가 성립하려면 그래야 한다).
	void BuildFrame(ys::FrameData& out) const;

	// 골든 케이스가 사다리 단계를 나눠 찍기 위해 쓴다.
	// 1번 Lighting은 텍스처 없이, 2번 TextureMapping은 텍스처를 켜고 찍는다.
	void SetTexturesEnabled(bool enabled) { m_TexturesEnabled = enabled; }

	// Triworld 에셋을 로드해 씬에 넣는다. 에셋 경로는 저장소 밖이라
	// 실패해도 절차적 씬은 그대로 돈다 (C4 — 케이스 분리).
	bool LoadAssetModel(Device& device, const std::wstring& assetRoot,
	                    const std::string& name);

	bool HasAssetModel() const { return m_AssetModel.IsValid(); }
	const std::string& AssetError() const { return m_AssetError; }

	// 텍스처 로딩 시도 기록.
	std::string AssetLog() const { return m_AssetLoader.Log(); }

	// 에셋 모델만 보여주는 모드. 절차적 씬은 감춘다.
	void SetAssetOnly(bool assetOnly) { m_AssetOnly = assetOnly; }

	// 사다리 3번 검증용. 노말맵을 끄면 지오메트리 노말만 쓴다.
	void SetNormalMapEnabled(bool enabled) { m_NormalMapEnabled = enabled; }

	// 사다리 4번 검증용. 반투명 패널을 씬에 넣는다.
	void SetTransparentEnabled(bool enabled) { m_TransparentEnabled = enabled; }

	//------------------------------------------------------------------
	// PBR (사다리 7번)
	//------------------------------------------------------------------

	// PBR 텍스처를 로드한다. 저장소 밖 경로라 실패해도 씬은 그대로 돈다 —
	// 그때는 상수 metallic/roughness 로 돌아 절차적 케이스가 유지된다.
	bool LoadPbrTextures(Device& device, const std::wstring& assetRoot);
	bool HasPbrTextures() const { return m_HasPbrTextures; }

	// PBR 구만 보여준다. 조명식 차이를 보려면 화면에 그것만 있어야 한다.
	void SetPbrOnly(bool pbrOnly) { m_PbrOnly = pbrOnly; }

	// 텍스처를 끄면 상수 metallic/roughness 로 돈다.
	// 텍스처가 저장소 밖이라, 이 토글이 있어야 커밋 가능한 골든이 나온다.
	void SetPbrTexturesEnabled(bool enabled) { m_PbrTexturesEnabled = enabled; }

	// 텍스처를 끈 상태에서 쓰는 상수값. BRDF 파라미터의 효과를 직접 본다.
	void SetPbrParams(float metallic, float roughness)
	{
		m_PbrMetallic = metallic;
		m_PbrRoughnessValue = roughness;
	}

	// 케이스 사이에 토글이 새지 않게 기본값으로 되돌린다.
	//
	// 골든 러너는 한 프로세스에서 케이스를 이어 돌린다. 케이스가 자기가
	// 쓰는 토글만 설정하면, **새 토글이 추가될 때 기존 케이스가 조용히**
	// **바뀐다** — 그림자를 넣자 사다리 1~4가 전부 그림자 켜진 상태로
	// 돌게 되는 것이 실제로 그랬다. 매 케이스 앞에서 초기화한다.
	void ResetToggles()
	{
		m_TexturesEnabled = true;
		m_AssetOnly = false;
		m_NormalMapEnabled = true;
		m_TransparentEnabled = false;
		m_ShadowEnabled = false;    // 사다리 1~5 골든이 그림자 없이 만들어졌다
		m_PcfMode = 0;
		m_ShadowBiasScale = 1.0f;
		m_ShadowRadiusXY = 6.0f;
		m_ShadowRadiusZ = 20.0f;
		m_PbrOnly = false;
		m_PbrTexturesEnabled = true;
		m_PbrMetallic = 1.0f;
		m_PbrRoughnessValue = 0.3f;
	}

	// 그림자 토글들 (사다리 6번).
	void SetShadowEnabled(bool enabled) { m_ShadowEnabled = enabled; }

	// 0 = 수동 비교, 1 = 하드웨어 PCF (E2). Triworld에 둘 다 있었다.
	void SetPcfMode(uint32_t mode) { m_PcfMode = mode; }

	// 머티리얼 바이어스에 곱하는 배율. E5의 세 케이스가 이걸 바꾼다 —
	// 너무 작으면 아크네, 너무 크면 피터패닝이 눈에 보여야 한다.
	void SetShadowBiasScale(float scale) { m_ShadowBiasScale = scale; }

	// 그림자 맵이 덮는 월드 범위. 넓히면 텍셀 하나가 담당하는 월드 크기가
	// 커지고, 그만큼 깊이 오차도 커진다 — 아크네가 나타나는 조건이다.
	void SetShadowRadius(float xy, float z) { m_ShadowRadiusXY = xy; m_ShadowRadiusZ = z; }

private:
	std::unique_ptr<ys::Mesh> m_Sphere;

	// 반투명 패널. 서로 겹치게 놓아야 정렬 오류가 드러난다.
	static constexpr int kPanels = 4;
	std::unique_ptr<ys::Mesh> m_Panel;
	ys::Material              m_PanelMaterial[kPanels];

	// 바닥을 세 줄로 나눈다. 같은 텍스처를 Point / Linear / Anisotropic
	// 으로 각각 샘플링해서 차이를 한 화면에서 보게 하려는 것이다.
	// 사다리 2번이 확인해야 하는 게 바로 이 차이다.
	static constexpr int kFloorStrips = 3;
	std::unique_ptr<ys::Mesh> m_FloorStrip[kFloorStrips];
	ys::Material              m_FloorMaterial[kFloorStrips];

	// 절차적으로 만든다. 에셋 파일에 기대지 않아야 골든 이미지가
	// 어느 머신에서든 같은 입력으로 시작한다.
	ys::Texture m_Checker;
	ys::Texture m_Grid;

	ys::Material m_SphereMaterial;

	// PBR (사다리 7번). 절차적 구를 그대로 쓰고 머티리얼만 다르다 (F7).
	// 텍스처는 Data/PBR/Sphere 에서 온 것이라 저장소 밖이다 —
	// 없으면 상수 metallic/roughness 로 돈다.
	ys::Material m_PbrMaterial;
	ys::Texture  m_PbrAlbedoTex;
	ys::Texture  m_PbrNormalTex;
	ys::Texture  m_PbrMetallicTex;
	ys::Texture  m_PbrRoughnessTex;
	ys::Texture  m_PbrAOTex;
	bool         m_HasPbrTextures = false;

	ys::Camera m_Camera;

	// PBR 구는 화면 가운데 크게 잡는다. 절차적 씬 카메라는 바닥을 담기 위해
	// 멀찍이 물러나 있어서, 그대로 쓰면 구가 작아 BRDF 차이가 안 보인다.
	ys::Camera m_PbrCamera;

	bool m_TexturesEnabled = true;
	bool m_AssetOnly = false;
	bool m_NormalMapEnabled = true;
	bool m_TransparentEnabled = false;
	bool m_ShadowEnabled = true;
	uint32_t m_PcfMode = 0;
	float m_ShadowBiasScale = 1.0f;
	float m_ShadowRadiusXY = 6.0f;
	float m_ShadowRadiusZ = 20.0f;
	bool  m_PbrOnly = false;
	bool  m_PbrTexturesEnabled = true;
	float m_PbrMetallic = 1.0f;
	float m_PbrRoughnessValue = 0.3f;

	// Triworld 에셋. 저장소 밖 경로라 없을 수 있다.
	ys::AssetLoader m_AssetLoader;
	ys::LoadedModel m_AssetModel;
	std::string     m_AssetError;

	// 에셋 카메라는 모델 크기에 맞춰 따로 잡는다.
	ys::Camera m_AssetCamera;

	// 프레임마다 만들어지는 머티리얼 사본. RenderItem이 포인터로 가리키므로
	// 프레임이 끝날 때까지 살아 있어야 한다.
	mutable std::vector<ys::Material> m_FrameMaterials;
};
