#include "GpuProfiler.h"

#include <cstdio>

namespace ys
{
	GpuProfiler::~GpuProfiler()
	{
		if (!m_Samples.empty())
		{
			Flush();
		}
	}

	bool GpuProfiler::EnsureResources(ID3D11DeviceContext* dxdc)
	{
		if (m_Initialized)
		{
			return true;
		}

		if (!dxdc)
		{
			return false;
		}

		dxdc->GetDevice(m_Device.GetAddressOf());
		if (!m_Device)
		{
			return false;
		}

		m_Context = dxdc;

		D3D11_QUERY_DESC disjointDesc{};
		disjointDesc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;

		D3D11_QUERY_DESC stampDesc{};
		stampDesc.Query = D3D11_QUERY_TIMESTAMP;

		D3D11_QUERY_DESC statsDesc{};
		statsDesc.Query = D3D11_QUERY_PIPELINE_STATISTICS;

		for (UINT i = 0; i < kFrameLatency; ++i)
		{
			FrameSlot& slot = m_Slots[i];

			if (FAILED(m_Device->CreateQuery(&disjointDesc, slot.disjoint.GetAddressOf()))) return false;
			if (FAILED(m_Device->CreateQuery(&stampDesc, slot.frameBegin.GetAddressOf()))) return false;
			if (FAILED(m_Device->CreateQuery(&stampDesc, slot.frameEnd.GetAddressOf()))) return false;

			for (UINT p = 0; p < kMaxPasses; ++p)
			{
				PassSlot& pass = slot.passes[p];
				if (FAILED(m_Device->CreateQuery(&stampDesc, pass.begin.GetAddressOf()))) return false;
				if (FAILED(m_Device->CreateQuery(&stampDesc, pass.end.GetAddressOf()))) return false;
				if (FAILED(m_Device->CreateQuery(&statsDesc, pass.stats.GetAddressOf()))) return false;
			}
		}

		LARGE_INTEGER freq{};
		QueryPerformanceFrequency(&freq);
		m_CpuFreq = freq.QuadPart;

		m_Initialized = true;
		return true;
	}

	void GpuProfiler::BeginFrame(ID3D11DeviceContext* dxdc)
	{
		if (!EnsureResources(dxdc))
		{
			return;
		}

		// 준비된 슬롯을 전부 수거한다. 슬롯 하나를 한 번만 폴링하고 곧바로
		// 재사용하면, 그 한 번이 S_FALSE일 때 측정치가 영영 사라진다.
		// (MRenderer에 처음 붙였을 때 8,160프레임 동안 샘플이 0이었던 원인)
		for (UINT i = 0; i < kFrameLatency; ++i)
		{
			Collect(i);
		}

		UINT freeSlot = kFrameLatency;
		for (UINT i = 0; i < kFrameLatency; ++i)
		{
			if (!m_Slots[i].inFlight)
			{
				freeSlot = i;
				break;
			}
		}

		if (freeSlot == kFrameLatency)
		{
			// 전부 대기 중이면 이번 프레임은 건너뛴다. 샘플링이라 문제없다.
			m_InFrame = false;
			++m_TotalFrames;
			return;
		}

		m_FrameIndex = freeSlot;
		FrameSlot& slot = m_Slots[m_FrameIndex];
		slot.passCount = 0;
		slot.drawCalls = 0;
		m_CurrentPass = 0;

		LARGE_INTEGER now{};
		QueryPerformanceCounter(&now);
		m_CpuStart = now.QuadPart;

		m_Context->Begin(slot.disjoint.Get());
		m_Context->End(slot.frameBegin.Get());

		m_InFrame = true;
	}

	void GpuProfiler::BeginPass(std::string_view name)
	{
		if (!m_Initialized || !m_InFrame)
		{
			return;
		}

		FrameSlot& slot = m_Slots[m_FrameIndex];
		if (slot.passCount >= kMaxPasses)
		{
			return;
		}

		m_CurrentPass = slot.passCount;
		PassSlot& pass = slot.passes[m_CurrentPass];
		pass.name.assign(name.data(), name.size());

		m_Context->End(pass.begin.Get());
		m_Context->Begin(pass.stats.Get());
	}

	void GpuProfiler::EndPass()
	{
		if (!m_Initialized || !m_InFrame)
		{
			return;
		}

		FrameSlot& slot = m_Slots[m_FrameIndex];
		if (slot.passCount >= kMaxPasses)
		{
			return;
		}

		PassSlot& pass = slot.passes[m_CurrentPass];
		m_Context->End(pass.stats.Get());
		m_Context->End(pass.end.Get());

		++slot.passCount;
	}

	void GpuProfiler::EndFrame()
	{
		if (!m_Initialized || !m_InFrame)
		{
			return;
		}

		FrameSlot& slot = m_Slots[m_FrameIndex];

		m_Context->End(slot.frameEnd.Get());
		m_Context->End(slot.disjoint.Get());

		LARGE_INTEGER now{};
		QueryPerformanceCounter(&now);
		slot.cpuMs = static_cast<double>(now.QuadPart - m_CpuStart) * 1000.0 / static_cast<double>(m_CpuFreq);

		slot.inFlight = true;
		m_InFrame = false;
		++m_TotalFrames;
	}

