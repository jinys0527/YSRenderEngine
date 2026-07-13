#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

HRESULT CompileShader(const wchar_t* path, const char* entry, const char* target, ID3DBlob** ppCode);

class VertexShader
{
public:
	HRESULT Load(ID3D11Device* dev, const wchar_t* path, const char* entry = "VSMain");
	void    Bind(ID3D11DeviceContext* ctx);

	ID3DBlob* GetCode() const { return m_Code.Get(); }

private:
	Microsoft::WRL::ComPtr<ID3D11VertexShader> m_VS;
	Microsoft::WRL::ComPtr<ID3DBlob>           m_Code;
};

class PixelShader
{
public:
	HRESULT Load(ID3D11Device* dev, const wchar_t* path, const char* entry = "PSMain");
	void    Bind(ID3D11DeviceContext* ctx);

private:
	Microsoft::WRL::ComPtr<ID3D11PixelShader> m_PS;
};
