#include "DemoScene.h"

#include <cmath>

#include "Device.h"

using namespace DirectX;

namespace
{
	// 저작한 색을 선형 공간으로 옮긴다.
	//
	// 조명 계산은 선형 공간에서 하고 출력에서 sRGB로 인코딩한다.
	// 그런데 사람이 "이 색으로 보이길 원한다"고 고르는 값은 sRGB 기준이다.
	// 그걸 그대로 선형 값으로 쓰면 화면이 밝아진다.
	//
	// 실제로 그 실수를 했다 — 감마 인코딩이 없던 동안 색을 "보기 좋게"
	// 골라놨고, 인코딩을 넣자 전부 하얗게 떴다. 텍스처는 _SRGB 포맷이라
	// 하드웨어가 알아서 변환해주는데 상수 색만 빠져 있었던 것이다.
	float SrgbToLinear(float c)
	{
		return (c <= 0.04045f) ? (c / 12.92f)
		                       : powf((c + 0.055f) / 1.055f, 2.4f);
	}

	DirectX::XMFLOAT4 SrgbColor(float r, float g, float b, float a = 1.0f)
	{
		return { SrgbToLinear(r), SrgbToLinear(g), SrgbToLinear(b), a };
	}

	// UV 구. 노말 보간을 보려면 곡면이 필요하다.
	//
	// 탄젠트도 같이 만든다. **처음에는 빼먹었고, 사다리 7번에서 이 구에
	// 노말맵을 붙이자 표면이 NaN으로 죽었다.** 탄젠트 버퍼가 없으면
	// 입력 레이아웃이 0을 읽어 TBN이 퇴화하고, normalize(0)이 NaN이 된다.
	// 사다리 3번까지는 에셋 모델만 노말맵을 써서 드러나지 않았다.
	//
	// UV 구는 탄젠트가 해석적으로 나온다 — u가 theta 방향이므로
	//   T = d(pos)/d(theta) 를 정규화하면 (-sin(theta), 0, cos(theta)) 다.
	// (반지름과 sin(phi)는 스케일이라 정규화하면 사라진다)
	//
	// handedness 는 +1이다. 검산하면 cross(N, T) 가 d(pos)/d(phi) 와
	// 정확히 같은 벡터가 나오고, 그게 v 증가 방향이다.
	void BuildSphere(uint32_t slices, uint32_t stacks, float radius,
	                 std::vector<ys::Mesh::Position>& positions,
	                 std::vector<ys::Mesh::Normal>& normals,
	                 std::vector<ys::Mesh::UV>& uvs,
	                 std::vector<ys::Mesh::Tangent>& tangents,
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
				tangents.push_back({ -sinf(theta), 0.0f, cosf(theta), 1.0f });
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
		std::vector<ys::Mesh::Tangent>  tangents;
		std::vector<uint32_t>           indices;

		BuildSphere(32, 24, 1.0f, positions, normals, uvs, tangents, indices);

		m_Sphere = std::make_unique<ys::Mesh>();
		m_Sphere->SetName("sphere");

		const uint32_t count = static_cast<uint32_t>(positions.size());

		if (FAILED(m_Sphere->CreateStream(device, ys::VertexStream::Position,
			positions.data(), sizeof(ys::Mesh::Position), count))) return E_FAIL;
		if (FAILED(m_Sphere->CreateStream(device, ys::VertexStream::Normal,
			normals.data(), sizeof(ys::Mesh::Normal), count))) return E_FAIL;
		if (FAILED(m_Sphere->CreateStream(device, ys::VertexStream::UV,
			uvs.data(), sizeof(ys::Mesh::UV), count))) return E_FAIL;

		// 탄젠트가 없으면 노말맵이 붙는 순간 TBN이 퇴화해 NaN이 된다.
		// 사다리 7번에서 실제로 겪었다 (BuildSphere 주석 참고).
		if (FAILED(m_Sphere->CreateStream(device, ys::VertexStream::Tangent,
			tangents.data(), sizeof(ys::Mesh::Tangent), count))) return E_FAIL;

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
	m_SphereMaterial.diffuse = SrgbColor(0.85f, 0.30f, 0.25f);
	m_SphereMaterial.ambient = SrgbColor(0.85f, 0.30f, 0.25f);
	m_SphereMaterial.specular = SrgbColor(1.0f, 1.0f, 1.0f);
	m_SphereMaterial.power = 32.0f;
	m_SphereMaterial.diffuseTexture = m_Grid.GetSRV();
	m_SphereMaterial.samplerMode = ys::SamplerMode::Linear;
	m_SphereMaterial.depthBias = 0.0004f;   // E4 — 바닥보다 작다

	//------------------------------------------------------------------
	// PBR 머티리얼 (사다리 7번)
	//
	// 같은 절차적 구를 쓰고 머티리얼만 다르다 (F7). 셰이딩 모델 플래그가
	// PbrPass 로 보내는 유일한 표식이다 (F2).
	//------------------------------------------------------------------
	m_PbrMaterial.name = "pbr_sphere";
	m_PbrMaterial.shadingModel = ys::ShadingModel::Pbr;

	// PBR 에서 diffuse 는 baseColor 틴트다. 텍스처가 없을 때 이 색이 쓰인다.
	m_PbrMaterial.diffuse = SrgbColor(0.95f, 0.78f, 0.35f);   // 금빛
	m_PbrMaterial.ambient = SrgbColor(1.0f, 1.0f, 1.0f);
	m_PbrMaterial.samplerMode = ys::SamplerMode::Linear;
	m_PbrMaterial.depthBias = 0.0004f;

	// 기본은 금속. 환경 반사가 상수뿐이라 (F3) 금속이 제일 아쉬운 조건이고,
	// 그래서 기본값으로 두어 그 한계가 골든에 남게 한다.
	m_PbrMaterial.metallic = 1.0f;
	m_PbrMaterial.roughness = 0.3f;
	m_PbrMaterial.specularParam = 0.5f;      // UE 기본값. 유전체 F0 = 0.04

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
		m_FloorMaterial[i].diffuse = SrgbColor(1.0f, 1.0f, 1.0f);
		m_FloorMaterial[i].ambient = SrgbColor(1.0f, 1.0f, 1.0f);
		m_FloorMaterial[i].specular = SrgbColor(0.15f, 0.15f, 0.15f);
		m_FloorMaterial[i].power = 8.0f;
		m_FloorMaterial[i].diffuseTexture = m_Checker.GetSRV();
		m_FloorMaterial[i].samplerMode = modes[i];

		// E4 — 바닥은 구보다 큰 바이어스가 필요하다.
		//
		// 이유는 기울기다. 빛이 비스듬히 닿는 넓은 평면은 한 텍셀 안에서
		// 깊이가 많이 변한다. 그 텍셀 하나의 깊이값으로 텍셀 전체를 판정하니
		// 오차가 그만큼 커지고, 그걸 덮으려면 바이어스도 커야 한다.
		// 구는 표면이 짧게 끊어져 같은 문제가 약하다.
		//
		// 전역 하나로는 이 차이를 표현할 수 없다 — 바닥에 맞추면 구가
		// 피터패닝하고, 구에 맞추면 바닥에 아크네가 남는다.
		m_FloorMaterial[i].depthBias = 0.0016f;
	}


