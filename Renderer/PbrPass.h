#pragma once

// PBR 불투명 패스 (사다리 7번). B4에서 "전용 패스"로 정했다.
//
// OpaquePass 를 상속한다. 드로우 루프·상수 버퍼 업로드·머티리얼 바인딩·
// 그림자 샘플링이 완전히 같고, 다른 것은 셰이더와 어느 머티리얼을 집는가
// 둘뿐이다. TransparentPass 와 같은 이유로 같은 방식을 쓴다.
//
// 원본 대조
//
//   Triworld  PBRSphere.fx / PBRMasterChief.fx  — 데모마다 .fx 파일이 따로
//   MRenderer Demo_PBR_PS.hlsl + DrawPass 분기
//
// **두 원본의 BRDF 코드가 사실상 동일하다.** UE_D_GGX / UE_G_Smith /
// UE_Fresnel_Schlick / ComputeF0 가 이름까지 같다. 같은 자료에서 왔다.
// 그래서 F1에서 "원본 그대로 UE 근사식"을 골랐다 — 새로 쓰는 게 아니라
// 이미 양쪽에 있는 것을 옮기는 일이다.
//
// 진짜 차이는 환경 반사다. Triworld 는 큐브맵을 쓰고 MRenderer 는 상수
// 0.3f 를 쓴다(그마저 합성에서 빠져 있다). F3에서 상수 쪽을 골랐다.

#include "OpaquePass.h"

namespace ys
{
	class PbrPass : public OpaquePass
	{
	public:
		PbrPass(ResourceHandle color, ResourceHandle depth)
			: OpaquePass(color, depth) {}

		std::string_view Name() const override { return "Pbr"; }

	protected:
		// PBR 머티리얼만 집는다. OpaquePass 는 그 반대를 집으므로 둘이
		// 같은 Opaque 레이어를 훑어도 겹치지 않는다.
		bool Accepts(const Material& material) const override;

		// 불투명 패스가 이미 SceneColor/SceneDepth 를 지웠다.
		// 여기서 또 지우면 그걸 날려버린다.
		bool ClearOnEntry() const override { return false; }
	};
}
