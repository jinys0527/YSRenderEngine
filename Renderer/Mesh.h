#pragma once

// 메시. Triworld의 Mesh에서 데이터 구조만 가져오고 그리기는 뺐다.
//
// 정점 스트림을 Pos / Nrm / UV / Tan 으로 나눠 두는 것은 원본을 그대로
// 따른 것인데, 이유가 있는 선택이다 —
//   ShadowPass는 위치만 있으면 된다. 인터리브 버퍼 하나면 노말·UV·탄젠트를
//   읽지 않으면서도 대역폭을 다 쓰게 된다. 스트림이 갈려 있으면 위치
//   스트림만 바인딩하면 된다.
//
// 원본의 Draw()/DrawSubset()/ShadowDraw()는 옮기지 않았다. 셰이더와
// 텍스처를 직접 바인딩하는 immediate-draw 구조라 패스 추상화와 맞지 않는다.
// 그리기는 패스가 한다.

#include <string>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

class Device;

namespace ys
{
	// 정점 스트림 종류. 슬롯 번호와 일치시킨다.
	enum class VertexStream : uint32_t
	{
		Position = 0,
		Normal,
		UV,
		Tangent,
		Count
	};

	// 서브셋 = 하나의 머티리얼로 그려지는 인덱스 구간.
	// Triworld Subset을 그대로 옮겼다.
	struct Subset
	{
		uint32_t startIndex = 0;
		uint32_t indexCount = 0;
		uint32_t materialIndex = 0;
	};

	class Mesh
	{
	public:
		struct Position { float x, y, z; };
		struct Normal   { float x, y, z; };
		struct UV       { float u, v; };
		struct Tangent  { float x, y, z, handedness; };

		HRESULT CreateStream(Device& device, VertexStream stream,
		                     const void* data, uint32_t elementSize, uint32_t count);

		HRESULT CreateIndices(Device& device, const uint32_t* indices, uint32_t count);

		void AddSubset(const Subset& subset) { m_Subsets.push_back(subset); }

		// 서브셋이 하나도 없으면 전체를 하나로 본다.
		void EnsureDefaultSubset();

		// 패스가 부른다. streamMask에 든 스트림만 바인딩한다 —
		// 뎁스 온리 패스는 Position만 넘긴다.
		void BindStreams(ID3D11DeviceContext* dxdc, uint32_t streamMask) const;
		void BindIndices(ID3D11DeviceContext* dxdc) const;

		const std::vector<Subset>& GetSubsets() const { return m_Subsets; }
		uint32_t IndexCount() const { return m_IndexCount; }
		uint32_t VertexCount() const { return m_VertexCount; }

		const std::string& GetName() const { return m_Name; }
		void SetName(const std::string& name) { m_Name = name; }

		bool HasStream(VertexStream stream) const
		{
			return m_Streams[static_cast<size_t>(stream)].buffer != nullptr;
		}

		static uint32_t StreamBit(VertexStream stream)
		{
			return 1u << static_cast<uint32_t>(stream);
		}

		static constexpr uint32_t kPositionOnly = 1u;
		static constexpr uint32_t kAllStreams = 0xFu;

	private:
		template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

		struct StreamBuffer
		{
			ComPtr<ID3D11Buffer> buffer;
			UINT                 stride = 0;
		};

		StreamBuffer         m_Streams[static_cast<size_t>(VertexStream::Count)];
		ComPtr<ID3D11Buffer> m_IndexBuffer;

		std::vector<Subset>  m_Subsets;

		uint32_t m_VertexCount = 0;
		uint32_t m_IndexCount = 0;

		std::string m_Name;
	};
}
