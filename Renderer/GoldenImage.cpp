#include "GoldenImage.h"

#include <cstdio>
#include <cmath>

#include "Device.h"

namespace ys
{
	namespace
	{
		uint8_t FloatToByte(float v)
		{
			// HDR 타겟을 8비트로 낮출 때의 임시 처리. 톤매핑이 들어오면 교체한다.
			if (v <= 0.0f) return 0;
			if (v >= 1.0f) return 255;
			return static_cast<uint8_t>(v * 255.0f + 0.5f);
		}

		float HalfToFloat(uint16_t h)
		{
			const uint32_t sign = (h >> 15) & 0x1;
			const uint32_t exp = (h >> 10) & 0x1F;
			const uint32_t mant = h & 0x3FF;

			uint32_t bits = 0;

			if (exp == 0)
			{
				if (mant == 0)
				{
					bits = sign << 31;                       // +-0
				}
				else
				{
					// 비정규화. 정규화 형태로 올린다.
					uint32_t e = 127 - 15 + 1;
					uint32_t m = mant;
					while ((m & 0x400) == 0) { m <<= 1; --e; }
					m &= 0x3FF;
					bits = (sign << 31) | (e << 23) | (m << 13);
				}
			}
			else if (exp == 0x1F)
			{
				bits = (sign << 31) | (0xFF << 23) | (mant << 13);   // inf / nan
			}
			else
			{
				bits = (sign << 31) | ((exp - 15 + 127) << 23) | (mant << 13);
			}

			float result;
			memcpy(&result, &bits, sizeof(result));
			return result;
		}

		// 스테이징 텍스처의 한 행을 RGBA8로 옮긴다.
		void ConvertRow(const uint8_t* src, uint8_t* dst, uint32_t width, DXGI_FORMAT format)
		{
			switch (format)
			{
			case DXGI_FORMAT_R8G8B8A8_UNORM:
			case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
				memcpy(dst, src, static_cast<size_t>(width) * 4);
				break;

			case DXGI_FORMAT_B8G8R8A8_UNORM:
			case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
				for (uint32_t x = 0; x < width; ++x)
				{
					dst[x * 4 + 0] = src[x * 4 + 2];
					dst[x * 4 + 1] = src[x * 4 + 1];
					dst[x * 4 + 2] = src[x * 4 + 0];
					dst[x * 4 + 3] = src[x * 4 + 3];
				}
				break;

			case DXGI_FORMAT_R16G16B16A16_FLOAT:
			{
				const uint16_t* s = reinterpret_cast<const uint16_t*>(src);
				for (uint32_t x = 0; x < width; ++x)
				{
					for (int c = 0; c < 4; ++c)
					{
						dst[x * 4 + c] = FloatToByte(HalfToFloat(s[x * 4 + c]));
					}
				}
				break;
			}

			case DXGI_FORMAT_R32G32B32A32_FLOAT:
			{
				const float* s = reinterpret_cast<const float*>(src);
				for (uint32_t x = 0; x < width; ++x)
				{
					for (int c = 0; c < 4; ++c)
					{
						dst[x * 4 + c] = FloatToByte(s[x * 4 + c]);
					}
				}
				break;
			}

			default:
				// 모르는 포맷은 검게 둔다. 조용히 틀린 그림을 만드는 것보다 낫다.
				memset(dst, 0, static_cast<size_t>(width) * 4);
				break;
			}
		}
	}

