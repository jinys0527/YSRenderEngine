#include "RenderPipeline.h"

#include <algorithm>

#include "Device.h"
#include "GpuProfiler.h"
#include "ResourceRegistry.h"

namespace ys
{
	RenderPipeline::RenderPipeline()
	{
		for (UINT i = 0; i < kMaxSRVSlots; ++i)
		{
			m_BoundSRV[i] = ResourceHandle::kInvalid;
		}
	}

	void RenderPipeline::AddPass(std::unique_ptr<RenderPass> pass)
	{
		if (!pass)
		{
			return;
		}

		PassNode node;
		node.pass = std::move(pass);
		m_Passes.push_back(std::move(node));

		m_Compiled = false;
	}

	RenderPass* RenderPipeline::FindPass(std::string_view name)
	{
		for (PassNode& node : m_Passes)
		{
			if (node.pass && node.pass->Name() == name)
			{
				return node.pass.get();
			}
		}
		return nullptr;
	}

	const RenderPass* RenderPipeline::FindPass(std::string_view name) const
	{
		return const_cast<RenderPipeline*>(this)->FindPass(name);
	}

	bool RenderPipeline::Compile(const ResourceRegistry& registry, std::vector<std::string>* outErrors)
	{
		bool ok = true;

		const auto fail = [&](const std::string& message)
		{
			ok = false;
			if (outErrors) outErrors->push_back(message);
		};

		// 여기까지 어떤 리소스가 "쓰인 적 있는지" 추적한다.
		// 아무도 쓰지 않은 것을 읽으면 초기화되지 않은 메모리를 읽는 것이다.
		std::vector<bool> written(registry.Count(), false);

		for (PassNode& node : m_Passes)
		{
			node.accesses.clear();
			node.reads.clear();
			node.writes.clear();

			if (!node.pass)
			{
				continue;
			}

			PassBuilder builder(node.accesses);
			node.pass->Setup(builder);

			const std::string passName(node.pass->Name());

			for (const PassAccess& access : node.accesses)
			{
				if (!access.handle.IsValid() || access.handle.id >= registry.Count())
				{
					fail(passName + " : 유효하지 않은 리소스 핸들");
					continue;
				}

				if (access.type == AccessType::Read)
				{
					if (access.slot >= kMaxSRVSlots)
					{
						fail(passName + " : SRV 슬롯 " + std::to_string(access.slot) +
							 " 는 한계(" + std::to_string(kMaxSRVSlots) + ")를 넘는다");
						continue;
					}

					if (!registry.GetSRV(access.handle))
					{
						fail(passName + " : '" + registry.GetName(access.handle) +
							 "' 를 읽으려 하지만 SRV가 없다 (shaderReadable=false?)");
						continue;
					}

					if (!written[access.handle.id])
					{
						fail(passName + " : '" + registry.GetName(access.handle) +
							 "' 를 읽지만 앞선 패스 중 여기에 쓴 패스가 없다");
					}

					node.reads.push_back(access);
				}
				else
				{
					const ResourceDesc& desc = registry.GetDesc(access.handle);
					const bool isDepth = (desc.kind == ResourceKind::DepthStencil);

					if (isDepth ? !registry.GetDSV(access.handle) : !registry.GetRTV(access.handle))
					{
						fail(passName + " : '" + registry.GetName(access.handle) + "' 에 쓸 뷰가 없다");
						continue;
					}

					written[access.handle.id] = true;
					node.writes.push_back(access);
				}
			}

			// 같은 패스에서 같은 리소스를 읽으면서 동시에 쓰는 것은
			// D3D11에서 불가능하다. 컴파일 때 잡아준다.
			for (const PassAccess& r : node.reads)
			{
				for (const PassAccess& w : node.writes)
				{
					if (r.handle == w.handle)
					{
						fail(passName + " : '" + registry.GetName(r.handle) +
							 "' 를 읽으면서 동시에 쓴다 (핑퐁 타겟이 필요하다)");
					}
				}
			}
		}

		m_Compiled = ok;
		return ok;
	}

	void RenderPipeline::UnbindConflictingSRVs(const PassNode& node, ID3D11DeviceContext* dxdc)
	{
		ID3D11ShaderResourceView* nullSRV = nullptr;

		for (const PassAccess& write : node.writes)
		{
			for (UINT slot = 0; slot < kMaxSRVSlots; ++slot)
			{
				if (m_BoundSRV[slot] != write.handle.id)
				{
					continue;
				}

				// 이 슬롯에 물린 텍스처를 지금 렌더 타겟으로 쓰려 한다. 슬롯만 푼다.
				dxdc->PSSetShaderResources(slot, 1, &nullSRV);
				m_BoundSRV[slot] = ResourceHandle::kInvalid;
			}
		}
	}

