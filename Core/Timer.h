#pragma once
#include <cstdint>

class Timer
{
public:
	Timer() { Reset(); }

	void  Reset();
	float Update();
	void  Suspend();
	void  Resume();

	bool  IsSuspend() const { return m_IsSuspend; }
	float GetDelta()  const { return m_Delta; }

private:
	int64_t m_Freq      = 0;
	int64_t m_PrevCount = 0;
	float   m_Delta     = 0.0f;
	bool    m_IsSuspend = false;
};
