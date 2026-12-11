// Host stand-in for Circle's timer, for the code that needs only its clock
// (Synth_Dexed's millis() in the DX7 tests). Part of mt32-pi (GPL-3.0-or-later).
#ifndef _host_circle_timer_h
#define _host_circle_timer_h

#include <chrono>
#include <cstdint>

#define CLOCKHZ 1000000

class CTimer
{
public:
	static CTimer* Get()
	{
		static CTimer Timer;
		return &Timer;
	}

	uint64_t GetClockTicks() const
	{
		using namespace std::chrono;
		return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
	}
};

#endif
