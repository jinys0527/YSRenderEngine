#include "DemoScene.h"

#include <cmath>

#include "Device.h"

using namespace DirectX;

namespace
{
	// UV 구. 노말 보간을 보려면 곡면이 필요하다.
	void BuildSphere(uint32_t slices, uint32_t stacks, float radius,
	                 std::vector<ys::Mesh::Position>& positions,
	                 std::vector<ys::Mesh::Normal>& normals,
	                 std::vector<ys::Mesh::UV>& uvs,
	                 std::vector<uint32_t>& indices)
	{
		constexpr float kPi = 3.14159265358979323846f;

		for (uint32_t stack = 0; stack <= stacks; ++stack)
		{
			const float v = static_cast<float>(stack) / stacks;
			const float phi = v * kPi;

			for (uint32_t slice = 0; slice <= slices; ++slice)
			{
				const float u = static_cast<float>(slice) / slices;
				const float theta = u * 2.0f * kPi;

				const float nx = sinf(phi) * cosf(theta);
				const float ny = cosf(phi);
				const float nz = sinf(phi) * sinf(theta);

				positions.push_back({ nx * radius, ny * radius, nz * radius });
				normals.push_back({ nx, ny, nz });
				uvs.push_back({ u, v });
			}
		}

		const uint32_t ring = slices + 1;

		for (uint32_t stack = 0; stack < stacks; ++stack)
		{
			for (uint32_t slice = 0; slice < slices; ++slice)
			{
				const uint32_t a = stack * ring + slice;
				const uint32_t b = a + ring;

				indices.push_back(a);
				indices.push_back(a + 1);
				indices.push_back(b);

				indices.push_back(b);
				indices.push_back(a + 1);
				indices.push_back(b + 1);
			}
		}
	}

	void BuildQuad(float halfSize, float y,
	               std::vector<ys::Mesh::Position>& positions,
	               std::vector<ys::Mesh::Normal>& normals,
	               std::vector<ys::Mesh::UV>& uvs,
	               std::vector<uint32_t>& indices)
	{
		positions = {
			{ -halfSize, y, -halfSize },
			{ -halfSize, y,  halfSize },
			{  halfSize, y,  halfSize },
			{  halfSize, y, -halfSize },
		};

		normals = { {0,1,0}, {0,1,0}, {0,1,0}, {0,1,0} };
		uvs = { {0,1}, {0,0}, {1,0}, {1,1} };
		indices = { 0, 1, 2, 0, 2, 3 };
	}
}

