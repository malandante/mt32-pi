// Host test for include/golem/channelmap.h (the mixer's channel map).
// Build: g++ -std=c++14 -Wall -Wextra -Werror -Iinclude tests/test_channelmap.cpp -o test_channelmap

#include <cstdio>
#include <cstring>

#include "golem/channelmap.h"

using namespace golem;

static int g_nFailures = 0;

static void Check(bool bOk, const char* pName)
{
	std::printf("%s %s\n", bOk ? "PASS" : "FAIL", pName);
	if (!bOk)
		++g_nFailures;
}

static bool AllDefault(const uint8_t Map[16], unsigned nExcept1 = 99, unsigned nExcept2 = 99)
{
	for (unsigned i = 0; i < 16; ++i)
		if (i != nExcept1 && i != nExcept2 && Map[i] != ChannelDefault)
			return false;
	return true;
}

int main()
{
	uint8_t Map[16];

	// Parse
	Check(ParseChannelMap("", Map) == 0 && AllDefault(Map), "empty: all channels on the active engine");
	Check(ParseChannelMap("1:minisynth, 10:soundfont", Map) == 2 && Map[0] == 3 && Map[9] == 1 && AllDefault(Map, 0, 9),
	      "'1:minisynth, 10:soundfont'");
	Check(ParseChannelMap("  16:opl3,2:mt32 ", Map) == 2 && Map[15] == 2 && Map[1] == 0 && AllDefault(Map, 15, 1),
	      "spaces and commas, any order");
	Check(ParseChannelMap("2:dx7, 3:DX7", Map) == 1 && Map[1] == 4 && AllDefault(Map, 1), "'2:dx7' (lower case only)");
	Check(EnginesInUse(Map, 0) == 0b10001, "in use: DX7 is bit 4");
	Check(ParseChannelMap("10:drums", Map) == 1 && Map[9] == 5 && EnginesInUse(Map, 4) == 0b110000,
	      "'10:drums': engine 5");
	Check(ParseChannelMap("1:minisynth 1:default", Map) == 2 && AllDefault(Map), "a later entry wins, default included");
	Check(ParseChannelMap("0:opl3, 17:opl3, 1:organ, x:opl3, 3opl3, :opl3, 4:, 5:OPL3", Map) == 0 && AllDefault(Map),
	      "nonsense is skipped");
	Check(ParseChannelMap("10:soundfont, nonsense, 11:opl3", Map) == 2 && Map[9] == 1 && Map[10] == 2,
	      "good entries around a bad one are kept");

	// Format, and back
	char Text[256];
	ParseChannelMap("10:soundfont, 1:minisynth", Map);
	FormatChannelMap(Map, Text, sizeof(Text));
	Check(std::strcmp(Text, "1:minisynth, 10:soundfont") == 0, "format: channel order, only the ones not on default");
	uint8_t Again[16];
	ParseChannelMap(Text, Again);
	Check(std::memcmp(Map, Again, 16) == 0, "format then parse gives the same map");
	ClearChannelMap(Map);
	FormatChannelMap(Map, Text, sizeof(Text));
	Check(Text[0] == '\0', "format: empty when all are default");
	for (unsigned i = 0; i < 16; ++i)
		Map[i] = 3;
	FormatChannelMap(Map, Text, sizeof(Text));
	ParseChannelMap(Text, Again);
	Check(std::memcmp(Map, Again, 16) == 0, "format: all 16 channels fit and read back");
	FormatChannelMap(Map, Text, 20);
	Check(std::strlen(Text) < 20 && std::strcmp(Text, "1:minisynth") == 0, "format: a small buffer holds whole entries only");

	// Which engine plays a channel, which engines render
	ParseChannelMap("1:minisynth, 10:soundfont", Map);
	Check(ChannelEngine(Map, 0, 0) == 3 && ChannelEngine(Map, 9, 0) == 1 && ChannelEngine(Map, 4, 0) == 0
	      && ChannelEngine(Map, 4, 2) == 2, "a channel plays on its engine, or on the active one");
	Check(EnginesInUse(Map, 0) == 0b1011, "in use: the active engine and the mapped ones");
	ClearChannelMap(Map);
	Check(EnginesInUse(Map, 2) == 0b0100, "nothing mapped: only the active engine");
	Check(EnginesInUse(Map, 0x7F) == 0, "no active engine, nothing mapped: none");

	std::printf("%s\n", g_nFailures ? "FAILED" : "ALL PASSED");
	return g_nFailures ? 1 : 0;
}
