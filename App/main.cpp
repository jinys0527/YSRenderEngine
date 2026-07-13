#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <DirectXMath.h>
#include <wrl/client.h>

#include "Device.h"
#include "Shader.h"
#include "Timer.h"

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
	HWND hwnd = InitWindow(hInstance, kWidth, kHeight);
	if (!hwnd) return 0;

	Device device;
	if (FAILED(device.Init(hwnd, kWidth, kHeight))) return 0;

	VertexShader vs;
	PixelShader  ps;
	if (FAILED(vs.Load(device.GetDevice(), L"..\\..\\App\\Shaders\\Triangle.hlsl"))) return 0;
	if (FAILED(ps.Load(device.GetDevice(), L"..\\..\\App\\Shaders\\Triangle.hlsl"))) return 0;

	const Vertex vertices[] =
	{
		{ {  0.0f,  0.5f, 0.5f }, { 1, 0, 0, 1 } },
		{ {  0.5f, -0.5f, 0.5f }, { 0, 1, 0, 1 } },
		{ { -0.5f, -0.5f, 0.5f }, { 0, 0, 1, 1 } },
	};

	ComPtr<ID3D11Buffer> vb;
	if (FAILED(device.CreateVertexBuffer(vertices, sizeof(vertices), &vb))) return 0;

	const D3D11_INPUT_ELEMENT_DESC layoutDesc[] =
	{
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
	};

	ComPtr<ID3D11InputLayout> layout;
	if (FAILED(device.CreateInputLayout(layoutDesc, _countof(layoutDesc), vs.GetCode(), &layout)))
		return 0;

	Timer timer;

	while (g_Running && MessagePump())
	{
		timer.Update();

		const float clearColor[4] = { 0.1f, 0.1f, 0.2f, 1.0f };
		device.Clear(clearColor);

		ID3D11DeviceContext* ctx = device.GetContext();
		UINT stride = sizeof(Vertex), offset = 0;
		ctx->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
		ctx->IASetInputLayout(layout.Get());
		ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		vs.Bind(ctx);
		ps.Bind(ctx);
		ctx->Draw(3, 0);

		device.Present();
	}

	device.Release();
	return 0;
}
