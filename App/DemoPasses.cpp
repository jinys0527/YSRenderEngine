#include "DemoPasses.h"

#include "Device.h"

HRESULT BlitPass::Init(Device& device, ys::StateCache& states)
{
	m_States = &states;

	HRESULT hr = m_VS.Load(device.GetDevice(), L"..\\..\\App\\Shaders\\Blit.hlsl");
	if (FAILED(hr)) return hr;

	hr = m_PS.Load(device.GetDevice(), L"..\\..\\App\\Shaders\\Blit.hlsl");
	if (FAILED(hr)) return hr;

	// 이 패스도 캐시를 거친다. 한 곳이라도 직접 바꾸면 캐시가 실제 상태와
	// 어긋나서, 패스마다 리셋할 수밖에 없게 된다.
	m_Sampler = states.GetSampler(ys::StateCache::SamplerLinearClamp());
	m_DepthOff = states.GetDepthStencil(ys::StateCache::DepthOff());
	m_BlendOpaque = states.GetBlend(ys::StateCache::BlendOpaque());

	return (m_Sampler && m_DepthOff && m_BlendOpaque) ? S_OK : E_FAIL;
}

void BlitPass::Execute(const ys::PassContext& ctx)
{
	ID3D11DeviceContext* dxdc = ctx.dxdc;

	// SceneColor는 파이프라인이 슬롯 0에 이미 물려놨다 (Setup의 Read 선언).
	if (m_States)
	{
		m_States->BindSampler(dxdc, 0, m_Sampler);
		m_States->BindDepthStencil(dxdc, m_DepthOff);
		m_States->BindBlend(dxdc, m_BlendOpaque);
	}

	// 정점 버퍼 없이 SV_VertexID로 풀스크린 삼각형을 만든다.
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
