// Host test for the I2S clock trim (include/golem/i2strim.h): no trim gives
// Circle's own divider, each ppm moves the rate by what it says, the value
// mapping of SET_PARAMETER 28 and its limits.

#include <cmath>
#include <cstdio>

#include "golem/i2strim.h"

using namespace golem::i2strim;

static int g_nFailures = 0;
#define CHECK(x) Check((x), #x, __LINE__)

static void Check(bool bOk, const char* pName, int nLine)
{
	if (!bOk)
	{
		std::printf("FAIL line %d: %s\n", nLine, pName);
		++g_nFailures;
	}
}

// Circle's computation (i2ssoundbasedevice.cpp), integers only
static TDivider Circle(unsigned nClockFreq, unsigned nSampleRate)
{
	unsigned nDivI = nClockFreq / 64 / nSampleRate;
	unsigned nTemp = nClockFreq / 64 % nSampleRate;
	unsigned nDivF = (nTemp * 4096 + nSampleRate / 2) / nSampleRate;
	if (nDivF > 4095)
	{
		nDivI++;
		nDivF = 0;
	}
	return {nDivI, nDivF, nDivF ? 1u : 0u};
}

int main()
{
	const unsigned Sources[] = {750000000, 500000000};	// Pi 4, Pi 3
	const unsigned Rates[] = {32000, 44100, 48000, 96000};

	for (unsigned nSource : Sources)
		for (unsigned nRate : Rates)
		{
			const TDivider A = Divider(nSource, nRate, 0);
			const TDivider B = Circle(nSource, nRate);
			CHECK(A.nDivI == B.nDivI && A.nDivF == B.nDivF && A.nMASH == B.nMASH);
		}

	// Pi 4 at 48 kHz: 244 + 576/4096, exactly 48000 Hz
	{
		const TDivider D = Divider(750000000, 48000, 0);
		CHECK(D.nDivI == 244 && D.nDivF == 576 && D.nMASH == 1);
		CHECK(std::fabs(Rate(750000000, D) - 48000.0) < 1e-9);
	}

	// Each trim lands within half a step of what it asks (1 ppm on the Pi 4,
	// 1.5 ppm on the Pi 3), and the rate moves the right way
	for (unsigned nSource : Sources)
	{
		const double nStep = 1e6 / (nSource / (48000.0 * 64.0) * 4096.0);
		double nLast = 0.0;
		for (int nPPM = MinPPM; nPPM <= MaxPPM; ++nPPM)
		{
			const double nRate = Rate(nSource, Divider(nSource, 48000, nPPM));
			const double nGot = (nRate / 48000.0 - 1.0) * 1e6;
			CHECK(std::fabs(nGot - nPPM) <= nStep / 2 + 1e-6);
			if (nPPM > MinPPM)
				CHECK(nRate >= nLast);
			nLast = nRate;
		}
	}

	// +52 ppm on the Pi 4: DIVF 52 steps lower
	{
		const TDivider D = Divider(750000000, 48000, 52);
		CHECK(D.nDivI == 244 && D.nDivF == 576 - 52);
	}

	// SET_PARAMETER 28: 64 is no trim; 0 and 126 the ends; 127 stays the query
	CHECK(PPMFromValue(64) == 0);
	CHECK(PPMFromValue(0) == -64);
	CHECK(PPMFromValue(126) == 62);
	CHECK(ValueFromPPM(0) == 64);
	CHECK(ValueFromPPM(-52) == 12);
	CHECK(ValueFromPPM(52) == 116);
	CHECK(ValueFromPPM(-500) == 0);
	CHECK(ValueFromPPM(500) == 126);
	for (int v = 0; v <= 126; ++v)
		CHECK(ValueFromPPM(PPMFromValue(static_cast<uint8_t>(v))) == v);

	if (g_nFailures)
	{
		std::printf("%d failure(s)\n", g_nFailures);
		return 1;
	}
	std::printf("i2s trim: all tests passed\n");
	return 0;
}
