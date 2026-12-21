//
// filter.h
//
// Low-pass filter
//
// MiniSynth Pi - A virtual analogue synthesizer for Raspberry Pi
// Copyright (C) 2017  R. Stange <rsta2@o2online.de>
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
// rate is set at run time; other changes are noted where they are made.
//
#ifndef _filter_h
#define _filter_h

#include "synthmodule.h"

namespace MiniSynth
{

class CFilter : public CSynthModule
{
public:
	CFilter (CSynthModule *pInput, CSynthModule *pModulator, CSynthModule *pEnvelope);
	~CFilter (void);

	void SetCutoffFrequency (unsigned nPercent);
	void SetResonance (unsigned nPercent);
	void SetModulationVolume (float fVolume);	// [0.0, 1.0]

	void NextSample (void);
	float GetOutputLevel (void) const;		// returns [-1.0, 1.0]

private:
	void CalculateCoefficients (float fCutoffFrequency);

private:
	CSynthModule *m_pInput;
	CSynthModule *m_pModulator;
	CSynthModule *m_pEnvelope;

	float m_fCutoffFrequency;
	float m_fResonance;
	float m_fModulationVolume;

	float m_Q;

	// Golem: the cutoff the coefficients were worked out for, and samples
	// since then (see NextSample)
	static const unsigned CoefficientsInterval = 4;
	float m_fCoefficientsCutoff;
	unsigned m_nCoefficientsAge;

	float m_A1;
	float m_A2;
	float m_B0_B2;
	float m_B1;

	float m_X1;
	float m_X2;
	float m_Y0;
	float m_Y1;
	float m_Y2;
};

} // namespace MiniSynth

#endif