	//------------------------------------------------------------------
	// 반투명 패널 (사다리 4번)
	//
	// XY 평면에 서 있는 정사각형 하나를 만들고 Z만 다르게 여러 장 놓는다.
	// 서로 겹쳐야 정렬 오류가 드러난다 — 순서가 틀리면 뒤 패널이 앞 패널
	// 위에 그려져서 색이 뒤바뀐다.
	//------------------------------------------------------------------
	{
		const float h = 1.4f;

		std::vector<ys::Mesh::Position> positions = {
			{ -h, -h + 0.4f, 0.0f },
			{ -h,  h + 0.4f, 0.0f },
			{  h,  h + 0.4f, 0.0f },
			{  h, -h + 0.4f, 0.0f },
		};
		std::vector<ys::Mesh::Normal> normals = { {0,0,-1}, {0,0,-1}, {0,0,-1}, {0,0,-1} };
		std::vector<ys::Mesh::UV>     uvs     = { {0,1}, {0,0}, {1,0}, {1,1} };
		std::vector<ys::Mesh::Tangent> tangents = {
			{1,0,0,1}, {1,0,0,1}, {1,0,0,1}, {1,0,0,1},
		};
		std::vector<uint32_t> indices = { 0, 1, 2, 0, 2, 3 };

		m_Panel = std::make_unique<ys::Mesh>();
		m_Panel->SetName("panel");

		const uint32_t count = static_cast<uint32_t>(positions.size());

		if (FAILED(m_Panel->CreateStream(device, ys::VertexStream::Position,
			positions.data(), sizeof(ys::Mesh::Position), count))) return E_FAIL;
		if (FAILED(m_Panel->CreateStream(device, ys::VertexStream::Normal,
			normals.data(), sizeof(ys::Mesh::Normal), count))) return E_FAIL;
		if (FAILED(m_Panel->CreateStream(device, ys::VertexStream::UV,
			uvs.data(), sizeof(ys::Mesh::UV), count))) return E_FAIL;
		if (FAILED(m_Panel->CreateStream(device, ys::VertexStream::Tangent,
			tangents.data(), sizeof(ys::Mesh::Tangent), count))) return E_FAIL;
		if (FAILED(m_Panel->CreateIndices(device, indices.data(),
			static_cast<uint32_t>(indices.size())))) return E_FAIL;

		m_Panel->EnsureDefaultSubset();

		// 알파가 서로 다르고 색이 명확히 구분돼야 순서를 눈으로 읽을 수 있다.
		const float panelColors[kPanels][3] = {
			{ 1.00f, 0.25f, 0.25f },   // 빨강
			{ 0.25f, 1.00f, 0.35f },   // 초록
			{ 0.30f, 0.45f, 1.00f },   // 파랑
			{ 1.00f, 0.90f, 0.25f },   // 노랑
		};
		const char* panelNames[kPanels] = { "panel_r", "panel_g", "panel_b", "panel_y" };

		for (int i = 0; i < kPanels; ++i)
		{
			m_PanelMaterial[i].name = panelNames[i];
			m_PanelMaterial[i].diffuse = SrgbColor(panelColors[i][0], panelColors[i][1], panelColors[i][2]);
			m_PanelMaterial[i].ambient = m_PanelMaterial[i].diffuse;
			m_PanelMaterial[i].specular = SrgbColor(0.2f, 0.2f, 0.2f);
			m_PanelMaterial[i].power = 16.0f;
			m_PanelMaterial[i].alpha = 0.55f;
		}
	}

