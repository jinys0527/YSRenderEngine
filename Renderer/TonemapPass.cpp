#include "TonemapPass.h"

#include "Device.h"
#include "ResourceRegistry.h"

namespace ys
{
	HRESULT TonemapPass::Init(Device& device, StateCache& states, const wchar_t* shaderPath)
	{
		m_States = &states;

		HRESULT hr = m_VS.Load(device.GetDevice(), shaderPath);
		if (FAILED(hr)) return hr;

		hr = m_PS.Load(device.GetDevice(), shaderPath);
		if (FAILED(hr)) return hr;

		// 상태는 캐시를 거친다. 한 곳이라도 직접 바꾸면 캐시가 실제 상태와
		// 어긋나서 패스마다 리셋할 수밖에 없어진다 (설계 노트 3.3).
		m_Sampler = states.GetSampler(StateCache::SamplerLinearClamp());
		m_DepthOff = states.GetDepthStencil(StateCache::DepthOff());
		m_BlendOpaque = states.GetBlend(StateCache::BlendOpaque());
		m_Raster = states.GetRasterizer(StateCache::RasterSolidBackCull());

		if (!m_Sampler || !m_DepthOff || !m_BlendOpaque || !m_Raster)
		{
			return E_FAIL;
		}

		return device.CreateConstantBuffer(sizeof(cbTonemap), m_CB.ReleaseAndGetAddressOf());
	}

	void TonemapPass::Setup(PassBuilder& builder)
	{
		builder.Read(m_Source, 0);
		builder.Write(m_Target);
	}

	void TonemapPass::Execute(const PassContext& ctx)
	{
		ID3D11DeviceContext* dxdc = ctx.dxdc;

		// SceneColor 는 파이프라인이 슬롯 0에 이미 물려놨다 (Setup의 Read 선언).
		if (m_States)
		{
			m_States->BindSampler(dxdc, 0, m_Sampler);
			m_States->BindDepthStencil(dxdc, m_DepthOff);
			m_States->BindBlend(dxdc, m_BlendOpaque);
			m_States->BindRasterizer(dxdc, m_Raster);
		}

		cbTonemap cb{};
		cb.exposure = m_Frame ? m_Frame->camera.exposure : 1.0f;
		dxdc->UpdateSubresource(m_CB.Get(), 0, nullptr, &cb, 0, 0);
		dxdc->PSSetConstantBuffers(0, 1, m_CB.GetAddressOf());

		// 정점 버퍼 없이 SV_VertexID 로 풀스크린 삼각형을 만든다.
		ID3D11Buffer* nullVB = nullptr;
		UINT stride = 0;
		UINT offset = 0;
		dxdc->IASetVertexBuffers(0, 1, &nullVB, &stride, &offset);
		dxdc->IASetInputLayout(nullptr);
		dxdc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		m_VS.Bind(dxdc);
		m_PS.Bind(dxdc);

		dxdc->Draw(3, 0);
	}
}
