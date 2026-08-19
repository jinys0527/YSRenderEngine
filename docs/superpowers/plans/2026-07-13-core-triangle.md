# Core + 삼각형 렌더링 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Yena 의존이 없는 Core(Device/Shader/Math/Timer) 라이브러리를 새로 작성하고 App에서 삼각형 렌더링을 확인한다 (MVP 목표 1).

**Architecture:** Triworld의 전역함수 스타일 Device/Shader를 클래스로 재설계한다. `Device`는 D3D11 디바이스/스왑체인/RTV/DSV/뷰포트와 버퍼 생성 헬퍼를 소유하고, `VertexShader`/`PixelShader`는 HLSL 컴파일+생성+바인딩을 담당한다. App은 Win32 창 + 메시지 펌프 + 렌더루프로 삼각형을 그린다.

**Tech Stack:** C++17, Win32, Direct3D 11, DirectXMath, WRL ComPtr, D3DCompiler. 외부 라이브러리 의존 없음 (Yena/DXTK 미사용).

## Global Constraints

- 교수님 제공 코드(Yena) 호출·포함 절대 금지: `ynError`, `ynTextDraw`, `YenaSetup`, `Yena.h`, `DXTK.h` 등장 시 실패.
- 툴셋 v143, C++17, x64 Debug/Release만 (이미 vcxproj에 설정됨).
- Core는 최하위 레이어: 다른 프로젝트 헤더를 include하지 않는다.
- 테스트는 시각적 확인 중심 (스펙의 "테스트 방식" 절). 각 태스크는 빌드 성공이 게이트, 마지막 태스크는 삼각형 화면 확인이 게이트.
- 빌드 명령 (PowerShell):
  ```powershell
  $msbuild = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe
  & $msbuild C:\ys\YSRenderEngine\YSRenderEngine.sln /p:Configuration=Debug /p:Platform=x64 /m /v:m
  ```
  Expected: `Build succeeded. 0 Error(s)` (경고는 허용).
- 커밋 메시지는 conventional commits (`feat:`, `chore:` 등).

---

### Task 1: Core — Math 이식

**Files:**
- Create: `Core/Math.h`
- Create: `Core/Math.cpp`
- Modify: `Core/Core.vcxproj` (빈 ItemGroup 두 개에 파일 등록)

**Interfaces:**
- Consumes: 없음
- Produces: `const DirectX::XMFLOAT4X4 MatrixIdentity`, `DirectX::XMFLOAT3 Lerp(DirectX::XMFLOAT3 sp, DirectX::XMFLOAT3 ep, float s)`, `float Lerp(float sp, float ep, float s)`

원본: `C:\ys\Triworld\Src\Math.h/.cpp`. Yena 미참조 확인됨. `ynLerp` → `Lerp`로 개명하고, 원본이 `MatrixIdentity` 초기화에 쓰던 DXTK `SimpleMath::Matrix::Identity`를 `XMMatrixIdentity()` 저장으로 교체한다 (DXTK 의존 제거).

- [ ] **Step 1: Core/Math.h 작성**

```cpp
#pragma once
#include <DirectXMath.h>

extern const DirectX::XMFLOAT4X4 MatrixIdentity;

DirectX::XMFLOAT3 Lerp(DirectX::XMFLOAT3 sp, DirectX::XMFLOAT3 ep, float s);
float Lerp(float sp, float ep, float s);
```

- [ ] **Step 2: Core/Math.cpp 작성**

```cpp
#include "Math.h"

using namespace DirectX;

const XMFLOAT4X4 MatrixIdentity = []
{
	XMFLOAT4X4 m;
	XMStoreFloat4x4(&m, XMMatrixIdentity());
	return m;
}();

XMFLOAT3 Lerp(XMFLOAT3 sp, XMFLOAT3 ep, float s)
{
	XMFLOAT3 pos;
	XMVECTOR vResult = XMVectorLerp(XMLoadFloat3(&sp), XMLoadFloat3(&ep), s);
	XMStoreFloat3(&pos, vResult);
	return pos;
}

float Lerp(float sp, float ep, float s)
{
	return sp * (1 - s) + ep * s;
}
```

- [ ] **Step 3: Core.vcxproj에 파일 등록**

`Core/Core.vcxproj`의 연속된 두 빈 `<ItemGroup>`(`<Import Project="$(VCTargetsPath)\Microsoft.Cpp.targets" />` 바로 위)을 다음으로 교체:

