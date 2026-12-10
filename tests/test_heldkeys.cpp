// Host test for include/golem/heldkeys.h (Active Sensing: keys still down).
// Build: g++ -std=c++14 -Wall -Wextra -Werror -Iinclude tests/test_heldkeys.cpp -o test_heldkeys

#include <cstdio>

#include "golem/heldkeys.h"

static int g_nFailures = 0;

static void Check(bool bOk, const char* pName)
{
	std::printf("%s %s\n", bOk ? "PASS" : "FAIL", pName);
	if (!bOk)
		++g_nFailures;
}

static uint32_t Msg(uint8_t nStatus, uint8_t nData1, uint8_t nData2 = 0)
{
	return nStatus | (nData1 << 8) | (nData2 << 16);
}

int main()
{
	golem::CHeldKeys Keys;
	Check(!Keys.Any(), "none at first");

	Keys.Update(Msg(0x90, 60, 100));
	Keys.Update(Msg(0x93, 127, 1));
	Check(Keys.Any(), "Note On: down");
	Keys.Update(Msg(0x80, 60, 64));
	Check(Keys.Any(), "one let go, the other still down");
	Keys.Update(Msg(0x93, 127, 0));
	Check(!Keys.Any(), "Note On with velocity 0 lets go");

	Keys.Update(Msg(0x95, 0, 90));
	Keys.Update(Msg(0x95, 64, 90));
	Keys.Update(Msg(0x94, 64, 90));
	Keys.Update(Msg(0xB5, 123, 0));
	Check(Keys.Any(), "All Notes Off clears its channel only");
	Keys.Update(Msg(0xB4, 120, 0));
	Check(!Keys.Any(), "All Sound Off clears its channel");

	Keys.Update(Msg(0x9F, 10, 90));
	Keys.Update(Msg(0xBF, 121, 0));
	Check(!Keys.Any(), "Reset All Controllers clears its channel");

	Keys.Update(Msg(0xB2, 64, 127));
	Check(Keys.Any(), "a sustain pedal down counts");
	Keys.Update(Msg(0xB2, 123, 0));
	Check(Keys.Any(), "All Notes Off leaves the pedal down");
	Keys.Update(Msg(0xB2, 64, 0));
	Check(!Keys.Any(), "pedal up");
	Keys.Update(Msg(0xB2, 64, 100));
	Keys.Update(Msg(0xB2, 121, 0));
	Check(!Keys.Any(), "Reset All Controllers lifts the pedal");

	Keys.Update(Msg(0x91, 40, 90));
	Keys.Update(Msg(0xB1, 7, 127));	// volume changes nothing
	Keys.Update(0xF8);			// clock changes nothing
	Check(Keys.Any(), "other messages change nothing");
	Keys.Update(Msg(0xB3, 64, 127));
	Keys.Update(0xFF);
	Check(!Keys.Any(), "System Reset clears keys and pedals");

	std::printf("%s\n", g_nFailures ? "FAILED" : "ALL PASSED");
	return g_nFailures ? 1 : 0;
}
