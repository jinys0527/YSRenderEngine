#pragma once

// 패스 추상화가 실제로 도는지 확인하는 최소 구성.
//
//   TrianglePass : SceneColor/SceneDepth 에 삼각형을 그린다
//   BlitPass     : SceneColor 를 읽어 Backbuffer 로 옮긴다
//
// 두 패스로 확인하려는 것
//   - 선언한 렌더 타겟이 자동으로 바인딩·클리어되는가
//   - 앞 패스가 쓴 것을 뒤 패스가 SRV로 읽을 수 있는가
//   - 그 SRV가 다음 프레임에 렌더 타겟이 될 때 슬롯이 자동으로 풀리는가
//     (안 풀리면 D3D 경고와 함께 화면이 검게 나온다)

#include <wrl/client.h>

#include "RenderPass.h"
#include "Shader.h"

class TrianglePass : public ys::RenderPass
{
public:
	TrianglePass(ys::ResourceHandle color, ys::ResourceHandle depth)
		: m_Color(color), m_Depth(depth) {}

	HRESULT Init(Device& device);

	std::string_view Name() const override { return "Triangle"; }

	void Setup(ys::PassBuilder& builder) override
	{
		const float clear[4] = { 0.10f, 0.10f, 0.20f, 1.0f };
		builder.WriteAndClear(m_Color, clear);
		builder.WriteAndClearDepth(m_Depth);
	}

	void Execute(const ys::PassContext& ctx) override;

private:
	template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

	ys::ResourceHandle m_Color;
	ys::ResourceHandle m_Depth;

	VertexShader m_VS;
	PixelShader  m_PS;
	ComPtr<ID3D11Buffer>      m_VB;
	ComPtr<ID3D11InputLayout> m_Layout;
};

class BlitPass : public ys::RenderPass
{
public:
	BlitPass(ys::ResourceHandle source, ys::ResourceHandle target)
		: m_Source(source), m_Target(target) {}

	HRESULT Init(Device& device);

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
	ComPtr<ID3D11SamplerState> m_Sampler;
};
