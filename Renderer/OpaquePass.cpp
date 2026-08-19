#include "OpaquePass.h"

#include "Device.h"
#include "Material.h"
#include "Mesh.h"
#include "ResourceRegistry.h"

using namespace DirectX;

namespace ys
{
	namespace
	{
		// HLSL은 열 우선이라 올리기 전에 전치한다.
		XMFLOAT4X4 Transposed(FXMMATRIX m)
		{
			XMFLOAT4X4 out;
			XMStoreFloat4x4(&out, XMMatrixTranspose(m));
			return out;
		}
	}

	HRESULT OpaquePass::Init(Device& device, StateCache& states, const wchar_t* shaderPath)
	{
		m_States = &states;

		ID3D11Device* dev = device.GetDevice();

		HRESULT hr = m_VS.Load(dev, shaderPath);
		if (FAILED(hr)) return hr;

		hr = m_PS.Load(dev, shaderPath);
		if (FAILED(hr)) return hr;

		// 슬롯 번호가 VertexStream 값과 일치한다.
		const D3D11_INPUT_ELEMENT_DESC layout[] =
		{
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    2, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TANGENT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 3, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};

		hr = device.CreateInputLayout(layout, _countof(layout), m_VS.GetCode(),
		                              m_Layout.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		// 스테이트는 캐시에서 받는다. 같은 서술이면 다른 패스와 공유된다.
		// 뎁스·블렌드는 파생 클래스가 정한다.
		m_DepthState = states.GetDepthStencil(DepthDesc());
		m_RasterState = states.GetRasterizer(StateCache::RasterSolidBackCull());
		m_BlendState = states.GetBlend(BlendDesc());

		m_Samplers[static_cast<size_t>(SamplerMode::Point)] =
			states.GetSampler(StateCache::SamplerPointWrap());
		m_Samplers[static_cast<size_t>(SamplerMode::Linear)] =
			states.GetSampler(StateCache::SamplerLinearWrap());
		m_Samplers[static_cast<size_t>(SamplerMode::Anisotropic)] =
			states.GetSampler(StateCache::SamplerAnisotropicWrap(16));

		if (!m_DepthState || !m_RasterState || !m_BlendState)
		{
			return E_FAIL;
		}

		if (FAILED(device.CreateConstantBuffer(sizeof(cbPerFrame), m_CBPerFrame.ReleaseAndGetAddressOf()))) return E_FAIL;
		if (FAILED(device.CreateConstantBuffer(sizeof(cbPerObject), m_CBPerObject.ReleaseAndGetAddressOf()))) return E_FAIL;
		if (FAILED(device.CreateConstantBuffer(sizeof(cbLights), m_CBLights.ReleaseAndGetAddressOf()))) return E_FAIL;
		if (FAILED(device.CreateConstantBuffer(sizeof(cbPerMaterial), m_CBPerMaterial.ReleaseAndGetAddressOf()))) return E_FAIL;

		return S_OK;
	}

	D3D11_DEPTH_STENCIL_DESC OpaquePass::DepthDesc() const
	{
		return StateCache::DepthDefault();
	}

	D3D11_BLEND_DESC OpaquePass::BlendDesc() const
	{
		return StateCache::BlendOpaque();
	}

	void OpaquePass::BuildDrawOrder(std::vector<const RenderItem*>& out) const
	{
		out.clear();
		if (!m_Frame) return;

		for (const RenderItem& item : m_Frame->Items(Layer()))
		{
			out.push_back(&item);
		}
	}

	void OpaquePass::Setup(PassBuilder& builder)
	{
		if (ClearOnEntry())
		{
			builder.WriteAndClear(m_Color, m_ClearColor);
			builder.WriteAndClearDepth(m_Depth);
		}
		else
		{
			// 불투명 패스가 이미 지웠다. 여기서 또 지우면 그걸 날려버린다.
			builder.Write(m_Color);
			builder.Write(m_Depth);
		}
	}

	void OpaquePass::UploadPerFrame(ID3D11DeviceContext* dxdc)
	{
		const CameraData& cam = m_Frame->camera;

		cbPerFrame cb;
		cb.view = Transposed(XMLoadFloat4x4(&cam.view));
		cb.proj = Transposed(XMLoadFloat4x4(&cam.proj));
		cb.viewProj = Transposed(XMLoadFloat4x4(&cam.viewProj));
		cb.eyePos = cam.position;

		dxdc->UpdateSubresource(m_CBPerFrame.Get(), 0, nullptr, &cb, 0, 0);
	}

	void OpaquePass::UploadLights(ID3D11DeviceContext* dxdc)
	{
		const XMMATRIX view = XMLoadFloat4x4(&m_Frame->camera.view);

		cbLights cb{};
		cb.globalAmbient = m_Frame->globalAmbient;

		const size_t count = (m_Frame->lights.size() < kMaxLights)
			? m_Frame->lights.size() : kMaxLights;

		for (size_t i = 0; i < count; ++i)
		{
			const LightData& src = m_Frame->lights[i];
			cbLight& dst = cb.lights[i];

			// 조명 계산을 뷰 공간에서 한다 — Triworld와 같은 방식이다.
			// 방향은 방향 벡터로, 위치는 점으로 변환해야 한다.
			const XMVECTOR dir = XMVector3TransformNormal(XMLoadFloat3(&src.direction), view);
			const XMVECTOR pos = XMVector3TransformCoord(XMLoadFloat3(&src.position), view);

			XMStoreFloat4(&dst.direction, dir);
			XMStoreFloat4(&dst.position, pos);

			dst.diffuse = src.diffuse;
			dst.ambient = src.ambient;
			dst.specular = src.specular;

			dst.range = src.range;
			dst.attenuation0 = src.attenuation0;
			dst.attenuation1 = src.attenuation1;
			dst.attenuation2 = src.attenuation2;

			dst.type = static_cast<uint32_t>(src.type);
			dst.diffuseOn = src.diffuseOn ? 1u : 0u;
			dst.specularOn = src.specularOn ? 1u : 0u;
		}

		dxdc->UpdateSubresource(m_CBLights.Get(), 0, nullptr, &cb, 0, 0);
	}

	void OpaquePass::UploadMaterial(ID3D11DeviceContext* dxdc, const Material& material)
	{
		cbPerMaterial cb;
		cb.diffuse = material.diffuse;
		cb.ambient = material.ambient;
		cb.specular = material.specular;
		cb.emissive = material.emissive;
		cb.alpha = material.alpha;
		cb.power = material.power;
		cb.hasTexture = material.HasTexture() ? 1u : 0u;
		cb.hasNormalMap = material.HasNormalMap() ? 1u : 0u;
		cb.hasSpecularMap = material.HasSpecularMap() ? 1u : 0u;
		cb._pad0[0] = cb._pad0[1] = cb._pad0[2] = 0.0f;

		dxdc->UpdateSubresource(m_CBPerMaterial.Get(), 0, nullptr, &cb, 0, 0);

		// 슬롯 순서는 Triworld Common.h 와 같다 — TEX0_ / BUMP_ / SPEC_.
		// 없는 텍스처는 널을 물려 이전 머티리얼의 바인딩이 남지 않게 한다.
		ID3D11ShaderResourceView* const srvs[] =
		{
			material.diffuseTexture,
			material.normalTexture,
			material.specularTexture,
		};

		dxdc->PSSetShaderResources(0, _countof(srvs), srvs);

		// 샘플러는 머티리얼이 고른다. 캐시가 중복 바인딩을 걸러준다.
		const size_t mode = static_cast<size_t>(material.samplerMode);
		if (mode < _countof(m_Samplers) && m_States)
		{
			m_States->BindSampler(dxdc, 0, m_Samplers[mode]);
		}
	}

	void OpaquePass::Execute(const PassContext& ctx)
	{
		m_LastDrawCalls = 0;

		if (!m_Frame)
		{
			return;
		}

		ID3D11DeviceContext* dxdc = ctx.dxdc;

		// 렌더 타겟 전환은 뎁스/래스터/블렌드 상태를 건드리지 않는다.
		// 모든 상태 변경이 캐시를 거치므로 리셋하지 않아도 어긋나지 않는다.
		if (m_States)
		{
			m_States->BindDepthStencil(dxdc, m_DepthState);
			m_States->BindRasterizer(dxdc, m_RasterState);
			m_States->BindBlend(dxdc, m_BlendState);
		}

		// 렌더 타겟·뷰포트·클리어는 파이프라인이 Setup 선언대로 이미 끝냈다.
		dxdc->IASetInputLayout(m_Layout.Get());
		dxdc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		m_VS.Bind(dxdc);
		m_PS.Bind(dxdc);

		// 프레임당 1회. 드로우마다 다시 올리지 않는다.
		UploadPerFrame(dxdc);
		UploadLights(dxdc);
		m_LastMaterial = nullptr;

		ID3D11Buffer* const frameCBs[] = { m_CBPerFrame.Get() };
		ID3D11Buffer* const lightCBs[] = { m_CBLights.Get() };

		dxdc->VSSetConstantBuffers(CB_PerFrame, 1, frameCBs);
		dxdc->PSSetConstantBuffers(CB_PerFrame, 1, frameCBs);
		dxdc->VSSetConstantBuffers(CB_Lights, 1, lightCBs);
		dxdc->PSSetConstantBuffers(CB_Lights, 1, lightCBs);

		ID3D11Buffer* const objectCBs[] = { m_CBPerObject.Get() };
		ID3D11Buffer* const materialCBs[] = { m_CBPerMaterial.Get() };

		dxdc->VSSetConstantBuffers(CB_PerObject, 1, objectCBs);
		dxdc->PSSetConstantBuffers(CB_PerObject, 1, objectCBs);
		dxdc->VSSetConstantBuffers(CB_PerMaterial, 1, materialCBs);
		dxdc->PSSetConstantBuffers(CB_PerMaterial, 1, materialCBs);

		const XMMATRIX view = XMLoadFloat4x4(&m_Frame->camera.view);
		const XMMATRIX viewProj = XMLoadFloat4x4(&m_Frame->camera.viewProj);

		// 그릴 순서는 파생 클래스가 정한다. 투명은 거리 순으로 정렬된다.
		std::vector<const RenderItem*> order;
		BuildDrawOrder(order);

		for (const RenderItem* ptr : order)
		{
			const RenderItem& item = *ptr;

			if (!item.mesh || !item.material)
			{
				continue;
			}

			const std::vector<Subset>& subsets = item.mesh->GetSubsets();
			if (item.subsetIndex >= subsets.size())
			{
				continue;
			}

			// 머티리얼이 바뀔 때만 올린다.
			if (item.material != m_LastMaterial)
			{
				UploadMaterial(dxdc, *item.material);
				m_LastMaterial = item.material;
			}

			const XMMATRIX world = XMLoadFloat4x4(&item.world);
			const XMMATRIX worldView = XMMatrixMultiply(world, view);

			cbPerObject cb;
			cb.world = Transposed(world);
			cb.worldView = Transposed(worldView);
			cb.worldViewProj = Transposed(XMMatrixMultiply(world, viewProj));

			// 노말용 역전치. 비균등 스케일이 있어도 노말이 틀어지지 않는다.
			const XMMATRIX invTrans = XMMatrixTranspose(
				XMMatrixInverse(nullptr, worldView));
			cb.worldViewInvTrans = Transposed(invTrans);

			dxdc->UpdateSubresource(m_CBPerObject.Get(), 0, nullptr, &cb, 0, 0);

			item.mesh->BindStreams(dxdc, Mesh::kAllStreams);
			item.mesh->BindIndices(dxdc);

			const Subset& subset = subsets[item.subsetIndex];
			dxdc->DrawIndexed(subset.indexCount, subset.startIndex, 0);

			++m_LastDrawCalls;
		}
	}
}
