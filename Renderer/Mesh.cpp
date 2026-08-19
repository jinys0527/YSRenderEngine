#include "Mesh.h"

#include "Device.h"

namespace ys
{
	HRESULT Mesh::CreateStream(Device& device, VertexStream stream,
	                           const void* data, uint32_t elementSize, uint32_t count)
	{
		if (!data || elementSize == 0 || count == 0)
		{
			return E_INVALIDARG;
		}

		StreamBuffer& target = m_Streams[static_cast<size_t>(stream)];

		const HRESULT hr = device.CreateVertexBuffer(data, elementSize * count,
		                                             target.buffer.ReleaseAndGetAddressOf());
		if (FAILED(hr))
		{
			return hr;
		}

		target.stride = elementSize;

		// 스트림마다 정점 수는 같아야 한다. 위치 스트림을 기준으로 삼는다.
		if (stream == VertexStream::Position || m_VertexCount == 0)
		{
			m_VertexCount = count;
		}

		return S_OK;
	}

	HRESULT Mesh::CreateIndices(Device& device, const uint32_t* indices, uint32_t count)
	{
		if (!indices || count == 0)
		{
			return E_INVALIDARG;
		}

		const HRESULT hr = device.CreateIndexBuffer(indices, sizeof(uint32_t) * count,
		                                            m_IndexBuffer.ReleaseAndGetAddressOf());
		if (FAILED(hr))
		{
			return hr;
		}

		m_IndexCount = count;
		return S_OK;
	}

	void Mesh::EnsureDefaultSubset()
	{
		if (!m_Subsets.empty())
		{
			return;
		}

		Subset all;
		all.startIndex = 0;
		all.indexCount = m_IndexCount;
		all.materialIndex = 0;
		m_Subsets.push_back(all);
	}

	void Mesh::BindStreams(ID3D11DeviceContext* dxdc, uint32_t streamMask) const
	{
		if (!dxdc)
		{
			return;
		}

		// 슬롯 번호는 VertexStream 값과 일치한다. 요청되지 않았거나 없는
		// 스트림은 널을 물려 이전 패스의 바인딩이 남지 않게 한다.
		for (uint32_t i = 0; i < static_cast<uint32_t>(VertexStream::Count); ++i)
		{
			const StreamBuffer& s = m_Streams[i];
			const bool wanted = (streamMask & (1u << i)) != 0;

			ID3D11Buffer* buffer = (wanted && s.buffer) ? s.buffer.Get() : nullptr;
			UINT stride = buffer ? s.stride : 0;
			UINT offset = 0;

			dxdc->IASetVertexBuffers(i, 1, &buffer, &stride, &offset);
		}
	}

	void Mesh::BindIndices(ID3D11DeviceContext* dxdc) const
	{
		if (!dxdc)
		{
			return;
		}

		dxdc->IASetIndexBuffer(m_IndexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
	}
}
