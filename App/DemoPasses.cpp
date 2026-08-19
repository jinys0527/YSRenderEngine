#include "DemoPasses.h"

#include "Device.h"

HRESULT BlitPass::Init(Device& device)
{
	HRESULT hr = m_VS.Load(device.GetDevice(), L"..\\..\\App\\Shaders\\Blit.hlsl");
	if (FAILED(hr)) return hr;

	hr = m_PS.Load(device.GetDevice(), L"..\\..\\App\\Shaders\\Blit.hlsl");
	if (FAILED(hr)) return hr;

	D3D11_SAMPLER_DESC sd{};
	sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
	sd.MaxLOD = D3D11_FLOAT32_MAX;

	return device.GetDevice()->CreateSamplerState(&sd, m_Sampler.GetAddressOf());
}

void BlitPass::Execute(const ys::PassContext& ctx)
{
	ID3D11DeviceContext* dxdc = ctx.dxdc;

	// SceneColor는 파이프라인이 슬롯 0에 이미 물려놨다 (Setup의 Read 선언).
	dxdc->PSSetSamplers(0, 1, m_Sampler.GetAddressOf());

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