```xml
  <ItemGroup>
    <ClInclude Include="Math.h" />
  </ItemGroup>
  <ItemGroup>
    <ClCompile Include="Math.cpp" />
  </ItemGroup>
```

- [ ] **Step 4: 빌드 확인**

Global Constraints의 빌드 명령 실행. Expected: `Build succeeded`.

- [ ] **Step 5: Commit**

```powershell
git add Core/Math.h Core/Math.cpp Core/Core.vcxproj
git commit -m "feat(core): port Math from Triworld (Lerp, MatrixIdentity), drop DXTK dependency"
```

---

### Task 2: Core — Timer 재작성 (Yena 제거, QPC 기반)

**Files:**
- Create: `Core/Timer.h`
- Create: `Core/Timer.cpp`
- Modify: `Core/Core.vcxproj`

**Interfaces:**
- Consumes: 없음
- Produces: `class Timer` — `void Reset()`, `float Update()` (지난 프레임 이후 경과초 반환), `void Suspend()`, `void Resume()`, `bool IsSuspend() const`, `float GetDelta() const`

원본: `C:\ys\Triworld\Src\Timer.h/.cpp`. `Info()`(ynTextDraw 사용)와 디버그 카운터는 폐기. `GetTickCount64`(±15ms 정밀도) 대신 `QueryPerformanceCounter`로 교체.

- [ ] **Step 1: Core/Timer.h 작성**

```cpp
#pragma once
#include <cstdint>

class Timer
{
public:
	Timer() { Reset(); }

	void  Reset();
	float Update();
	void  Suspend();
	void  Resume();

	bool  IsSuspend() const { return m_IsSuspend; }
	float GetDelta()  const { return m_Delta; }

private:
	int64_t m_Freq      = 0;
	int64_t m_PrevCount = 0;
	float   m_Delta     = 0.0f;
	bool    m_IsSuspend = false;
};
```

- [ ] **Step 2: Core/Timer.cpp 작성**

```cpp
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Timer.h"

void Timer::Reset()
{
	LARGE_INTEGER freq, count;
	QueryPerformanceFrequency(&freq);
	QueryPerformanceCounter(&count);
	m_Freq      = freq.QuadPart;
	m_PrevCount = count.QuadPart;
	m_Delta     = 0.0f;
	m_IsSuspend = false;
}

float Timer::Update()
{
	if (m_IsSuspend)
	{
		m_Delta = 0.0f;
		return 0.0f;
	}

	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	m_Delta     = static_cast<float>(count.QuadPart - m_PrevCount) / m_Freq;
	m_PrevCount = count.QuadPart;
	return m_Delta;
}

void Timer::Suspend()
{
	m_Delta     = 0.0f;
	m_IsSuspend = true;
}

void Timer::Resume()
{
	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	m_PrevCount = count.QuadPart;
	m_IsSuspend = false;
}
```

- [ ] **Step 3: Core.vcxproj에 파일 추가**

```xml
    <ClInclude Include="Timer.h" />
```
를 `<ClInclude Include="Math.h" />` 아래에,
```xml
    <ClCompile Include="Timer.cpp" />
```
를 `<ClCompile Include="Math.cpp" />` 아래에 추가.

- [ ] **Step 4: 빌드 확인**

Global Constraints의 빌드 명령 실행. Expected: `Build succeeded`.

- [ ] **Step 5: Commit**

```powershell
git add Core/Timer.h Core/Timer.cpp Core/Core.vcxproj
git commit -m "feat(core): rewrite Timer on QueryPerformanceCounter, drop Yena debug output"
```

---

### Task 3: Core — Common.h(축소) + ConstBufferStruct.h(본 팔레트 추가)

**Files:**
- Create: `Core/Common.h`
- Create: `Core/ConstBufferStruct.h`
- Modify: `Core/Core.vcxproj`

**Interfaces:**
- Consumes: 없음
- Produces: 텍스처 슬롯 enum (`TEX0_`, `TEX1_`, `SPEC_`, `BUMP_`, `ENV_`, `TEX_MAX_`), `struct cbMATERIAL`, `struct cbBONEPALETTE` (`MAX_BONES = 256`)