HRESULT DemoScene::Init(Device& device, uint32_t width, uint32_t height)
{
	//------------------------------------------------------------------
	// 구
	//------------------------------------------------------------------
	{
		std::vector<ys::Mesh::Position> positions;
		std::vector<ys::Mesh::Normal>   normals;
		std::vector<ys::Mesh::UV>       uvs;
		std::vector<uint32_t>           indices;

		BuildSphere(32, 24, 1.0f, positions, normals, uvs, indices);

		m_Sphere = std::make_unique<ys::Mesh>();
		m_Sphere->SetName("sphere");

		const uint32_t count = static_cast<uint32_t>(positions.size());

		if (FAILED(m_Sphere->CreateStream(device, ys::VertexStream::Position,
			positions.data(), sizeof(ys::Mesh::Position), count))) return E_FAIL;
		if (FAILED(m_Sphere->CreateStream(device, ys::VertexStream::Normal,
			normals.data(), sizeof(ys::Mesh::Normal), count))) return E_FAIL;
		if (FAILED(m_Sphere->CreateStream(device, ys::VertexStream::UV,
			uvs.data(), sizeof(ys::Mesh::UV), count))) return E_FAIL;
		if (FAILED(m_Sphere->CreateIndices(device, indices.data(),
			static_cast<uint32_t>(indices.size())))) return E_FAIL;

		m_Sphere->EnsureDefaultSubset();
	}

	//------------------------------------------------------------------
	// 바닥
	//------------------------------------------------------------------
	{
		std::vector<ys::Mesh::Position> positions;
		std::vector<ys::Mesh::Normal>   normals;
		std::vector<ys::Mesh::UV>       uvs;
		std::vector<uint32_t>           indices;

		BuildQuad(6.0f, -1.0f, positions, normals, uvs, indices);

		m_Floor = std::make_unique<ys::Mesh>();
		m_Floor->SetName("floor");

		const uint32_t count = static_cast<uint32_t>(positions.size());

		if (FAILED(m_Floor->CreateStream(device, ys::VertexStream::Position,
			positions.data(), sizeof(ys::Mesh::Position), count))) return E_FAIL;
		if (FAILED(m_Floor->CreateStream(device, ys::VertexStream::Normal,
			normals.data(), sizeof(ys::Mesh::Normal), count))) return E_FAIL;
		if (FAILED(m_Floor->CreateStream(device, ys::VertexStream::UV,
			uvs.data(), sizeof(ys::Mesh::UV), count))) return E_FAIL;
		if (FAILED(m_Floor->CreateIndices(device, indices.data(),
			static_cast<uint32_t>(indices.size())))) return E_FAIL;

		m_Floor->EnsureDefaultSubset();
	}

	//------------------------------------------------------------------
	// 머티리얼
	//------------------------------------------------------------------
	m_SphereMaterial.name = "sphere";
	m_SphereMaterial.diffuse = { 0.85f, 0.30f, 0.25f, 1.0f };
	m_SphereMaterial.ambient = { 0.85f, 0.30f, 0.25f, 1.0f };
	m_SphereMaterial.specular = { 1.0f, 1.0f, 1.0f, 1.0f };
	m_SphereMaterial.power = 32.0f;

	m_FloorMaterial.name = "floor";
	m_FloorMaterial.diffuse = { 0.55f, 0.55f, 0.60f, 1.0f };
	m_FloorMaterial.ambient = { 0.55f, 0.55f, 0.60f, 1.0f };
	m_FloorMaterial.specular = { 0.2f, 0.2f, 0.2f, 1.0f };
	m_FloorMaterial.power = 8.0f;

	//------------------------------------------------------------------
	// 카메라. 고정이다 — 골든 이미지가 성립하려면 움직이면 안 된다.
	//------------------------------------------------------------------
	m_Camera.LookAt({ 3.5f, 2.5f, -4.5f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f });
	m_Camera.SetPerspective(XM_PIDIV4,
	                        static_cast<float>(width) / static_cast<float>(height),
	                        0.1f, 100.0f);

	return S_OK;
}

void DemoScene::BuildFrame(ys::FrameData& out) const
{
	out.Clear();

	m_Camera.Fill(out.camera);
	out.globalAmbient = { 0.08f, 0.08f, 0.10f, 1.0f };

	// 방향광 하나. 사다리 1번의 확인 대상이다.
	ys::LightData dir;
	dir.type = ys::LightType::Directional;
	dir.direction = { -0.5f, -1.0f, 0.4f };
	dir.diffuse = { 1.0f, 0.97f, 0.90f, 1.0f };
	dir.ambient = { 0.15f, 0.15f, 0.18f, 1.0f };
	dir.specular = { 1.0f, 1.0f, 1.0f, 1.0f };
	out.lights.push_back(dir);

	// 점광 하나. 감쇠식을 같이 확인한다.
	ys::LightData point;
	point.type = ys::LightType::Point;
	point.position = { -2.5f, 1.5f, -1.5f };
	point.diffuse = { 0.30f, 0.55f, 1.0f, 1.0f };
	point.ambient = { 0.0f, 0.0f, 0.0f, 1.0f };
	point.range = 12.0f;
	point.attenuation0 = 1.0f;
	point.attenuation1 = 0.12f;
	point.attenuation2 = 0.02f;
	point.specularOn = false;
	out.lights.push_back(point);

	auto& opaque = out.Items(ys::RenderLayer::Opaque);

	ys::RenderItem floor;
	floor.mesh = m_Floor.get();
	floor.material = &m_FloorMaterial;
	XMStoreFloat4x4(&floor.world, XMMatrixIdentity());
	opaque.push_back(floor);

	ys::RenderItem sphere;
	sphere.mesh = m_Sphere.get();
	sphere.material = &m_SphereMaterial;
	XMStoreFloat4x4(&sphere.world, XMMatrixIdentity());
	opaque.push_back(sphere);
}
