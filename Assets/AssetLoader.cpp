#include "AssetLoader.h"

#include <cstdio>

#include "Device.h"
#include "MeshBinFormat.h"

using namespace DirectX;
namespace fmt = ys::assetfmt;

namespace
{
	std::wstring ToWide(const std::string& s)
	{
		if (s.empty()) return {};

		const int need = MultiByteToWideChar(CP_UTF8, 0, s.c_str(),
		                                    static_cast<int>(s.size()), nullptr, 0);
		std::wstring out(static_cast<size_t>(need), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()),
		                    out.data(), need);
		return out;
	}

	std::string ToNarrow(const std::wstring& s)
	{
		if (s.empty()) return {};

		const int need = WideCharToMultiByte(CP_UTF8, 0, s.c_str(),
		                                     static_cast<int>(s.size()),
		                                     nullptr, 0, nullptr, nullptr);
		std::string out(static_cast<size_t>(need), '\0');
		WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()),
		                    out.data(), need, nullptr, nullptr);
		return out;
	}

	// 스트링 테이블에서 오프셋으로 문자열을 꺼낸다.
	// 오프셋 0은 "없음"을 뜻하는 규약이라 빈 문자열로 돌려준다.
	std::string StringAt(const uint8_t* table, uint32_t tableBytes, uint32_t offset)
	{
		if (offset == 0 || offset >= tableBytes) return {};

		const char* begin = reinterpret_cast<const char*>(table + offset);
		const char* limit = reinterpret_cast<const char*>(table + tableBytes);

		const char* p = begin;
		while (p < limit && *p != '\0') ++p;

		return std::string(begin, static_cast<size_t>(p - begin));
	}

	std::wstring FileName(const std::wstring& path)
	{
		const size_t slash = path.find_last_of(L"\\/");
		return (slash == std::wstring::npos) ? path : path.substr(slash + 1);
	}

	// 확장자를 뗀 파일명. "Armor.dds" -> "Armor"
	std::wstring StemOf(const std::wstring& fileName)
	{
		const size_t dot = fileName.find_last_of(L'.');
		return (dot == std::wstring::npos) ? fileName : fileName.substr(0, dot);
	}

	bool FileExists(const std::wstring& path)
	{
		const DWORD attr = GetFileAttributesW(path.c_str());
		return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
	}

	bool EndsWithNoCase(const std::wstring& s, const wchar_t* suffix)
	{
		const size_t n = wcslen(suffix);
		if (s.size() < n) return false;

		for (size_t i = 0; i < n; ++i)
		{
			if (towlower(s[s.size() - n + i]) != towlower(suffix[i])) return false;
		}
		return true;
	}
}

namespace ys
{
	void AssetLoader::Init(Device& device, const std::wstring& assetRoot)
	{
		m_Device = &device;
		m_AssetRoot = assetRoot;
	}