마이그레이션 문서 결정사항: Common.h는 PBR/Shadow용 슬롯(`METALLIC_`, `AO_`, `ROUGHNESS_`, `MAGICCIRCLE`, `SHADOWMAP_`, `MASK_`, `MASK2_`, `BUMP2_`, `CUBEENV_`) 제외한 축소판. cbBONEPALETTE는 신규 (스키닝 스펙 항목).

- [ ] **Step 1: Core/Common.h 작성**

```cpp
#pragma once

// 텍스처 슬롯 인덱스. Material/Effect의 텍스처 바인딩 슬롯 번호.
// PBR/Shadow용 슬롯은 해당 후속 스펙에서 추가한다.
enum
{
	TEX0_,
	TEX1_,
	SPEC_,
	BUMP_,
	ENV_,

	TEX_MAX_
};
```

- [ ] **Step 2: Core/ConstBufferStruct.h 작성**

```cpp
#pragma once
#include <DirectXMath.h>
#include <windows.h>

//! 재질 정보용 상수버퍼 구조체
struct cbMATERIAL
{
	DirectX::XMVECTOR Diffuse;		//!< 주 광량(확산광)의 반사율(%)
	DirectX::XMVECTOR Ambient;		//!< 보조 광량(주변광)의 반사율(%)
	DirectX::XMVECTOR Specular;
	DirectX::XMVECTOR Emissive;
	FLOAT             Alpha;
	FLOAT             Power;		//!< 거칠기
	BOOL              bTexOn;
};

//! 스키닝 본 팔레트 상수버퍼 구조체
constexpr UINT MAX_BONES = 256;

struct cbBONEPALETTE
{
	DirectX::XMFLOAT4X4 Bones[MAX_BONES];	//!< 본별 스키닝 행렬 (행우선 저장, 셰이더에서 mul(v, M))
};
```

- [ ] **Step 3: Core.vcxproj에 파일 추가**

ClInclude ItemGroup에 추가:

```xml
    <ClInclude Include="Common.h" />
    <ClInclude Include="ConstBufferStruct.h" />
```

- [ ] **Step 4: 빌드 확인**

Global Constraints의 빌드 명령 실행. Expected: `Build succeeded`.

- [ ] **Step 5: Commit**

```powershell
git add Core/Common.h Core/ConstBufferStruct.h Core/Core.vcxproj
git commit -m "feat(core): add texture slot enum (MVP subset) and constant buffer structs incl. bone palette"
```

---

### Task 4: Core — Shader 클래스 (컴파일/생성/바인딩)

**Files:**
- Create: `Core/Shader.h`
- Create: `Core/Shader.cpp`
- Modify: `Core/Core.vcxproj`

**Interfaces:**
- Consumes: 없음
- Produces:
  - `HRESULT CompileShader(const wchar_t* path, const char* entry, const char* target, ID3DBlob** ppCode)` — 실패 시 컴파일 에러를 디버그 출력창에 남김
  - `class VertexShader` — `HRESULT Load(ID3D11Device* dev, const wchar_t* path, const char* entry = "VSMain")`, `void Bind(ID3D11DeviceContext* ctx)`, `ID3DBlob* GetCode() const` (입력 레이아웃 생성용 바이트코드)
  - `class PixelShader` — `HRESULT Load(ID3D11Device* dev, const wchar_t* path, const char* entry = "PSMain")`, `void Bind(ID3D11DeviceContext* ctx)`

원본: `C:\ys\Triworld\Src\Shader.h/.cpp`의 전역 `g_pVS[]`/`ShaderLoad`/`ShaderCompile`을 클래스로 재설계. 전역 셰이더 배열(`FX_DEFAULT` 등)과 전역 상수버퍼(`g_pCB` 등)는 폐기 — 셰이더 소유는 사용처(App/Renderer)가 한다. `ynError` 호출은 `OutputDebugStringA`로 대체.

- [ ] **Step 1: Core/Shader.h 작성**

```cpp
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

HRESULT CompileShader(const wchar_t* path, const char* entry, const char* target, ID3DBlob** ppCode);

class VertexShader
{
public:
	HRESULT Load(ID3D11Device* dev, const wchar_t* path, const char* entry = "VSMain");
	void    Bind(ID3D11DeviceContext* ctx);

	ID3DBlob* GetCode() const { return m_Code.Get(); }

private:
	Microsoft::WRL::ComPtr<ID3D11VertexShader> m_VS;
	Microsoft::WRL::ComPtr<ID3DBlob>           m_Code;
};

class PixelShader
{
public:
	HRESULT Load(ID3D11Device* dev, const wchar_t* path, const char* entry = "PSMain");
	void    Bind(ID3D11DeviceContext* ctx);

private:
	Microsoft::WRL::ComPtr<ID3D11PixelShader> m_PS;
};
```

