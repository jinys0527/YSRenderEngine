#include "Camera.h"

#include "FrameData.h"

using namespace DirectX;

namespace ys
{
	void Camera::LookAt(const XMFLOAT3& eye, const XMFLOAT3& target, const XMFLOAT3& up)
	{
		m_Eye = eye;
		m_Target = target;
		m_Up = up;

		const XMMATRIX view = XMMatrixLookAtLH(XMLoadFloat3(&m_Eye),
		                                       XMLoadFloat3(&m_Target),
		                                       XMLoadFloat3(&m_Up));
		XMStoreFloat4x4(&m_View, view);
		Recompute();
	}

	void Camera::SetPerspective(float fovY, float aspect, float nearZ, float farZ)
	{
		m_NearZ = nearZ;
		m_FarZ = farZ;

		XMStoreFloat4x4(&m_Proj, XMMatrixPerspectiveFovLH(fovY, aspect, nearZ, farZ));
		Recompute();
	}

	void Camera::SetOrthographic(float width, float height, float nearZ, float farZ)
	{
		m_NearZ = nearZ;
		m_FarZ = farZ;

		XMStoreFloat4x4(&m_Proj, XMMatrixOrthographicLH(width, height, nearZ, farZ));
		Recompute();
	}

	void Camera::Recompute()
	{
		const XMMATRIX view = XMLoadFloat4x4(&m_View);
		const XMMATRIX proj = XMLoadFloat4x4(&m_Proj);

		XMStoreFloat4x4(&m_ViewProj, XMMatrixMultiply(view, proj));
	}

	void Camera::Fill(CameraData& out) const
	{
		out.view = m_View;
		out.proj = m_Proj;
		out.viewProj = m_ViewProj;
		out.position = m_Eye;
		out.nearZ = m_NearZ;
		out.farZ = m_FarZ;
	}
}