	bool AssetLoader::ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& out)
	{
		FILE* fp = nullptr;
		if (_wfopen_s(&fp, path.c_str(), L"rb") != 0 || !fp)
		{
			m_LastError = "파일을 열 수 없다 : " + ToNarrow(path);
			return false;
		}

		fseek(fp, 0, SEEK_END);
		const long size = ftell(fp);
		fseek(fp, 0, SEEK_SET);

		if (size <= 0)
		{
			fclose(fp);
			m_LastError = "빈 파일 : " + ToNarrow(path);
			return false;
		}

		out.resize(static_cast<size_t>(size));
		const size_t read = fread(out.data(), 1, out.size(), fp);
		fclose(fp);

		if (read != out.size())
		{
			m_LastError = "파일을 끝까지 읽지 못했다 : " + ToNarrow(path);
			return false;
		}

		return true;
	}

	ID3D11ShaderResourceView* AssetLoader::LoadTextureCached(const std::wstring& path, bool srgb)
	{
		const auto found = m_Textures.find(path);
		if (found != m_Textures.end())
		{
			return found->second ? found->second->GetSRV() : nullptr;
		}

		auto texture = std::make_unique<Texture>();

		// C3 : 원본(Triworld Texture::Load)과 같은 순서 —
		// WIC로 먼저 시도하고 실패하면 DDS로 재시도한다.
		const HRESULT hr = texture->LoadFromFile(*m_Device, path.c_str(), srgb);

		// 텍스처가 조용히 안 붙으면 원인을 찾기가 매우 어렵다.
		// (모델은 정상인데 전부 흰색으로 나오고 에러가 없다)
		// 그래서 시도마다 결과를 남긴다.
		char line[512];
		sprintf_s(line, "%-48s %ux%u mip%u  hr=0x%08lX %s\n",
		          ToNarrow(FileName(path)).c_str(),
		          texture->Width(), texture->Height(), texture->MipLevels(),
		          static_cast<unsigned long>(hr),
		          SUCCEEDED(hr) ? "OK" : "실패");
		m_Log += line;

		if (FAILED(hr))
		{
			// 실패도 캐시한다. 없는 텍스처를 매번 다시 시도하지 않도록.
			m_Textures.emplace(path, nullptr);
			return nullptr;
		}

		ID3D11ShaderResourceView* srv = texture->GetSRV();
		m_Textures.emplace(path, std::move(texture));
		return srv;
	}

	void AssetLoader::ResolveDerivedMaps(const std::wstring& textureDir,
	                                     const std::wstring& diffuseStem,
	                                     Material& material)
	{
		// Triworld 가 하던 방식 그대로다 (Src/Render.cpp:765).
		// 디퓨즈 텍스처 이름에서 확장자를 떼고 접미사를 붙여 찾는다.
		//
		//   Armor.dds  ->  Armor_bumpmap.dds  ->  BUMP_
		//              ->  Armor_spec.BMP     ->  SPEC_
		//
		// .x 파일 머티리얼에는 노말맵 참조가 없어서 Assimp가 못 잡는다.
		// 그래서 규칙으로 유도할 수밖에 없고, 원본도 같은 이유로 그렇게 했다.
		//
		// 모델마다 접미사 대소문자가 다르다 — Dwarf는 _bumpmap, JN-4는 _Bumpmap.
		// 윈도우 파일시스템이 대소문자를 무시하므로 하나만 시도해도 되지만
		// 확장자는 실제로 다를 수 있어 여러 개를 순서대로 본다.
		static const wchar_t* kNormalSuffixes[] =
		{
			L"_bumpmap.dds",      // Triworld Dwarf / JN-4
			L"_normal.png",
			L"_n.png",            // Triworld Box / Terrain / Tree
			L"_normal-map.jpg",   // Triworld Brick
			L"_normal.tga",
		};

		static const wchar_t* kSpecularSuffixes[] =
		{
			L"_spec.BMP",         // Triworld Dwarf
			L"_spec.png",
			L"_s.png",
		};

		const auto tryLoad = [&](const wchar_t* const* suffixes, size_t count)
			-> ID3D11ShaderResourceView*
		{
			for (size_t i = 0; i < count; ++i)
			{
				const std::wstring candidate = textureDir + L"\\" + diffuseStem + suffixes[i];
				if (!FileExists(candidate)) continue;

				// srgb = false. 노말맵과 스페큘러맵은 색이 아니라 데이터다.
				// sRGB로 읽으면 값이 왜곡돼 노말 방향이 틀어진다.
				return LoadTextureCached(candidate, false);
			}
			return nullptr;
		};

		material.normalTexture = tryLoad(kNormalSuffixes, _countof(kNormalSuffixes));
		material.specularTexture = tryLoad(kSpecularSuffixes, _countof(kSpecularSuffixes));
	}

	bool AssetLoader::LoadMeshBin(const std::wstring& path, LoadedModel& out,
	                              std::vector<std::string>& outMaterialNames)
	{
		std::vector<uint8_t> bytes;
		if (!ReadFileBytes(path, bytes)) return false;

		if (bytes.size() < sizeof(fmt::MeshHeader))
		{
			m_LastError = "meshbin이 헤더보다 짧다";
			return false;
		}

		const auto* header = reinterpret_cast<const fmt::MeshHeader*>(bytes.data());

		if (header->magic != fmt::kMeshMagic)
		{
			char buf[96];
			sprintf_s(buf, "meshbin magic 불일치 : 0x%08X (기대 0x%08X)",
			          header->magic, fmt::kMeshMagic);
			m_LastError = buf;
			return false;
		}

		if (header->version != fmt::kMeshVersion)
		{
			char buf[80];
			sprintf_s(buf, "meshbin version %u (기대 %u)",
			          header->version, fmt::kMeshVersion);
			m_LastError = buf;
			return false;
		}

		const bool skinned = (header->flags & 1u) != 0;
		const size_t vertexStride = skinned
			? sizeof(fmt::SkinnedVertexRecord)
			: sizeof(fmt::VertexRecord);

		// 레이아웃 : 헤더 → 서브메시 → 인스턴스 → 정점 → 인덱스 → 스트링 테이블
		size_t offset = sizeof(fmt::MeshHeader);

		const auto* subMeshes = reinterpret_cast<const fmt::SubMeshRecord*>(bytes.data() + offset);
		offset += sizeof(fmt::SubMeshRecord) * header->subMeshCount;

		const auto* instances = reinterpret_cast<const fmt::InstanceRecord*>(bytes.data() + offset);
		offset += sizeof(fmt::InstanceRecord) * header->instanceCount;

		const uint8_t* vertexBase = bytes.data() + offset;
		offset += vertexStride * header->vertexCount;

		const auto* indices = reinterpret_cast<const uint32_t*>(bytes.data() + offset);
		offset += sizeof(uint32_t) * header->indexCount;

		const uint8_t* stringTable = bytes.data() + offset;
		offset += header->stringTableBytes;

		if (offset > bytes.size())
		{
			char buf[112];
			sprintf_s(buf, "meshbin 크기가 맞지 않는다 : 필요 %zu / 실제 %zu",
			          offset, bytes.size());
			m_LastError = buf;
			return false;
		}

		//--------------------------------------------------------------
		// 디인터리브 (C1)
		//
		// 온디스크는 인터리브 48바이트, ys::Mesh 는 스트림 4개다.
		// 여기서 한 번 순회해 쪼갠다. 로딩 시 CPU 비용과 일시적 메모리
		// 2배가 이 결정의 대가다.
		//--------------------------------------------------------------
		const uint32_t count = header->vertexCount;

		std::vector<Mesh::Position> positions(count);
		std::vector<Mesh::Normal>   normals(count);
		std::vector<Mesh::UV>       uvs(count);
		std::vector<Mesh::Tangent>  tangents(count);

		for (uint32_t i = 0; i < count; ++i)
		{
			const auto* v = reinterpret_cast<const fmt::VertexRecord*>(vertexBase + vertexStride * i);

			positions[i] = { v->px, v->py, v->pz };
			normals[i]   = { v->nx, v->ny, v->nz };
			uvs[i]       = { v->u,  v->v };
			tangents[i]  = { v->tx, v->ty, v->tz, v->handedness };
		}

		auto mesh = std::make_unique<Mesh>();
		mesh->SetName(out.name);

		if (FAILED(mesh->CreateStream(*m_Device, VertexStream::Position,
			positions.data(), sizeof(Mesh::Position), count)) ||
		    FAILED(mesh->CreateStream(*m_Device, VertexStream::Normal,
			normals.data(), sizeof(Mesh::Normal), count)) ||
		    FAILED(mesh->CreateStream(*m_Device, VertexStream::UV,
			uvs.data(), sizeof(Mesh::UV), count)) ||
		    FAILED(mesh->CreateStream(*m_Device, VertexStream::Tangent,
			tangents.data(), sizeof(Mesh::Tangent), count)))
		{
			m_LastError = "정점 스트림 생성 실패";
			return false;
		}

		if (FAILED(mesh->CreateIndices(*m_Device, indices, header->indexCount)))
		{
			m_LastError = "인덱스 버퍼 생성 실패";
			return false;
		}

		// 서브메시 → 서브셋. 머티리얼 이름을 순서대로 모아 둔다.
		outMaterialNames.clear();
		outMaterialNames.reserve(header->subMeshCount);

		for (uint32_t s = 0; s < header->subMeshCount; ++s)
		{
			const fmt::SubMeshRecord& src = subMeshes[s];

			Subset subset;
			subset.startIndex = src.indexStart;
			subset.indexCount = src.indexCount;
			subset.materialIndex = s;      // 서브셋 순서 = 머티리얼 순서로 맞춘다
			mesh->AddSubset(subset);

			outMaterialNames.push_back(
				StringAt(stringTable, header->stringTableBytes, src.materialNameOffset));
		}

		mesh->EnsureDefaultSubset();

		out.instances.clear();
		out.instances.reserve(header->instanceCount);

		for (uint32_t i = 0; i < header->instanceCount; ++i)
		{
			XMFLOAT4X4 m;
			memcpy(&m, instances[i].localToWorld, sizeof(m));
			out.instances.push_back(m);
		}

		out.boundsMin = { header->bounds.min[0], header->bounds.min[1], header->bounds.min[2] };
		out.boundsMax = { header->bounds.max[0], header->bounds.max[1], header->bounds.max[2] };

		out.mesh = std::move(mesh);
		return true;
	}

	bool AssetLoader::LoadMatBin(const std::wstring& path,
	                             const std::wstring& textureDir,
	                             const std::vector<std::string>& materialNames,
	                             LoadedModel& out)
	{
		std::vector<uint8_t> bytes;
		if (!ReadFileBytes(path, bytes)) return false;

		if (bytes.size() < sizeof(fmt::MatHeader))
		{
			m_LastError = "matbin이 헤더보다 짧다";
			return false;
		}

		const auto* header = reinterpret_cast<const fmt::MatHeader*>(bytes.data());

		if (header->magic != fmt::kMatMagic)
		{
			m_LastError = "matbin magic 불일치";
			return false;
		}

		size_t offset = sizeof(fmt::MatHeader);

		const auto* records = reinterpret_cast<const fmt::MatRecord*>(bytes.data() + offset);
		offset += sizeof(fmt::MatRecord) * header->materialCount;

		const uint8_t* stringTable = bytes.data() + offset;

		if (offset + header->stringTableBytes > bytes.size())
		{
			m_LastError = "matbin 크기가 맞지 않는다";
			return false;
		}

		// 이름 → 레코드 인덱스
		std::unordered_map<std::string, uint32_t> byName;
		for (uint16_t i = 0; i < header->materialCount; ++i)
		{
			const std::string name =
				StringAt(stringTable, header->stringTableBytes, records[i].materialNameOffset);
			if (!name.empty()) byName.emplace(name, i);
		}

		// 서브메시 순서대로 머티리얼을 만든다. 이름이 안 맞으면 기본값을 넣는다 —
		// 그림이 비어 보이는 것보다 흰색으로라도 나오는 게 진단에 낫다.
		out.materials.clear();
		out.materials.reserve(materialNames.size());

		for (const std::string& wanted : materialNames)
		{
			Material material;
			material.name = wanted;

			const auto found = byName.find(wanted);
			if (found == byName.end())
			{
				out.materials.push_back(material);
				continue;
			}

			const fmt::MatRecord& src = records[found->second];

			// baseColor 를 확산광·주변광 반사율로 쓴다. 조명식이 램버트+블린퐁이라
			// PBR 파라미터(metallic/roughness)는 아직 쓰지 않는다 — 사다리 7번에서.
			material.diffuse = { src.baseColor[0], src.baseColor[1],
			                     src.baseColor[2], src.baseColor[3] };
			material.ambient = material.diffuse;
			material.alpha = src.opacity;

			// roughness 를 스페큘러 지수로 뒤집어 쓴다. 임시 대응이고
			// 원본과 완전히 같지는 않다 — 의도된 차이 목록에 들어갈 항목이다.
			material.power = 2.0f + (1.0f - src.roughness) * 62.0f;

			const std::string albedo = StringAt(
				stringTable, header->stringTableBytes,
				src.texPathOffset[static_cast<size_t>(fmt::TextureSlot::Albedo)]);

			if (!albedo.empty())
			{
				// 임포터가 남긴 경로는 파일명만 쓰고 Textures 폴더 기준으로 붙인다.
				const std::wstring file = FileName(ToWide(albedo));
				material.diffuseTexture = LoadTextureCached(textureDir + L"\\" + file, true);

				// 노말맵·스페큘러맵을 명명 규칙으로 유도한다.
				ResolveDerivedMaps(textureDir, StemOf(file), material);
			}

			// 임포터가 Normal 슬롯을 채워준 경우도 받는다 (glTF 등).
			// 규칙 유도보다 이쪽이 우선이다.
			const std::string normalPath = StringAt(
				stringTable, header->stringTableBytes,
				src.texPathOffset[static_cast<size_t>(fmt::TextureSlot::Normal)]);

			if (!normalPath.empty())
			{
				const std::wstring file = FileName(ToWide(normalPath));
				material.normalTexture = LoadTextureCached(textureDir + L"\\" + file, false);
			}

			out.materials.push_back(material);
		}

		return true;
	}

	bool AssetLoader::LoadModel(const std::string& name, LoadedModel& out)
	{
		if (!m_Device)
		{
			m_LastError = "AssetLoader::Init 이 호출되지 않았다";
			return false;
		}

		m_LastError.clear();

		out = LoadedModel{};
		out.name = name;

		const std::wstring wname = ToWide(name);
		const std::wstring base = m_AssetRoot + L"\\" + wname;

		std::vector<std::string> materialNames;

		if (!LoadMeshBin(base + L"\\Meshes\\" + wname + L".meshbin", out, materialNames))
		{
			return false;
		}

		// 머티리얼은 없어도 진행한다. 지오메트리는 이미 올라갔고,
		// 머티리얼이 비면 기본 흰색으로 나온다.
		if (!LoadMatBin(base + L"\\Mats\\" + wname + L".matbin",
		                base + L"\\Textures", materialNames, out))
		{
			out.materials.assign(materialNames.size(), Material{});
		}

		return true;
	}
}
