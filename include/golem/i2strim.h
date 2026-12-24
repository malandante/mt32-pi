//
// i2strim.h
//
// mt32-pi - A baremetal MIDI synthesizer for Raspberry Pi
//
// The Pi's I2S clock, nudged by a few parts per million. Through the Next
// (output_device = i2s) the Golem's samples are held by the Next and read
// again at the Next's own HDMI audio rate (27 MHz / 562.5). The two crystals
// differ by some tens of ppm, so every so often one sample is read twice or
// not at all: a faint click, about every 1 / (48000 x the difference)
// seconds (0.4 s at 52 ppm). The difference belongs to each Next and Pi, so
// it is a setting (SET_PARAMETER 28, [audio] i2s_trim): with the Pi's clock
// matched to the Next's, the clicks come minutes apart instead.
//
// The PCM clock is PLLD (500 MHz on the Pi 3, 750 MHz on the Pi 4) divided
// by DIVI + DIVF / 4096 with MASH 1; one step of DIVF is 1 ppm on the Pi 4 and
// 1.5 ppm on the Pi 3. Kept free of Circle so the host tests use the same
// code (tests/test_i2strim.cpp).
//
// This file is part of mt32-pi.
//
// mt32-pi is free software: you can redistribute it and/or modify it under the
// terms of the GNU General Public License as published by the Free Software
// Foundation, either version 3 of the License, or (at your option) any later
// version.
//
// mt32-pi is distributed in the hope that it will be useful, but WITHOUT ANY
// WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
// FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
// details.
//
// You should have received a copy of the GNU General Public License along with
// mt32-pi. If not, see <http://www.gnu.org/licenses/>.
//

#ifndef _golem_i2strim_h
#define _golem_i2strim_h

#include <stdint.h>

namespace golem
{

namespace i2strim
{
	constexpr int MinPPM = -64;
	constexpr int MaxPPM = 62;
	constexpr uint8_t Centre = 64;	// SET_PARAMETER 28: value 64 is no trim

	// SET_PARAMETER 28 value (0-126) <-> ppm
	inline int PPMFromValue(uint8_t nValue) { return static_cast<int>(nValue) - Centre; }
	inline uint8_t ValueFromPPM(int nPPM)
	{
		nPPM = nPPM < MinPPM ? MinPPM : nPPM > MaxPPM ? MaxPPM : nPPM;
		return static_cast<uint8_t>(nPPM + Centre);
	}

	struct TDivider
	{
		unsigned nDivI;
		unsigned nDivF;	// 0-4095
		unsigned nMASH;	// 1 when nDivF is not 0
	};

	// The divider for a bit clock of nSampleRate x 64 (two 32-bit slots)
	// from nSourceRate, made faster by nPPM parts per million (slower if
	// negative). With nPPM 0 it equals Circle's own (i2ssoundbasedevice.cpp).
	inline TDivider Divider(unsigned nSourceRate, unsigned nSampleRate, int nPPM)
	{
		const double nBitClock = static_cast<double>(nSampleRate) * 64.0 * (1.0 + nPPM * 1e-6);
		const double nDiv = nSourceRate / nBitClock;
		TDivider Div;
		Div.nDivI = static_cast<unsigned>(nDiv);
		double nFrac = (nDiv - Div.nDivI) * 4096.0;
		Div.nDivF = static_cast<unsigned>(nFrac + 0.5);
		if (Div.nDivF > 4095)
		{
			++Div.nDivI;
			Div.nDivF = 0;
		}
		Div.nMASH = Div.nDivF ? 1 : 0;
		return Div;
	}

	// The sample rate a divider gives
	inline double Rate(unsigned nSourceRate, const TDivider& Div)
	{
		return nSourceRate / (Div.nDivI + Div.nDivF / 4096.0) / 64.0;
	}
}

}

#endif
