#pragma once

// 골든 이미지 회귀 검증.
//
// 계획서 6.1의 두 검증 중 "회귀 검증"에 해당한다 —
// 내 렌더러 vs 내 이전 빌드. 여기서만 픽셀 동일을 요구하는 게 정당하다.
// 원본(Triworld / MRenderer)과의 등가 검증에 이 임계값을 들이대면 안 된다.
//
// 하네스는 포폴용 회귀 테스트이기 전에 이식 작업의 도구다.
// 패스를 하나씩 채워 나갈 때 diff 이미지가 그대로 버그 목록이 된다.

#include <string>
#include <vector>

#include "ImageIO.h"
#include "RenderResource.h"

class Device;

namespace ys
{
	class ResourceRegistry;

	// 임계값.
	//
	// 평균만 보면 그림자 경계 한 줄이 어긋나도 통과한다.
	// 국소 지표(maxError, failedPixelRatio)가 반드시 같이 있어야 한다.
	struct GoldenThreshold
	{
		// 픽셀 하나가 "틀렸다"고 볼 채널 차이 (0~255)
		uint8_t perPixelTolerance = 4;

		// 전체 평균 절대 오차 상한 (0~255)
		double maxMeanAbsError = 1.0;

		// 단일 채널 최대 오차 상한
		uint8_t maxChannelError = 16;

		// 허용 오차를 넘은 픽셀 비율 상한 (0.0~1.0)
		double maxFailedPixelRatio = 0.001;   // 0.1%
	};

	struct GoldenResult
	{
		bool     passed = false;
		bool     created = false;   // 기준 이미지가 없어 새로 만든 경우
		bool     sizeMismatch = false;

		double   meanAbsError = 0.0;
		uint8_t  maxChannelError = 0;
		uint32_t failedPixels = 0;
		double   failedPixelRatio = 0.0;

		uint32_t width = 0;
		uint32_t height = 0;

		std::string name;
		std::string message;
	};

	// GPU 리소스를 CPU 이미지로 읽어온다. RGBA8로 변환한다.
	// HDR 타겟(R16G16B16A16_FLOAT)은 단순 클램프로 낮춘다 —
	// 톤매핑이 들어오기 전까지의 임시 처리다.
	bool CaptureToImage(Device& device, ID3D11Resource* source, Image& outImage);

	// 백버퍼를 캡처한다. 최종 출력이라 골든 대상으로 가장 적합하다.
	bool CaptureBackbuffer(Device& device, Image& outImage);

	// 두 이미지를 비교하고, 필요하면 diff 이미지를 만든다.
	// diff는 차이를 증폭해서 빨강으로 칠한다 — 눈으로 찾기 쉽게.
	GoldenResult Compare(const Image& actual, const Image& golden,
	                     const GoldenThreshold& threshold, Image* outDiff);

	// 기준 이미지와 대조한다.
	//   goldenPath가 없으면 actual을 기준으로 저장하고 created=true로 돌려준다.
	//   있으면 비교하고, 실패 시 actual/diff를 outDir에 남긴다.
	GoldenResult CheckAgainstGolden(const Image& actual,
	                                const std::wstring& goldenPath,
	                                const std::wstring& outDir,
	                                const std::string& caseName,
	                                const GoldenThreshold& threshold);

	// PASS/FAIL 표를 마크다운으로 쓴다. 계획서 10장의 검증 문서 형식.
	bool WriteReport(const std::wstring& path,
	                 const std::vector<GoldenResult>& results,
	                 const GoldenThreshold& threshold,
	                 const std::string& environment);
}
