#include "StateCache.h"

#include <cstring>

namespace ys
{
	namespace
	{
		// 서술은 POD라 바이트 비교로 충분하다.
		// 다만 패딩이 쓰레기면 같은 서술도 다르게 잡히므로,
		// 호출부는 반드시 {} 로 영초기화한 뒤 채워야 한다.
		template <typename Desc>
		bool SameDesc(const Desc& a, const Desc& b)
		{
			return std::memcmp(&a, &b, sizeof(Desc)) == 0;
		}

		template <typename Container, typename Desc, typename Create>
		auto FindOrCreate(Container& container, const Desc& desc,
		                  StateCache::Stats& stats, Create create) -> decltype(container[0].state.Get())
		{
			for (auto& entry : container)
			{
				if (SameDesc(entry.desc, desc))
				{
					++stats.reused;
					return entry.state.Get();
				}
			}

			typename Container::value_type entry;
			entry.desc = desc;

			if (FAILED(create(&desc, entry.state.GetAddressOf())))
			{
				return nullptr;
			}

			++stats.created;
			container.push_back(entry);
			return container.back().state.Get();
		}
	}

	void StateCache::Release()
	{
		m_Samplers.clear();
		m_Blends.clear();
		m_Rasterizers.clear();
		m_DepthStencils.clear();
		ResetBindings();
	}

	ID3D11SamplerState* StateCache::GetSampler(const D3D11_SAMPLER_DESC& desc)
	{
		if (!m_Device) return nullptr;

		return FindOrCreate(m_Samplers, desc, m_Stats,
			[this](const D3D11_SAMPLER_DESC* d, ID3D11SamplerState** out)
			{
				return m_Device->CreateSamplerState(d, out);
			});
	}

	ID3D11BlendState* StateCache::GetBlend(const D3D11_BLEND_DESC& desc)
	{
		if (!m_Device) return nullptr;

		return FindOrCreate(m_Blends, desc, m_Stats,
			[this](const D3D11_BLEND_DESC* d, ID3D11BlendState** out)
			{
				return m_Device->CreateBlendState(d, out);
			});
	}

	ID3D11RasterizerState* StateCache::GetRasterizer(const D3D11_RASTERIZER_DESC& desc)
	{
		if (!m_Device) return nullptr;

		return FindOrCreate(m_Rasterizers, desc, m_Stats,
			[this](const D3D11_RASTERIZER_DESC* d, ID3D11RasterizerState** out)
			{
				return m_Device->CreateRasterizerState(d, out);
			});
	}

	ID3D11DepthStencilState* StateCache::GetDepthStencil(const D3D11_DEPTH_STENCIL_DESC& desc)
	{
		if (!m_Device) return nullptr;

		return FindOrCreate(m_DepthStencils, desc, m_Stats,
			[this](const D3D11_DEPTH_STENCIL_DESC* d, ID3D11DepthStencilState** out)
			{
				return m_Device->CreateDepthStencilState(d, out);
			});
	}

	void StateCache::BindSampler(ID3D11DeviceContext* dxdc, UINT slot, ID3D11SamplerState* state)
	{
		if (!dxdc || slot >= kMaxSamplerSlots) return;

		++m_Stats.bindCalls;

		if (m_BoundSamplers[slot] == state)
		{
			++m_Stats.bindsSkipped;
			return;
		}

		dxdc->PSSetSamplers(slot, 1, &state);
		m_BoundSamplers[slot] = state;
	}

	void StateCache::BindBlend(ID3D11DeviceContext* dxdc, ID3D11BlendState* state)
	{
		if (!dxdc) return;

		++m_Stats.bindCalls;

		if (m_BoundBlend == state)
		{
			++m_Stats.bindsSkipped;
			return;
		}

		const FLOAT factor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		dxdc->OMSetBlendState(state, factor, 0xFFFFFFFF);
		m_BoundBlend = state;
	}

	void StateCache::BindRasterizer(ID3D11DeviceContext* dxdc, ID3D11RasterizerState* state)
	{
		if (!dxdc) return;

		++m_Stats.bindCalls;

		if (m_BoundRasterizer == state)
		{
			++m_Stats.bindsSkipped;
			return;
		}

		dxdc->RSSetState(state);
		m_BoundRasterizer = state;
	}

	void StateCache::BindDepthStencil(ID3D11DeviceContext* dxdc,
	                                  ID3D11DepthStencilState* state, UINT stencilRef)
	{
		if (!dxdc) return;

		++m_Stats.bindCalls;

		if (m_BoundDepthStencil == state && m_BoundStencilRef == stencilRef)
		{
			++m_Stats.bindsSkipped;
			return;
		}

		dxdc->OMSetDepthStencilState(state, stencilRef);
		m_BoundDepthStencil = state;
		m_BoundStencilRef = stencilRef;
	}

	void StateCache::ResetBindings()
	{
		for (UINT i = 0; i < kMaxSamplerSlots; ++i)
		{
			m_BoundSamplers[i] = nullptr;
		}

		m_BoundBlend = nullptr;
		m_BoundRasterizer = nullptr;
		m_BoundDepthStencil = nullptr;
		m_BoundStencilRef = 0;
	}

