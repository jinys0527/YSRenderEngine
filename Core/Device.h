#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#pragma comment(lib, "d3d11")

class Device
{
public:
	HRESULT Init(HWND hwnd, UINT width, UINT height);
	void    Release();

	void Clear(const float color[4]);
	void Present();

	ID3D11Device*        GetDevice()  const { return m_Device.Get(); }
	ID3D11DeviceContext* GetContext() const { return m_Context.Get(); }

	// 백버퍼 뷰. ResourceRegistry가 참조로 들고 간다(소유하지 않음).
	Microsoft::WRL::ComPtr<ID3D11RenderTargetView> GetBackbufferRTV() const { return m_RTView; }
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> GetBackbufferDSV() const { return m_DSView; }

	UINT GetWidth()  const { return m_Width; }
	UINT GetHeight() const { return m_Height; }

	HRESULT CreateVertexBuffer(const void* data, UINT size, ID3D11Buffer** ppVB);
	HRESULT CreateIndexBuffer(const void* data, UINT size, ID3D11Buffer** ppIB);
	HRESULT CreateConstantBuffer(UINT size, ID3D11Buffer** ppCB);
	void    UpdateBuffer(ID3D11Buffer* buf, const void* data, UINT size);
	HRESULT CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* desc, UINT num,
	                          ID3DBlob* vsCode, ID3D11InputLayout** ppLayout);

private:
	HRESULT CreateDeviceSwapChain(HWND hwnd, UINT width, UINT height);
	HRESULT CreateRenderTarget();
	HRESULT CreateDepthStencil(UINT width, UINT height);
	void    SetViewport(UINT width, UINT height);

	Microsoft::WRL::ComPtr<ID3D11Device>           m_Device;
	Microsoft::WRL::ComPtr<ID3D11DeviceContext>    m_Context;
	Microsoft::WRL::ComPtr<IDXGISwapChain>         m_SwapChain;
	Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_RTView;
	Microsoft::WRL::ComPtr<ID3D11Texture2D>        m_DSBuffer;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_DSView;

	UINT m_Width = 0;
	UINT m_Height = 0;
};
