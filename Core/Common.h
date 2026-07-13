#pragma once

// 텍스처 슬롯 인덱스. Material/Effect의 텍스처 바인딩 슬롯 번호.
// PBR/Shadow용 슬롯은 해당 후속 스펙에서 추가한다.
enum
{
	TEX0_,
	TEX1_,
	SPEC_,
	BUMP_,
	ENV_,

	TEX_MAX_
};
