#pragma once

// 렌더 타겟·뎁스 버퍼를 핸들로 소유한다.
//
// 화면 비례 리소스(1/2 해상도 블룸 타겟 등)는 scale로 선언하면
// 리사이즈 때 자동으로 다시 만들어진다.

#include <string>
#include <vector>

#include <wrl/client.h>

#include "RenderResource.h"

class Device;

namespace ys
{
	class ResourceRegistry
	{
	public:
		// 선언만 한다. 실제 D3D 객체는 Realize에서 만든다.
		ResourceHandle Declare(const char* name, const ResourceDesc& desc);

		// 스왑체인 백버퍼를 등록한다. Registry가 소유하지 않는다.
		ResourceHandle DeclareBackbuffer(const char* name);

		// 선언된 것들을 실제로 생성한다. 화면 크기가 바뀌면 다시 부른다.
		HRESULT Realize(Device& device, uint32_t screenWidth, uint32_t screenHeight);

		// 절대 크기로 선언한 리소스 하나만 다시 만든다 (그림자 맵 해상도 변경).
		// 백버퍼에는 쓸 수 없다 — 스왑체인이 소유하기 때문이다.
		HRESULT Resize(ResourceHandle handle, uint32_t width, uint32_t height);
		void    Release();

		ID3D11RenderTargetView*   GetRTV(ResourceHandle handle) const;
		ID3D11DepthStencilView*   GetDSV(ResourceHandle handle) const;
		ID3D11ShaderResourceView* GetSRV(ResourceHandle handle) const;

		const ResourceDesc& GetDesc(ResourceHandle handle) const;
		const char*         GetName(ResourceHandle handle) const;

		// 이 리소스가 차지하는 픽셀 크기 (뷰포트 설정용)
		void GetSize(ResourceHandle handle, uint32_t& outWidth, uint32_t& outHeight) const;

		size_t Count() const { return m_Entries.size(); }

	private:
		template <typename T>
		using ComPtr = Microsoft::WRL::ComPtr<T>;

		struct Entry
		{
			std::string  name;
			ResourceDesc desc;

			uint32_t width = 0;
			uint32_t height = 0;

			ComPtr<ID3D11Texture2D>          texture;
			ComPtr<ID3D11RenderTargetView>   rtv;
			ComPtr<ID3D11DepthStencilView>   dsv;
			ComPtr<ID3D11ShaderResourceView> srv;

			// Backbuffer는 Device가 소유하므로 여기서 만들지 않는다.
			bool external = false;
		};

		HRESULT CreateColor(ID3D11Device* dev, Entry& entry);
		HRESULT CreateDepth(ID3D11Device* dev, Entry& entry);
		void    ResolveSize(Entry& entry, uint32_t screenWidth, uint32_t screenHeight) const;

		bool IsValidIndex(ResourceHandle handle) const
		{
			return handle.IsValid() && handle.id < m_Entries.size();
		}

		std::vector<Entry> m_Entries;
		Device*            m_Device = nullptr;
	};
}
