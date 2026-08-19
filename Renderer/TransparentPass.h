#pragma once

// 반투명 지오메트리 패스.
//
// Triworld의 ObjDraw() 마지막 구간에 대응한다 —
//   TransparentSort();
//   for (auto& unit : transparentList) unit->Draw(dTime);
//
// 불투명 패스와 드로우 루프·상수 버퍼·머티리얼 바인딩이 완전히 같다.
// 원본도 투명 유닛이 같은 Effect 를 썼다. 그래서 OpaquePass 를 상속하고
// 다른 셋만 재정의한다 — 레이어, 정렬, 상태.
//
//----------------------------------------------------------------------
// 사용자 결정 (설계 노트 8, B2)
//
//   정렬 기준 : 카메라까지의 거리
//   정렬 단위 : 서브셋
//   깊이 쓰기 : 끔
//----------------------------------------------------------------------

#include "OpaquePass.h"

namespace ys
{
	class TransparentPass : public OpaquePass
	{
	public:
		TransparentPass(ResourceHandle color, ResourceHandle depth)
			: OpaquePass(color, depth) {}

		std::string_view Name() const override { return "Transparent"; }

		// 정렬을 끄고 찍으면 순서 오류가 그대로 드러난다.
		// 정렬이 실제로 먹는지 확인하려면 그 비교가 있어야 한다.
		void SetSortEnabled(bool enabled) { m_SortEnabled = enabled; }

	protected:
		RenderLayer Layer() const override { return RenderLayer::Transparent; }

		// 불투명 패스가 이미 지웠다.
		bool ClearOnEntry() const override { return false; }

		void BuildDrawOrder(std::vector<const RenderItem*>& out) const override;

		D3D11_DEPTH_STENCIL_DESC DepthDesc() const override;
		D3D11_BLEND_DESC         BlendDesc() const override;

	private:
		bool m_SortEnabled = true;
	};
}
