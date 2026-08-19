#include "DemoPasses.h"

#include "Device.h"

namespace
{
	struct Vertex
	{
		float pos[3];
		float color[4];
	};
}

HRESULT TrianglePass::Init(Device& device)
{
	HRESULT hr = m_VS.Load(device.GetDevice(), L"..\\..\\App\\Shaders\\Triangle.hlsl");
	if (FAILED(hr)) return hr;

	hr = m_PS.Load(device.GetDevice(), L"..\\..\\App\\Shaders\\Triangle.hlsl");
	if (FAILED(hr)) return hr;

	const Vertex vertices[] =
	{
		{ {  0.0f,  0.5f, 0.5f }, { 1, 0, 0, 1 } },
		{ {  0.5f, -0.5f, 0.5f }, { 0, 1, 0, 1 } },
		{ { -0.5f, -0.5f, 0.5f }, { 0, 0, 1, 1 } },
	};

	hr = device.CreateVertexBuffer(vertices, sizeof(vertices), m_VB.GetAddressOf());
	if (FAILED(hr)) return hr;

	const D3D11_INPUT_ELEMENT_DESC layoutDesc[] =
	{
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
	};

	return device.CreateInputLayout(layoutDesc, _countof(layoutDesc),
	                                m_VS.GetCode(), m_Layout.GetAddressOf());
}

void TrianglePass::Execute(const ys::PassContext& ctx)
{
	ID3D11DeviceContext* dxdc = ctx.dxdc;

	// 렌더 타겟·뷰포트·클리어는 파이프라인이 Setup 선언대로 이미 끝냈다.
	UINT stride = sizeof(Vertex);
	UINT offset = 0;

	dxdc->IASetVertexBuffers(0, 1, m_VB.GetAddressOf(), &stride, &offset);
	dxdc->IASetInputLayout(m_Layout.Get());
	dxdc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	m_VS.Bind(dxdc);
	m_PS.Bind(dxdc);

	dxdc->Draw(3, 0);
}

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
