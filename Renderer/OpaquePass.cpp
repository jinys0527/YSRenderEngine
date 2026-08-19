#include "OpaquePass.h"

#include "Device.h"
#include "Material.h"
#include "Mesh.h"
#include "ResourceRegistry.h"
#include "ShadowPass.h"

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
		if (FAILED(device.CreateConstantBuffer(sizeof(cbShadow), m_CBShadow.ReleaseAndGetAddressOf()))) return E_FAIL;

		// 그림자 샘플러 둘. E2로 두 경로를 다 두기로 했으니 둘 다 필요하다.
		m_ShadowPointSampler = states.GetSampler(StateCache::SamplerShadowPoint());
		m_ShadowCompareSampler = states.GetSampler(StateCache::SamplerShadowCompare());

		if (!m_ShadowPointSampler || !m_ShadowCompareSampler) return E_FAIL;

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

	bool OpaquePass::Accepts(const Material& material) const
	{
		return !material.IsPbr();
	}

	void OpaquePass::BuildDrawOrder(std::vector<const RenderItem*>& out) const
	{
		out.clear();
		if (!m_Frame) return;

		for (const RenderItem& item : m_Frame->Items(Layer()))
		{
			if (item.material && !Accepts(*item.material)) continue;
			out.push_back(&item);
		}
	}

	void OpaquePass::Setup(PassBuilder& builder)
	{
		// 그림자 맵을 읽는다고 선언한다. 이 선언 덕분에 파이프라인이
		// (a) SRV를 슬롯 3에 물려 주고,
		// (b) ShadowPass가 같은 리소스에 쓸 때 이 슬롯을 먼저 풀어 준다.
		// (b)가 없으면 D3D11이 SRV를 조용히 널로 만들고 그림자가 전부 사라진다.
		if (m_ShadowMap.IsValid())
		{
			builder.Read(m_ShadowMap, TEX_ShadowMap);
		}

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
		cbLights cb{};
		cb.globalAmbient = m_Frame->globalAmbient;

		const size_t count = (m_Frame->lights.size() < kMaxLights)
			? m_Frame->lights.size() : kMaxLights;

		for (size_t i = 0; i < count; ++i)
		{
			const LightData& src = m_Frame->lights[i];
			cbLight& dst = cb.lights[i];

			// 조명을 월드 공간에서 계산한다 (E1-c). 뷰 공간 변환을 하지 않는다.
			//
			// 원래는 Triworld처럼 뷰 공간이었다. 그림자를 넣으려면 라이트 시점
			// 좌표가 필요하고, 그건 월드 좌표에서 나온다. 뷰 공간을 유지하면
			// 월드 좌표를 추가로 넘겨 둘을 같이 들고 다녀야 한다.
			// 사다리 7번(PBR/IBL)에서도 월드 노말이 필요하므로 여기서 옮겼다.
			//
			// 대가 : 조명식이 바뀌어 사다리 1~4 골든이 전부 갱신됐다.
			XMStoreFloat4(&dst.direction, XMVectorSetW(XMLoadFloat3(&src.direction), 0.0f));
			XMStoreFloat4(&dst.position, XMVectorSetW(XMLoadFloat3(&src.position), 1.0f));

			dst.diffuse = src.diffuse;
			dst.ambient = src.ambient;
			dst.specular = src.specular;

			dst.range = src.range;
			dst.attenuation0 = src.attenuation0;
			dst.attenuation1 = src.attenuation1;
			dst.attenuation2 = src.attenuation2;

			dst.strength = src.strength;

			dst.type = static_cast<uint32_t>(src.type);
			dst.diffuseOn = src.diffuseOn ? 1u : 0u;
			dst.specularOn = src.specularOn ? 1u : 0u;
		}

		dxdc->UpdateSubresource(m_CBLights.Get(), 0, nullptr, &cb, 0, 0);
	}

	void OpaquePass::UploadShadow(const PassContext& ctx)
	{
		ID3D11DeviceContext* dxdc = ctx.dxdc;

		cbShadow cb{};

		// ShadowPass가 실제로 그렸을 때만 켠다. 라이트가 방향광이 아니거나
		// 그림자가 꺼져 있으면 셰이더가 그림자 계산을 통째로 건너뛴다.
		const bool active = m_ShadowMap.IsValid() && m_ShadowPass &&
		                    m_ShadowPass->IsShadowValid() && m_Frame->shadow.enabled;

		if (active)
		{
			// ShadowPass가 이미 lightView*lightProj*(NDC→UV) 를 합쳐 뒀다.
			// 전치만 해서 올린다.
			cb.lightViewProjTex = Transposed(XMLoadFloat4x4(&m_ShadowPass->LightViewProjTex()));

			// PCF 탭 간격이 텍셀 크기라, 해상도를 셰이더가 알아야 한다.
			// 리소스 서술에서 읽으므로 E3(2048 vs 4096) 비교에 코드 수정이 없다.
			uint32_t w = 0, h = 0;
			if (ctx.registry) ctx.registry->GetSize(m_ShadowMap, w, h);

			cb.texSize = XMFLOAT2(static_cast<float>(w), static_cast<float>(h));
			cb.pcfMode = m_Frame->shadow.pcfMode;
			cb.enabled = 1;
		}

		dxdc->UpdateSubresource(m_CBShadow.Get(), 0, nullptr, &cb, 0, 0);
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
		cb.depthBias = material.depthBias;      // E4 — 머티리얼마다 다른 값

		// PBR (사다리 7번). BlinnPhong 셰이더는 이 필드를 선언하지 않으므로
		// 값이 들어가 있어도 무해하다. 레이아웃을 하나로 유지하는 값이다.
		cb.metallic = material.metallic;
		cb.roughness = material.roughness;
		cb.specularParam = material.specularParam;
		cb.hasMetallicMap = material.HasMetallicMap() ? 1u : 0u;
		cb.hasRoughnessMap = material.HasRoughnessMap() ? 1u : 0u;
		cb.hasAOMap = material.HasAOMap() ? 1u : 0u;

		dxdc->UpdateSubresource(m_CBPerMaterial.Get(), 0, nullptr, &cb, 0, 0);

		// 슬롯 순서는 Triworld Common.h 와 같다 — TEX0_ / BUMP_ / SPEC_.
		// 없는 텍스처는 널을 물려 이전 머티리얼의 바인딩이 남지 않게 한다.
		ID3D11ShaderResourceView* const srvs[] =
		{
			material.diffuseTexture,
			material.normalTexture,
			material.specularTexture,
		};

		dxdc->PSSetShaderResources(TEX_Diffuse, _countof(srvs), srvs);

		// PBR 텍스처는 슬롯 4~6. **3번을 건너뛰는 것이 중요하다** —
		// 거기에는 파이프라인이 물린 그림자 맵이 있고, 0~6을 한 번에 쓰면
		// 머티리얼이 그걸 널로 덮어 그림자가 조용히 사라진다.
		ID3D11ShaderResourceView* const pbrSrvs[] =
		{
			material.metallicTexture,
			material.roughnessTexture,
			material.aoTexture,
		};

		dxdc->PSSetShaderResources(TEX_Metallic, _countof(pbrSrvs), pbrSrvs);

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
		UploadShadow(ctx);
		m_LastMaterial = nullptr;

		// 그림자 샘플러 둘을 물린다. 셰이더가 pcfMode 로 골라 쓴다.
		//
		// 둘 다 항상 물리는 이유 : 분기 안에서 샘플러를 바꾸면 상태 변경이
		// 드로우 단위로 내려온다. 샘플러 슬롯은 남아 있으니 둘 다 두는 게 싸다.
		if (m_States && m_ShadowMap.IsValid())
		{
			m_States->BindSampler(dxdc, SMP_ShadowClamp, m_ShadowPointSampler);
			m_States->BindSampler(dxdc, SMP_ShadowCompare, m_ShadowCompareSampler);
		}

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

		// 그림자 행렬은 픽셀 셰이더에서만 쓴다 (월드 좌표를 PS로 넘겨
		// 거기서 변환한다). VS에 물릴 필요가 없다.
		ID3D11Buffer* const shadowCBs[] = { m_CBShadow.Get() };
		dxdc->PSSetConstantBuffers(CB_Shadow, 1, shadowCBs);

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

			cbPerObject cb;
			cb.world = Transposed(world);
			cb.worldViewProj = Transposed(XMMatrixMultiply(world, viewProj));

			// 노말용 역전치. 비균등 스케일이 있어도 노말이 틀어지지 않는다.
			// 조명이 월드 공간이므로 월드 기준이다 (E1-c).
			cb.worldInvTrans = Transposed(
				XMMatrixTranspose(XMMatrixInverse(nullptr, world)));

			dxdc->UpdateSubresource(m_CBPerObject.Get(), 0, nullptr, &cb, 0, 0);

			item.mesh->BindStreams(dxdc, Mesh::kAllStreams);
			item.mesh->BindIndices(dxdc);

			const Subset& subset = subsets[item.subsetIndex];
			dxdc->DrawIndexed(subset.indexCount, subset.startIndex, 0);

			++m_LastDrawCalls;
		}
	}
}
