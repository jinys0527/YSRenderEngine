#include "Texture.h"

#include "Device.h"
#include "ImageIO.h"

namespace ys
{
	HRESULT Texture::Create(Device& device, const void* rgba8,
	                        uint32_t width, uint32_t height, bool srgb)
	{
		if (!rgba8 || width == 0 || height == 0)
		{
			return E_INVALIDARG;
		}

		ID3D11Device* dev = device.GetDevice();
		ID3D11DeviceContext* ctx = device.GetContext();
		if (!dev || !ctx)
		{
			return E_FAIL;
		}

		const DXGI_FORMAT format = srgb
			? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
			: DXGI_FORMAT_R8G8B8A8_UNORM;

		// 밉을 GPU가 생성하게 하려면 RENDER_TARGET 바인딩과
		// GENERATE_MIPS 플래그가 필요하다. Triworld도 같은 방식이었다.
		D3D11_TEXTURE2D_DESC td{};
		td.Width = width;
		td.Height = height;
		td.MipLevels = 0;               // 0 = 전체 체인
		td.ArraySize = 1;
		td.Format = format;
		td.SampleDesc.Count = 1;
		td.Usage = D3D11_USAGE_DEFAULT;
		td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
		td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

		// MipLevels=0 이면 초기 데이터를 넘길 수 없다. 만들고 나서 채운다.
		HRESULT hr = dev->CreateTexture2D(&td, nullptr, m_Texture.ReleaseAndGetAddressOf());
		if (FAILED(hr))
		{
			return hr;
		}

		ctx->UpdateSubresource(m_Texture.Get(), 0, nullptr, rgba8, width * 4, 0);

		D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
		sd.Format = format;
		sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		sd.Texture2D.MostDetailedMip = 0;
		sd.Texture2D.MipLevels = static_cast<UINT>(-1);   // 전부

		hr = dev->CreateShaderResourceView(m_Texture.Get(), &sd, m_SRV.ReleaseAndGetAddressOf());
		if (FAILED(hr))
		{
			return hr;
		}

		ctx->GenerateMips(m_SRV.Get());

		D3D11_TEXTURE2D_DESC actual{};
		m_Texture->GetDesc(&actual);

		m_Width = width;
		m_Height = height;
		m_MipLevels = actual.MipLevels;

		return S_OK;
	}

	HRESULT Texture::CreateFromMemory(Device& device, const void* rgba8,
	                                  uint32_t width, uint32_t height, bool srgb)
	{
		m_Path.clear();
		return Create(device, rgba8, width, height, srgb);
	}

	HRESULT Texture::LoadFromFile(Device& device, const wchar_t* path, bool srgb)
	{
		if (!path)
		{
			return E_INVALIDARG;
		}

		Image image;
		if (!LoadPNG(path, image) || !image.IsValid())
		{
			return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
		}

		const HRESULT hr = Create(device, image.pixels.data(), image.width, image.height, srgb);
		if (SUCCEEDED(hr))
		{
			m_Path = path;
		}

		return hr;
	}
}
