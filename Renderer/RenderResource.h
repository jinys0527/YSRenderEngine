#pragma once

// 렌더 패스가 주고받는 리소스의 핸들과 서술.
//
// 패스는 D3D 객체를 직접 들지 않고 핸들만 안다. 실제 생성과 수명은
// ResourceRegistry가 맡는다. 이렇게 해야 패스가 "무엇을 읽고 쓰는지"만
// 선언하고, 바인딩은 파이프라인이 대신 할 수 있다.

#include <cstdint>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>

namespace ys
{
	// 리소스 핸들. 값 타입이고 ResourceRegistry 안에서만 의미가 있다.
	struct ResourceHandle
	{
		static constexpr uint32_t kInvalid = 0xFFFFFFFFu;

		uint32_t id = kInvalid;

		bool IsValid() const { return id != kInvalid; }
		bool operator==(const ResourceHandle& rhs) const { return id == rhs.id; }
		bool operator!=(const ResourceHandle& rhs) const { return id != rhs.id; }
	};

	enum class ResourceKind
	{
		Color,        // 렌더 타겟 + 셰이더 리소스
		DepthStencil, // 뎁스 스텐실 + (옵션) 셰이더 리소스
		Backbuffer,   // 스왑체인이 소유. Registry는 참조만 한다
	};

	// 크기 지정 방식
	//   width/height가 0이면 화면 크기 x scale 로 계산한다.
	//   화면 비례로 두면 리사이즈가 자동으로 따라온다 —
	//   Triworld는 RenderTarget::Resize()를 손으로 불러야 했다.
	struct ResourceDesc
	{
		ResourceKind kind = ResourceKind::Color;

		uint32_t width = 0;
		uint32_t height = 0;
		float    scale = 1.0f;

		DXGI_FORMAT format = DXGI_FORMAT_R16G16B16A16_FLOAT;

		// 뎁스를 나중에 SRV로 읽어야 하면 true.
		// (그림자 맵이 여기 해당한다)
		bool shaderReadable = true;

		// 스텐실이 필요한가. 호수 반사가 스텐실을 쓴다.
		bool needStencil = false;

		UINT sampleCount = 1;
	};

	// 패스가 리소스를 어떤 자격으로 참조하는가
	enum class AccessType
	{
		Read,   // SRV로 읽는다
		Write,  // RTV/DSV로 쓴다
	};
}