- [ ] **Step 2: Core/Shader.cpp 작성**

```cpp
#include "Shader.h"

#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler")

using Microsoft::WRL::ComPtr;

HRESULT CompileShader(const wchar_t* path, const char* entry, const char* target, ID3DBlob** ppCode)
{
	UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#ifdef _DEBUG
	flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

	ComPtr<ID3DBlob> error;
	HRESULT hr = D3DCompileFromFile(path, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
	                                entry, target, flags, 0, ppCode, &error);
	if (FAILED(hr) && error)
	{
		OutputDebugStringA(static_cast<const char*>(error->GetBufferPointer()));
	}
	return hr;
}

HRESULT VertexShader::Load(ID3D11Device* dev, const wchar_t* path, const char* entry)
{
	HRESULT hr = CompileShader(path, entry, "vs_5_0", &m_Code);
	if (FAILED(hr)) return hr;

	return dev->CreateVertexShader(m_Code->GetBufferPointer(), m_Code->GetBufferSize(),
	                               nullptr, &m_VS);
}

void VertexShader::Bind(ID3D11DeviceContext* ctx)
{
	ctx->VSSetShader(m_VS.Get(), nullptr, 0);
}

HRESULT PixelShader::Load(ID3D11Device* dev, const wchar_t* path, const char* entry)
{
	ComPtr<ID3DBlob> code;
	HRESULT hr = CompileShader(path, entry, "ps_5_0", &code);
	if (FAILED(hr)) return hr;

	return dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(),
	                              nullptr, &m_PS);
}

void PixelShader::Bind(ID3D11DeviceContext* ctx)
{
	ctx->PSSetShader(m_PS.Get(), nullptr, 0);
}
```

- [ ] **Step 3: Core.vcxproj에 파일 추가**

ClInclude에 `<ClInclude Include="Shader.h" />`, ClCompile에 `<ClCompile Include="Shader.cpp" />` 추가.

- [ ] **Step 4: 빌드 확인**

Global Constraints의 빌드 명령 실행. Expected: `Build succeeded`.

- [ ] **Step 5: Commit**

```powershell
git add Core/Shader.h Core/Shader.cpp Core/Core.vcxproj
git commit -m "feat(core): rewrite shader framework as VertexShader/PixelShader classes"
```

---

### Task 5: Core — Device 클래스 (디바이스/스왑체인/버퍼 헬퍼)

**Files:**
- Create: `Core/Device.h`
- Create: `Core/Device.cpp`
- Modify: `Core/Core.vcxproj`

**Interfaces:**
- Consumes: 없음
- Produces: `class Device` —
  - `HRESULT Init(HWND hwnd, UINT width, UINT height)` / `void Release()`
  - `void Clear(const float color[4])` (RTV+DSV 클리어) / `void Present()`
  - `ID3D11Device* GetDevice() const` / `ID3D11DeviceContext* GetContext() const`
  - `HRESULT CreateVertexBuffer(const void* data, UINT size, ID3D11Buffer** ppVB)`
  - `HRESULT CreateIndexBuffer(const void* data, UINT size, ID3D11Buffer** ppIB)`
  - `HRESULT CreateConstantBuffer(UINT size, ID3D11Buffer** ppCB)` (16바이트 정렬 내부 처리)
  - `void UpdateBuffer(ID3D11Buffer* buf, const void* data, UINT size)` (UpdateSubresource)
  - `HRESULT CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* desc, UINT num, ID3DBlob* vsCode, ID3D11InputLayout** ppLayout)`

원본: `C:\ys\Triworld\Src\Device.h/.cpp`의 `DXSetup`/`CreateDeviceSwapChain`/`CreateRenderTarget`/`CreateDepthStencil`/`SetViewPort`/버퍼 함수들을 클래스로 재설계. Yena 호출(`ynError`, `YenaSetup`), ResourceManager, 상태객체 배열(`g_DSState[]` 등), 디스플레이모드 전환/디바이스 리셋은 전부 제외 (MVP는 창모드 고정, 상태객체는 D3D 기본값 사용). 창모드 고정이므로 스왑 이펙트는 `DXGI_SWAP_EFFECT_DISCARD`, MSAA 없음(`SampleDesc.Count=1`), 깊이 포맷 `DXGI_FORMAT_D24_UNORM_S8_UINT`.

