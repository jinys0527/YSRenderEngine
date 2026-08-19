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

class Device;

class DemoScene
{
public:
	HRESULT Init(Device& device, uint32_t width, uint32_t height);

	// 프레임 서술을 채운다. time을 쓰지 않으면 매 프레임 같은 그림이 나온다
	// (골든 이미지가 성립하려면 그래야 한다).
	void BuildFrame(ys::FrameData& out) const;

private:
	std::unique_ptr<ys::Mesh> m_Sphere;
	std::unique_ptr<ys::Mesh> m_Floor;

	ys::Material m_SphereMaterial;
	ys::Material m_FloorMaterial;

	ys::Camera m_Camera;
};
