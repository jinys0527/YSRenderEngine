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

private:
	std::unique_ptr<ys::Mesh> m_Sphere;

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

	// 프레임마다 만들어지는 머티리얼 사본. RenderItem이 포인터로 가리키므로
	// 프레임이 끝날 때까지 살아 있어야 한다.
	mutable std::vector<ys::Material> m_FrameMaterials;
};