- [ ] **Step 1: Core/Device.h 작성**

```cpp
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#pragma comment(lib, "d3d11")

class Device
{
public:
	HRESULT Init(HWND hwnd, UINT width, UINT height);
	void    Release();

	void Clear(const float color[4]);
	void Present();

	ID3D11Device*        GetDevice()  const { return m_Device.Get(); }
	ID3D11DeviceContext* GetContext() const { return m_Context.Get(); }

	HRESULT CreateVertexBuffer(const void* data, UINT size, ID3D11Buffer** ppVB);
	HRESULT CreateIndexBuffer(const void* data, UINT size, ID3D11Buffer** ppIB);
	HRESULT CreateConstantBuffer(UINT size, ID3D11Buffer** ppCB);
	void    UpdateBuffer(ID3D11Buffer* buf, const void* data, UINT size);
	HRESULT CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* desc, UINT num,
	                          ID3DBlob* vsCode, ID3D11InputLayout** ppLayout);

private:
	HRESULT CreateDeviceSwapChain(HWND hwnd, UINT width, UINT height);
	HRESULT CreateRenderTarget();
	HRESULT CreateDepthStencil(UINT width, UINT height);
	void    SetViewport(UINT width, UINT height);

	Microsoft::WRL::ComPtr<ID3D11Device>           m_Device;
	Microsoft::WRL::ComPtr<ID3D11DeviceContext>    m_Context;
	Microsoft::WRL::ComPtr<IDXGISwapChain>         m_SwapChain;
	Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_RTView;
	Microsoft::WRL::ComPtr<ID3D11Texture2D>        m_DSBuffer;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_DSView;
};
```

- [ ] **Step 2: Core/Device.cpp 작성**