	void GpuProfiler::AddDrawCall(UINT /*indexCount*/)
	{
		if (!m_Initialized || !m_InFrame)
		{
			return;
		}

		++m_Slots[m_FrameIndex].drawCalls;
	}

	void GpuProfiler::SetResolution(UINT width, UINT height)
	{
		m_Width = width;
		m_Height = height;
	}

	void GpuProfiler::Collect(UINT slotIndex)
	{
		FrameSlot& slot = m_Slots[slotIndex];
		if (!slot.inFlight)
		{
			return;
		}

		D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
		if (m_Context->GetData(slot.disjoint.Get(), &disjoint, sizeof(disjoint), 0) != S_OK)
		{
			return;   // 아직 준비되지 않음. 다음 프레임에 다시 시도한다.
		}

		slot.inFlight = false;

		if (disjoint.Disjoint || disjoint.Frequency == 0)
		{
			return;   // 클럭이 흔들린 프레임. 버린다.
		}

		UINT64 frameBegin = 0;
		UINT64 frameEnd = 0;
		if (m_Context->GetData(slot.frameBegin.Get(), &frameBegin, sizeof(frameBegin), 0) != S_OK) return;
		if (m_Context->GetData(slot.frameEnd.Get(), &frameEnd, sizeof(frameEnd), 0) != S_OK) return;

		const double toMs = 1000.0 / static_cast<double>(disjoint.Frequency);

		Sample sample;
		sample.cpuMs = slot.cpuMs;
		sample.gpuMs = static_cast<double>(frameEnd - frameBegin) * toMs;
		sample.drawCalls = slot.drawCalls;
		sample.passes.reserve(slot.passCount);

		for (UINT p = 0; p < slot.passCount; ++p)
		{
			PassSlot& pass = slot.passes[p];

			UINT64 begin = 0;
			UINT64 end = 0;
			if (m_Context->GetData(pass.begin.Get(), &begin, sizeof(begin), 0) != S_OK) continue;
			if (m_Context->GetData(pass.end.Get(), &end, sizeof(end), 0) != S_OK) continue;

			D3D11_QUERY_DATA_PIPELINE_STATISTICS stats{};
			m_Context->GetData(pass.stats.Get(), &stats, sizeof(stats), 0);

			PassSample ps;
			ps.name = pass.name;
			ps.ms = static_cast<double>(end - begin) * toMs;
			ps.primitives = stats.IAPrimitives;

			sample.primitives += ps.primitives;
			sample.passes.push_back(std::move(ps));
		}

		m_Samples.push_back(std::move(sample));

		if (++m_SinceFlush >= kFlushInterval)
		{
			m_SinceFlush = 0;
			Flush();
		}
	}

	void GpuProfiler::Flush() const
	{
		if (m_Samples.empty() || m_OutputPath.empty())
		{
			return;
		}

		FILE* fp = nullptr;
		if (fopen_s(&fp, m_OutputPath.c_str(), "w") != 0 || !fp)
		{
			return;
		}

		const Sample& last = m_Samples.back();

		fprintf(fp, "# resolution=%ux%u passes=%zu\n", m_Width, m_Height, last.passes.size());

		// primitives_total은 전 패스 합이라 같은 지오메트리가 여러 패스에서
		// 중복 계산된다. 씬 규모를 알려면 패스별 컬럼을 봐야 한다.
		fprintf(fp, "frame,cpu_ms,gpu_ms,draw_calls,primitives_total");
		for (const PassSample& ps : last.passes) fprintf(fp, ",%s_ms", ps.name.c_str());
		for (const PassSample& ps : last.passes) fprintf(fp, ",%s_tris", ps.name.c_str());
		fprintf(fp, "\n");

		for (size_t i = 0; i < m_Samples.size(); ++i)
		{
			const Sample& s = m_Samples[i];
			fprintf(fp, "%zu,%.4f,%.4f,%u,%llu",
				i, s.cpuMs, s.gpuMs, s.drawCalls,
				static_cast<unsigned long long>(s.primitives));

			for (const PassSample& header : last.passes)
			{
				double ms = 0.0;
				for (const PassSample& ps : s.passes)
				{
					if (ps.name == header.name) { ms = ps.ms; break; }
				}
				fprintf(fp, ",%.4f", ms);
			}

			for (const PassSample& header : last.passes)
			{
				UINT64 tris = 0;
				for (const PassSample& ps : s.passes)
				{
					if (ps.name == header.name) { tris = ps.primitives; break; }
				}
				fprintf(fp, ",%llu", static_cast<unsigned long long>(tris));
			}

			fprintf(fp, "\n");
		}

		fclose(fp);
	}
}
