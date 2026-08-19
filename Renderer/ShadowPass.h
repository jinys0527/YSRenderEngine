#pragma once

// 그림자 맵 생성 패스. 라이트 시점에서 깊이만 그린다.
//
// 원본 대조
//
//   Triworld  ProjMapShadowUpdate() + RT_SHADOWMAP(2048², R32_TYPELESS)
//             라이트 공간 AABB 피팅 + 텍셀 스냅까지 들어 있다.
//   MRenderer ShadowPass::Execute() + 4096²
//             고정 128x128 직교 박스. 텍셀 스냅 없음.
//
// **MRenderer는 이 맵을 만들고 쓰지 않는다.** Lights.hlsl 의 CastShadow()/PCF()
// 는 어느 픽셀 셰이더에서도 호출되지 않고, 적용하는 한 줄은 주석 처리돼 있다
// (Demo_PBR_PS.hlsl:41). 0단계 계측에서 이 패스가 프레임의 2.3~5.7%,
// 삼각형 103,541개였다 — 전부 버려지는 일이다. 결과물 B의 개선 항목이다.
//
// 이 패스는 위치 스트림만 바인딩한다. 정점당 48바이트 중 12바이트만 읽으므로
// 설계 노트 2.3의 스트림 분리가 여기서 값을 한다.

#include <vector>

#include <wrl/client.h>

#include "FrameData.h"
#include "RenderPass.h"
#include "Shader.h"
#include "ShaderConstants.h"
#include "StateCache.h"

class Device;

namespace ys
{
	class ShadowPass : public RenderPass
	{
	public:
		explicit ShadowPass(ResourceHandle shadowMap) : m_ShadowMap(shadowMap) {}

		HRESULT Init(Device& device, StateCache& states, const wchar_t* shaderPath);

		std::string_view Name() const override { return "Shadow"; }

		void Setup(PassBuilder& builder) override;
		void Execute(const PassContext& ctx) override;

		void SetFrameData(const FrameData* frame) { m_Frame = frame; }

		// OpaquePass가 이걸 읽어 cbShadow 를 채운다.
		//
		// 왜 FrameData 에 되써넣지 않는가 : FrameData 는 App → 렌더러 입력이다.
		// 패스가 거기에 결과를 쓰면 입력과 출력이 같은 자료구조에 섞이고,
		// "이 필드를 누가 채우는가"를 코드에서 알 수 없게 된다.
		// 패스 사이의 값 전달은 명시적인 의존으로 둔다.
		const DirectX::XMFLOAT4X4& LightViewProjTex() const { return m_LightViewProjTex; }
		bool IsShadowValid() const { return m_Valid; }

		uint32_t LastDrawCalls() const { return m_LastDrawCalls; }

	private:
		template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

		// 라이트 시점 뷰·투영을 만든다. 실패하면(라이트 없음 등) false.
		bool BuildLightMatrices(uint32_t texWidth, uint32_t texHeight,
		                        DirectX::XMMATRIX& outView,
		                        DirectX::XMMATRIX& outProj) const;

		ResourceHandle m_ShadowMap;

		const FrameData* m_Frame = nullptr;

		VertexShader m_VS;

		ComPtr<ID3D11InputLayout> m_Layout;
		ComPtr<ID3D11Buffer>      m_CBPerObject;

		StateCache*              m_States = nullptr;
		ID3D11DepthStencilState* m_DepthState = nullptr;
		ID3D11RasterizerState*   m_RasterState = nullptr;
		ID3D11BlendState*        m_BlendState = nullptr;

		DirectX::XMFLOAT4X4 m_LightViewProjTex{};
		bool                m_Valid = false;
		uint32_t            m_LastDrawCalls = 0;
	};
}
