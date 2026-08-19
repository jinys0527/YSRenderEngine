#pragma once

// 골든 이미지 테스트 러너.
//
// App.exe --golden [--warp] [--update]
//
//   창을 띄우지만 사람이 조작하지 않는다. 케이스마다 정해진 프레임 수를
//   돌린 뒤 백버퍼를 캡처해서 기준 이미지와 대조하고, 결과를 마크다운으로
//   남긴 다음 종료 코드로 성패를 알린다 (0 = 전부 통과).
//
//   --warp   : 소프트웨어 래스터라이저. 느리지만 머신 무관하게 재현된다
//   --update : 비교하지 않고 현재 결과를 기준 이미지로 덮어쓴다
//              (의도적으로 그림을 바꿨을 때만 쓴다)

#include <string>

#include "RenderResource.h"

class Device;
class DemoScene;

namespace ys
{
	class RenderPipeline;
	class ResourceRegistry;
	class StateCache;
	struct FrameData;
}

// Triworld 에셋 변환 산출물 경로. **저장소 밖이다** (C4).
//
// 절차적 케이스는 코드만으로 재현되지만 에셋 케이스는 이 경로에 의존한다.
// 그래서 골든 기준 이미지도 여기 하위에 따로 둔다.
// 에셋이 없는 머신에서는 에셋 케이스를 건너뛴다.
inline const wchar_t* const kAssetRoot = L"C:\\ys\\assets\\ysre";

struct GoldenOptions
{
	bool enabled = false;
	bool useWarp = false;
	bool update = false;
};

// 커맨드라인에서 옵션을 읽는다.
GoldenOptions ParseGoldenOptions();

// 케이스를 모두 돌리고 종료 코드를 돌려준다. 0 = 전부 통과.
//
// shadowMap 은 케이스마다 해상도를 바꿀 수 있어야 해서 받는다 (E3/E5).
int RunGoldenTests(Device& device,
                   ys::RenderPipeline& pipeline,
                   ys::ResourceRegistry& registry,
                   DemoScene& scene,
                   ys::FrameData& frameData,
                   const ys::StateCache* states,
                   const GoldenOptions& options,
                   ys::ResourceHandle shadowMap);