	//------------------------------------------------------------------
	// 카메라. 고정이다 — 골든 이미지가 성립하려면 움직이면 안 된다.
	//------------------------------------------------------------------
	m_Camera.LookAt({ 0.0f, 1.6f, -6.0f }, { 0.0f, 0.2f, 6.0f }, { 0.0f, 1.0f, 0.0f });
	m_Camera.SetPerspective(XM_PIDIV4,
	                        static_cast<float>(width) / static_cast<float>(height),
	                        0.1f, 100.0f);

	// PBR 구 전용 카메라. 구(반지름 1)를 화면 높이의 대부분으로 채운다.
	//
	// 절차적 씬 카메라를 그대로 쓰면 구가 화면의 1/4 정도밖에 안 된다.
	// 그러면 거칠기에 따른 하이라이트 폭 변화나 노말맵 디테일이 몇 픽셀로
	// 눌려 골든 이미지가 차이를 못 담는다. 실제로 노말맵 on/off 차이가
	// 0.23%까지 내려갔다 — 효과가 없는 게 아니라 화면에 안 담긴 것이었다.
	m_PbrCamera.LookAt({ 0.0f, 0.35f, -3.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f });
	m_PbrCamera.SetPerspective(XM_PIDIV4,
	                           static_cast<float>(width) / static_cast<float>(height),
	                           0.1f, 100.0f);

