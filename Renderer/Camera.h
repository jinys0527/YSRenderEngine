#pragma once

// 카메라. Triworld의 Camera는 eye/lookAt/up 세 개짜리 구조체였고
// 뷰·투영 행렬 계산은 Render.cpp의 CameraUpdate에 흩어져 있었다.
// 계산을 여기로 모아서 FrameData::camera를 채우는 책임까지 준다.

#include <DirectXMath.h>

namespace ys
{
	struct CameraData;

	class Camera
	{
	public:
		void LookAt(const DirectX::XMFLOAT3& eye,
		            const DirectX::XMFLOAT3& target,
		            const DirectX::XMFLOAT3& up);

		void SetPerspective(float fovY, float aspect, float nearZ, float farZ);

		// 직교 투영. Triworld의 g_bOrtho 토글에 해당한다.
		void SetOrthographic(float width, float height, float nearZ, float farZ);

		// 계산 결과를 프레임 서술에 채워 넣는다.
		void Fill(CameraData& out) const;

		const DirectX::XMFLOAT3& Position() const { return m_Eye; }

	private:
		void Recompute();

		DirectX::XMFLOAT3 m_Eye{ 0.0f, 0.0f, -5.0f };
		DirectX::XMFLOAT3 m_Target{ 0.0f, 0.0f, 0.0f };
		DirectX::XMFLOAT3 m_Up{ 0.0f, 1.0f, 0.0f };

		DirectX::XMFLOAT4X4 m_View{};
		DirectX::XMFLOAT4X4 m_Proj{};
		DirectX::XMFLOAT4X4 m_ViewProj{};

		float m_NearZ = 1.0f;
		float m_FarZ = 1000.0f;
	};
}