```cpp
#include "Device.h"

using Microsoft::WRL::ComPtr;

HRESULT Device::Init(HWND hwnd, UINT width, UINT height)
{
	HRESULT hr = CreateDeviceSwapChain(hwnd, width, height);
	if (FAILED(hr)) return hr;

	hr = CreateRenderTarget();
	if (FAILED(hr)) return hr;

	hr = CreateDepthStencil(width, height);
	if (FAILED(hr)) return hr;

	m_Context->OMSetRenderTargets(1, m_RTView.GetAddressOf(), m_DSView.Get());
	SetViewport(width, height);

	return S_OK;
}

void Device::Release()
{
	if (m_Context) m_Context->ClearState();

	m_DSView.Reset();
	m_DSBuffer.Reset();
	m_RTView.Reset();
	m_SwapChain.Reset();
	m_Context.Reset();
	m_Device.Reset();
}

void Device::Clear(const float color[4])
{
	m_Context->ClearRenderTargetView(m_RTView.Get(), color);
	m_Context->ClearDepthStencilView(m_DSView.Get(),
	                                 D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
}

void Device::Present()
{
	m_SwapChain->Present(1, 0);		// VSync On
}

HRESULT Device::CreateDeviceSwapChain(HWND hwnd, UINT width, UINT height)
{
	UINT flags = 0;
#ifdef _DEBUG
	flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

	DXGI_SWAP_CHAIN_DESC sd = {};
	sd.Windowed                         = TRUE;
	sd.OutputWindow                     = hwnd;
	sd.BufferCount                      = 1;
	sd.BufferDesc.Width                 = width;
	sd.BufferDesc.Height                = height;
	sd.BufferDesc.Format                = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.BufferDesc.RefreshRate.Numerator = 60;
	sd.BufferDesc.RefreshRate.Denominator = 1;
	sd.BufferUsage                      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.SwapEffect                       = DXGI_SWAP_EFFECT_DISCARD;
	sd.SampleDesc.Count                 = 1;
	sd.SampleDesc.Quality               = 0;

	D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;

	return D3D11CreateDeviceAndSwapChain(
		nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
		&level, 1, D3D11_SDK_VERSION,
		&sd, &m_SwapChain, &m_Device, nullptr, &m_Context);
}

HRESULT Device::CreateRenderTarget()
{
	ComPtr<ID3D11Texture2D> backBuffer;
	HRESULT hr = m_SwapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
	if (FAILED(hr)) return hr;

	return m_Device->CreateRenderTargetView(backBuffer.Get(), nullptr, &m_RTView);
}

HRESULT Device::CreateDepthStencil(UINT width, UINT height)
{
	D3D11_TEXTURE2D_DESC td = {};
	td.Width              = width;
	td.Height             = height;
	td.MipLevels          = 1;
	td.ArraySize          = 1;
	td.Format             = DXGI_FORMAT_D24_UNORM_S8_UINT;
	td.SampleDesc.Count   = 1;
	td.SampleDesc.Quality = 0;
	td.Usage              = D3D11_USAGE_DEFAULT;
	td.BindFlags          = D3D11_BIND_DEPTH_STENCIL;

	HRESULT hr = m_Device->CreateTexture2D(&td, nullptr, &m_DSBuffer);
	if (FAILED(hr)) return hr;

	D3D11_DEPTH_STENCIL_VIEW_DESC dd = {};
	dd.Format             = td.Format;
	dd.ViewDimension      = D3D11_DSV_DIMENSION_TEXTURE2D;
	dd.Texture2D.MipSlice = 0;

	return m_Device->CreateDepthStencilView(m_DSBuffer.Get(), &dd, &m_DSView);
}

void Device::SetViewport(UINT width, UINT height)
{
	D3D11_VIEWPORT vp = {};
	vp.Width    = static_cast<FLOAT>(width);
	vp.Height   = static_cast<FLOAT>(height);
	vp.MinDepth = 0.0f;
	vp.MaxDepth = 1.0f;

	m_Context->RSSetViewports(1, &vp);
}

HRESULT Device::CreateVertexBuffer(const void* data, UINT size, ID3D11Buffer** ppVB)
{
	D3D11_BUFFER_DESC bd = {};
	bd.Usage     = D3D11_USAGE_DEFAULT;
	bd.ByteWidth = size;
	bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;

	D3D11_SUBRESOURCE_DATA sd = {};
	sd.pSysMem = data;

	return m_Device->CreateBuffer(&bd, &sd, ppVB);
}

HRESULT Device::CreateIndexBuffer(const void* data, UINT size, ID3D11Buffer** ppIB)
{
	D3D11_BUFFER_DESC bd = {};
	bd.Usage     = D3D11_USAGE_DEFAULT;
	bd.ByteWidth = size;
	bd.BindFlags = D3D11_BIND_INDEX_BUFFER;

	D3D11_SUBRESOURCE_DATA sd = {};
	sd.pSysMem = data;

	return m_Device->CreateBuffer(&bd, &sd, ppIB);
}

HRESULT Device::CreateConstantBuffer(UINT size, ID3D11Buffer** ppCB)
{
	D3D11_BUFFER_DESC bd = {};
	bd.Usage     = D3D11_USAGE_DEFAULT;
	bd.ByteWidth = (size + 15) & ~15u;		// 상수버퍼는 16바이트 배수 필수
	bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

	return m_Device->CreateBuffer(&bd, nullptr, ppCB);
}

void Device::UpdateBuffer(ID3D11Buffer* buf, const void* data, UINT size)
{
	m_Context->UpdateSubresource(buf, 0, nullptr, data, size, 0);
}

HRESULT Device::CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* desc, UINT num,
                                  ID3DBlob* vsCode, ID3D11InputLayout** ppLayout)
{
	return m_Device->CreateInputLayout(desc, num,
	                                   vsCode->GetBufferPointer(), vsCode->GetBufferSize(),
	                                   ppLayout);
}
```

- [ ] **Step 3: Core.vcxproj에 파일 추가**

ClInclude에 `<ClInclude Include="Device.h" />`, ClCompile에 `<ClCompile Include="Device.cpp" />` 추가.

- [ ] **Step 4: 빌드 확인**

Global Constraints의 빌드 명령 실행. Expected: `Build succeeded`.

- [ ] **Step 5: Commit**

```powershell
git add Core/Device.h Core/Device.cpp Core/Core.vcxproj
git commit -m "feat(core): rewrite D3D11 device layer as Device class, no Yena dependency"
```

---

### Task 6: App — 윈도우 + 삼각형 데모 (시각 확인)

