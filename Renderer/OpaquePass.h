#pragma once

// 불투명 지오메트리 패스.
//
// Triworld의 ObjDraw() 중 Terrain / TeaPot / PBRSphere / Box / SceneBox /
// SceneDwarf / SceneAirplane 등을 그리던 구간에 해당한다. 원본은 유닛마다
// Draw()를 불러 각자 셰이더·상수버퍼·텍스처를 바인딩했다.
// 여기서는 FrameData의 Opaque 목록을 받아 패스가 직접 돈다.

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
	class ShadowPass;

	class OpaquePass : public RenderPass
	{
	public:
		virtual ~OpaquePass() = default;

		OpaquePass(ResourceHandle color, ResourceHandle depth)
			: m_Color(color), m_Depth(depth) {}

		HRESULT Init(Device& device, StateCache& states, const wchar_t* shaderPath);

		std::string_view Name() const override { return "Opaque"; }

		void Setup(PassBuilder& builder) override;
		void Execute(const PassContext& ctx) override;

		// 그림자 맵을 읽는다. ShadowPass 가 라이트 행렬을 계산하므로 그 결과도
		// 같이 받아야 한다. 리소스 의존(Read 선언)과 값 의존(행렬)이 짝이다.
		//
		// 핸들이 무효면 그림자 없이 돈다 — 사다리 1~5 골든 케이스가 그림자
		// 패스 없이도 그대로 돌아야 하기 때문이다.
		void SetShadowSource(ResourceHandle shadowMap, const ShadowPass* pass)
		{
			m_ShadowMap = shadowMap;
			m_ShadowPass = pass;
		}

		// 매 프레임 App이 채워 넣는다.
		void SetFrameData(const FrameData* frame) { m_Frame = frame; }
		const FrameData* GetFrameData() const { return m_Frame; }

		// 클리어 색. Triworld의 g_BkColor에 해당한다.
		void SetClearColor(float r, float g, float b, float a)
		{
			m_ClearColor[0] = r; m_ClearColor[1] = g;
			m_ClearColor[2] = b; m_ClearColor[3] = a;
		}

		uint32_t LastDrawCalls() const { return m_LastDrawCalls; }

	protected:
		//--------------------------------------------------------------
		// TransparentPass 가 재정의하는 지점.
		//
		// 드로우 루프·상수 버퍼 업로드·머티리얼 바인딩은 두 패스가 완전히
		// 같다. Triworld도 투명 유닛이 불투명과 같은 Effect 를 썼다.
		// 다른 것은 어느 레이어를 그리는가, 정렬을 하는가, 상태가 무엇인가
		// 셋뿐이라 그 셋만 가상 함수로 뽑는다.
		//--------------------------------------------------------------
		virtual RenderLayer Layer() const { return RenderLayer::Opaque; }

		// 진입 시 렌더 타겟을 지우는가. 불투명이 먼저 지우므로 투명은 안 지운다.
		virtual bool ClearOnEntry() const { return true; }

		// 그릴 순서를 정한다. 기본은 프레임 서술에 담긴 순서 그대로.
		virtual void BuildDrawOrder(std::vector<const RenderItem*>& out) const;

		// 이 패스가 그릴 머티리얼인가 (F2).
		// OpaquePass 는 BlinnPhong 만, PbrPass 는 Pbr 만 집는다.
		// 두 패스가 같은 Opaque 레이어를 훑되 서로 겹치지 않는다.
		virtual bool Accepts(const Material& material) const;

		// 이 패스가 쓸 상태. Init 에서 캐시에 요청한다.
		virtual D3D11_DEPTH_STENCIL_DESC DepthDesc() const;
		virtual D3D11_BLEND_DESC         BlendDesc() const;

		template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

		void UploadPerFrame(ID3D11DeviceContext* dxdc);
		void UploadLights(ID3D11DeviceContext* dxdc);
		void UploadMaterial(ID3D11DeviceContext* dxdc, const Material& material);
		void UploadShadow(const PassContext& ctx);

		ResourceHandle m_Color;
		ResourceHandle m_Depth;
		ResourceHandle m_ShadowMap;

		const ShadowPass* m_ShadowPass = nullptr;
		ID3D11SamplerState* m_ShadowPointSampler = nullptr;
		ID3D11SamplerState* m_ShadowCompareSampler = nullptr;

		const FrameData* m_Frame = nullptr;

		VertexShader m_VS;
		PixelShader  m_PS;

		ComPtr<ID3D11InputLayout> m_Layout;

		// 스테이트는 직접 들지 않고 캐시에서 받는다.
		StateCache*              m_States = nullptr;
		ID3D11DepthStencilState* m_DepthState = nullptr;
		ID3D11RasterizerState*   m_RasterState = nullptr;
		ID3D11BlendState*        m_BlendState = nullptr;

		// 샘플러는 머티리얼이 고른다. 미리 받아 두고 인덱스로 쓴다.
		ID3D11SamplerState* m_Samplers[3] = {};

		ComPtr<ID3D11Buffer> m_CBPerFrame;
		ComPtr<ID3D11Buffer> m_CBPerObject;
		ComPtr<ID3D11Buffer> m_CBLights;
		ComPtr<ID3D11Buffer> m_CBPerMaterial;
		ComPtr<ID3D11Buffer> m_CBShadow;

		// 같은 머티리얼이 연속으로 오면 다시 올리지 않는다.
		// (계획서 8장 "중복 바인딩 제거"의 가장 싼 형태)
		const Material* m_LastMaterial = nullptr;
		ID3D11SamplerState* m_LastSampler = nullptr;

		// 선형 공간 값이다. sRGB로 (0.10, 0.10, 0.20) 처럼 보이길 원하면
		// 저작 쪽에서 변환해서 넘겨야 한다 (DemoScene::SrgbColor).
		// 여기 값은 그 변환을 거친 어두운 남색이다.
		float    m_ClearColor[4] = { 0.0100f, 0.0100f, 0.0331f, 1.0f };
		uint32_t m_LastDrawCalls = 0;
	};
}
