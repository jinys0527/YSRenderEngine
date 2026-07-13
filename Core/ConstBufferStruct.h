#pragma once
#include <DirectXMath.h>
#include <windows.h>

//! 재질 정보용 상수버퍼 구조체
struct cbMATERIAL
{
	DirectX::XMVECTOR Diffuse;		//!< 주 광량(확산광)의 반사율(%)
	DirectX::XMVECTOR Ambient;		//!< 보조 광량(주변광)의 반사율(%)
	DirectX::XMVECTOR Specular;
	DirectX::XMVECTOR Emissive;
	FLOAT             Alpha;
	FLOAT             Power;		//!< 거칠기
	BOOL              bTexOn;
};

//! 스키닝 본 팔레트 상수버퍼 구조체
constexpr UINT MAX_BONES = 256;

struct cbBONEPALETTE
{
	DirectX::XMFLOAT4X4 Bones[MAX_BONES];	//!< 본별 스키닝 행렬 (행우선 저장, 셰이더에서 mul(v, M))
};
