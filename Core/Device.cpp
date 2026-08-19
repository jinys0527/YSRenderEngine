#include "Device.h"

using Microsoft::WRL::ComPtr;

HRESULT Device::Init(HWND hwnd, UINT width, UINT height, bool useWarp)
{
	m_Width = width;
	m_Height = height;
	m_IsWarp = useWarp;

	HRESULT hr = CreateDeviceSwapChain(hwnd, width, height, useWarp);
	if (FAILED(hr)) return hr;

	hr = CreateRenderTarget();
	if (FAILED(hr)) return hr;

	hr = CreateDepthStencil(width, height);
	if (FAILED(hr)) return hr;

	m_Context->OMSetRenderTargets(1, m_RTView.GetAddressOf(), m_DSView.Get());
	SetViewport(width, height);

	return S_OK;
}

void Device::Release()
{
	if (m_Context) m_Context->ClearState();

	m_DSView.Reset();
	m_DSBuffer.Reset();
	m_RTView.Reset();
	m_SwapChain.Reset();
	m_Context.Reset();
	m_Device.Reset();
}

void Device::Clear(const float color[4])
{
	m_Context->ClearRenderTargetView(m_RTView.Get(), color);
	m_Context->ClearDepthStencilView(m_DSView.Get(),
	                                 D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
}

void Device::Present()
{
	m_SwapChain->Present(1, 0);		// VSync On
}

HRESULT Device::CreateDeviceSwapChain(HWND hwnd, UINT width, UINT height, bool useWarp)
{
	UINT flags = 0;
#ifdef _DEBUG
	flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

	DXGI_SWAP_CHAIN_DESC sd = {};
	sd.Windowed                         = TRUE;
	sd.OutputWindow                     = hwnd;
	sd.BufferCount                      = 1;
	sd.BufferDesc.Width                 = width;
	sd.BufferDesc.Height                = height;
	sd.BufferDesc.Format                = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.BufferDesc.RefreshRate.Numerator = 60;
	sd.BufferDesc.RefreshRate.Denominator = 1;
	sd.BufferUsage                      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.SwapEffect                       = DXGI_SWAP_EFFECT_DISCARD;
	sd.SampleDesc.Count                 = 1;
	sd.SampleDesc.Quality               = 0;

	D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;

	return D3D11CreateDeviceAndSwapChain(
		nullptr,
		useWarp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
		nullptr, flags,
		&level, 1, D3D11_SDK_VERSION,
		&sd, &m_SwapChain, &m_Device, nullptr, &m_Context);
}

HRESULT Device::CreateRenderTarget()
{
	ComPtr<ID3D11Texture2D> backBuffer;
	HRESULT hr = m_SwapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
	if (FAILED(hr)) return hr;

	return m_Device->CreateRenderTargetView(backBuffer.Get(), nullptr, &m_RTView);
}

HRESULT Device::CreateDepthStencil(UINT width, UINT height)
{
	D3D11_TEXTURE2D_DESC td = {};
	td.Width              = width;
	td.Height             = height;
	td.MipLevels          = 1;
	td.ArraySize          = 1;
	td.Format             = DXGI_FORMAT_D24_UNORM_S8_UINT;
	td.SampleDesc.Count   = 1;
	td.SampleDesc.Quality = 0;
	td.Usage              = D3D11_USAGE_DEFAULT;
	td.BindFlags          = D3D11_BIND_DEPTH_STENCIL;

	HRESULT hr = m_Device->CreateTexture2D(&td, nullptr, &m_DSBuffer);
	if (FAILED(hr)) return hr;

	D3D11_DEPTH_STENCIL_VIEW_DESC dd = {};
	dd.Format             = td.Format;
	dd.ViewDimension      = D3D11_DSV_DIMENSION_TEXTURE2D;
	dd.Texture2D.MipSlice = 0;

	return m_Device->CreateDepthStencilView(m_DSBuffer.Get(), &dd, &m_DSView);
}

void Device::SetViewport(UINT width, UINT height)
{
	D3D11_VIEWPORT vp = {};
	vp.Width    = static_cast<FLOAT>(width);
	vp.Height   = static_cast<FLOAT>(height);
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;

	m_Context->RSSetViewports(1, &vp);
}

HRESULT Device::CreateVertexBuffer(const void* data, UINT size, ID3D11Buffer** ppVB)
{
	D3D11_BUFFER_DESC bd = {};
	bd.Usage     = D3D11_USAGE_DEFAULT;
	bd.ByteWidth = size;
	bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

	D3D11_SUBRESOURCE_DATA sd = {};
	sd.pSysMem = data;

	return m_Device->CreateBuffer(&bd, &sd, ppVB);
}

HRESULT Device::CreateIndexBuffer(const void* data, UINT size, ID3D11Buffer** ppIB)
{
	D3D11_BUFFER_DESC bd = {};
	bd.Usage     = D3D11_USAGE_DEFAULT;
	bd.ByteWidth = size;
	bd.BindFlags = D3D11_BIND_INDEX_BUFFER;

	D3D11_SUBRESOURCE_DATA sd = {};
	sd.pSysMem = data;

	return m_Device->CreateBuffer(&bd, &sd, ppIB);
}

HRESULT Device::CreateConstantBuffer(UINT size, ID3D11Buffer** ppCB)
{
	D3D11_BUFFER_DESC bd = {};
	bd.Usage     = D3D11_USAGE_DEFAULT;
	bd.ByteWidth = (size + 15) & ~15u;		// 상수버퍼는 16바이트 배수 필수
	bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

	return m_Device->CreateBuffer(&bd, nullptr, ppCB);
}

void Device::UpdateBuffer(ID3D11Buffer* buf, const void* data, UINT size)
{
	m_Context->UpdateSubresource(buf, 0, nullptr, data, size, 0);
}

HRESULT Device::CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* desc, UINT num,
                                  ID3DBlob* vsCode, ID3D11InputLayout** ppLayout)
{
	return m_Device->CreateInputLayout(desc, num,
	                                   vsCode->GetBufferPointer(), vsCode->GetBufferSize(),
	                                   ppLayout);
}

HRESULT Device::GetBackbufferTexture(ID3D11Texture2D** ppTexture) const
{
	if (!ppTexture || !m_SwapChain)
	{
		return E_INVALIDARG;
	}

	return m_SwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(ppTexture));
}
