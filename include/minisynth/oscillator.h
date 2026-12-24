//
// oscillator.h
//
// MiniSynth Pi - A virtual analogue synthesizer for Raspberry Pi
// Copyright (C) 2017-2020  R. Stange <rsta2@o2online.de>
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
// Modified for Golem (2026): builds without Circle (see msconfig.h), the sample
// rate is set at run time; the oscillator keeps a fractional phase instead of
// counting whole samples per period, so it stays in tune at high notes (the
// period was rounded to a whole number of samples: C8 played about 70 cents
// sharp at 48 kHz). The waveforms are the same.
//
#ifndef _oscillator_h
#define _oscillator_h

#include "synthmodule.h"

namespace MiniSynth
{

enum TWaveform
{
	WaveformSine,
	WaveformSquare,
	WaveformSawtooth,
	WaveformTriangle,
	WaveformPulse12,
	WaveformPulse25,
	WaveformWhiteNoise,
	WaveformUnknown
};

class COscillator : public CSynthModule
{
public:
	COscillator (CSynthModule *pModulator = 0);
	~COscillator (void);

	void SetWaveform (TWaveform Waveform);
	void SetFrequency (float fFrequency);			// in Hz
	void SetDetune (float fDetune);				// [-1.0, 1.0]
	void SetModulationVolume (float fVolume);		// [0.0, 1.0]

	void NextSample (void);
	float GetOutputLevel (void) const;			// returns [-1.0, 1.0]

private:
	static float PolyBLEP (float t, float dt);
	static float Wrap (float fPhase);

	CSynthModule *m_pModulator;

	TWaveform m_Waveform;
	float m_fFrequency;
	float m_fMidFrequency;
	float m_fDetune;
	float m_fModulationVolume;

	float m_fPhase;						// [0.0, 1.0)
	float m_fOutputLevel;

	unsigned m_nRandSeed;

	static const float s_SineTable[];
};

} // namespace MiniSynth

#endif