**Files:**
- Create: `App/main.cpp`
- Create: `App/Shaders/Triangle.hlsl`
- Modify: `App/App.vcxproj`

**Interfaces:**
- Consumes: `Device` (Init/Clear/Present/CreateVertexBuffer/CreateInputLayout — Task 5), `VertexShader`/`PixelShader` (Load/Bind/GetCode — Task 4), `Timer` (Update — Task 2)
- Produces: 실행 가능한 `App.exe` — 이후 데모 씬의 뼈대

원본 참고: `C:\ys\Triworld\Src\main.cpp`의 InitWindow/MessagePump 구조. 피킹/전체화면 전환/디바이스 리셋은 제외.

- [ ] **Step 1: App/Shaders/Triangle.hlsl 작성**

```hlsl
struct VSInput
{
	float3 pos   : POSITION;
	float4 color : COLOR;
};

struct PSInput
{
	float4 pos   : SV_POSITION;
	float4 color : COLOR;
};

PSInput VSMain(VSInput input)
{
	PSInput output;
	output.pos   = float4(input.pos, 1.0f);
	output.color = input.color;
	return output;
}

float4 PSMain(PSInput input) : SV_TARGET
{
	return input.color;
}
```

- [ ] **Step 2: App/main.cpp 작성**

```cpp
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
	if (FAILED(vs.Load(device.GetDevice(), L"..\\App\\Shaders\\Triangle.hlsl"))) return 0;
	if (FAILED(ps.Load(device.GetDevice(), L"..\\App\\Shaders\\Triangle.hlsl"))) return 0;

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
```

- [ ] **Step 3: App.vcxproj에 파일 등록**

`App/App.vcxproj`의 연속된 두 빈 `<ItemGroup>`(`<ProjectReference ...>` ItemGroup 바로 위)을 다음으로 교체:

```xml
  <ItemGroup>
  </ItemGroup>
  <ItemGroup>
    <ClCompile Include="main.cpp" />
  </ItemGroup>
  <ItemGroup>
    <None Include="Shaders\Triangle.hlsl" />
  </ItemGroup>
```

주의: `.hlsl`은 `<None>`으로 등록 — `<FXCompile>`로 잡히면 VS가 빌드타임 컴파일을 시도한다. 셰이더는 런타임에 `CompileShader`로 컴파일한다.

- [ ] **Step 4: 빌드 확인**

Global Constraints의 빌드 명령 실행. Expected: `Build succeeded` (이 시점부터 App.exe 링크 성공).

- [ ] **Step 5: 시각 확인 (MVP 목표 1 게이트)**

```powershell
Start-Process -WorkingDirectory C:\ys\YSRenderEngine\x64\Debug C:\ys\YSRenderEngine\x64\Debug\App.exe
```

Expected: 어두운 남색 배경에 RGB 그라데이션 삼각형이 보이는 1280x720 창. ESC로 종료. 스크린샷 저장 후 확인.

주의: 셰이더 경로 `..\App\Shaders\Triangle.hlsl`는 작업 디렉토리가 `x64\Debug`일 때 기준. exe를 다른 위치에서 실행하면 셰이더 로드 실패로 즉시 종료된다 (이후 Assets 스펙에서 경로 처리 개선).

- [ ] **Step 6: Commit**

```powershell
git add App/main.cpp App/Shaders/Triangle.hlsl App/App.vcxproj
git commit -m "feat(app): add window framework and triangle demo (MVP goal 1)"
```

---

## Self-Review 결과

- **Spec coverage:** MVP 목표 1(삼각형 렌더링)과 마이그레이션 문서의 Core 대상 전체(Math 이식, Timer 수정이식, Common 축소이식, ConstBufferStruct 수정이식+본팔레트, Device/Shader 재작성, main 재작성)를 Task 1–6이 커버. IDeviceResource/Projection/ResourceManager는 폐기/이동 확정이라 태스크 없음 (의도됨).
- **Placeholder scan:** 통과 — 모든 코드 스텝에 완전한 코드 포함.
- **Type consistency:** Task 6이 소비하는 `Device::Init/Clear/Present/CreateVertexBuffer/CreateInputLayout`, `VertexShader::Load/Bind/GetCode`, `PixelShader::Load/Bind`, `Timer::Update` 시그니처가 Task 2/4/5 정의와 일치 확인.

## 변경 이력

- 2026-07-13: 초안 작성.
