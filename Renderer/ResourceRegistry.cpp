#include "ResourceRegistry.h"

#include <algorithm>

#include "Device.h"

namespace ys
{
	namespace
	{
		// 뎁스를 SRV로도 읽으려면 텍스처는 TYPELESS로 만들고
		// DSV/SRV에서 각각 다른 포맷으로 해석해야 한다.
		struct DepthFormats
		{
			DXGI_FORMAT texture;
			DXGI_FORMAT dsv;
			DXGI_FORMAT srv;
		};

		DepthFormats PickDepthFormats(bool needStencil)
		{
			if (needStencil)
			{
				return { DXGI_FORMAT_R24G8_TYPELESS,
						 DXGI_FORMAT_D24_UNORM_S8_UINT,
						 DXGI_FORMAT_R24_UNORM_X8_TYPELESS };
			}

			return { DXGI_FORMAT_R32_TYPELESS,
					 DXGI_FORMAT_D32_FLOAT,
					 DXGI_FORMAT_R32_FLOAT };
		}
	}

	ResourceHandle ResourceRegistry::Declare(const char* name, const ResourceDesc& desc)
	{
		Entry entry;
		entry.name = name ? name : "";
		entry.desc = desc;
		entry.external = (desc.kind == ResourceKind::Backbuffer);

		m_Entries.push_back(std::move(entry));

		ResourceHandle handle;
		handle.id = static_cast<uint32_t>(m_Entries.size() - 1);
		return handle;
	}

	ResourceHandle ResourceRegistry::DeclareBackbuffer(const char* name)
	{
		ResourceDesc desc;
		desc.kind = ResourceKind::Backbuffer;
		desc.shaderReadable = false;
		return Declare(name, desc);
	}

	void ResourceRegistry::ResolveSize(Entry& entry, uint32_t screenWidth, uint32_t screenHeight) const
	{
		if (entry.desc.width != 0 && entry.desc.height != 0)
		{
			entry.width = entry.desc.width;
			entry.height = entry.desc.height;
			return;
		}

		const float scale = (entry.desc.scale > 0.0f) ? entry.desc.scale : 1.0f;

		// 최소 1픽셀은 보장한다. 1/4, 1/8 체인에서 0이 되는 것을 막는다.
		// windows.h의 max 매크로와 충돌하므로 std::max를 쓰지 않는다.
		const auto atLeastOne = [](uint32_t v) -> uint32_t { return v > 0u ? v : 1u; };

		entry.width = atLeastOne(static_cast<uint32_t>(screenWidth * scale));
		entry.height = atLeastOne(static_cast<uint32_t>(screenHeight * scale));
	}