	//------------------------------------------------------------------
	// 프리셋
	//------------------------------------------------------------------
	D3D11_SAMPLER_DESC StateCache::SamplerLinearWrap()
	{
		D3D11_SAMPLER_DESC d{};
		d.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
		d.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
		d.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
		d.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
		d.ComparisonFunc = D3D11_COMPARISON_NEVER;
		d.MaxAnisotropy = 1;
		d.MinLOD = 0.0f;
		d.MaxLOD = D3D11_FLOAT32_MAX;
		return d;
	}

	D3D11_SAMPLER_DESC StateCache::SamplerAnisotropicWrap(UINT maxAnisotropy)
	{
		D3D11_SAMPLER_DESC d = SamplerLinearWrap();
		d.Filter = D3D11_FILTER_ANISOTROPIC;
		d.MaxAnisotropy = maxAnisotropy;
		return d;
	}

	D3D11_SAMPLER_DESC StateCache::SamplerPointWrap()
	{
		D3D11_SAMPLER_DESC d = SamplerLinearWrap();
		d.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
		return d;
	}

	D3D11_SAMPLER_DESC StateCache::SamplerLinearClamp()
	{
		D3D11_SAMPLER_DESC d = SamplerLinearWrap();
		d.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
		d.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
		d.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		return d;
	}

	D3D11_SAMPLER_DESC StateCache::SamplerShadowPoint()
	{
		// 수동 비교 경로용. 깊이값을 **그대로** 읽어야 하므로 선형 보간을
		// 걸면 안 된다 — 두 깊이의 평균은 아무 의미 없는 깊이다.
		// (그림자 경계에서 없는 표면의 깊이가 만들어져 아티팩트가 된다.
		//  하드웨어 PCF가 이기는 이유가 정확히 이것이다 — 그쪽은 비교를
		//  먼저 하고 그 결과(0/1)를 보간하므로 평균이 의미를 가진다.)
		D3D11_SAMPLER_DESC d = SamplerLinearClamp();
		d.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
		return d;
	}

	D3D11_SAMPLER_DESC StateCache::SamplerShadowCompare()
	{
		// 하드웨어 PCF용 비교 샘플러 (HLSL SamplerComparisonState).
		// COMPARISON 필터는 "샘플 후 보간"이 아니라 "비교 후 보간"이라,
		// 한 번의 SampleCmpLevelZero가 2x2 비교 결과의 이중선형 평균을 준다.
		//
		// 경계 밖은 1.0(그림자 없음)이 되게 BORDER + 흰색으로 둔다.
		// CLAMP로 두면 맵 가장자리 깊이가 밖으로 무한히 늘어나 지평선까지
		// 그림자가 끌린다.
		D3D11_SAMPLER_DESC d{};
		d.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
		d.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
		d.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
		d.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
		d.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
		d.BorderColor[0] = 1.0f;
		d.BorderColor[1] = 1.0f;
		d.BorderColor[2] = 1.0f;
		d.BorderColor[3] = 1.0f;
		d.MinLOD = 0.0f;
		d.MaxLOD = D3D11_FLOAT32_MAX;
		return d;
	}

	D3D11_RASTERIZER_DESC StateCache::RasterSolidBackCull()
	{
		D3D11_RASTERIZER_DESC d{};
		d.FillMode = D3D11_FILL_SOLID;
		d.CullMode = D3D11_CULL_BACK;
		d.FrontCounterClockwise = FALSE;
		d.DepthClipEnable = TRUE;
		return d;
	}

	D3D11_RASTERIZER_DESC StateCache::RasterWireframe()
	{
		D3D11_RASTERIZER_DESC d = RasterSolidBackCull();
		d.FillMode = D3D11_FILL_WIREFRAME;
		d.CullMode = D3D11_CULL_NONE;
		return d;
	}

	D3D11_DEPTH_STENCIL_DESC StateCache::DepthDefault()
	{
		D3D11_DEPTH_STENCIL_DESC d{};
		d.DepthEnable = TRUE;
		d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
		d.DepthFunc = D3D11_COMPARISON_LESS;
		return d;
	}

	D3D11_DEPTH_STENCIL_DESC StateCache::DepthReadOnly()
	{
		D3D11_DEPTH_STENCIL_DESC d = DepthDefault();
		d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
		return d;
	}

	D3D11_DEPTH_STENCIL_DESC StateCache::DepthOff()
	{
		D3D11_DEPTH_STENCIL_DESC d{};
		d.DepthEnable = FALSE;
		d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
		d.DepthFunc = D3D11_COMPARISON_ALWAYS;
		return d;
	}

	D3D11_BLEND_DESC StateCache::BlendOpaque()
	{
		D3D11_BLEND_DESC d{};
		d.RenderTarget[0].BlendEnable = FALSE;
		d.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		return d;
	}

	D3D11_BLEND_DESC StateCache::BlendAlpha()
	{
		D3D11_BLEND_DESC d{};
		d.RenderTarget[0].BlendEnable = TRUE;
		d.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
		d.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
		d.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
		d.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
		d.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
		d.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
		d.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		return d;
	}

	D3D11_BLEND_DESC StateCache::BlendAdditive()
	{
		D3D11_BLEND_DESC d = BlendAlpha();
		d.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
		return d;
	}
}
