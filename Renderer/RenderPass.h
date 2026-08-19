#pragma once

// 렌더 패스의 공통 인터페이스.
//
// 패스는 두 가지를 한다.
//   Setup   : 무엇을 읽고 무엇에 쓰는지 선언한다 (초기화 때 1회)
//   Execute : 실제로 그린다
//
// 렌더 타겟 바인딩, 뷰포트, 클리어, 충돌하는 SRV 해제는 파이프라인이
// Setup에서 받은 선언대로 대신 한다. 패스는 그리기에만 집중한다.

#include <string_view>
#include <vector>

#include "RenderResource.h"

class Device;

namespace ys
{
	class ResourceRegistry;

	// 패스가 선언한 접근 목록
	struct PassAccess
	{
		ResourceHandle handle;
		AccessType     type = AccessType::Read;

		// Read일 때 바인딩될 픽셀 셰이더 슬롯
		UINT slot = 0;

		// Write일 때 진입 시 클리어할지
		bool  clear = false;
		float clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
		float clearDepth = 1.0f;
		UINT8 clearStencil = 0;
	};

	// Setup에서 패스가 의존성을 적어 넣는 곳
	class PassBuilder
	{
	public:
		explicit PassBuilder(std::vector<PassAccess>& accesses) : m_Accesses(accesses) {}

		// 이 패스가 SRV로 읽는 리소스
		void Read(ResourceHandle handle, UINT pixelShaderSlot)
		{
			PassAccess access;
			access.handle = handle;
			access.type = AccessType::Read;
			access.slot = pixelShaderSlot;
			m_Accesses.push_back(access);
		}

		// 이 패스가 렌더 타겟/뎁스로 쓰는 리소스
		void Write(ResourceHandle handle)
		{
			PassAccess access;
			access.handle = handle;
			access.type = AccessType::Write;
			m_Accesses.push_back(access);
		}

		// 쓰면서 진입 시 클리어까지
		void WriteAndClear(ResourceHandle handle, const float color[4])
		{
			PassAccess access;
			access.handle = handle;
			access.type = AccessType::Write;
			access.clear = true;
			if (color)
			{
				for (int i = 0; i < 4; ++i) access.clearColor[i] = color[i];
			}
			m_Accesses.push_back(access);
		}

		void WriteAndClearDepth(ResourceHandle handle, float depth = 1.0f, UINT8 stencil = 0)
		{
			PassAccess access;
			access.handle = handle;
			access.type = AccessType::Write;
			access.clear = true;
			access.clearDepth = depth;
			access.clearStencil = stencil;
			m_Accesses.push_back(access);
		}

	private:
		std::vector<PassAccess>& m_Accesses;
	};

	// Execute가 받는 것
	struct PassContext
	{
		Device*                device = nullptr;
		ID3D11DeviceContext*   dxdc = nullptr;
		const ResourceRegistry* registry = nullptr;

		// 이 패스가 그리는 대상의 픽셀 크기 (뷰포트와 동일)
		uint32_t targetWidth = 0;
		uint32_t targetHeight = 0;

		float deltaTime = 0.0f;
		uint64_t frameIndex = 0;
	};

	class RenderPass
	{
	public:
		virtual ~RenderPass() = default;

		virtual std::string_view Name() const = 0;

		// 의존성 선언. 파이프라인 Compile 때 한 번 호출된다.
		virtual void Setup(PassBuilder& builder) = 0;

		// 실제 그리기. 렌더 타겟과 SRV는 이미 바인딩된 상태로 들어온다.
		virtual void Execute(const PassContext& ctx) = 0;

		void SetEnabled(bool enabled) { m_Enabled = enabled; }
		bool IsEnabled() const { return m_Enabled; }

	private:
		// Triworld의 안개/스텐실/그림자 토글이 여기로 온다.
		bool m_Enabled = true;
	};
}
