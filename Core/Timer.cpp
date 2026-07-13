#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Timer.h"

void Timer::Reset()
{
	LARGE_INTEGER freq, count;
	QueryPerformanceFrequency(&freq);
	QueryPerformanceCounter(&count);
	m_Freq      = freq.QuadPart;
	m_PrevCount = count.QuadPart;
	m_Delta     = 0.0f;
	m_IsSuspend = false;
}

float Timer::Update()
{
	if (m_IsSuspend)
	{
		m_Delta = 0.0f;
		return 0.0f;
	}

	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	m_Delta     = static_cast<float>(count.QuadPart - m_PrevCount) / m_Freq;
	m_PrevCount = count.QuadPart;
	return m_Delta;
}

void Timer::Suspend()
{
	m_Delta     = 0.0f;
	m_IsSuspend = true;
}

void Timer::Resume()
{
	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	m_PrevCount = count.QuadPart;
	m_IsSuspend = false;
}
