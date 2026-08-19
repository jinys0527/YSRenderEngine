#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <DirectXMath.h>
#include <wrl/client.h>

#include "Device.h"
#include "GpuProfiler.h"
#include "Shader.h"
#include "Timer.h"

#include "RenderPipeline.h"
#include "StateCache.h"
#include "ResourceRegistry.h"

#include "PbrPass.h"
#include "ShadowPass.h"
#include "TonemapPass.h"
#include "TransparentPass.h"
#include "DemoScene.h"
#include "OpaquePass.h"
#include "GoldenRunner.h"

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace DirectX;

namespace
{
	constexpr UINT kWidth  = 1280;
	constexpr UINT kHeight = 720;
	const wchar_t* kClassName  = L"YSRenderEngine";
	const wchar_t* kWindowName = L"YSRenderEngine - Triangle";

	bool g_Running = true;
}

LRESULT CALLBACK MsgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_KEYDOWN:
		if (wParam == VK_ESCAPE) DestroyWindow(hwnd);
		return 0;
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProc(hwnd, msg, wParam, lParam);
}

HWND InitWindow(HINSTANCE hInstance, UINT width, UINT height)
{
	WNDCLASSEX wc = { sizeof(WNDCLASSEX), CS_CLASSDC, MsgProc, 0, 0,
	                  hInstance, nullptr, LoadCursor(nullptr, IDC_ARROW),
	                  reinterpret_cast<HBRUSH>(GetStockObject(DKGRAY_BRUSH)),
	                  nullptr, kClassName, nullptr };
	RegisterClassEx(&wc);

	// 클라이언트 영역이 width x height가 되도록 창 전체 크기 보정
	RECT rc = { 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
	DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	AdjustWindowRect(&rc, style, FALSE);

	HWND hwnd = CreateWindow(kClassName, kWindowName, style,
	                         CW_USEDEFAULT, CW_USEDEFAULT,
	                         rc.right - rc.left, rc.bottom - rc.top,
	                         nullptr, nullptr, hInstance, nullptr);
	if (hwnd)
	{
		ShowWindow(hwnd, SW_SHOWDEFAULT);
		UpdateWindow(hwnd);
	}
	return hwnd;
}

bool MessagePump()
{
	MSG msg = {};
	while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
	{
		if (msg.message == WM_QUIT) return false;
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}
	return true;
}

struct Vertex
{
	XMFLOAT3 pos;
	XMFLOAT4 color;
};


int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int)
{
	const GoldenOptions golden = ParseGoldenOptions();

	HWND hwnd = InitWindow(hInstance, kWidth, kHeight);
	if (!hwnd) return 0;

	Device device;
	if (FAILED(device.Init(hwnd, kWidth, kHeight, golden.useWarp))) return 0;

	//-------------------------------------------------------------
	// 리소스 선언
	//
	// 크기를 화면 비례(scale)로 두면 리사이즈가 자동으로 따라온다.
	// Triworld는 RenderTarget::Resize()를 손으로 불러야 했다.
	//-------------------------------------------------------------
	ys::ResourceRegistry registry;

	ys::ResourceDesc colorDesc;
	colorDesc.kind = ys::ResourceKind::Color;
	colorDesc.scale = 1.0f;
	colorDesc.format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	const ys::ResourceHandle sceneColor = registry.Declare("SceneColor", colorDesc);

	ys::ResourceDesc depthDesc;
	depthDesc.kind = ys::ResourceKind::DepthStencil;
	depthDesc.scale = 1.0f;
	depthDesc.needStencil = true;      // 호수 반사(스텐실)를 대비해 미리 잡아둔다
	depthDesc.shaderReadable = false;
	const ys::ResourceHandle sceneDepth = registry.Declare("SceneDepth", depthDesc);

	// 그림자 맵. 화면 비례가 아니라 **절대 크기**로 선언한다 —
	// 그림자 품질은 창 크기와 무관하고, 라이트가 덮는 월드 영역에 대한
	// 텍셀 밀도로 정해진다. 1.4에서 둘 다 지원하게 둔 이유가 이것이다.
	//
	// 2048² 은 Triworld 의 값이다 (MRenderer 는 4096²). E3 비교 대상.
	ys::ResourceDesc shadowDesc;
	shadowDesc.kind = ys::ResourceKind::DepthStencil;
	shadowDesc.width = 2048;
	shadowDesc.height = 2048;
	shadowDesc.needStencil = false;     // → R32_TYPELESS. Triworld와 같은 포맷
	shadowDesc.shaderReadable = true;   // 조명 패스가 SRV로 읽는다
	const ys::ResourceHandle shadowMap = registry.Declare("ShadowMap", shadowDesc);

	const ys::ResourceHandle backbuffer = registry.DeclareBackbuffer("Backbuffer");

	if (FAILED(registry.Realize(device, kWidth, kHeight)))
	{
		MessageBoxW(hwnd, L"렌더 타겟 생성 실패", L"YSRenderEngine", MB_OK | MB_ICONERROR);
		return 0;
	}

	//-------------------------------------------------------------
	// 씬
	//-------------------------------------------------------------
	// 스테이트 캐시는 패스들이 공유한다. 같은 서술이면 같은 객체가 간다.
	ys::StateCache states;
	states.Init(device.GetDevice());

	DemoScene scene;
	if (FAILED(scene.Init(device, kWidth, kHeight)))
	{
		MessageBoxW(hwnd, L"씬 초기화 실패", L"YSRenderEngine", MB_OK | MB_ICONERROR);
		return 0;
	}

	//-------------------------------------------------------------
	// 패스 구성
	//-------------------------------------------------------------
	auto shadowPass = std::make_unique<ys::ShadowPass>(shadowMap);
	auto opaquePass = std::make_unique<ys::OpaquePass>(sceneColor, sceneDepth);
	auto pbrPass = std::make_unique<ys::PbrPass>(sceneColor, sceneDepth);
	auto transparentPass = std::make_unique<ys::TransparentPass>(sceneColor, sceneDepth);
	auto tonemapPass = std::make_unique<ys::TonemapPass>(sceneColor, backbuffer);

	// 투명 패스는 불투명과 같은 셰이더를 쓴다. 원본도 투명 유닛이 같은
	// Effect 를 썼다 — 다른 것은 정렬과 블렌드 상태뿐이다.
	// PBR 은 조명식이 다르니 셰이더가 따로다 (B4 — 전용 패스).
	if (FAILED(shadowPass->Init(device, states, L"..\\..\\App\\Shaders\\Shadow.hlsl")) ||
	    FAILED(opaquePass->Init(device, states, L"..\\..\\App\\Shaders\\Opaque.hlsl")) ||
	    FAILED(pbrPass->Init(device, states, L"..\\..\\App\\Shaders\\Pbr.hlsl")) ||
	    FAILED(transparentPass->Init(device, states, L"..\\..\\App\\Shaders\\Opaque.hlsl")) ||
	    FAILED(tonemapPass->Init(device, states, L"..\\..\\App\\Shaders\\Tonemap.hlsl")))
	{
		MessageBoxW(hwnd, L"셰이더 로드 실패", L"YSRenderEngine", MB_OK | MB_ICONERROR);
		return 0;
	}

	ys::ShadowPass* shadow = shadowPass.get();
	ys::OpaquePass* opaque = opaquePass.get();
	ys::PbrPass* pbr = pbrPass.get();
	ys::TransparentPass* transparent = transparentPass.get();
	ys::TonemapPass* tonemap = tonemapPass.get();

	// 그림자 맵을 쓰는 패스에게 출처를 알려준다. 리소스 의존은 Setup 의
	// Read 선언이 처리하고, 라이트 행렬은 이 포인터로 전달된다.
	opaque->SetShadowSource(shadowMap, shadow);
	pbr->SetShadowSource(shadowMap, shadow);
	transparent->SetShadowSource(shadowMap, shadow);

	// 순서가 중요하다. 그림자 맵을 만든 뒤에 읽어야 한다 —
	// Compile() 이 "쓴 적 없는 리소스를 읽는다"로 잡아준다.
	//
	// PBR 은 불투명 뒤, 투명 앞이다. 같은 Opaque 레이어를 나눠 그리므로
	// 둘 사이 순서는 결과에 영향이 없지만(깊이 테스트가 정리한다),
	// 불투명이 먼저 클리어해야 하므로 앞설 수는 없다.
	ys::RenderPipeline pipeline;
	pipeline.AddPass(std::move(shadowPass));
	pipeline.AddPass(std::move(opaquePass));
	pipeline.AddPass(std::move(pbrPass));
	pipeline.AddPass(std::move(transparentPass));
	pipeline.AddPass(std::move(tonemapPass));

	// Triworld 에셋 로드 시도. 저장소 밖 경로라 없을 수 있고,
	// 없어도 절차적 씬은 그대로 돈다 (C4 — 케이스 분리).
	{
		const bool loaded = scene.LoadAssetModel(device, kAssetRoot, "Dwarf");

		// PBR 텍스처도 같은 경로에서 온다. 없으면 상수 metallic/roughness로
		// 도는 절차적 케이스만 남는다.
		scene.LoadPbrTextures(device, kAssetRoot);

		// 텍스처가 조용히 안 붙는 경우를 찾을 수 있게 결과를 파일로 남긴다.
		// (모델은 정상인데 전부 흰색으로 나오고 에러가 없는 상황이 실제로 있었다)
		FILE* fp = nullptr;
		if (_wfopen_s(&fp, L"asset-log.txt", L"wb") == 0 && fp)
		{
			const unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
			fwrite(bom, 1, sizeof(bom), fp);

			const std::string header = loaded
				? "Dwarf 로드 성공\n\n"
				: "Dwarf 로드 실패 : " + scene.AssetError() + "\n\n";
			fwrite(header.data(), 1, header.size(), fp);

			const std::string log = scene.AssetLog();
			fwrite(log.data(), 1, log.size(), fp);
			fclose(fp);
		}
	}

	// 프레임 서술은 매번 새로 만들지 않고 씬이 채워 넣는다.
	ys::FrameData frameData;
	scene.BuildFrame(frameData);
	shadow->SetFrameData(&frameData);
	opaque->SetFrameData(&frameData);
	pbr->SetFrameData(&frameData);
	transparent->SetFrameData(&frameData);
	tonemap->SetFrameData(&frameData);

	// 의존성 검증. 쓰지 않은 리소스를 읽거나, 같은 리소스를 읽으면서
	// 동시에 쓰면 여기서 걸린다.
	std::vector<std::string> errors;
	if (!pipeline.Compile(registry, &errors))
	{
		std::wstring message = L"패스 의존성 오류:\n\n";
		for (const std::string& e : errors)
		{
			message += std::wstring(e.begin(), e.end()) + L"\n";
		}
		MessageBoxW(hwnd, message.c_str(), L"YSRenderEngine", MB_OK | MB_ICONERROR);
		return 0;
	}

	// 골든 테스트 모드 : 케이스를 돌리고 종료 코드로 성패를 알린다.
	// 계측은 붙이지 않는다 — 검증 실행에 프로파일링 부하를 섞지 않는다.
	if (golden.enabled)
	{
		const int failed = RunGoldenTests(device, pipeline, registry, scene, frameData, &states, golden, shadowMap);

		states.Release();
		registry.Release();
		device.Release();
		return failed;
	}

	// 패스 경계가 명시적이라 계측이 한 줄로 붙는다.
	ys::GpuProfiler profiler;
	profiler.SetResolution(kWidth, kHeight);
	pipeline.SetProfiler(&profiler);

	Timer timer;
	uint64_t frameIndex = 0;

	while (g_Running && MessagePump())
	{
		timer.Update();

		ys::PassContext ctx;
		ctx.device = &device;
		ctx.dxdc = device.GetContext();
		ctx.registry = &registry;
		ctx.deltaTime = timer.GetDelta();
		ctx.frameIndex = frameIndex++;

		pipeline.Execute(ctx);

		device.Present();
	}

	profiler.Flush();
	states.Release();
	registry.Release();
	device.Release();
	return 0;
}
