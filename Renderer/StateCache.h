#pragma once

// 스테이트 오브젝트 캐시 + 중복 바인딩 제거.
//
// 계획서 8장의 "스테이트 오브젝트 캐싱 — 블렌드·래스터라이저·뎁스스텐실
// 재사용, 중복 바인딩 제거" 항목이다.
//
// 두 가지를 한다.
//   1) 같은 서술로 스테이트를 두 번 만들지 않는다
//   2) 이미 물려 있는 스테이트를 다시 물리지 않는다
//
// Triworld는 g_BState[] / g_DSState[] / g_RState[] 전역 배열에 미리 만들어
// 두고 인덱스로 골랐다. 종류가 고정이면 잘 도는 방식이지만, 패스마다
// 필요한 조합이 늘어나면 배열과 enum을 계속 손대야 한다.
// 서술로 요청하면 그럴 일이 없다.
//
// 스테이트 종류는 실제로 20개를 넘지 않는다. 해시맵 대신 선형 탐색 +
// memcmp 로 둔다 — 이 규모에서는 그게 더 빠르고 코드도 짧다.

#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

namespace ys
{
	class StateCache
	{
	public:
		void Init(ID3D11Device* device) { m_Device = device; }
		void Release();

		// 서술로 요청한다. 같은 서술이면 같은 객체가 돌아온다.
		ID3D11SamplerState*      GetSampler(const D3D11_SAMPLER_DESC& desc);
		ID3D11BlendState*        GetBlend(const D3D11_BLEND_DESC& desc);
		ID3D11RasterizerState*   GetRasterizer(const D3D11_RASTERIZER_DESC& desc);
		ID3D11DepthStencilState* GetDepthStencil(const D3D11_DEPTH_STENCIL_DESC& desc);

		// 이미 물려 있으면 건너뛴다.
		void BindSampler(ID3D11DeviceContext* dxdc, UINT slot, ID3D11SamplerState* state);
		void BindBlend(ID3D11DeviceContext* dxdc, ID3D11BlendState* state);
		void BindRasterizer(ID3D11DeviceContext* dxdc, ID3D11RasterizerState* state);
		void BindDepthStencil(ID3D11DeviceContext* dxdc, ID3D11DepthStencilState* state, UINT stencilRef = 0);

		// 파이프라인이 렌더 타겟을 바꾸는 등 외부에서 상태를 건드렸을 때.
		// 캐시가 실제 상태와 어긋나지 않게 초기화한다.
		void ResetBindings();

		//--------------------------------------------------------------
		// 자주 쓰는 조합. Triworld의 enum 상수에 대응한다.
		//--------------------------------------------------------------
		static D3D11_SAMPLER_DESC SamplerLinearWrap();
		static D3D11_SAMPLER_DESC SamplerAnisotropicWrap(UINT maxAnisotropy = 16);
		static D3D11_SAMPLER_DESC SamplerPointWrap();
		static D3D11_SAMPLER_DESC SamplerLinearClamp();

		// 그림자용. 수동 비교 경로와 하드웨어 PCF 경로가 서로 다른 샘플러를 쓴다.
		static D3D11_SAMPLER_DESC SamplerShadowPoint();
		static D3D11_SAMPLER_DESC SamplerShadowCompare();

		static D3D11_RASTERIZER_DESC RasterSolidBackCull();
		static D3D11_RASTERIZER_DESC RasterWireframe();

		static D3D11_DEPTH_STENCIL_DESC DepthDefault();
		static D3D11_DEPTH_STENCIL_DESC DepthReadOnly();
		static D3D11_DEPTH_STENCIL_DESC DepthOff();

		static D3D11_BLEND_DESC BlendOpaque();
		static D3D11_BLEND_DESC BlendAlpha();
		static D3D11_BLEND_DESC BlendAdditive();

		//--------------------------------------------------------------
		// 계측. 캐싱이 실제로 먹는지 수치로 봐야 한다.
		//--------------------------------------------------------------
		struct Stats
		{
			uint32_t created = 0;          // 실제로 만든 스테이트 수
			uint32_t reused = 0;           // 캐시 적중
			uint32_t bindCalls = 0;        // Bind* 호출 횟수
			uint32_t bindsSkipped = 0;     // 이미 물려 있어 건너뛴 횟수
		};

		const Stats& GetStats() const { return m_Stats; }
		void ResetStats() { m_Stats = Stats{}; }

	private:
		template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

		template <typename Desc, typename State>
		struct Entry
		{
			Desc          desc;
			ComPtr<State> state;
		};

		ID3D11Device* m_Device = nullptr;

		std::vector<Entry<D3D11_SAMPLER_DESC, ID3D11SamplerState>>            m_Samplers;
		std::vector<Entry<D3D11_BLEND_DESC, ID3D11BlendState>>                m_Blends;
		std::vector<Entry<D3D11_RASTERIZER_DESC, ID3D11RasterizerState>>      m_Rasterizers;
		std::vector<Entry<D3D11_DEPTH_STENCIL_DESC, ID3D11DepthStencilState>> m_DepthStencils;

		static constexpr UINT kMaxSamplerSlots = 8;

		ID3D11SamplerState*      m_BoundSamplers[kMaxSamplerSlots] = {};
		ID3D11BlendState*        m_BoundBlend = nullptr;
		ID3D11RasterizerState*   m_BoundRasterizer = nullptr;
		ID3D11DepthStencilState* m_BoundDepthStencil = nullptr;
		UINT                     m_BoundStencilRef = 0;

		Stats m_Stats;
	};
}