	void RenderPipeline::BindTargets(const PassNode& node, const PassContext& ctx, PassContext& outLocal)
	{
		ID3D11DeviceContext* dxdc = ctx.dxdc;
		const ResourceRegistry& registry = *ctx.registry;

		ID3D11RenderTargetView* rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
		UINT rtvCount = 0;
		ID3D11DepthStencilView* dsv = nullptr;

		uint32_t width = 0;
		uint32_t height = 0;

		for (const PassAccess& write : node.writes)
		{
			const ResourceDesc& desc = registry.GetDesc(write.handle);

			if (desc.kind == ResourceKind::DepthStencil)
			{
				dsv = registry.GetDSV(write.handle);

				if (write.clear && dsv)
				{
					UINT flags = D3D11_CLEAR_DEPTH;
					if (desc.needStencil) flags |= D3D11_CLEAR_STENCIL;
					dxdc->ClearDepthStencilView(dsv, flags, write.clearDepth, write.clearStencil);
				}
			}
			else
			{
				if (rtvCount < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT)
				{
					ID3D11RenderTargetView* rtv = registry.GetRTV(write.handle);
					rtvs[rtvCount++] = rtv;

					if (write.clear && rtv)
					{
						dxdc->ClearRenderTargetView(rtv, write.clearColor);
					}
				}
			}

			// 뷰포트는 첫 번째 쓰기 대상 크기를 따른다.
			if (width == 0)
			{
				registry.GetSize(write.handle, width, height);
			}
		}

		dxdc->OMSetRenderTargets(rtvCount, rtvCount ? rtvs : nullptr, dsv);

		if (width > 0 && height > 0)
		{
			D3D11_VIEWPORT vp{};
			vp.TopLeftX = 0.0f;
			vp.TopLeftY = 0.0f;
			vp.Width = static_cast<float>(width);
			vp.Height = static_cast<float>(height);
			vp.MinDepth = 0.0f;
			vp.MaxDepth = 1.0f;
			dxdc->RSSetViewports(1, &vp);
		}

		outLocal.targetWidth = width;
		outLocal.targetHeight = height;
	}

	void RenderPipeline::BindReads(const PassNode& node, const PassContext& ctx)
	{
		ID3D11DeviceContext* dxdc = ctx.dxdc;
		const ResourceRegistry& registry = *ctx.registry;

		for (const PassAccess& read : node.reads)
		{
			ID3D11ShaderResourceView* srv = registry.GetSRV(read.handle);
			dxdc->PSSetShaderResources(read.slot, 1, &srv);
			m_BoundSRV[read.slot] = read.handle.id;
		}
	}

	void RenderPipeline::UnbindReads(const PassNode& node, ID3D11DeviceContext* dxdc)
	{
		ID3D11ShaderResourceView* nullSRV = nullptr;

		for (const PassAccess& read : node.reads)
		{
			dxdc->PSSetShaderResources(read.slot, 1, &nullSRV);
			m_BoundSRV[read.slot] = ResourceHandle::kInvalid;
		}
	}

	void RenderPipeline::Execute(const PassContext& ctx)
	{
		if (!ctx.dxdc || !ctx.registry)
		{
			return;
		}

		if (m_Profiler)
		{
			m_Profiler->BeginFrame(ctx.dxdc);
		}

		for (PassNode& node : m_Passes)
		{
			if (!node.pass || !node.pass->IsEnabled())
			{
				continue;
			}

			UnbindConflictingSRVs(node, ctx.dxdc);

			PassContext local = ctx;
			BindTargets(node, ctx, local);
			BindReads(node, ctx);

			if (m_Profiler)
			{
				GpuScope scope(*m_Profiler, node.pass->Name());
				node.pass->Execute(local);
			}
			else
			{
				node.pass->Execute(local);
			}

			// 다음 패스가 이 리소스를 렌더 타겟으로 쓸 수 있으므로 정리해둔다.
			// 어느 슬롯을 썼는지 알고 있으니 그 슬롯만 건드린다.
			UnbindReads(node, ctx.dxdc);
		}

		if (m_Profiler)
		{
			m_Profiler->EndFrame();
		}
	}

	void RenderPipeline::Clear()
	{
		m_Passes.clear();
		m_Compiled = false;

		for (UINT i = 0; i < kMaxSRVSlots; ++i)
		{
			m_BoundSRV[i] = ResourceHandle::kInvalid;
		}
	}
}
