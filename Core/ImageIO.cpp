#include "ImageIO.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <vector>

#pragma comment(lib, "windowscodecs")

namespace ys
{
	namespace
	{
		template <typename T>
		using ComPtr = Microsoft::WRL::ComPtr<T>;

		// WIC 팩토리는 스레드마다 COM 초기화가 필요하다.
		// 하네스는 단일 스레드라 한 번만 잡아두면 된다.
		class WicFactory
		{
		public:
			IWICImagingFactory* Get()
			{
				if (!m_Factory)
				{
					// 이미 초기화돼 있으면 RPC_E_CHANGED_MODE가 나는데 정상으로 본다.
					CoInitializeEx(nullptr, COINIT_MULTITHREADED);

					CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
					                 IID_PPV_ARGS(m_Factory.GetAddressOf()));
				}
				return m_Factory.Get();
			}

		private:
			ComPtr<IWICImagingFactory> m_Factory;
		};

		WicFactory g_Wic;
	}

	bool SavePNG(const wchar_t* path, const Image& image)
	{
		if (!path || !image.IsValid())
		{
			return false;
		}

		IWICImagingFactory* factory = g_Wic.Get();
		if (!factory)
		{
			return false;
		}

		ComPtr<IWICStream> stream;
		if (FAILED(factory->CreateStream(stream.GetAddressOf()))) return false;
		if (FAILED(stream->InitializeFromFilename(path, GENERIC_WRITE))) return false;

		ComPtr<IWICBitmapEncoder> encoder;
		if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf()))) return false;
		if (FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return false;

		ComPtr<IWICBitmapFrameEncode> frame;
		ComPtr<IPropertyBag2>         props;
		if (FAILED(encoder->CreateNewFrame(frame.GetAddressOf(), props.GetAddressOf()))) return false;
		if (FAILED(frame->Initialize(props.Get()))) return false;
		if (FAILED(frame->SetSize(image.width, image.height))) return false;

		// SetPixelFormat은 "요청"이지 "지정"이 아니다. 인코더가 지원하는
		// 가장 가까운 포맷으로 바꿔서 돌려준다. PNG 인코더는 보통 BGRA를
		// 고르는데, 그걸 확인하지 않고 RGBA 바이트를 그대로 넣으면
		// R/B가 뒤바뀐 파일이 나온다. (골든 이미지가 매번 FAIL 나던 원인)
		WICPixelFormatGUID format = GUID_WICPixelFormat32bppRGBA;
		if (FAILED(frame->SetPixelFormat(&format))) return false;

		const UINT stride = image.width * 4;
		const UINT total = stride * image.height;

		std::vector<uint8_t> converted;
		const uint8_t* source = image.pixels.data();

		if (format == GUID_WICPixelFormat32bppBGRA ||
		    format == GUID_WICPixelFormat32bppPBGRA)
		{
			converted.resize(total);
			for (size_t i = 0; i < static_cast<size_t>(image.width) * image.height; ++i)
			{
				converted[i * 4 + 0] = image.pixels[i * 4 + 2];
				converted[i * 4 + 1] = image.pixels[i * 4 + 1];
				converted[i * 4 + 2] = image.pixels[i * 4 + 0];
				converted[i * 4 + 3] = image.pixels[i * 4 + 3];
			}
			source = converted.data();
		}
		else if (format != GUID_WICPixelFormat32bppRGBA &&
		         format != GUID_WICPixelFormat32bppPRGBA)
		{
			// 32비트 RGBA/BGRA 외의 포맷으로 협상되면 조용히 틀린 색을
			// 쓰느니 실패시킨다.
			return false;
		}

		if (FAILED(frame->WritePixels(image.height, stride, total,
		                              const_cast<BYTE*>(source))))
		{
			return false;
		}

		if (FAILED(frame->Commit())) return false;
		if (FAILED(encoder->Commit())) return false;

		return true;
	}

	bool LoadImageWIC(const wchar_t* path, Image& outImage)
	{
		if (!path)
		{
			return false;
		}

		IWICImagingFactory* factory = g_Wic.Get();
		if (!factory)
		{
			return false;
		}

		ComPtr<IWICBitmapDecoder> decoder;
		if (FAILED(factory->CreateDecoderFromFilename(path, nullptr, GENERIC_READ,
		                                              WICDecodeMetadataCacheOnDemand,
		                                              decoder.GetAddressOf())))
		{
			return false;   // 파일이 없는 경우도 여기로 온다 (기준 이미지 최초 생성)
		}

		ComPtr<IWICBitmapFrameDecode> frame;
		if (FAILED(decoder->GetFrame(0, frame.GetAddressOf()))) return false;

		// 무엇으로 저장돼 있든 RGBA8로 통일해서 받는다.
		ComPtr<IWICFormatConverter> converter;
		if (FAILED(factory->CreateFormatConverter(converter.GetAddressOf()))) return false;
		if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
		                                 WICBitmapDitherTypeNone, nullptr, 0.0,
		                                 WICBitmapPaletteTypeCustom)))
		{
			return false;
		}

		UINT w = 0, h = 0;
		if (FAILED(converter->GetSize(&w, &h))) return false;

		outImage.Resize(w, h);

		const UINT stride = w * 4;
		const UINT total = stride * h;

		return SUCCEEDED(converter->CopyPixels(nullptr, stride, total, outImage.pixels.data()));
	}
}
