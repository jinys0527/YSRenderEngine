#pragma once

// 패스를 순서대로 실행하고, 선언된 의존성대로 바인딩을 대신 해준다.
//
// Compile()에서 각 패스의 Setup을 부르고 접근 목록을 모은 뒤 검증한다.
// Execute()는 매 프레임 이렇게 돈다.
//
//   1. 이 패스가 Write하는 리소스가 SRV로 물려 있으면 그 슬롯만 푼다
//   2. Write 선언대로 OMSetRenderTargets + 뷰포트 + (필요시) Clear
//   3. Read 선언대로 SRV 바인딩
//   4. GPU 타임스탬프 스코프
//   5. pass->Execute()
//
// 1번이 이 구조의 핵심이다. MRenderer는 어느 슬롯이 충돌하는지 알 수 없어
// 패스마다 PSSetShaderResources(0, 128, nullSRVs)로 전부 밀어야 했다.

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "RenderPass.h"

namespace ys
{
	class ResourceRegistry;
	class GpuProfiler;

	class RenderPipeline
	{
	public:
		RenderPipeline();

		void AddPass(std::unique_ptr<RenderPass> pass);

		RenderPass*       FindPass(std::string_view name);
		const RenderPass* FindPass(std::string_view name) const;

		// 각 패스의 Setup을 호출하고 의존성을 검증한다.
		// 문제가 있으면 outErrors에 사람이 읽을 수 있는 메시지를 채운다.
		bool Compile(const ResourceRegistry& registry, std::vector<std::string>* outErrors = nullptr);

		void Execute(const PassContext& ctx);

		// 붙여두면 패스마다 GPU 시간이 자동으로 잡힌다.
		void SetProfiler(GpuProfiler* profiler) { m_Profiler = profiler; }

		size_t PassCount() const { return m_Passes.size(); }
		void   Clear();

	private:
		struct PassNode
		{
			std::unique_ptr<RenderPass> pass;
			std::vector<PassAccess>     accesses;

			// Setup 결과를 미리 갈라둔다 — 매 프레임 다시 훑지 않으려고
			std::vector<PassAccess> reads;
			std::vector<PassAccess> writes;
		};

		// 이 패스가 쓰는 리소스가 지금 SRV로 물려 있으면 해당 슬롯만 해제
		void UnbindConflictingSRVs(const PassNode& node, ID3D11DeviceContext* dxdc);

		void BindTargets(const PassNode& node, const PassContext& ctx, PassContext& outLocal);
		void BindReads(const PassNode& node, const PassContext& ctx);
		void UnbindReads(const PassNode& node, ID3D11DeviceContext* dxdc);

		std::vector<PassNode> m_Passes;
		bool                  m_Compiled = false;
		GpuProfiler*          m_Profiler = nullptr;

		// 슬롯별로 지금 무엇이 바인딩돼 있는지 (핸들 id). 충돌 판정용.
		// 0은 유효한 핸들이므로 kInvalid로 초기화해야 한다 — 생성자에서 채운다.
		static constexpr UINT kMaxSRVSlots = 16;
		uint32_t m_BoundSRV[kMaxSRVSlots];
	};
}
