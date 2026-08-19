#pragma once

// 텍스처.
//
// Triworld의 Texture는 DirectXTK의 CreateWICTextureFromFileEx 를 썼다.
// 여기서는 Core/ImageIO(WIC 직접)로 픽셀을 읽고 GPU 텍스처는 직접 만든다.
// 외부 라이브러리를 하나 줄이려는 것도 있지만, 밉 생성과 sRGB 처리를
// 어디서 하는지 명시적으로 두려는 이유가 크다.
//
// sRGB : 원본은 WIC_LOADER_FORCE_SRGB 로 읽었다. 즉 디퓨즈 텍스처는
//        감마 공간에 저장돼 있고 샘플링할 때 선형으로 변환된다.
//        같은 결과를 내려면 여기서도 _SRGB 포맷을 써야 한다.
//        (안 그러면 전체적으로 밝아진다 — 등가 비교에서 바로 드러난다)

#include <string>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

class Device;

namespace ys
{
	struct Image;

	class Texture
	{
	public:
		// PNG 파일에서 읽는다. 밉맵을 자동 생성한다.
		HRESULT LoadFromFile(Device& device, const wchar_t* path, bool srgb = true);

		// 메모리의 RGBA8 픽셀에서 만든다. 절차적 텍스처와 테스트용.
		HRESULT CreateFromMemory(Device& device, const void* rgba8,
		                         uint32_t width, uint32_t height, bool srgb = true);

		ID3D11ShaderResourceView* GetSRV() const { return m_SRV.Get(); }

		uint32_t Width() const { return m_Width; }
		uint32_t Height() const { return m_Height; }
		uint32_t MipLevels() const { return m_MipLevels; }

		const std::wstring& GetPath() const { return m_Path; }

	private:
		template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

		HRESULT Create(Device& device, const void* rgba8,
		               uint32_t width, uint32_t height, bool srgb);

		// WIC가 실패했을 때의 폴백. BC 압축을 풀지 않고 그대로 올린다.
		HRESULT LoadDDS(Device& device, const wchar_t* path, bool srgb);

		ComPtr<ID3D11Texture2D>          m_Texture;
		ComPtr<ID3D11ShaderResourceView> m_SRV;

		uint32_t m_Width = 0;
		uint32_t m_Height = 0;
		uint32_t m_MipLevels = 0;

		std::wstring m_Path;
	};
}
