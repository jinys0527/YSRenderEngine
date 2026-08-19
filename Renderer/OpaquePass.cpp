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

	HRESULT OpaquePass::Init(Device& device, const wchar_t* shaderPath)
	{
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
		};

		hr = device.CreateInputLayout(layout, _countof(layout), m_VS.GetCode(),
		                              m_Layout.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		D3D11_DEPTH_STENCIL_DESC ds{};
		ds.DepthEnable = TRUE;
		ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
		ds.DepthFunc = D3D11_COMPARISON_LESS;
		hr = dev->CreateDepthStencilState(&ds, m_DepthState.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		D3D11_RASTERIZER_DESC rs{};
		rs.FillMode = D3D11_FILL_SOLID;
		rs.CullMode = D3D11_CULL_BACK;
		rs.FrontCounterClockwise = FALSE;
		rs.DepthClipEnable = TRUE;
		hr = dev->CreateRasterizerState(&rs, m_RasterState.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		D3D11_SAMPLER_DESC sd{};
		sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
		sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
		sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
		sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
		sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
		sd.MaxLOD = D3D11_FLOAT32_MAX;
		hr = dev->CreateSamplerState(&sd, m_Sampler.ReleaseAndGetAddressOf());
		if (FAILED(hr)) return hr;

		if (FAILED(device.CreateConstantBuffer(sizeof(cbPerFrame), m_CBPerFrame.ReleaseAndGetAddressOf()))) return E_FAIL;
		if (FAILED(device.CreateConstantBuffer(sizeof(cbPerObject), m_CBPerObject.ReleaseAndGetAddressOf()))) return E_FAIL;
		if (FAILED(device.CreateConstantBuffer(sizeof(cbLights), m_CBLights.ReleaseAndGetAddressOf()))) return E_FAIL;
		if (FAILED(device.CreateConstantBuffer(sizeof(cbPerMaterial), m_CBPerMaterial.ReleaseAndGetAddressOf()))) return E_FAIL;

		return S_OK;
	}

	void OpaquePass::Setup(PassBuilder& builder)
	{
		builder.WriteAndClear(m_Color, m_ClearColor);
		builder.WriteAndClearDepth(m_Depth);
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
		cb._pad0 = 0.0f;

		dxdc->UpdateSubresource(m_CBPerMaterial.Get(), 0, nullptr, &cb, 0, 0);

		ID3D11ShaderResourceView* srv = material.diffuseTexture;
		dxdc->PSSetShaderResources(0, 1, &srv);
	}

	void OpaquePass::Execute(const PassContext& ctx)
	{
		m_LastDrawCalls = 0;

		if (!m_Frame)
		{
			return;
		}

		ID3D11DeviceContext* dxdc = ctx.dxdc;

		// 렌더 타겟·뷰포트·클리어는 파이프라인이 Setup 선언대로 이미 끝냈다.
		dxdc->OMSetDepthStencilState(m_DepthState.Get(), 0);
		dxdc->RSSetState(m_RasterState.Get());
		dxdc->IASetInputLayout(m_Layout.Get());
		dxdc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		dxdc->PSSetSamplers(0, 1, m_Sampler.GetAddressOf());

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

		for (const RenderItem& item : m_Frame->Items(RenderLayer::Opaque))
		{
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
