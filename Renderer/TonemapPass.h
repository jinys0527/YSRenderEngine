#pragma once

// HDR SceneColor 를 톤매핑해서 백버퍼로 옮기는 최종 합성 패스.
//
// 설계 문서(design-render-pass.md)의 CompositePass 자리다.
// Triworld의 BBFilter 합성 구간에 대응하고, 블룸이 들어오면 여기서
// HalfScreen 을 같이 읽어 더한다.
//
// App 쪽 BlitPass(파이프라인 동작 확인용 비계)를 대체한다.
// 톤매핑은 렌더러의 기능이라 Renderer 로 옮겼다.

#include <wrl/client.h>

#include "FrameData.h"
#include "RenderPass.h"
#include "Shader.h"
#include "StateCache.h"

class Device;

namespace ys
{
	class TonemapPass : public RenderPass
	{
	public:
		TonemapPass(ResourceHandle source, ResourceHandle target)
			: m_Source(source), m_Target(target) {}

		HRESULT Init(Device& device, StateCache& states, const wchar_t* shaderPath);

		std::string_view Name() const override { return "Tonemap"; }

		void Setup(PassBuilder& builder) override;
		void Execute(const PassContext& ctx) override;

		// 노출은 카메라가 들고 있다. 프레임 서술에서 읽는다.
		void SetFrameData(const FrameData* frame) { m_Frame = frame; }

	private:
		template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

		struct cbTonemap
		{
			float exposure;
			float pad[3];
		};

		ResourceHandle m_Source;
		ResourceHandle m_Target;

		const FrameData* m_Frame = nullptr;

		VertexShader m_VS;
		PixelShader  m_PS;

		StateCache*              m_States = nullptr;
		ID3D11SamplerState*      m_Sampler = nullptr;
		ID3D11DepthStencilState* m_DepthOff = nullptr;
		ID3D11BlendState*        m_BlendOpaque = nullptr;
		ID3D11RasterizerState*   m_Raster = nullptr;

		ComPtr<ID3D11Buffer> m_CB;
	};
}
