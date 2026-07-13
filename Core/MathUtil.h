#pragma once
#include <DirectXMath.h>

extern const DirectX::XMFLOAT4X4 MatrixIdentity;

DirectX::XMFLOAT3 Lerp(DirectX::XMFLOAT3 sp, DirectX::XMFLOAT3 ep, float s);
float Lerp(float sp, float ep, float s);
