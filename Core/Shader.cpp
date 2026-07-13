#include "Shader.h"

#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler")

using Microsoft::WRL::ComPtr;

HRESULT CompileShader(const wchar_t* path, const char* entry, const char* target, ID3DBlob** ppCode)
{
	UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#ifdef _DEBUG
	flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

	ComPtr<ID3DBlob> error;
	HRESULT hr = D3DCompileFromFile(path, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
	                                entry, target, flags, 0, ppCode, &error);
	if (FAILED(hr) && error)
	{
		OutputDebugStringA(static_cast<const char*>(error->GetBufferPointer()));
	}
	return hr;
}

HRESULT VertexShader::Load(ID3D11Device* dev, const wchar_t* path, const char* entry)
{
	HRESULT hr = CompileShader(path, entry, "vs_5_0", &m_Code);
	if (FAILED(hr)) return hr;

	return dev->CreateVertexShader(m_Code->GetBufferPointer(), m_Code->GetBufferSize(),
	                               nullptr, &m_VS);
}

void VertexShader::Bind(ID3D11DeviceContext* ctx)
{
	ctx->VSSetShader(m_VS.Get(), nullptr, 0);
}

HRESULT PixelShader::Load(ID3D11Device* dev, const wchar_t* path, const char* entry)
{
	ComPtr<ID3DBlob> code;
	HRESULT hr = CompileShader(path, entry, "ps_5_0", &code);
	if (FAILED(hr)) return hr;

	return dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(),
	                              nullptr, &m_PS);
}

void PixelShader::Bind(ID3D11DeviceContext* ctx)
{
	ctx->PSSetShader(m_PS.Get(), nullptr, 0);
}
