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

	ys::Camera m_Camera;

	bool m_TexturesEnabled = true;
	bool m_AssetOnly = false;
	bool m_NormalMapEnabled = true;
	bool m_TransparentEnabled = false;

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
