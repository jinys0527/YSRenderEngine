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

class Device;
class DemoScene;

namespace ys
{
	class RenderPipeline;
	class ResourceRegistry;
	class StateCache;
	struct FrameData;
}

struct GoldenOptions
{
	bool enabled = false;
	bool useWarp = false;
	bool update = false;
};

// 커맨드라인에서 옵션을 읽는다.
GoldenOptions ParseGoldenOptions();

// 케이스를 모두 돌리고 종료 코드를 돌려준다. 0 = 전부 통과.
int RunGoldenTests(Device& device,
                   ys::RenderPipeline& pipeline,
                   ys::ResourceRegistry& registry,
                   DemoScene& scene,
                   ys::FrameData& frameData,
                   const ys::StateCache* states,
                   const GoldenOptions& options);
