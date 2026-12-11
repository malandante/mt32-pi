//
// msconfig.h
//
// Golem: what MiniSynth Pi took from its config.h and from Circle, so its DSP
// builds both in the firmware and in the host tests.
//
// MiniSynth Pi - A virtual analogue synthesizer for Raspberry Pi
// Copyright (C) 2017-2020  R. Stange <rsta2@o2online.de>
// Golem changes Copyright (C) 2026 malandante
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//
#ifndef _minisynth_msconfig_h
#define _minisynth_msconfig_h

#include <stdint.h>

namespace MiniSynth
{
	// Set once, before any module is used (MiniSynth Pi fixed it at 48000)
	extern unsigned SampleRate;
}

#define SAMPLE_RATE	(MiniSynth::SampleRate)

#ifndef PI
#define PI		3.14159265358979f
#endif

#endif
