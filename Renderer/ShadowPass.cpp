#include "ShadowPass.h"

#include <cfloat>
#include <cmath>

#include "Device.h"
#include "Material.h"
#include "Mesh.h"
#include "ResourceRegistry.h"

using namespace DirectX;

namespace ys
{
	namespace
	{
		XMFLOAT4X4 Transposed(FXMMATRIX m)
		{
			XMFLOAT4X4 out;
			XMStoreFloat4x4(&out, XMMatrixTranspose(m));
			return out;
		}

		// NDC(-1~+1) → 텍스처 좌표(0~1) 보정 행렬.
		//
		// y가 -0.5인 이유 : NDC는 위가 +1인데 텍스처 v는 위가 0이다. 뒤집는다.
		// z는 그대로 통과시킨다 — 깊이 비교에 쓸 값이라 건드리면 안 된다.
		//
		// 원본 둘이 완전히 같은 행렬을 쓴다 (Triworld Projection.cpp,
		// MRenderer ShadowPass.cpp). 검산해서 같은 것을 확인했다.
		XMMATRIX NdcToUV()
		{
			const XMFLOAT4X4 m
			{
				0.5f,  0.0f, 0.0f, 0.0f,
				0.0f, -0.5f, 0.0f, 0.0f,
				0.0f,  0.0f, 1.0f, 0.0f,
				0.5f,  0.5f, 0.0f, 1.0f
			};
			return XMLoadFloat4x4(&m);
		}
	}