	return S_OK;
}

void DemoScene::BuildFrame(ys::FrameData& out) const
{
	out.Clear();

	m_Camera.Fill(out.camera);

	// 노출은 씬이 정한다 (D3). 자동 노출은 시간적 누적이라 골든이 깨진다.
	// 절차적 씬은 조명이 밝게 잡혀 있어 조금 내린다.
	out.camera.exposure = 1.0f;

	out.globalAmbient = SrgbColor(0.08f, 0.08f, 0.10f);

	// 방향광 하나. 사다리 1번의 확인 대상이다.
	ys::LightData dir;
	dir.type = ys::LightType::Directional;
	dir.direction = { -0.5f, -1.0f, 0.4f };
	dir.diffuse = SrgbColor(1.0f, 0.97f, 0.90f);
	dir.ambient = SrgbColor(0.15f, 0.15f, 0.18f);
	dir.specular = SrgbColor(1.0f, 1.0f, 1.0f);
	out.lights.push_back(dir);

	// 점광 하나. 감쇠식을 같이 확인한다.
	ys::LightData point;
	point.type = ys::LightType::Point;
	point.position = { -2.5f, 1.5f, -1.5f };
	point.diffuse = SrgbColor(0.30f, 0.55f, 1.0f);
	point.ambient = { 0.0f, 0.0f, 0.0f, 1.0f };
	point.range = 12.0f;
	point.attenuation0 = 1.0f;
	point.attenuation1 = 0.12f;
	point.attenuation2 = 0.02f;
	point.specularOn = false;
	out.lights.push_back(point);

	//------------------------------------------------------------------
	// 그림자 영역 — 설계 노트 2.2의 "번역"이 실제로 일어나는 자리
	//
	// 원본 둘은 여기서 플레이어/영웅 위치를 직접 썼다. 렌더러는 그런 게
	// 있는지 몰라야 하므로, App이 "무엇을 중심으로 볼지"를 정해서
	// 렌더러가 아는 말(focus + 반경)로 바꿔 넣는다.
	//
	// 이 씬에서 그림자를 던지는 것은 구 하나다. 4QEngine에 붙일 때는 이
	// 세 줄이 playerPosition 을 읽는 코드로 바뀌고, **렌더러는 안 바뀐다.**
	// 그게 이 경계를 지킨 대가로 얻는 것이다.
	//------------------------------------------------------------------
	out.shadow.enabled = m_ShadowEnabled;
	out.shadow.focus = { 0.0f, 0.0f, 0.0f };   // 구의 위치
	out.shadow.radiusXY = m_ShadowRadiusXY;    // 바닥에 그림자가 떨어질 범위
	out.shadow.radiusZ = m_ShadowRadiusZ;      // 캐스터가 잘리지 않게 넉넉히
	out.shadow.pcfMode = m_PcfMode;

	// 텍스처 on/off를 프레임 서술 단계에서 가른다.
	// 머티리얼을 직접 고치지 않는 이유는 BuildFrame이 const이기도 하지만,
	// 렌더러 입장에서 "텍스처가 없는 머티리얼"과 구분되지 않아야 하기 때문이다.
	//
	// 바이어스 배율도 같이 먹인다 (E5의 세 케이스가 이걸 흔든다).
	const auto withTexture = [this](const ys::Material& src) -> ys::Material
	{
		ys::Material m = src;
		if (!m_TexturesEnabled) m.diffuseTexture = nullptr;
		m.depthBias = src.depthBias * m_ShadowBiasScale;
		return m;
	};

	m_FrameMaterials.clear();
	m_FrameMaterials.reserve(kFloorStrips + 1 + kPanels);

	auto& opaque = out.Items(ys::RenderLayer::Opaque);

	//------------------------------------------------------------------
	// 에셋 모델만 보여주는 모드
	//
	// 임포터가 남긴 인스턴스 변환을 그대로 쓴다. Triworld 모델은 노드
	// 계층이 있어서(Dwarf는 인스턴스 6개) 원점에 그냥 놓으면 부위가
	// 겹쳐 보인다.
	//------------------------------------------------------------------
	//------------------------------------------------------------------
	// PBR 구만 보여주는 모드 (사다리 7번)
	//
	// 절차적 씬을 감추는 이유 : 조명식이 다른 물체가 한 화면에 섞이면
	// "이 차이가 PBR 때문인가 머티리얼 때문인가"를 가릴 수 없다.
	// 사다리 1번에서 텍스처를 끄고 음영만 본 것과 같은 이유다.
	//------------------------------------------------------------------
	if (m_PbrOnly)
	{
		m_PbrCamera.Fill(out.camera);

		out.shadow.enabled = false;   // 바닥이 없으니 받을 면이 없다

		// 라이트를 PBR에 맞게 다시 잡는다.
		//
		// **strength 를 여기서 처음 쓴다 (F6).** PBR의 스페큘러 로브는
		// 거칠기가 낮으면 매우 좁고 밝아서, 색을 1 이하로 유지한 채
		// 밝기만 올릴 수단이 필요하다. Blinn-Phong 쪽은 strength 1.0
		// 기본값이라 사다리 1~6 결과가 바뀌지 않는다.
		out.lights.clear();
		out.globalAmbient = SrgbColor(0.10f, 0.11f, 0.14f);

		ys::LightData key;
		key.type = ys::LightType::Directional;
		key.direction = { -0.5f, -0.6f, 0.62f };
		key.diffuse = SrgbColor(1.0f, 0.96f, 0.90f);
		key.ambient = SrgbColor(0.12f, 0.13f, 0.16f);
		key.specular = SrgbColor(1.0f, 1.0f, 1.0f);
		key.strength = 3.0f;
		out.lights.push_back(key);

		ys::LightData fill;
		fill.type = ys::LightType::Point;
		fill.position = { -2.2f, 1.0f, -2.0f };
		fill.diffuse = SrgbColor(0.35f, 0.55f, 1.0f);
		fill.ambient = { 0.0f, 0.0f, 0.0f, 1.0f };
		fill.range = 12.0f;
		fill.attenuation0 = 1.0f;
		fill.attenuation1 = 0.15f;
		fill.attenuation2 = 0.03f;
		fill.strength = 4.0f;
		out.lights.push_back(fill);

		out.camera.exposure = 1.0f;

		m_FrameMaterials.clear();
		m_FrameMaterials.reserve(1);

		ys::Material material = m_PbrMaterial;

		if (m_PbrTexturesEnabled && m_HasPbrTextures)
		{
			material.diffuseTexture = m_PbrAlbedoTex.GetSRV();
			material.metallicTexture = m_PbrMetallicTex.GetSRV();
			material.roughnessTexture = m_PbrRoughnessTex.GetSRV();
			material.aoTexture = m_PbrAOTex.GetSRV();

			// 텍스처가 baseColor를 정하므로 틴트는 흰색으로 둔다.
			material.diffuse = { 1.0f, 1.0f, 1.0f, 1.0f };

			if (m_NormalMapEnabled) material.normalTexture = m_PbrNormalTex.GetSRV();
		}
		else
		{
			// 텍스처 없이 상수 metallic/roughness 로 돈다.
			// 이 경로가 있어야 저장소에 커밋 가능한 골든이 나온다 (C4).
			material.metallic = m_PbrMetallic;
			material.roughness = m_PbrRoughnessValue;
		}

		m_FrameMaterials.push_back(material);

		ys::RenderItem sphere;
		sphere.mesh = m_Sphere.get();
		sphere.material = &m_FrameMaterials.back();
		sphere.subsetIndex = 0;
		XMStoreFloat4x4(&sphere.world, XMMatrixIdentity());
		opaque.push_back(sphere);

		return;
	}

	if (m_AssetOnly && m_AssetModel.IsValid())
	{
		m_AssetCamera.Fill(out.camera);

		// 조명을 다시 잡는다. 절차적 씬의 점광은 그 씬 규모(반경 12)에
		// 맞춰 둔 것이라, 높이 2단위인 모델에는 너무 가깝고 밝다.
		// 그대로 두면 확산광 합이 1을 넘겨 saturate에 걸리고,
		// 텍스처가 붙어 있어도 하얗게 날아간다.
		//
		// 근본 해결은 톤매핑이다(계획서 3장 Must, 설계 노트 6.1).
		// 지금은 조명을 모델 규모에 맞추는 것으로 둔다.
		// 노출은 씬이 정한다 (D3). 모델 규모가 절차적 씬과 달라 값이 다르다.
		out.camera.exposure = 1.0f;

		out.lights.clear();
		out.globalAmbient = SrgbColor(0.06f, 0.06f, 0.08f);

		ys::LightData key;
		key.type = ys::LightType::Directional;
		key.direction = { -0.45f, -0.75f, 0.5f };
		key.diffuse = SrgbColor(0.85f, 0.83f, 0.78f);
		key.ambient = SrgbColor(0.18f, 0.19f, 0.22f);
		key.specular = SrgbColor(0.35f, 0.35f, 0.35f);
		out.lights.push_back(key);

		const auto& subsets = m_AssetModel.mesh->GetSubsets();

		// 노말맵 on/off 를 프레임 서술 단계에서 가른다.
		// 머티리얼 원본을 고치지 않는 이유는 BuildFrame이 const이기도 하고,
		// 렌더러 입장에서 "노말맵이 없는 머티리얼"과 구분되지 않아야 하기 때문이다.
		m_FrameMaterials.clear();
		m_FrameMaterials.reserve(subsets.size());

		for (uint32_t s = 0; s < static_cast<uint32_t>(subsets.size()); ++s)
		{
			if (s >= m_AssetModel.materials.size()) continue;

			ys::Material material = m_AssetModel.materials[s];
			if (!m_NormalMapEnabled) material.normalTexture = nullptr;
			m_FrameMaterials.push_back(material);

			ys::RenderItem item;
			item.mesh = m_AssetModel.mesh.get();
			item.subsetIndex = s;
			item.material = &m_FrameMaterials.back();

			// 인스턴스가 있으면 그것을, 없으면 항등을 쓴다.
			if (s < m_AssetModel.instances.size())
			{
				item.world = m_AssetModel.instances[s];
			}
			else
			{
				XMStoreFloat4x4(&item.world, XMMatrixIdentity());
			}

			opaque.push_back(item);
		}

		return;
	}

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

	//------------------------------------------------------------------
	// 반투명 패널 (사다리 4번)
	//
	// 카메라에서 먼 것부터 z 를 크게 잡는다. RenderItem을 넣는 순서는
	// 일부러 거리 순이 아니게 둔다 — 정렬을 끄면 순서가 틀리는 게
	// 그대로 드러나야 한다.
	//------------------------------------------------------------------
	if (m_TransparentEnabled && m_Panel)
	{
		auto& transparent = out.Items(ys::RenderLayer::Transparent);

		// z, x 를 짝지어 대각선으로 늘어놓는다. 겹치는 영역이 생겨야
		// 블렌딩 순서가 눈에 보인다.
		const float placement[kPanels][2] = {
			{  1.2f, -1.1f },   // 가까움
			{  3.4f, -0.4f },
			{  5.6f,  0.3f },
			{  7.8f,  1.0f },   // 멀다
		};

		// 순서를 섞어서 넣는다. 정렬이 있으면 결과가 같아야 하고,
		// 없으면 달라야 한다.
		const int insertOrder[kPanels] = { 2, 0, 3, 1 };

		for (int k = 0; k < kPanels; ++k)
		{
			const int i = insertOrder[k];

			m_FrameMaterials.push_back(m_PanelMaterial[i]);

			ys::RenderItem panel;
			panel.mesh = m_Panel.get();
			panel.material = &m_FrameMaterials.back();
			XMStoreFloat4x4(&panel.world,
				XMMatrixTranslation(placement[i][1], 0.0f, placement[i][0]));

			transparent.push_back(panel);
		}
	}

}

