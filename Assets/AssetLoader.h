#pragma once

// .meshbin / .matbin 을 런타임 객체로 복원한다.
//
// 임포터는 4QEngine 것을 그대로 쓴다(설계 노트 8, C2). 여기서는 읽기만 한다.
// 산출물 배치는 임포터가 정한 그대로다.
//
//   <assetRoot>/<name>/Meshes/<name>.meshbin
//   <assetRoot>/<name>/Mats/<name>.matbin
//   <assetRoot>/<name>/Meta/<name>.asset.json
//   <assetRoot>/<name>/Textures/*.dds | *.png ...
//
// 텍스처는 같은 파일을 두 번 로드하지 않도록 경로로 캐시한다.

#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "Material.h"
#include "Mesh.h"
#include "Texture.h"

class Device;

namespace ys
{
	// 에셋 하나(모델 + 머티리얼들)를 로드한 결과.
	struct LoadedModel
	{
		std::string               name;
		std::unique_ptr<Mesh>     mesh;

		// 서브메시 순서와 1:1로 대응한다. Mesh의 서브셋 인덱스가 곧 이 인덱스다.
		std::vector<Material>     materials;

		// 임포터가 남긴 인스턴스 변환. 서브메시마다 0개 이상이다.
		// Triworld 모델은 노드 계층이 있어 이게 채워진다.
		std::vector<DirectX::XMFLOAT4X4> instances;

		// 파일에 들어 있는 AABB. 모델 단위가 제각각이라
		// 카메라를 추측으로 잡으면 화면 밖이거나 점으로 보인다.
		// (Dwarf는 높이 2.0 단위였는데 처음에 100단위로 가정해 틀렸다)
		DirectX::XMFLOAT3 boundsMin{ 0.0f, 0.0f, 0.0f };
		DirectX::XMFLOAT3 boundsMax{ 0.0f, 0.0f, 0.0f };

		DirectX::XMFLOAT3 Center() const
		{
			return { (boundsMin.x + boundsMax.x) * 0.5f,
			         (boundsMin.y + boundsMax.y) * 0.5f,
			         (boundsMin.z + boundsMax.z) * 0.5f };
		}

		// 바운딩 구의 반지름. 카메라 거리 계산에 쓴다.
		float Radius() const
		{
			const float dx = boundsMax.x - boundsMin.x;
			const float dy = boundsMax.y - boundsMin.y;
			const float dz = boundsMax.z - boundsMin.z;
			return 0.5f * sqrtf(dx * dx + dy * dy + dz * dz);
		}

		bool IsValid() const { return mesh != nullptr; }
	};

	class AssetLoader
	{
	public:
		void Init(Device& device, const std::wstring& assetRoot);

		// <assetRoot>/<name>/ 아래를 읽는다.
		bool LoadModel(const std::string& name, LoadedModel& out);

		// 실패 원인을 사람이 읽을 수 있게 남긴다.
		const std::string& LastError() const { return m_LastError; }

		// 텍스처 로딩 시도 기록. 조용히 안 붙는 경우를 찾기 위한 것이다.
		const std::string& Log() const { return m_Log; }

		size_t TextureCacheSize() const { return m_Textures.size(); }

	private:
		// 확장자에 따라 WIC / DDS 를 고른다. 같은 경로는 캐시에서 돌려준다.
		ID3D11ShaderResourceView* LoadTextureCached(const std::wstring& path, bool srgb);

		bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& out);

		// 디퓨즈 텍스처 이름에서 노말맵·스페큘러맵을 유도한다.
		// .x 머티리얼에 참조가 없어 Assimp가 못 잡으므로 규칙으로 찾는다.
		// 원본(Triworld Src/Render.cpp:765)도 같은 방식이다.
		void ResolveDerivedMaps(const std::wstring& textureDir,
		                        const std::wstring& diffuseStem,
		                        Material& material);

		bool LoadMeshBin(const std::wstring& path, LoadedModel& out,
		                 std::vector<std::string>& outMaterialNames);

		bool LoadMatBin(const std::wstring& path,
		                const std::wstring& textureDir,
		                const std::vector<std::string>& materialNames,
		                LoadedModel& out);

		Device*      m_Device = nullptr;
		std::wstring m_AssetRoot;
		std::string  m_LastError;
		std::string  m_Log;

		// 경로 → SRV. Texture 객체를 소유해 수명을 잡아둔다.
		std::unordered_map<std::wstring, std::unique_ptr<Texture>> m_Textures;
	};
}
