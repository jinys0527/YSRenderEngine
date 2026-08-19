#pragma once

// GPU 타임스탬프 기반 패스별 프로파일러.
//
// 4QEngine의 MRenderer에 붙였던 것을 옮겨왔다. 남의 렌더러에 먼저 붙여본
// 덕분에 렌더러 구현에 의존하지 않는 형태로 정리됐다. 필요한 것은
//   프레임 경계 (BeginFrame / EndFrame)
//   패스 경계   (BeginPass / EndPass)
//   드로우콜 통지 (AddDrawCall)
// 뿐이고, 디바이스는 DeviceContext에서 역으로 얻는다.
//
// 원본과 달라진 점 : 싱글턴이 아니라 인스턴스다. 나중에 두 렌더러를
// 런타임에 토글할 때 각각 따로 계측할 수 있어야 한다.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <string>
#include <string_view>
#include <vector>

namespace ys
{
	class GpuProfiler
	{
	public:
		static constexpr UINT kFrameLatency = 4;   // 링 버퍼 깊이
		static constexpr UINT kMaxPasses = 32;
		static constexpr UINT kFlushInterval = 300;

		GpuProfiler() = default;
		~GpuProfiler();

		GpuProfiler(const GpuProfiler&) = delete;
		GpuProfiler& operator=(const GpuProfiler&) = delete;

		void BeginFrame(ID3D11DeviceContext* dxdc);
		void BeginPass(std::string_view name);
		void EndPass();
		void EndFrame();

		void AddDrawCall(UINT indexCount);

		void SetResolution(UINT width, UINT height);
		void SetOutputPath(const char* path) { m_OutputPath = path ? path : ""; }
		void Flush() const;

		UINT SampleCount() const { return static_cast<UINT>(m_Samples.size()); }

	private:
		template <typename T>
		using ComPtr = Microsoft::WRL::ComPtr<T>;

		struct PassSlot
		{
			std::string         name;
			ComPtr<ID3D11Query> begin;
			ComPtr<ID3D11Query> end;
			ComPtr<ID3D11Query> stats;
		};

		struct FrameSlot
		{
			ComPtr<ID3D11Query> disjoint;
			ComPtr<ID3D11Query> frameBegin;
			ComPtr<ID3D11Query> frameEnd;
			PassSlot            passes[kMaxPasses];
			UINT                passCount = 0;
			UINT                drawCalls = 0;
			double              cpuMs = 0.0;
			bool                inFlight = false;
		};

		struct PassSample
		{
			std::string name;
			double      ms = 0.0;
			UINT64      primitives = 0;
		};

		struct Sample
		{
			double                  cpuMs = 0.0;
			double                  gpuMs = 0.0;
			UINT                    drawCalls = 0;
			UINT64                  primitives = 0;
			std::vector<PassSample> passes;
		};

		bool EnsureResources(ID3D11DeviceContext* dxdc);
		void Collect(UINT slotIndex);

		ComPtr<ID3D11Device> m_Device;
		ID3D11DeviceContext* m_Context = nullptr;   // 소유하지 않음

		FrameSlot m_Slots[kFrameLatency];
		UINT      m_FrameIndex = 0;
		UINT      m_CurrentPass = 0;
		bool      m_Initialized = false;
		bool      m_InFrame = false;

		long long m_CpuFreq = 0;
		long long m_CpuStart = 0;

		std::vector<Sample> m_Samples;
		std::string         m_OutputPath = "profile-ysrenderer.csv";
		UINT                m_SinceFlush = 0;
		UINT                m_TotalFrames = 0;
		UINT                m_Width = 0;
		UINT                m_Height = 0;
	};

	// 패스 구간을 감싸는 RAII 헬퍼
	class GpuScope
	{
	public:
		GpuScope(GpuProfiler& profiler, std::string_view name)
			: m_Profiler(profiler)
		{
			m_Profiler.BeginPass(name);
		}

		~GpuScope() { m_Profiler.EndPass(); }

		GpuScope(const GpuScope&) = delete;
		GpuScope& operator=(const GpuScope&) = delete;

	private:
		GpuProfiler& m_Profiler;
	};
}