bool DemoScene::LoadPbrTextures(Device& device, const std::wstring& assetRoot)
{
	// Data/PBR/Sphere 에서 에셋 루트로 복사해 둔 것들이다 (F5 — 분리 3장).
	const std::wstring dir = assetRoot + L"\\PbrSphere\\";

	// baseColor 만 sRGB 다. metallic / roughness / AO / normal 은
	// **색이 아니라 데이터**라 sRGB로 디코드하면 값이 왜곡된다.
	// 사다리 3번에서 노말맵에 대해 같은 판단을 했다 (설계 노트 8.5).
	const bool ok =
		SUCCEEDED(m_PbrAlbedoTex.LoadFromFile(device, (dir + L"sphere_Base_Color.png").c_str(), true)) &&
		SUCCEEDED(m_PbrNormalTex.LoadFromFile(device, (dir + L"sphere_Normal.png").c_str(), false)) &&
		SUCCEEDED(m_PbrMetallicTex.LoadFromFile(device, (dir + L"sphere_Metallic.png").c_str(), false)) &&
		SUCCEEDED(m_PbrRoughnessTex.LoadFromFile(device, (dir + L"sphere_Roughness.png").c_str(), false)) &&
		SUCCEEDED(m_PbrAOTex.LoadFromFile(device, (dir + L"sphere_Mixed_AO.png").c_str(), false));

	m_HasPbrTextures = ok;
	return ok;
}