	HRESULT ResourceRegistry::CreateColor(ID3D11Device* dev, Entry& entry)
	{
		D3D11_TEXTURE2D_DESC td{};
		td.Width = entry.width;
		td.Height = entry.height;
		td.MipLevels = 1;
		td.ArraySize = 1;
		td.Format = entry.desc.format;
		td.SampleDesc.Count = entry.desc.sampleCount;
		td.Usage = D3D11_USAGE_DEFAULT;
		td.BindFlags = D3D11_BIND_RENDER_TARGET;

		if (entry.desc.shaderReadable)
		{
			td.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
		}

		HRESULT hr = dev->CreateTexture2D(&td, nullptr, entry.texture.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		hr = dev->CreateRenderTargetView(entry.texture.Get(), nullptr, entry.rtv.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		if (entry.desc.shaderReadable)
		{
			hr = dev->CreateShaderResourceView(entry.texture.Get(), nullptr, entry.srv.ReleaseAndGetAddressOf());
			if (FAILED(hr)) return hr;
		}

		return S_OK;
	}

	HRESULT ResourceRegistry::CreateDepth(ID3D11Device* dev, Entry& entry)
	{
		const DepthFormats fmt = PickDepthFormats(entry.desc.needStencil);

		D3D11_TEXTURE2D_DESC td{};
		td.Width = entry.width;
		td.Height = entry.height;
		td.MipLevels = 1;
		td.ArraySize = 1;
		td.Format = entry.desc.shaderReadable ? fmt.texture : fmt.dsv;
		td.SampleDesc.Count = entry.desc.sampleCount;
		td.Usage = D3D11_USAGE_DEFAULT;
		td.BindFlags = D3D11_BIND_DEPTH_STENCIL;

		if (entry.desc.shaderReadable)
		{
			td.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
		}

		HRESULT hr = dev->CreateTexture2D(&td, nullptr, entry.texture.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
		dsvDesc.Format = fmt.dsv;
		dsvDesc.ViewDimension = (entry.desc.sampleCount > 1)
			? D3D11_DSV_DIMENSION_TEXTURE2DMS
			: D3D11_DSV_DIMENSION_TEXTURE2D;

		hr = dev->CreateDepthStencilView(entry.texture.Get(), &dsvDesc, entry.dsv.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		if (entry.desc.shaderReadable)
		{
			D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
			srvDesc.Format = fmt.srv;
			srvDesc.ViewDimension = (entry.desc.sampleCount > 1)
				? D3D11_SRV_DIMENSION_TEXTURE2DMS
				: D3D11_SRV_DIMENSION_TEXTURE2D;
			srvDesc.Texture2D.MipLevels = 1;

			hr = dev->CreateShaderResourceView(entry.texture.Get(), &srvDesc, entry.srv.ReleaseAndGetAddressOf());
			if (FAILED(hr)) return hr;
		}

		return S_OK;
	}

	HRESULT ResourceRegistry::Realize(Device& device, uint32_t screenWidth, uint32_t screenHeight)
	{
		m_Device = &device;

		ID3D11Device* dev = device.GetDevice();
		if (!dev)
		{
			return E_FAIL;
		}

		for (Entry& entry : m_Entries)
		{
			if (entry.external)
			{
				// 백버퍼는 Device가 소유한다. 뷰만 빌려온다.
				entry.width = screenWidth;
				entry.height = screenHeight;
				entry.rtv = device.GetBackbufferRTV();
				entry.dsv = device.GetBackbufferDSV();
				continue;
			}

			ResolveSize(entry, screenWidth, screenHeight);

			const HRESULT hr = (entry.desc.kind == ResourceKind::DepthStencil)
				? CreateDepth(dev, entry)
				: CreateColor(dev, entry);

			if (FAILED(hr))
			{
				return hr;
			}
		}

		return S_OK;
	}

	void ResourceRegistry::Release()
	{
		for (Entry& entry : m_Entries)
		{
			entry.srv.Reset();
			entry.dsv.Reset();
			entry.rtv.Reset();
			entry.texture.Reset();
		}
	}

	ID3D11RenderTargetView* ResourceRegistry::GetRTV(ResourceHandle handle) const
	{
		return IsValidIndex(handle) ? m_Entries[handle.id].rtv.Get() : nullptr;
	}

	ID3D11DepthStencilView* ResourceRegistry::GetDSV(ResourceHandle handle) const
	{
		return IsValidIndex(handle) ? m_Entries[handle.id].dsv.Get() : nullptr;
	}

	ID3D11ShaderResourceView* ResourceRegistry::GetSRV(ResourceHandle handle) const
	{
		return IsValidIndex(handle) ? m_Entries[handle.id].srv.Get() : nullptr;
	}

	const ResourceDesc& ResourceRegistry::GetDesc(ResourceHandle handle) const
	{
		static const ResourceDesc kEmpty{};
		return IsValidIndex(handle) ? m_Entries[handle.id].desc : kEmpty;
	}

	const char* ResourceRegistry::GetName(ResourceHandle handle) const
	{
		return IsValidIndex(handle) ? m_Entries[handle.id].name.c_str() : "<invalid>";
	}

	void ResourceRegistry::GetSize(ResourceHandle handle, uint32_t& outWidth, uint32_t& outHeight) const
	{
		if (!IsValidIndex(handle))
		{
			outWidth = 0;
			outHeight = 0;
			return;
		}

		outWidth = m_Entries[handle.id].width;
		outHeight = m_Entries[handle.id].height;
	}
}
