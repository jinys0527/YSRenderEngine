#pragma once

// PNG 입출력. Windows SDK의 WIC만 쓴다 (외부 라이브러리 의존 없음).
//
// 골든 이미지는 8비트로 다룬다. HDR 렌더 타겟을 그대로 저장하면 장당
// 십수 MB가 되고, 사람이 비교할 수 있는 정밀도도 아니다.
// (4QEngine 캡처가 16비트라 장당 14~20MB였다)

#include <cstdint>
#include <vector>

namespace ys
{
	// RGBA8, 행 우선, 상단부터
	struct Image
	{
		uint32_t             width = 0;
		uint32_t             height = 0;
		std::vector<uint8_t> pixels;   // width * height * 4

		bool IsValid() const
		{
			return width > 0 && height > 0 &&
			       pixels.size() == static_cast<size_t>(width) * height * 4;
		}

		void Resize(uint32_t w, uint32_t h)
		{
			width = w;
			height = h;
			pixels.assign(static_cast<size_t>(w) * h * 4, 0);
		}

		uint8_t*       At(uint32_t x, uint32_t y)       { return &pixels[(static_cast<size_t>(y) * width + x) * 4]; }
		const uint8_t* At(uint32_t x, uint32_t y) const { return &pixels[(static_cast<size_t>(y) * width + x) * 4]; }
	};

	bool SavePNG(const wchar_t* path, const Image& image);

	// WIC가 읽을 수 있는 포맷 전부를 받는다 — PNG / BMP / JPG / TIFF 등.
	// Triworld 에셋에 노말맵(.dds), 스페큘러맵(.BMP), 디퓨즈(.jpg)가 섞여 있어
	// PNG 전용이 아니게 됐다. DDS는 WIC가 못 읽어서 Texture::LoadDDS 가 받는다.
	bool LoadImageWIC(const wchar_t* path, Image& outImage);
}
