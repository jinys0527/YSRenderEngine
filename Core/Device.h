#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#pragma comment(lib, "d3d11")

class Device
{
public:
	// useWarp : 하드웨어 대신 소프트웨어 래스터라이저(WARP)를 쓴다.
	//           느리지만 머신·드라이버에 무관하게 같은 픽셀이 나온다.
	//           골든 이미지의 재현성 문제를 푸는 선택지다.
	HRESULT Init(HWND hwnd, UINT width, UINT height, bool useWarp = false);
	void    Release();

	bool IsWarp() const { return m_IsWarp; }

	void Clear(const float color[4]);
	void Present();

	ID3D11Device*        GetDevice()  const { return m_Device.Get(); }
	ID3D11DeviceContext* GetContext() const { return m_Context.Get(); }

	// 백버퍼 뷰. ResourceRegistry가 참조로 들고 간다(소유하지 않음).
	Microsoft::WRL::ComPtr<ID3D11RenderTargetView> GetBackbufferRTV() const { return m_RTView; }
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> GetBackbufferDSV() const { return m_DSView; }

	// 골든 이미지 캡처용. 스왑체인에서 매번 꺼낸다(캐시하지 않는다).
	HRESULT GetBackbufferTexture(ID3D11Texture2D** ppTexture) const;

	UINT GetWidth()  const { return m_Width; }
	UINT GetHeight() const { return m_Height; }

	HRESULT CreateVertexBuffer(const void* data, UINT size, ID3D11Buffer** ppVB);
	HRESULT CreateIndexBuffer(const void* data, UINT size, ID3D11Buffer** ppIB);
	HRESULT CreateConstantBuffer(UINT size, ID3D11Buffer** ppCB);
	void    UpdateBuffer(ID3D11Buffer* buf, const void* data, UINT size);
	HRESULT CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* desc, UINT num,
	                          ID3DBlob* vsCode, ID3D11InputLayout** ppLayout);

private:
	HRESULT CreateDeviceSwapChain(HWND hwnd, UINT width, UINT height, bool useWarp);
	HRESULT CreateRenderTarget();
	HRESULT CreateDepthStencil(UINT width, UINT height);
	void    SetViewport(UINT width, UINT height);

	Microsoft::WRL::ComPtr<ID3D11Device>           m_Device;
	Microsoft::WRL::ComPtr<ID3D11DeviceContext>    m_Context;
	Microsoft::WRL::ComPtr<IDXGISwapChain>         m_SwapChain;
	Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_RTView;
	Microsoft::WRL::ComPtr<ID3D11Texture2D>        m_DSBuffer;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_DSView;

	bool m_IsWarp = false;

	UINT m_Width = 0;
	UINT m_Height = 0;
};
