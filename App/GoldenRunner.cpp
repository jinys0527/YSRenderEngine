#include "GoldenRunner.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "Device.h"
#include "GoldenImage.h"
#include "RenderPipeline.h"
#include "ResourceRegistry.h"

#include "StateCache.h"

#include "DemoScene.h"

namespace
{
	// 케이스 하나 = "이렇게 설정하고 N프레임 돌린 뒤 백버퍼를 찍는다"
	struct GoldenCase
	{
		const char* name;

		// 케이스별 설정. nullptr이면 기본 구성 그대로.
		void (*configure)(ys::RenderPipeline&, DemoScene&);

		// 캡처 전에 돌릴 프레임 수.
		// 첫 프레임은 리소스 초기 상태가 섞일 수 있어 몇 장 버린다.
		int warmupFrames;
	};

	// 계획서 4장의 Triworld parity 사다리가 그대로 케이스가 된다.
	// 패스를 채워 나가면서 여기에 쌓인다.
	const GoldenCase kCases[] =
	{
		// 1번 : 라이팅 기본식과 노말. 텍스처를 끄고 음영만 본다.
		{ "lighting", [](ys::RenderPipeline&, DemoScene& scene)
		              { scene.SetTexturesEnabled(false); }, 3 },

		// 2번 : 텍스처 + 샘플러. 바닥 세 줄이 Point / Linear / Aniso 다.
		{ "texturemapping", [](ys::RenderPipeline&, DemoScene& scene)
		                    { scene.SetTexturesEnabled(true); }, 3 },
	};

	std::wstring GetExeDir()
	{
		wchar_t path[MAX_PATH]{};
		GetModuleFileNameW(nullptr, path, MAX_PATH);

		std::wstring dir(path);
		const size_t slash = dir.find_last_of(L'\\');
		return (slash == std::wstring::npos) ? L"." : dir.substr(0, slash);
	}

	void EnsureDir(const std::wstring& path)
	{
		CreateDirectoryW(path.c_str(), nullptr);
	}

	std::string DescribeEnvironment(Device& device, const ys::StateCache* states)
	{
		std::string env;
		env += "빌드      ";
#ifdef _DEBUG
		env += "Debug, x64\n";
#else
		env += "Release, x64\n";
#endif
		env += "드라이버  ";
		env += device.IsWarp() ? "WARP (소프트웨어 래스터라이저)\n" : "하드웨어\n";

		char buf[160];
		sprintf_s(buf, "해상도    %ux%u\n", device.GetWidth(), device.GetHeight());
		env += buf;

		// 스테이트 캐싱이 실제로 먹는지 수치로 남긴다.
		if (states)
		{
			const ys::StateCache::Stats& s = states->GetStats();
			sprintf_s(buf, "스테이트  생성 %u / 재사용 %u | 바인드 %u 중 %u 건너뜀\n",
			          s.created, s.reused, s.bindCalls, s.bindsSkipped);
			env += buf;
		}

		return env;
	}

	// 메시지를 흘려보내지 않으면 창이 응답 없음으로 잡힌다.
	void PumpMessages()
	{
		MSG msg;
		while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}
	}
}

GoldenOptions ParseGoldenOptions()
{
	GoldenOptions options;

	int argc = 0;
	LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (!argv)
	{
		return options;
	}

	for (int i = 1; i < argc; ++i)
	{
		const std::wstring arg = argv[i];

		if (arg == L"--golden") options.enabled = true;
		else if (arg == L"--warp") options.useWarp = true;
		else if (arg == L"--update") options.update = true;
	}

	LocalFree(argv);
	return options;
}

int RunGoldenTests(Device& device,
                   ys::RenderPipeline& pipeline,
                   ys::ResourceRegistry& registry,
                   DemoScene& scene,
                   ys::FrameData& frameData,
                   const ys::StateCache* states,
                   const GoldenOptions& options)
{
	const std::wstring exeDir = GetExeDir();

	// 기준 이미지는 저장소에, 실패 산출물은 빌드 폴더에 둔다.
	const std::wstring goldenDir = exeDir + L"\\..\\..\\docs\\golden";
	const std::wstring outDir = exeDir + L"\\golden-out";

	EnsureDir(goldenDir);
	EnsureDir(outDir);

	ys::GoldenThreshold threshold;
	std::vector<ys::GoldenResult> results;

	for (const GoldenCase& testCase : kCases)
	{
		if (testCase.configure)
		{
			testCase.configure(pipeline, scene);
		}

		// 설정이 바뀌었으므로 프레임 서술을 다시 만든다.
		scene.BuildFrame(frameData);

		const auto renderOneFrame = [&](int frame)
		{
			PumpMessages();

			ys::PassContext ctx;
			ctx.device = &device;
			ctx.dxdc = device.GetContext();
			ctx.registry = &registry;
			ctx.deltaTime = 0.0f;
			ctx.frameIndex = static_cast<uint64_t>(frame);

			pipeline.Execute(ctx);
		};

		// 워밍업. 프레임마다 같은 그림이 나오도록 시간 의존 요소는 넣지 않는다.
		for (int f = 0; f < testCase.warmupFrames; ++f)
		{
			renderOneFrame(f);
			device.Present();
		}

		// 마지막 프레임은 그린 뒤 Present 하기 전에 찍는다.
		// 스왑 효과가 DISCARD라 Present 후에는 백버퍼 내용이 무효다.
		renderOneFrame(testCase.warmupFrames);

		ys::Image actual;
		const bool captured = ys::CaptureBackbuffer(device, actual);
		device.Present();

		if (!captured)
		{
			ys::GoldenResult failure;
			failure.name = testCase.name;
			failure.message = "백버퍼 캡처 실패";
			results.push_back(failure);
			continue;
		}

		const std::wstring caseNameW(testCase.name, testCase.name + strlen(testCase.name));
		const std::wstring goldenPath = goldenDir + L"\\" + caseNameW + L".png";

		if (options.update)
		{
			ys::GoldenResult updated;
			updated.name = testCase.name;
			updated.width = actual.width;
			updated.height = actual.height;
			updated.created = true;
			updated.passed = ys::SavePNG(goldenPath.c_str(), actual);
			updated.message = updated.passed ? "--update 로 기준 이미지를 덮어썼다"
			                                 : "기준 이미지 저장 실패";
			results.push_back(updated);
			continue;
		}

		results.push_back(
			ys::CheckAgainstGolden(actual, goldenPath, outDir, testCase.name, threshold));
	}

	ys::WriteReport(outDir + L"\\golden-report.md", results, threshold,
	                DescribeEnvironment(device, states));

	int failed = 0;
	for (const ys::GoldenResult& r : results)
	{
		if (!r.passed) ++failed;
	}

	return failed;
}