bool DemoScene::LoadAssetModel(Device& device, const std::wstring& assetRoot,
                               const std::string& name)
{
	m_AssetLoader.Init(device, assetRoot);

	if (!m_AssetLoader.LoadModel(name, m_AssetModel))
	{
		m_AssetError = m_AssetLoader.LastError();
		return false;
	}

	m_AssetError.clear();

	// 모델 단위가 제각각이라 카메라를 추측으로 잡으면 안 된다.
	// 처음에 100단위로 가정했는데 Dwarf는 높이 2.0 단위였고, 화면에
	// 몇 픽셀로만 찍혔다. 파일에 들어 있는 AABB로 자동 맞춘다.
	const XMFLOAT3 center = m_AssetModel.Center();
	const float radius = m_AssetModel.Radius();

	// 바운딩 구가 시야에 꽉 차는 거리 + 여유.
	const float fovY = XM_PIDIV4;
	const float distance = (radius / tanf(fovY * 0.5f)) * 1.6f;

	m_AssetCamera.LookAt(
		{ center.x + distance * 0.45f, center.y + radius * 0.5f, center.z - distance },
		center,
		{ 0.0f, 1.0f, 0.0f });

	// near/far도 모델 크기에 비례시킨다. 고정값이면 z-fighting이나 클리핑이 난다.
	m_AssetCamera.SetPerspective(fovY, 1280.0f / 720.0f,
	                             radius * 0.01f, distance + radius * 4.0f);

	return true;
}
