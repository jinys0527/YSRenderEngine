#pragma once

// SceneColor 를 읽어 Backbuffer 로 옮기는 풀스크린 블릿.
//
// 앞 패스가 렌더 타겟으로 쓴 것을 SRV로 읽는 구조라, 다음 프레임에
// 그 SRV가 다시 렌더 타겟이 될 때 파이프라인이 슬롯을 풀어주는지
// 검증하는 역할도 겸한다 (안 풀리면 화면이 검게 나온다).

#include <wrl/client.h>

#include "RenderPass.h"
#include "Shader.h"
#include "StateCache.h"

class BlitPass : public ys::RenderPass
{
public:
	BlitPass(ys::ResourceHandle source, ys::ResourceHandle target)
		: m_Source(source), m_Target(target) {}

	HRESULT Init(Device& device, ys::StateCache& states);

	std::string_view Name() const override { return "Blit"; }

	void Setup(ys::PassBuilder& builder) override
	{
		builder.Read(m_Source, 0);
		builder.Write(m_Target);
	}

	void Execute(const ys::PassContext& ctx) override;

private:
	template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

	ys::ResourceHandle m_Source;
	ys::ResourceHandle m_Target;

	VertexShader m_VS;
	PixelShader  m_PS;
	ys::StateCache*          m_States = nullptr;
	ID3D11SamplerState*      m_Sampler = nullptr;
	ID3D11DepthStencilState* m_DepthOff = nullptr;
	ID3D11BlendState*        m_BlendOpaque = nullptr;
};
