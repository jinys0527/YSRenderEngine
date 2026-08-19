#pragma once

// .meshbin / .matbin 온디스크 포맷.
//
// 4QEngine Importer(`Importer/MeshBin.h`, `Importer/MaterialBin.h`)의 구조를
// 그대로 옮긴 것이다. **포맷을 바꾸지 않는다** — 같은 포맷을 유지해야
// 결과물 B에서 4QEngine 에셋을 그대로 읽을 수 있다. 포맷을 갈라면
// 로더를 둘 만들어야 한다. (설계 노트 8, C1)
//
// 원본이 #pragma pack(push, 1) 이므로 여기서도 1바이트 정렬이어야 한다.
// 하나라도 어긋나면 조용히 엉뚱한 값을 읽는다.

#include <cstdint>

namespace ys::assetfmt
{
	constexpr uint32_t kMeshMagic = 0x4D455348;   // "MESH"
	constexpr uint32_t kMatMagic  = 0x4D41544C;   // "MATL"

	constexpr uint16_t kMeshVersion = 3;
	constexpr uint16_t kMatVersion  = 1;

	// 머티리얼이 참조하는 텍스처 종류. 원본 ETextureType 과 순서가 같아야 한다.
	enum class TextureSlot : uint8_t
	{
		Albedo = 0,
		Normal,
		Metallic,
		Roughness,
		AO,
		Emissive,
		Count
	};

	constexpr size_t kTexMax = static_cast<size_t>(TextureSlot::Count);

#pragma pack(push, 1)

	struct AABB
	{
		float min[3];
		float max[3];
	};

	struct MeshHeader
	{
		uint32_t magic;
		uint16_t version;
		uint16_t flags;             // bit0 : hasSkinning
		uint32_t vertexCount;
		uint32_t indexCount;
		uint32_t subMeshCount;
		uint32_t instanceCount;
		uint32_t stringTableBytes;
		AABB     bounds;
	};

	struct SubMeshRecord
	{
		uint32_t indexStart;
		uint32_t indexCount;
		uint32_t materialNameOffset;
		uint32_t nameOffset;
		AABB     bounds;
		uint32_t instanceStart;
		uint32_t instanceCount;
	};

	struct InstanceRecord
	{
		float localToWorld[16];
	};

	// 온디스크 정점은 인터리브다. ys::Mesh 는 스트림 분리라서
	// 로더가 한 번 순회해 쪼갠다. (C1)
	struct VertexRecord
	{
		float px, py, pz;
		float nx, ny, nz;
		float  u,  v;
		float tx, ty, tz, handedness;
	};

	struct SkinnedVertexRecord : VertexRecord
	{
		uint16_t boneIndex[4];
		uint16_t boneWeight[4];     // 0..65535 정규화
	};

	struct MatHeader
	{
		uint32_t magic;
		uint16_t version;
		uint16_t materialCount;
		uint32_t stringTableBytes;
	};

	struct MatRecord
	{
		uint32_t materialNameOffset;
		float    baseColor[4];
		float    metallic;
		float    roughness;
		uint8_t  alphaMode;         // 0 Opaque / 1 Mask / 2 Blend
		float    alphaCutOff;
		float    opacity;
		uint8_t  doubleSided;
		uint8_t  pad[3];
		uint32_t texPathOffset[kTexMax];   // 0이면 없음
	};

#pragma pack(pop)

	// 원본과 크기가 어긋나면 조용히 틀린 값을 읽으므로 컴파일 시점에 막는다.
	// magic 4 + version 2 + flags 2 + uint32 5개 20 + bounds 24 = 52
	static_assert(sizeof(MeshHeader) == 52, "메시 헤더 크기가 원본과 다르다");

	// uint32 4개 16 + bounds 24 + uint32 2개 8 = 48
	static_assert(sizeof(SubMeshRecord) == 48, "서브메시 레코드 크기가 원본과 다르다");

	// pos 12 + nrm 12 + uv 8 + tan 16 = 48
	static_assert(sizeof(VertexRecord) == 48, "정점 레코드 크기가 원본과 다르다");
	static_assert(sizeof(SkinnedVertexRecord) == 64, "스키닝 정점 크기가 원본과 다르다");

	static_assert(sizeof(InstanceRecord) == 64, "인스턴스 레코드 크기가 원본과 다르다");
	static_assert(sizeof(MatHeader) == 12, "머티리얼 헤더 크기가 원본과 다르다");

	// 4 + 16 + 4 + 4 + 1 + 4 + 4 + 1 + 3 + 24 = 65
	static_assert(sizeof(MatRecord) == 65, "머티리얼 레코드 크기가 원본과 다르다");
}
