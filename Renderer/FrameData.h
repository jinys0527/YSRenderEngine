#pragma once

// 한 프레임을 렌더러에게 서술하는 자료구조.
//
// 렌더러는 씬 그래프를 걸어 다니지 않는다. "이 카메라로 이 목록을 그려라"만
// 받는다. 4QEngine의 RenderData::FrameData와 같은 발상이고, 그래야 같은
// 파이프라인이 Triworld 데모와 4QEngine 양쪽을 받을 수 있다.
//
// 다만 4QEngine이 넘긴 실수는 되풀이하지 않는다 — 그쪽 FrameData에는
// playerPosition / combatEnemyPositions / currScene 같은 게임 개념이
// 새어 있었다. 여기에는 렌더러가 해석할 수 있는 것만 넣는다.

#include <DirectXMath.h>
#include <vector>

namespace ys
{
	class Mesh;
	class Material;

	struct CameraData
	{
		DirectX::XMFLOAT4X4 view{};
		DirectX::XMFLOAT4X4 proj{};
		DirectX::XMFLOAT4X4 viewProj{};

		DirectX::XMFLOAT3   position{ 0.0f, 0.0f, 0.0f };
		float               nearZ = 1.0f;
		float               farZ = 1000.0f;

		// 톤매핑 전에 곱하는 노출값. 씬이 정한다.
		//
		// 자동 노출로 하지 않는 이유 : 시간적 누적이라 프레임마다 값이 바뀌고
		// 수렴에 시간이 걸린다. 골든 이미지가 결정적이지 않게 된다.
		// 필요해지면 App이 값을 계산해 여기 넣으면 되고 렌더러는 안 바뀐다.
		//
		// 카메라에 두는 이유 : 4QEngine CameraContext에 이미 exposure가 있다.
		// 결과물 B에서 그쪽 FrameData를 받으면 그대로 이어진다.
		float               exposure = 1.0f;
	};

	// Triworld의 LIGHT 구조를 옮긴 것. 조명식을 그대로 유지해야
	// 결과물 A의 "의도된 차이 목록"이 짧아진다.
	enum class LightType : uint32_t
	{
		Directional = 0,
		Point = 1,
		Spot = 2,
	};

	struct LightData
	{
		LightType           type = LightType::Directional;

		DirectX::XMFLOAT3   direction{ 0.0f, -1.0f, 0.0f };
		DirectX::XMFLOAT3   position{ 0.0f, 0.0f, 0.0f };

		DirectX::XMFLOAT4   diffuse{ 1.0f, 1.0f, 1.0f, 1.0f };
		DirectX::XMFLOAT4   ambient{ 0.2f, 0.2f, 0.2f, 1.0f };
		DirectX::XMFLOAT4   specular{ 1.0f, 1.0f, 1.0f, 1.0f };

		float               range = 100.0f;
		float               attenuation0 = 1.0f;
		float               attenuation1 = 0.0f;
		float               attenuation2 = 0.0f;

		// 라디언스에 곱하는 강도 (F6). 원본 g_DirLit.Strength 에 대응한다.
		// 색(diffuse)과 밝기를 나눠 두면 색은 sRGB 감각으로 고르고 밝기만
		// 1을 넘길 수 있다. 기본값 1.0이면 사다리 1~6 결과가 바뀌지 않는다.
		float               strength = 1.0f;

		bool                diffuseOn = true;
		bool                specularOn = true;
	};

	// 그림자 맵이 덮을 영역. 씬이 정한다.
	//
	// **여기가 설계 노트 2.2의 시험대다.** 원본 둘 다 그림자 영역을
	// "플레이어/영웅 위치"로 정했다.
	//
	//   Triworld  : focusW = g_pHero->GetPos()
	//   MRenderer : playerpos = frame.playerPosition   ← FrameData에 들어 있다
	//
	// MRenderer 쪽이 정확히 내가 2.2에서 지적한 누수다 — 렌더러가 "플레이어"를
	// 안다. 그래서 같은 정보를 **렌더러가 해석할 수 있는 말로 번역해서** 받는다.
	// 렌더러 입장에서 필요한 것은 "어디를 중심으로 얼마만큼 덮을까"뿐이고,
	// 그 중심이 플레이어인지 카메라인지 보스인지는 렌더러가 알 이유가 없다.
	//
	// 이것이 2.2에서 예고한 "번역 코드가 App 쪽에 생긴다"는 비용이다.
	// 실제로 App이 focus를 채우는 한 줄이 늘었고, 그 대가로 렌더러는
	// 게임 개념을 모르는 상태를 유지한다.
	struct ShadowSettings
	{
		bool              enabled = true;

		DirectX::XMFLOAT3 focus{ 0.0f, 0.0f, 0.0f };

		// focus를 중심으로 덮을 반경. 라이트 공간에서 잰다.
		// Triworld는 r=10 / rz=40 이었다 (횡으로 좁고 깊이로 길게 —
		// 직교 투영의 near/far 는 넉넉해야 캐스터가 잘리지 않는다).
		float             radiusXY = 10.0f;
		float             radiusZ = 40.0f;

		// 0 = 수동 비교, 1 = 하드웨어 PCF (E2). Triworld에 둘 다 있었다.
		uint32_t          pcfMode = 0;
	};

	enum class RenderLayer : uint32_t
	{
		Opaque = 0,
		Transparent,
		Count
	};

	// 드로우 하나. 메시 전체가 아니라 서브셋 단위다 —
	// 서브셋마다 머티리얼이 다르기 때문이다.
	struct RenderItem
	{
		const Mesh*         mesh = nullptr;
		const Material*     material = nullptr;
		DirectX::XMFLOAT4X4 world{};
		uint32_t            subsetIndex = 0;
	};

	struct FrameData
	{
		CameraData              camera;
		ShadowSettings          shadow;
		std::vector<LightData>  lights;
		DirectX::XMFLOAT4       globalAmbient{ 0.1f, 0.1f, 0.1f, 1.0f };

		std::vector<RenderItem> layers[static_cast<size_t>(RenderLayer::Count)];

		std::vector<RenderItem>& Items(RenderLayer layer)
		{
			return layers[static_cast<size_t>(layer)];
		}

		const std::vector<RenderItem>& Items(RenderLayer layer) const
		{
			return layers[static_cast<size_t>(layer)];
		}

		void Clear()
		{
			lights.clear();
			for (auto& layer : layers) layer.clear();
		}
	};
}