	HRESULT ShadowPass::Init(Device& device, StateCache& states, const wchar_t* shaderPath)
	{
		m_States = &states;

		ID3D11Device* dev = device.GetDevice();

		HRESULT hr = m_VS.Load(dev, shaderPath);
		if (FAILED(hr)) return hr;

		// 위치만 받는다. 슬롯 0 = VertexStream::Position.
		// 노말·UV·탄젠트를 선언하지 않으므로 그 버퍼는 바인딩조차 하지 않는다.
		const D3D11_INPUT_ELEMENT_DESC layout[] =
		{
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};

		hr = device.CreateInputLayout(layout, _countof(layout), m_VS.GetCode(),
		                              m_Layout.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		m_DepthState = states.GetDepthStencil(StateCache::DepthDefault());
		m_RasterState = states.GetRasterizer(StateCache::RasterSolidBackCull());
		m_BlendState = states.GetBlend(StateCache::BlendOpaque());

		if (!m_DepthState || !m_RasterState || !m_BlendState) return E_FAIL;

		if (FAILED(device.CreateConstantBuffer(sizeof(cbPerObject),
		                                       m_CBPerObject.ReleaseAndGetAddressOf())))
		{
			return E_FAIL;
		}

		return S_OK;
	}

	void ShadowPass::Setup(PassBuilder& builder)
	{
		// 깊이만 쓴다. 컬러 타겟이 없으므로 파이프라인이 OMSetRenderTargets에
		// RTV 0개를 넘긴다.
		builder.WriteAndClearDepth(m_ShadowMap);
	}

	bool ShadowPass::BuildLightMatrices(uint32_t texWidth, uint32_t texHeight,
	                                    XMMATRIX& outView, XMMATRIX& outProj) const
	{
		// 0번 방향광 기준. 원본 둘 다 같은 가정이다.
		const LightData* dirLight = nullptr;
		for (const LightData& light : m_Frame->lights)
		{
			if (light.type == LightType::Directional) { dirLight = &light; break; }
		}
		if (!dirLight) return false;

		XMVECTOR dir = XMLoadFloat3(&dirLight->direction);
		if (XMVectorGetX(XMVector3LengthSq(dir)) < 1e-12f) return false;
		dir = XMVector3Normalize(dir);

		// up이 시선과 거의 평행하면 LookAt이 무너진다 (외적이 0).
		// 위에서 정확히 내리쬐는 빛에서 실제로 걸리는 경우다.
		XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
		if (XMVectorGetX(XMVectorAbs(XMVector3Dot(dir, up))) > 0.99f)
		{
			up = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
		}

		const ShadowSettings& s = m_Frame->shadow;

		const XMVECTOR focus = XMLoadFloat3(&s.focus);

		// 라이트를 focus 뒤로 충분히 물린다. 직교 투영이라 거리 자체는
		// 결과에 영향을 주지 않지만, near/far 범위 안에 캐스터가 들어와야 한다.
		const XMVECTOR eye = XMVectorSubtract(focus, XMVectorScale(dir, s.radiusZ * 2.0f));

		outView = XMMatrixLookAtLH(eye, focus, up);

		// focus 주위 박스의 8꼭짓점을 라이트 공간으로 옮겨 AABB를 잡는다.
		// 고정 크기 박스를 쓰지 않는 이유 : 라이트 방향이 바뀌면 같은 월드
		// 영역이 라이트 공간에서 다른 크기로 보인다. MRenderer는 128x128
		// 고정이라 방향에 따라 낭비되거나 잘렸다.
		const float r = s.radiusXY;
		const float rz = s.radiusZ;

		const XMVECTOR corners[8] =
		{
			XMVectorAdd(focus, XMVectorSet(-r, -r, -rz, 0.0f)),
			XMVectorAdd(focus, XMVectorSet(-r, -r, +rz, 0.0f)),
			XMVectorAdd(focus, XMVectorSet(-r, +r, -rz, 0.0f)),
			XMVectorAdd(focus, XMVectorSet(-r, +r, +rz, 0.0f)),
			XMVectorAdd(focus, XMVectorSet(+r, -r, -rz, 0.0f)),
			XMVectorAdd(focus, XMVectorSet(+r, -r, +rz, 0.0f)),
			XMVectorAdd(focus, XMVectorSet(+r, +r, -rz, 0.0f)),
			XMVectorAdd(focus, XMVectorSet(+r, +r, +rz, 0.0f)),
		};

		float minX = +FLT_MAX, minY = +FLT_MAX, minZ = +FLT_MAX;
		float maxX = -FLT_MAX, maxY = -FLT_MAX, maxZ = -FLT_MAX;

		for (const XMVECTOR& corner : corners)
		{
			XMFLOAT3 p;
			XMStoreFloat3(&p, XMVector3TransformCoord(corner, outView));

			if (p.x < minX) minX = p.x;   if (p.x > maxX) maxX = p.x;
			if (p.y < minY) minY = p.y;   if (p.y > maxY) maxY = p.y;
			if (p.z < minZ) minZ = p.z;   if (p.z > maxZ) maxZ = p.z;
		}

		const float zMargin = 10.0f;
		float nearZ = minZ - zMargin;
		const float farZ = maxZ + zMargin;

		// 직교 투영이라 near가 음수여도 수학적으로는 성립하지만, 깊이를
		// [0,1]로 쓰는 쪽에서 혼란이 생기므로 0 아래로는 내리지 않는다.
		if (nearZ < 0.01f) nearZ = 0.01f;

		//--------------------------------------------------------------
		// 텍셀 스냅 — 그림자 경계 떨림(shadow shimmering) 보정
		//
		// focus가 조금 움직이면 직교 박스도 조금 움직인다. 그러면 같은 표면이
		// 프레임마다 **다른 텍셀에** 래스터화되고, 경계 계단이 기어 다니는
		// 것처럼 보인다. 카메라를 멈춰도 지글거린다.
		//
		// 박스 중심을 텍셀 크기의 정수배로 내림하면, 박스가 텍셀 격자에
		// 정렬된 채로만 움직여서 표면이 항상 같은 텍셀에 떨어진다.
		//
		// Triworld에 이 코드가 있었고 MRenderer에는 없었다. 원본에 있던
		// 것이므로 "양쪽 어디에도 없으면 뺀다" 규칙에 걸리지 않는다.
		//
		// 골든 이미지에도 필요하다 : 스냅이 없으면 focus의 부동소수 오차가
		// 그림자 경계를 한 텍셀 흔들 수 있고, 그게 최대 채널 오차로 잡힌다.
		//--------------------------------------------------------------
		{
			const float width = maxX - minX;
			const float height = maxY - minY;

			const float unitsPerTexelX = width / static_cast<float>(texWidth);
			const float unitsPerTexelY = height / static_cast<float>(texHeight);

			if (unitsPerTexelX > 0.0f && unitsPerTexelY > 0.0f)
			{
				float cx = 0.5f * (minX + maxX);
				float cy = 0.5f * (minY + maxY);

				cx = std::floor(cx / unitsPerTexelX + 0.5f) * unitsPerTexelX;
				cy = std::floor(cy / unitsPerTexelY + 0.5f) * unitsPerTexelY;

				const float halfW = 0.5f * width;
				const float halfH = 0.5f * height;

				minX = cx - halfW;  maxX = cx + halfW;
				minY = cy - halfH;  maxY = cy + halfH;
			}
		}

		outProj = XMMatrixOrthographicOffCenterLH(minX, maxX, minY, maxY, nearZ, farZ);
		return true;
	}

	void ShadowPass::Execute(const PassContext& ctx)
	{
		m_LastDrawCalls = 0;
		m_Valid = false;

		if (!m_Frame || !m_Frame->shadow.enabled)
		{
			return;
		}

		ID3D11DeviceContext* dxdc = ctx.dxdc;

		XMMATRIX lightView, lightProj;
		if (!BuildLightMatrices(ctx.targetWidth, ctx.targetHeight, lightView, lightProj))
		{
			return;
		}

		// 월드 → 그림자 UV+깊이. OpaquePass가 이 행렬을 받아 쓴다.
		XMStoreFloat4x4(&m_LightViewProjTex, lightView * lightProj * NdcToUV());
		m_Valid = true;

		const XMMATRIX lightViewProj = XMMatrixMultiply(lightView, lightProj);

		if (m_States)
		{
			m_States->BindDepthStencil(dxdc, m_DepthState);
			m_States->BindRasterizer(dxdc, m_RasterState);
			m_States->BindBlend(dxdc, m_BlendState);
		}

		dxdc->IASetInputLayout(m_Layout.Get());
		dxdc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		m_VS.Bind(dxdc);

		// 픽셀 셰이더 없이 그린다. 깊이만 쓰면 되므로 래스터라이저 뒤가 비어도
		// 된다 — 오히려 픽셀 셰이더를 물리면 쓰지도 않을 색을 계산한다.
		// (Triworld Shadow.fx 는 알파 테스트를 위해 PS를 달았다. 알파 컷아웃
		//  캐스터를 지원하게 되면 그때 조건부로 붙인다. 지금 씬에는 없다.)
		dxdc->PSSetShader(nullptr, nullptr, 0);

		ID3D11Buffer* const objectCBs[] = { m_CBPerObject.Get() };
		dxdc->VSSetConstantBuffers(CB_PerObject, 1, objectCBs);

		for (const RenderItem& item : m_Frame->Items(RenderLayer::Opaque))
		{
			if (!item.mesh || !item.material) continue;

			const std::vector<Subset>& subsets = item.mesh->GetSubsets();
			if (item.subsetIndex >= subsets.size()) continue;

			const XMMATRIX world = XMLoadFloat4x4(&item.world);

			// 뎁스 온리라 world / worldInvTrans 는 쓰이지 않는다. 상수 버퍼를
			// 따로 만들지 않고 같은 구조를 재사용한다 — 레이아웃이 하나면
			// 셰이더 쪽에서 슬롯 의미가 갈리지 않는다.
			cbPerObject cb{};
			cb.world = Transposed(world);
			cb.worldViewProj = Transposed(XMMatrixMultiply(world, lightViewProj));
			cb.worldInvTrans = cb.world;

			dxdc->UpdateSubresource(m_CBPerObject.Get(), 0, nullptr, &cb, 0, 0);

			// 위치 스트림만. 정점당 48바이트 중 12바이트만 읽는다 (설계 노트 2.3).
			item.mesh->BindStreams(dxdc, Mesh::kPositionOnly);
			item.mesh->BindIndices(dxdc);

			const Subset& subset = subsets[item.subsetIndex];
			dxdc->DrawIndexed(subset.indexCount, subset.startIndex, 0);

			++m_LastDrawCalls;
		}

		// 투명 물체는 캐스터로 넣지 않는다. 뎁스 온리로 그리면 반투명이
		// 불투명 그림자를 던진다 — 유리창이 벽처럼 어두워진다.
		// 원본 둘 다 불투명(+벽)만 캐스터로 돌렸다.
	}
}
