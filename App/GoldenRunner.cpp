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
#include "TransparentPass.h"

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

		// true면 에셋이 로드돼 있을 때만 실행한다 (C4).
		// 절차적 케이스는 어느 머신에서든 돌지만 에셋 케이스는 그렇지 않다.
		bool requiresAsset = false;

		// 그림자 맵 해상도. 0이면 기본값(2048)을 쓴다.
		// 해상도가 케이스의 축이 되는 이유는 설계 노트 10.5에 있다 —
		// 텍셀의 월드 크기가 필요한 바이어스를 정하기 때문이다.
		uint32_t shadowRes = 0;

		// true면 PBR 텍스처가 있을 때만 실행한다. requiresAsset 과 나눠 두는
		// 이유 : Dwarf 모델과 PBR 텍스처는 서로 다른 파일이라 하나만 있을 수
		// 있다. 하나로 묶으면 한쪽이 없을 때 다른 쪽 케이스까지 건너뛴다.
		bool requiresPbrTextures = false;
	};

	// 계획서 4장의 Triworld parity 사다리가 그대로 케이스가 된다.
	// 패스를 채워 나가면서 여기에 쌓인다.
	const GoldenCase kCases[] =
	{
		// 1번 : 라이팅 기본식과 노말. 텍스처를 끄고 음영만 본다.
		{ "lighting", [](ys::RenderPipeline&, DemoScene& scene)
		              { scene.SetTexturesEnabled(false); scene.SetAssetOnly(false);
		                scene.SetTransparentEnabled(false); }, 3 },

		// 2번 : 텍스처 + 샘플러. 바닥 세 줄이 Point / Linear / Aniso 다.
		{ "texturemapping", [](ys::RenderPipeline&, DemoScene& scene)
		                    { scene.SetTexturesEnabled(true); scene.SetAssetOnly(false);
		                      scene.SetTransparentEnabled(false); }, 3 },

		// 4번 : 알파 블렌딩 + 정렬. 정렬 off/on 두 장을 찍는다.
		// 한 장만 있으면 정렬이 실제로 먹었는지 알 수 없다 —
		// RenderItem을 넣는 순서를 일부러 거리 순이 아니게 뒀다.
		{ "alphablend-unsorted", [](ys::RenderPipeline& pipeline, DemoScene& scene)
		                         {
		                             scene.SetAssetOnly(false);
		                             scene.SetTransparentEnabled(true);
		                             if (auto* p = pipeline.FindPass("Transparent"))
		                                 static_cast<ys::TransparentPass*>(p)->SetSortEnabled(false);
		                         }, 3 },

		{ "alphablend", [](ys::RenderPipeline& pipeline, DemoScene& scene)
		                {
		                    scene.SetAssetOnly(false);
		                    scene.SetTransparentEnabled(true);
		                    if (auto* p = pipeline.FindPass("Transparent"))
		                        static_cast<ys::TransparentPass*>(p)->SetSortEnabled(true);
		                }, 3 },

		// 6번 : 그림자 매핑.
		//
		// 케이스를 여러 장으로 쪼개는 이유는 사다리 4번과 같다 — 그림자는
		// **틀려도 그럴듯하게** 나온다. 한 장만 보면 바이어스가 맞는지,
		// PCF가 실제로 먹는지 알 수 없다.
		//
		// off/on 대조로 "그림자가 실제로 그려졌는가"를 먼저 못 박는다.
		{ "shadow-off", [](ys::RenderPipeline&, DemoScene& scene)
		                {
		                    scene.SetTexturesEnabled(true); scene.SetAssetOnly(false);
		                    scene.SetTransparentEnabled(false);
		                    scene.SetShadowEnabled(false);
		                }, 3 },

		// E2 — 수동 비교 경로. Triworld SampleShadowProjTex 에 해당한다.
		{ "shadow-pcf-manual", [](ys::RenderPipeline&, DemoScene& scene)
		                       {
		                           scene.SetTexturesEnabled(true); scene.SetAssetOnly(false);
		                           scene.SetTransparentEnabled(false);
		                           scene.SetShadowEnabled(true);
		                           scene.SetPcfMode(0);
		                           scene.SetShadowBiasScale(1.0f);
		                       }, 3 },

		// E2 — 하드웨어 PCF. Triworld SampleShadowProjTex_HW_PCF_4x4.
		// 같은 16탭인데 경계가 더 매끄러워야 한다 (비교 후 보간이므로).
		{ "shadow-pcf-hw", [](ys::RenderPipeline&, DemoScene& scene)
		                   {
		                       scene.SetTexturesEnabled(true); scene.SetAssetOnly(false);
		                       scene.SetTransparentEnabled(false);
		                       scene.SetShadowEnabled(true);
		                       scene.SetPcfMode(1);
		                       scene.SetShadowBiasScale(1.0f);
		                   }, 3 },

		// E5 — 바이어스 세 단계. 실패 모드를 **일부러 골든으로 남긴다.**
		//
		// 보통 골든은 "올바른 결과"만 담는데, 여기서는 틀린 결과도 담는다.
		// 아크네와 피터패닝은 서로 반대 방향의 실패라, 둘 사이에 올바른 값이
		// 있다는 것을 보여주는 것이 한 장의 정답보다 설명력이 크다.
		// 나중에 바이어스 코드를 건드렸을 때 어느 방향으로 틀어졌는지도 잡힌다.
		//
		// **세 케이스 모두 해상도를 256²로 낮춘다.** 이게 이 사다리에서 제일
		// 많이 배운 부분이다.
		//
		// 처음에는 2048² 그대로 두고 바이어스만 흔들었다. 그런데 바이어스를
		// **0으로 내려도 아크네가 안 나왔다** — 반경 6에 2048²이면 텍셀
		// 하나가 담당하는 월드 크기가 작아서 깊이 오차가 부동소수 수준이다.
		//
		// 다음으로 그림자 범위를 반경 60으로 넓혀 텍셀을 키워봤다. 이번에는
		// 반대로 **그림자가 아예 사라졌다.** 바이어스는 정규화 깊이 단위인데
		// 범위를 넓히면 near~far 폭도 같이 커져서, 같은 0.0016이 8월드유닛이
		// 되어 버린다. 구가 바닥에서 1유닛 떠 있으니 전부 먹힌다.
		//   (측정 : bias-ok / bias-high 가 shadow-off 와 픽셀 단위로 동일했다)
		//
		// 해상도를 내리는 것이 옳은 축이다 — 텍셀의 월드 크기는 커지는데
		// 깊이 범위는 그대로라, 바이어스 값의 의미가 보존된다.
		//
		// 결론 : **바이어스는 텍셀의 월드 크기에 딸린 값이고, 깊이 범위에
		// 대해 정규화된 단위로 두면 두 축이 엉킨다.** Triworld가 g_DepthBias를
		// NumPad로 손으로 맞춰야 했던 이유가 이것이다.
		{ "shadow-bias-low", [](ys::RenderPipeline&, DemoScene& scene)
		                     {
		                         scene.SetTexturesEnabled(true); scene.SetAssetOnly(false);
		                         scene.SetTransparentEnabled(false);
		                         scene.SetShadowEnabled(true);
		                         scene.SetPcfMode(1);
		                         scene.SetShadowBiasScale(0.0f);    // 아크네
		                     }, 3, false, 256 },

		{ "shadow-bias-ok", [](ys::RenderPipeline&, DemoScene& scene)
		                    {
		                        scene.SetTexturesEnabled(true); scene.SetAssetOnly(false);
		                        scene.SetTransparentEnabled(false);
		                        scene.SetShadowEnabled(true);
		                        scene.SetPcfMode(1);
		                        scene.SetShadowBiasScale(1.0f);    // 적정
		                    }, 3, false, 256 },

		{ "shadow-bias-high", [](ys::RenderPipeline&, DemoScene& scene)
		                      {
		                          scene.SetTexturesEnabled(true); scene.SetAssetOnly(false);
		                          scene.SetTransparentEnabled(false);
		                          scene.SetShadowEnabled(true);
		                          scene.SetPcfMode(1);
		                          scene.SetShadowBiasScale(8.0f);    // 피터패닝
		                      }, 3, false, 256 },

		// E3 — 해상도 비교. Triworld 2048² vs MRenderer 4096².
		//
		// 같은 씬·같은 바이어스로 해상도만 바꾼다. 그림자 경계의 계단이
		// 얼마나 줄어드는지가 4배 메모리(16MB → 64MB)의 대가다.
		{ "shadow-res-2048", [](ys::RenderPipeline&, DemoScene& scene)
		                     {
		                         scene.SetTexturesEnabled(true); scene.SetAssetOnly(false);
		                         scene.SetTransparentEnabled(false);
		                         scene.SetShadowEnabled(true);
		                         scene.SetPcfMode(1);
		                     }, 3, false, 2048 },

		{ "shadow-res-4096", [](ys::RenderPipeline&, DemoScene& scene)
		                     {
		                         scene.SetTexturesEnabled(true); scene.SetAssetOnly(false);
		                         scene.SetTransparentEnabled(false);
		                         scene.SetShadowEnabled(true);
		                         scene.SetPcfMode(1);
		                     }, 3, false, 4096 },

		// 7번 : PBR. 원본의 UE 근사 BRDF (F1).
		//
		// 텍스처 없이 상수 metallic/roughness 로 도는 케이스라 **절차적**이다 —
		// 저장소에 골든을 커밋할 수 있다. 텍스처 케이스는 아래 에셋 쪽에 있다.
		//
		// 금속/비금속을 나눠 두 장 찍는다. 한 장만 보면 metallic 이 실제로
		// 먹었는지 알 수 없다 — 사다리 3·4·6과 같은 이유다.
		{ "pbr-metal", [](ys::RenderPipeline&, DemoScene& scene)
		               {
		                   scene.SetPbrOnly(true);
		                   scene.SetPbrTexturesEnabled(false);
		                   scene.SetPbrParams(1.0f, 0.25f);   // 금속, 매끈
		               }, 3 },

		{ "pbr-dielectric", [](ys::RenderPipeline&, DemoScene& scene)
		                    {
		                        scene.SetPbrOnly(true);
		                        scene.SetPbrTexturesEnabled(false);
		                        scene.SetPbrParams(0.0f, 0.25f);   // 비금속, 매끈
		                    }, 3 },

		// 거칠기 축. metallic 을 고정하고 roughness 만 바꾼다.
		// GGX 로브가 넓어지면서 하이라이트가 퍼지는 것이 보여야 한다.
		{ "pbr-rough", [](ys::RenderPipeline&, DemoScene& scene)
		               {
		                   scene.SetPbrOnly(true);
		                   scene.SetPbrTexturesEnabled(false);
		                   scene.SetPbrParams(1.0f, 0.85f);   // 금속, 거칢
		               }, 3 },

		// 에셋 케이스. 저장소 밖 에셋에 의존하므로 이 머신 전용이다 (C4).
		// 에셋이 없으면 러너가 건너뛴다 — 절차적 케이스의 판정은 그대로 유지된다.

		// 3번 : 노말맵. 같은 모델을 노말맵 off/on 으로 두 장 찍는다.
		// 한 장만 있으면 "노말맵이 실제로 먹었나"를 알 수 없다.
		{ "asset-dwarf-flat", [](ys::RenderPipeline&, DemoScene& scene)
		                      { scene.SetAssetOnly(true); scene.SetNormalMapEnabled(false);
		                        scene.SetTransparentEnabled(false); },
		                      3, /*requiresAsset*/ true },

		{ "asset-dwarf", [](ys::RenderPipeline&, DemoScene& scene)
		                 { scene.SetAssetOnly(true); scene.SetNormalMapEnabled(true);
		                   scene.SetTransparentEnabled(false); },
		                 3, /*requiresAsset*/ true },

		// 7번 에셋 케이스 : 실제 PBR 텍스처 세트 (F5 — 분리 3장).
		// Data/PBR/Sphere 의 baseColor/Metallic/Roughness/Normal/AO 를 쓴다.
		{ "asset-pbr-sphere", [](ys::RenderPipeline&, DemoScene& scene)
		                      {
		                          scene.SetPbrOnly(true);
		                          scene.SetPbrTexturesEnabled(true);
		                          scene.SetNormalMapEnabled(true);
		                      },
		                      3, /*requiresAsset*/ false, /*shadowRes*/ 0,
		                      /*requiresPbrTextures*/ true },

		// 노말맵 off/on 대조. 사다리 3번과 같은 이유로 두 장이 필요하다.
		{ "asset-pbr-sphere-flat", [](ys::RenderPipeline&, DemoScene& scene)
		                           {
		                               scene.SetPbrOnly(true);
		                               scene.SetPbrTexturesEnabled(true);
		                               scene.SetNormalMapEnabled(false);
		                           },
		                           3, /*requiresAsset*/ false, /*shadowRes*/ 0,
		                           /*requiresPbrTextures*/ true },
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
                   const GoldenOptions& options,
                   ys::ResourceHandle shadowMap)
{
	const std::wstring exeDir = GetExeDir();

	// 기준 이미지는 저장소에, 실패 산출물은 빌드 폴더에 둔다.
	const std::wstring goldenDir = exeDir + L"\\..\\..\\docs\\golden";
	const std::wstring outDir = exeDir + L"\\golden-out";

	EnsureDir(goldenDir);
	EnsureDir(outDir);

	ys::GoldenThreshold threshold;
	std::vector<ys::GoldenResult> results;

	// C4 — 케이스를 두 종류로 나눈다.
	//   절차적 케이스 : docs/golden    저장소에 커밋. 어느 머신에서든 재현
	//   에셋 케이스   : <에셋경로>/golden  저장소 밖. 이 머신 전용
	// 재현성 문제를 임계값으로 풀 수 없으니 경로로 가른다 (설계 노트 4.4).
	const std::wstring assetGoldenDir = std::wstring(kAssetRoot) + L"\\golden";
	EnsureDir(assetGoldenDir);

	for (const GoldenCase& testCase : kCases)
	{
		// 에셋이 없으면 그 케이스는 아예 돌리지 않는다.
		// 실패로 기록하면 에셋 없는 머신에서 항상 FAIL이 되어
		// 절차적 케이스의 판정이 묻힌다.
		// 모델과 PBR 텍스처는 서로 다른 파일이라 하나만 있을 수 있다.
		// 조건을 나눠 두면 한쪽이 없어도 다른 쪽 케이스는 그대로 돈다.
		const bool missingAsset = testCase.requiresAsset && !scene.HasAssetModel();
		const bool missingPbr = testCase.requiresPbrTextures && !scene.HasPbrTextures();

		if (missingAsset || missingPbr)
		{
			ys::GoldenResult skipped;
			skipped.name = testCase.name;
			skipped.passed = true;          // 판정 대상이 아니다
			skipped.created = true;         // 리포트에서 CREATED와 같은 칸에 표시
			skipped.message = missingPbr
				? "PBR 텍스처가 없어 건너뜀"
				: "에셋이 없어 건너뜀 : " + scene.AssetError();
			results.push_back(skipped);
			continue;
		}

		// 케이스는 자기가 쓰는 토글만 설정한다. 그러면 새 토글이 추가될 때
		// 기존 케이스가 조용히 바뀌므로, 매번 기본값에서 시작한다.
		scene.ResetToggles();

		// 그림자 맵 해상도도 케이스의 축이다 (E3/E5). 기본값은 2048.
		if (shadowMap.IsValid())
		{
			const uint32_t res = testCase.shadowRes ? testCase.shadowRes : 2048u;
			registry.Resize(shadowMap, res, res);
		}

		if (auto* p = pipeline.FindPass("Transparent"))
		{
			static_cast<ys::TransparentPass*>(p)->SetSortEnabled(true);
		}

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

		// 저장소 밖 파일에 의존하는 케이스는 기준 이미지도 저장소 밖에 둔다.
		// 모델이든 텍스처든 마찬가지다.
		const bool machineLocal = testCase.requiresAsset || testCase.requiresPbrTextures;

		const std::wstring goldenPath =
			(machineLocal ? assetGoldenDir : goldenDir) + L"\\" + caseNameW + L".png";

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
