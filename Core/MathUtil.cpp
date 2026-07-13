#include "MathUtil.h"

using namespace DirectX;

const XMFLOAT4X4 MatrixIdentity = []
{
	XMFLOAT4X4 m;
	XMStoreFloat4x4(&m, XMMatrixIdentity());
	return m;
}();

XMFLOAT3 Lerp(XMFLOAT3 sp, XMFLOAT3 ep, float s)
{
	XMFLOAT3 pos;
	XMVECTOR vResult = XMVectorLerp(XMLoadFloat3(&sp), XMLoadFloat3(&ep), s);
	XMStoreFloat3(&pos, vResult);
	return pos;
}

float Lerp(float sp, float ep, float s)
{
	return sp * (1 - s) + ep * s;
}
