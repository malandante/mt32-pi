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
	Check(!Keys.AnyKeys(), "none at first");

	Keys.Update(Msg(0x90, 60, 100));
	Keys.Update(Msg(0x93, 127, 1));
	Check(Keys.AnyKeys(), "Note On: down");
	Keys.Update(Msg(0x80, 60, 64));
	Check(Keys.AnyKeys(), "one let go, the other still down");
	Keys.Update(Msg(0x93, 127, 0));
	Check(!Keys.AnyKeys(), "Note On with velocity 0 lets go");

	Keys.Update(Msg(0x95, 0, 90));
	Keys.Update(Msg(0x95, 64, 90));
	Keys.Update(Msg(0x94, 64, 90));
	Keys.Update(Msg(0xB5, 123, 0));
	Check(Keys.AnyKeys(), "All Notes Off clears its channel only");
	Keys.Update(Msg(0xB4, 120, 0));
	Check(!Keys.AnyKeys(), "All Sound Off clears its channel");

	Keys.Update(Msg(0x9F, 10, 90));
	Keys.Update(Msg(0xBF, 121, 0));
	Check(!Keys.AnyKeys(), "Reset All Controllers clears its channel");

	Keys.Update(Msg(0xB2, 64, 127));
	Check(!Keys.AnyKeys() && Keys.GetPedals() == 1 << 2, "a sustain pedal down: a pedal, not a key");
	Keys.Update(Msg(0xB2, 123, 0));
	Check(Keys.GetPedals() == 1 << 2, "All Notes Off leaves the pedal down");
	Keys.Update(Msg(0xB2, 64, 0));
	Check(Keys.GetPedals() == 0, "pedal up");
	Keys.Update(Msg(0xB2, 64, 100));
	Keys.Update(Msg(0xB2, 121, 0));
	Check(Keys.GetPedals() == 0, "Reset All Controllers lifts the pedal");

	Keys.Update(Msg(0x91, 40, 90));
	Keys.Update(Msg(0xB1, 7, 127));	// volume changes nothing
	Keys.Update(0xF8);			// clock changes nothing
	Check(Keys.AnyKeys(), "other messages change nothing");
	Keys.Update(Msg(0xB3, 64, 127));
	Keys.Update(0xFF);
	Check(!Keys.AnyKeys() && Keys.GetPedals() == 0, "System Reset clears keys and pedals");

	// The resets that come as SysEx
	const uint8_t GMOn[] = {0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7}, GM2On[] = {0xF0, 0x7E, 0x10, 0x09, 0x03, 0xF7};
	const uint8_t GSReset[] = {0xF0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7F, 0x00, 0x41, 0xF7};
	const uint8_t MT32Reset[] = {0xF0, 0x41, 0x10, 0x16, 0x12, 0x7F, 0x00, 0x00, 0x00, 0x01, 0xF7};
	const uint8_t GMOff[] = {0xF0, 0x7E, 0x7F, 0x09, 0x02, 0xF7};
	const uint8_t MT32Patch[] = {0xF0, 0x41, 0x10, 0x16, 0x12, 0x05, 0x00, 0x00, 0x00, 0x01, 0x7A, 0xF7};
	Check(golem::CHeldKeys::IsReset(GMOn, sizeof(GMOn)) && golem::CHeldKeys::IsReset(GM2On, sizeof(GM2On))
	          && golem::CHeldKeys::IsReset(GSReset, sizeof(GSReset))
	          && golem::CHeldKeys::IsReset(MT32Reset, sizeof(MT32Reset)),
	      "resets: GM 1 and 2 System On, GS reset, MT-32 reset all");
	Check(!golem::CHeldKeys::IsReset(GMOff, sizeof(GMOff)) && !golem::CHeldKeys::IsReset(MT32Patch, sizeof(MT32Patch)),
	      "not resets: GM System Off, an MT-32 patch write");

	std::printf("%s\n", g_nFailures ? "FAILED" : "ALL PASSED");
	return g_nFailures ? 1 : 0;
}