	bool CaptureToImage(Device& device, ID3D11Resource* source, Image& outImage)
	{
		if (!source) return false;

		ID3D11Device* dev = device.GetDevice();
		ID3D11DeviceContext* ctx = device.GetContext();
		if (!dev || !ctx) return false;

		Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
		if (FAILED(source->QueryInterface(__uuidof(ID3D11Texture2D),
		                                  reinterpret_cast<void**>(tex.GetAddressOf()))))
		{
			return false;
		}

		D3D11_TEXTURE2D_DESC desc{};
		tex->GetDesc(&desc);

		// CPU에서 읽으려면 스테이징 복사본이 필요하다.
		D3D11_TEXTURE2D_DESC staging = desc;
		staging.Usage = D3D11_USAGE_STAGING;
		staging.BindFlags = 0;
		staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		staging.MiscFlags = 0;

		Microsoft::WRL::ComPtr<ID3D11Texture2D> stagingTex;
		if (FAILED(dev->CreateTexture2D(&staging, nullptr, stagingTex.GetAddressOf())))
		{
			return false;
		}

		if (desc.SampleDesc.Count > 1)
		{
			// MSAA는 리졸브 후에 복사한다.
			D3D11_TEXTURE2D_DESC resolveDesc = desc;
			resolveDesc.SampleDesc.Count = 1;
			resolveDesc.SampleDesc.Quality = 0;
			resolveDesc.Usage = D3D11_USAGE_DEFAULT;
			resolveDesc.BindFlags = 0;
			resolveDesc.CPUAccessFlags = 0;

			Microsoft::WRL::ComPtr<ID3D11Texture2D> resolved;
			if (FAILED(dev->CreateTexture2D(&resolveDesc, nullptr, resolved.GetAddressOf())))
			{
				return false;
			}

			ctx->ResolveSubresource(resolved.Get(), 0, tex.Get(), 0, desc.Format);
			ctx->CopyResource(stagingTex.Get(), resolved.Get());
		}
		else
		{
			ctx->CopyResource(stagingTex.Get(), tex.Get());
		}

		D3D11_MAPPED_SUBRESOURCE mapped{};
		if (FAILED(ctx->Map(stagingTex.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
		{
			return false;
		}

		outImage.Resize(desc.Width, desc.Height);

		const uint8_t* src = static_cast<const uint8_t*>(mapped.pData);
		for (uint32_t y = 0; y < desc.Height; ++y)
		{
			ConvertRow(src + static_cast<size_t>(y) * mapped.RowPitch,
			           outImage.At(0, y), desc.Width, desc.Format);
		}

		ctx->Unmap(stagingTex.Get(), 0);
		return true;
	}

	bool CaptureBackbuffer(Device& device, Image& outImage)
	{
		Microsoft::WRL::ComPtr<ID3D11Texture2D> backbuffer;
		if (FAILED(device.GetBackbufferTexture(backbuffer.GetAddressOf())))
		{
			return false;
		}

		return CaptureToImage(device, backbuffer.Get(), outImage);
	}

	GoldenResult Compare(const Image& actual, const Image& golden,
	                     const GoldenThreshold& threshold, Image* outDiff)
	{
		GoldenResult result;
		result.width = actual.width;
		result.height = actual.height;

		if (!actual.IsValid() || !golden.IsValid())
		{
			result.message = "이미지가 유효하지 않다";
			return result;
		}

		if (actual.width != golden.width || actual.height != golden.height)
		{
			result.sizeMismatch = true;
			char buf[160];
			sprintf_s(buf, "크기가 다르다 : 실제 %ux%u / 기준 %ux%u",
			          actual.width, actual.height, golden.width, golden.height);
			result.message = buf;
			return result;
		}

		if (outDiff)
		{
			outDiff->Resize(actual.width, actual.height);
		}

		const size_t pixelCount = static_cast<size_t>(actual.width) * actual.height;

		double   sumAbs = 0.0;
		uint8_t  maxErr = 0;
		uint32_t failed = 0;

		for (size_t i = 0; i < pixelCount; ++i)
		{
			const uint8_t* a = &actual.pixels[i * 4];
			const uint8_t* g = &golden.pixels[i * 4];

			uint8_t pixelMax = 0;

			// 알파는 비교에서 뺀다. 백버퍼 알파는 표시에 쓰이지 않는다.
			for (int c = 0; c < 3; ++c)
			{
				const int d = (a[c] > g[c]) ? (a[c] - g[c]) : (g[c] - a[c]);
				sumAbs += d;
				if (d > pixelMax) pixelMax = static_cast<uint8_t>(d);
			}

			if (pixelMax > maxErr) maxErr = pixelMax;

			const bool pixelFailed = (pixelMax > threshold.perPixelTolerance);
			if (pixelFailed) ++failed;

			if (outDiff)
			{
				uint8_t* d = &outDiff->pixels[i * 4];

				if (pixelFailed)
				{
					// 틀린 픽셀은 빨강으로 증폭한다. 차이가 작아도 눈에 띄게.
					const int amplified = pixelMax * 8;
					d[0] = static_cast<uint8_t>(amplified > 255 ? 255 : amplified);
					d[1] = 0;
					d[2] = 0;
				}
				else
				{
					// 맞은 부분은 어둡게 깔아 위치를 알아볼 수 있게 한다.
					const uint8_t gray = static_cast<uint8_t>((a[0] + a[1] + a[2]) / 3 / 4);
					d[0] = d[1] = d[2] = gray;
				}

				d[3] = 255;
			}
		}

		result.meanAbsError = sumAbs / (pixelCount * 3.0);
		result.maxChannelError = maxErr;
		result.failedPixels = failed;
		result.failedPixelRatio = static_cast<double>(failed) / pixelCount;

		result.passed =
			(result.meanAbsError <= threshold.maxMeanAbsError) &&
			(result.maxChannelError <= threshold.maxChannelError) &&
			(result.failedPixelRatio <= threshold.maxFailedPixelRatio);

		return result;
	}

	GoldenResult CheckAgainstGolden(const Image& actual,
	                                const std::wstring& goldenPath,
	                                const std::wstring& outDir,
	                                const std::string& caseName,
	                                const GoldenThreshold& threshold)
	{
		GoldenResult result;
		result.name = caseName;
		result.width = actual.width;
		result.height = actual.height;

		Image golden;
		if (!LoadImageWIC(goldenPath.c_str(), golden))
		{
			// 기준 이미지가 없다. 지금 것을 기준으로 삼는다.
			// 이 경우는 PASS가 아니라 CREATED다 — 검증한 게 아니다.
			if (SavePNG(goldenPath.c_str(), actual))
			{
				result.created = true;
				result.passed = true;
				result.message = "기준 이미지를 새로 만들었다 (검증한 것이 아니다)";
			}
			else
			{
				result.message = "기준 이미지를 만들지 못했다";
			}
			return result;
		}

		Image diff;
		const GoldenResult compared = Compare(actual, golden, threshold, &diff);

		result.passed = compared.passed;
		result.sizeMismatch = compared.sizeMismatch;
		result.meanAbsError = compared.meanAbsError;
		result.maxChannelError = compared.maxChannelError;
		result.failedPixels = compared.failedPixels;
		result.failedPixelRatio = compared.failedPixelRatio;
		result.message = compared.message;

		if (!result.passed)
		{
			// 실패한 경우에만 산출물을 남긴다. 통과한 케이스로 폴더를 채우지 않는다.
			const std::wstring stem = outDir + L"\\" +
				std::wstring(caseName.begin(), caseName.end());

			SavePNG((stem + L".actual.png").c_str(), actual);

			if (!compared.sizeMismatch)
			{
				SavePNG((stem + L".diff.png").c_str(), diff);
			}
		}

		return result;
	}

	bool WriteReport(const std::wstring& path,
	                 const std::vector<GoldenResult>& results,
	                 const GoldenThreshold& threshold,
	                 const std::string& environment)
	{
		// UTF-8 바이트를 그대로 쓴다. 소스가 /utf-8 로 컴파일되므로
		// 좁은 문자열 리터럴이 이미 UTF-8이다.
		// (wide 스트림 + %hs 조합은 ANSI 코드페이지로 해석해 깨진다)
		FILE* fp = nullptr;
		if (_wfopen_s(&fp, path.c_str(), L"wb") != 0 || !fp)
		{
			return false;
		}

		const unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
		fwrite(bom, 1, sizeof(bom), fp);

		uint32_t passed = 0;
		uint32_t failed = 0;
		uint32_t created = 0;

		for (const GoldenResult& r : results)
		{
			if (r.created) ++created;
			else if (r.passed) ++passed;
			else ++failed;
		}

		fprintf(fp, "# 골든 이미지 검증 결과\n\n");
		fprintf(fp, "```\n%s```\n\n", environment.c_str());

		fprintf(fp, "**%u PASS / %u FAIL", passed, failed);
		if (created) fprintf(fp, " / %u CREATED", created);
		fprintf(fp, "**\n\n");

		fprintf(fp, "| 케이스 | 결과 | 평균 오차 | 최대 오차 | 실패 픽셀 | 비고 |\n");
		fprintf(fp, "| --- | --- | ---: | ---: | ---: | --- |\n");

		for (const GoldenResult& r : results)
		{
			const char* verdict = r.created ? "CREATED" : (r.passed ? "PASS" : "**FAIL**");

			fprintf(fp, "| %s | %s | %.4f | %u | %u (%.4f%%) | %s |\n",
			        r.name.c_str(), verdict,
			        r.meanAbsError, static_cast<unsigned>(r.maxChannelError),
			        r.failedPixels, r.failedPixelRatio * 100.0,
			        r.message.c_str());
		}

		fprintf(fp, "\n## 임계값\n\n");
		fprintf(fp, "| 항목 | 값 |\n| --- | ---: |\n");
		fprintf(fp, "| 픽셀 허용 오차 | %u |\n", static_cast<unsigned>(threshold.perPixelTolerance));
		fprintf(fp, "| 평균 절대 오차 상한 | %.4f |\n", threshold.maxMeanAbsError);
		fprintf(fp, "| 최대 채널 오차 상한 | %u |\n", static_cast<unsigned>(threshold.maxChannelError));
		fprintf(fp, "| 실패 픽셀 비율 상한 | %.4f%% |\n", threshold.maxFailedPixelRatio * 100.0);

		fprintf(fp, "\n평균만 보면 그림자 경계 한 줄이 어긋나도 통과한다. ");
		fprintf(fp, "국소 지표(최대 오차, 실패 픽셀 비율)가 같이 있어야 한다.\n");

		fprintf(fp, "\n## 재현성 전제\n\n");
		fprintf(fp, "GPU/드라이버가 바뀌면 부동소수 재결합과 텍스처 필터링 정밀도 때문에 ");
		fprintf(fp, "픽셀이 미묘하게 달라진다. 이 결과는 **같은 머신·같은 드라이버에서만** 유효하다.\n\n");
		fprintf(fp, "`--warp` 로 실행하면 소프트웨어 래스터라이저를 쓴다. 느리지만 머신에 무관하게 재현된다.\n");

		fclose(fp);
		return true;
	}
}
