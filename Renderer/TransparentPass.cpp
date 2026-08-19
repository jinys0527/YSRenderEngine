#include "TransparentPass.h"

#include <algorithm>

#include "Mesh.h"

using namespace DirectX;

namespace ys
{
	D3D11_DEPTH_STENCIL_DESC TransparentPass::DepthDesc() const
	{
		// 깊이 테스트는 하고 쓰기는 안 한다 (B2).
		//
		// 쓰기를 켜면 앞쪽 반투명이 뒤쪽을 가려버려서 뒤가 안 보인다.
		// 끄면 순서가 전부다 — 그래서 정렬이 필요하다.
		return StateCache::DepthReadOnly();
	}

	D3D11_BLEND_DESC TransparentPass::BlendDesc() const
	{
		return StateCache::BlendAlpha();
	}

	void TransparentPass::BuildDrawOrder(std::vector<const RenderItem*>& out) const
	{
		out.clear();

		const FrameData* frame = GetFrameData();
		if (!frame) return;

		for (const RenderItem& item : frame->Items(RenderLayer::Transparent))
		{
			out.push_back(&item);
		}

		if (!m_SortEnabled || out.size() < 2)
		{
			return;
		}

		//--------------------------------------------------------------
		// 거리 순 정렬 — 먼 것부터 (B2)
		//
		// 기준을 뷰 공간 z 가 아니라 카메라까지의 실제 거리로 잡았다.
		// z 는 계산이 싸지만 카메라가 회전하면 순서가 흔들린다. 화면 가장자리
		// 물체는 z 가 작아도 실제로는 더 멀 수 있다.
		//
		// 단위는 서브셋이다. 서브셋마다 머티리얼이 다르고 알파도 다르므로
		// 오브젝트 단위로 묶으면 한 오브젝트 안에서 순서가 틀어진다.
		//--------------------------------------------------------------
		const XMVECTOR eye = XMLoadFloat3(&frame->camera.position);

		const auto distanceSq = [&eye](const RenderItem* item) -> float
		{
			// 월드 행렬의 이동 성분을 대표점으로 쓴다.
			// 엄밀히는 서브셋 AABB 중심이 맞지만, 지금 씬은 오브젝트가
			// 원점 기준이라 이동 성분이 곧 위치다.
			// AABB 가 필요해지면 Mesh 에 서브셋별 bounds 를 넣어야 한다.
			const XMFLOAT4X4& w = item->world;
			const XMVECTOR pos = XMVectorSet(w.m[3][0], w.m[3][1], w.m[3][2], 1.0f);

			return XMVectorGetX(XMVector3LengthSq(XMVectorSubtract(pos, eye)));
		};

		// stable_sort 를 쓴다. 거리가 같은 항목의 순서가 프레임마다 바뀌면
		// 골든 이미지가 결정적이지 않게 된다.
		std::stable_sort(out.begin(), out.end(),
			[&distanceSq](const RenderItem* a, const RenderItem* b)
			{
				return distanceSq(a) > distanceSq(b);   // 먼 것 먼저
			});
	}
}
