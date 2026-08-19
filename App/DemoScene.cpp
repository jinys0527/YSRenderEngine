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

	// 체커보드. 축소될 때 밉·이방성 필터링 차이가 가장 잘 드러나는 패턴이다.
	// 밉이 없거나 이방성이 꺼져 있으면 원경에서 모아레가 생긴다.
	std::vector<uint8_t> MakeChecker(uint32_t size, uint32_t cell,
	                                 uint8_t r0, uint8_t g0, uint8_t b0,
	                                 uint8_t r1, uint8_t g1, uint8_t b1)
	{
		std::vector<uint8_t> pixels(static_cast<size_t>(size) * size * 4);

		for (uint32_t y = 0; y < size; ++y)
		{
			for (uint32_t x = 0; x < size; ++x)
			{
				const bool odd = (((x / cell) + (y / cell)) & 1) != 0;
				uint8_t* p = &pixels[(static_cast<size_t>(y) * size + x) * 4];

				p[0] = odd ? r1 : r0;
				p[1] = odd ? g1 : g0;
				p[2] = odd ? b1 : b0;
				p[3] = 255;
			}
		}

		return pixels;
	}

	// 격자선. UV 방향과 왜곡을 보기 위한 것이다.
	std::vector<uint8_t> MakeGrid(uint32_t size, uint32_t cell, uint32_t lineWidth)
	{
		std::vector<uint8_t> pixels(static_cast<size_t>(size) * size * 4);

		for (uint32_t y = 0; y < size; ++y)
		{
			for (uint32_t x = 0; x < size; ++x)
			{
				const bool line = (x % cell) < lineWidth || (y % cell) < lineWidth;
				uint8_t* p = &pixels[(static_cast<size_t>(y) * size + x) * 4];

				p[0] = line ? 240 : 90;
				p[1] = line ? 240 : 95;
				p[2] = line ? 240 : 110;
				p[3] = 255;
			}
		}

		return pixels;
	}

	// X 방향 [x0, x1], Z 방향 [z0, z1] 구간의 바닥 조각.
	// UV는 월드 좌표에 비례시킨다 — 조각이 달라도 무늬가 이어진다.
	void BuildFloorStrip(float x0, float x1, float z0, float z1, float y, float uvScale,
	                     std::vector<ys::Mesh::Position>& positions,
	                     std::vector<ys::Mesh::Normal>& normals,
	                     std::vector<ys::Mesh::UV>& uvs,
	                     std::vector<uint32_t>& indices)
	{
		positions = {
			{ x0, y, z0 },
			{ x0, y, z1 },
			{ x1, y, z1 },
			{ x1, y, z0 },
		};

		normals = { {0,1,0}, {0,1,0}, {0,1,0}, {0,1,0} };

		uvs = {
			{ x0 * uvScale, z0 * uvScale },
			{ x0 * uvScale, z1 * uvScale },
			{ x1 * uvScale, z1 * uvScale },
			{ x1 * uvScale, z0 * uvScale },
		};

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
	// 바닥 세 줄. 원경까지 길게 뻗어야 축소가 충분히 일어난다.
	//------------------------------------------------------------------
	{
		const float stripWidth = 8.0f;
		const float xStart = -stripWidth * 1.5f;

		for (int i = 0; i < kFloorStrips; ++i)
		{
			std::vector<ys::Mesh::Position> positions;
			std::vector<ys::Mesh::Normal>   normals;
			std::vector<ys::Mesh::UV>       uvs;
			std::vector<uint32_t>           indices;

			const float x0 = xStart + stripWidth * i;
			const float x1 = x0 + stripWidth;

			BuildFloorStrip(x0, x1, -4.0f, 60.0f, -1.0f, 0.5f,
			                positions, normals, uvs, indices);

			auto mesh = std::make_unique<ys::Mesh>();
			mesh->SetName("floor_strip");

			const uint32_t count = static_cast<uint32_t>(positions.size());

			if (FAILED(mesh->CreateStream(device, ys::VertexStream::Position,
				positions.data(), sizeof(ys::Mesh::Position), count))) return E_FAIL;
			if (FAILED(mesh->CreateStream(device, ys::VertexStream::Normal,
				normals.data(), sizeof(ys::Mesh::Normal), count))) return E_FAIL;
			if (FAILED(mesh->CreateStream(device, ys::VertexStream::UV,
				uvs.data(), sizeof(ys::Mesh::UV), count))) return E_FAIL;
			if (FAILED(mesh->CreateIndices(device, indices.data(),
				static_cast<uint32_t>(indices.size())))) return E_FAIL;

			mesh->EnsureDefaultSubset();
			m_FloorStrip[i] = std::move(mesh);
		}
	}

	//------------------------------------------------------------------
	// 텍스처
	//
	// sRGB로 만든다. Triworld가 WIC_LOADER_FORCE_SRGB 로 읽었으므로
	// 같은 밝기가 나오려면 여기서도 감마 공간으로 다뤄야 한다.
	//------------------------------------------------------------------
	{
		const auto checker = MakeChecker(256, 32, 210, 210, 215, 40, 40, 48);
		if (FAILED(m_Checker.CreateFromMemory(device, checker.data(), 256, 256, true)))
		{
			return E_FAIL;
		}

		const auto grid = MakeGrid(256, 32, 3);
		if (FAILED(m_Grid.CreateFromMemory(device, grid.data(), 256, 256, true)))
		{
			return E_FAIL;
		}
	}

	//------------------------------------------------------------------
	// 머티리얼
	//------------------------------------------------------------------
	m_SphereMaterial.name = "sphere";
	m_SphereMaterial.diffuse = { 0.85f, 0.30f, 0.25f, 1.0f };
	m_SphereMaterial.ambient = { 0.85f, 0.30f, 0.25f, 1.0f };
	m_SphereMaterial.specular = { 1.0f, 1.0f, 1.0f, 1.0f };
	m_SphereMaterial.power = 32.0f;
	m_SphereMaterial.diffuseTexture = m_Grid.GetSRV();
	m_SphereMaterial.samplerMode = ys::SamplerMode::Linear;

	// 세 줄이 텍스처만 같고 샘플러가 다르다. 왼쪽부터 Point / Linear / Aniso.
	const ys::SamplerMode modes[kFloorStrips] =
	{
		ys::SamplerMode::Point,
		ys::SamplerMode::Linear,
		ys::SamplerMode::Anisotropic,
	};

	const char* modeNames[kFloorStrips] = { "floor_point", "floor_linear", "floor_aniso" };

	for (int i = 0; i < kFloorStrips; ++i)
	{
		m_FloorMaterial[i].name = modeNames[i];
		m_FloorMaterial[i].diffuse = { 1.0f, 1.0f, 1.0f, 1.0f };
		m_FloorMaterial[i].ambient = { 1.0f, 1.0f, 1.0f, 1.0f };
		m_FloorMaterial[i].specular = { 0.15f, 0.15f, 0.15f, 1.0f };
		m_FloorMaterial[i].power = 8.0f;
		m_FloorMaterial[i].diffuseTexture = m_Checker.GetSRV();
		m_FloorMaterial[i].samplerMode = modes[i];
	}

	//------------------------------------------------------------------
	// 카메라. 고정이다 — 골든 이미지가 성립하려면 움직이면 안 된다.
	//------------------------------------------------------------------
	m_Camera.LookAt({ 0.0f, 1.6f, -6.0f }, { 0.0f, 0.2f, 6.0f }, { 0.0f, 1.0f, 0.0f });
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

	// 텍스처 on/off를 프레임 서술 단계에서 가른다.
	// 머티리얼을 직접 고치지 않는 이유는 BuildFrame이 const이기도 하지만,
	// 렌더러 입장에서 "텍스처가 없는 머티리얼"과 구분되지 않아야 하기 때문이다.
	const auto withTexture = [this](const ys::Material& src) -> ys::Material
	{
		ys::Material m = src;
		if (!m_TexturesEnabled) m.diffuseTexture = nullptr;
		return m;
	};

	m_FrameMaterials.clear();
	m_FrameMaterials.reserve(kFloorStrips + 1);

	auto& opaque = out.Items(ys::RenderLayer::Opaque);

	for (int i = 0; i < kFloorStrips; ++i)
	{
		m_FrameMaterials.push_back(withTexture(m_FloorMaterial[i]));

		ys::RenderItem strip;
		strip.mesh = m_FloorStrip[i].get();
		strip.material = &m_FrameMaterials.back();
		XMStoreFloat4x4(&strip.world, XMMatrixIdentity());
		opaque.push_back(strip);
	}

	m_FrameMaterials.push_back(withTexture(m_SphereMaterial));

	ys::RenderItem sphere;
	sphere.mesh = m_Sphere.get();
	sphere.material = &m_FrameMaterials.back();
	XMStoreFloat4x4(&sphere.world, XMMatrixIdentity());
	opaque.push_back(sphere);
}
