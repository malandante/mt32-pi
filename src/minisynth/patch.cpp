//
// patch.cpp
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
// Golem (2026): see patch.h.
//
#include "minisynth/patch.h"
#include "minisynth/oscillator.h"
#include "minisynth/msconfig.h"
#include <string.h>
#include <assert.h>

namespace MiniSynth
{

unsigned SampleRate = 48000;

static const TParameterInfo ParameterList[] =		// must match TSynthParameter
{
	// VCO
	{"LFOVCOWaveform", WaveformSine, WaveformPulse25, WaveformSine},
	{"LFOVCOFrequency", 1, 35, 20},

	{"VCOWaveform", WaveformSine, WaveformUnknown-1, WaveformSquare},
	{"VCOModulationVolume", 0, 100, 0},
	{"VCODetune", 0, 200, 100},

	// VCF
	{"LFOVCFWaveform", WaveformSine, WaveformPulse25, WaveformSine},
	{"LFOVCFFrequency", 5, 50, 20},

	{"VCFCutoffFrequency", 10, 100, 80},
	{"VCFResonance", 0, 100, 50},

	{"EGVCFAttack", 0, 2000, 0},
	{"EGVCFDecay", 100, 10000, 4000},
	{"EGVCFSustain", 0, 100, 100},
	{"EGVCFRelease", 0, 5000, 1000},

	{"VCFModulationVolume", 0, 100, 0},

	// VCA
	{"LFOVCAWaveform", WaveformSine, WaveformPulse25, WaveformSine},
	{"LFOVCAFrequency", 5, 50, 20},

	{"EGVCAAttack", 0, 2000, 100},
	{"EGVCADecay", 100, 10000, 4000},
	{"EGVCASustain", 0, 100, 100},
	{"EGVCARelease", 0, 5000, 100},

	{"VCAModulationVolume", 0, 100, 0},

	// Effects
	{"ReverbDecay", 0, 50, 20},
	{"ReverbVolume", 0, 30, 0},

	// Synth
	{"SynthVolume", 0, 100, 50},
	{"MIDIChannel", 0, 16, 0}
};

static_assert (sizeof ParameterList / sizeof ParameterList[0] == SynthParameterUnknown,
	       "ParameterList must match TSynthParameter");

const TParameterInfo &GetParameterInfo (TSynthParameter Parameter)
{
	assert (Parameter < SynthParameterUnknown);
	return ParameterList[Parameter];
}

CPatch::CPatch (void)
{
	SetDefaults ();
}

void CPatch::SetDefaults (void)
{
	for (unsigned i = 0; i < SynthParameterUnknown; i++)
	{
		m_Value[i] = ParameterList[i].nDefault;
	}

	m_Name[0] = '\0';
}

unsigned CPatch::GetParameter (TSynthParameter Parameter) const
{
	assert (Parameter < SynthParameterUnknown);
	return m_Value[Parameter];
}

void CPatch::SetParameter (TSynthParameter Parameter, unsigned nValue)
{
	assert (Parameter < SynthParameterUnknown);
	if (   ParameterList[Parameter].nMinimum <= nValue
	    && nValue <= ParameterList[Parameter].nMaximum)
	{
		m_Value[Parameter] = nValue;
	}
}

void CPatch::SetMIDIParameter (TSynthParameter Parameter, uint8_t ucValue)
{
	assert (Parameter < SynthParameterUnknown);

	unsigned nValue = ucValue;
	nValue *= ParameterList[Parameter].nMaximum - ParameterList[Parameter].nMinimum;
	nValue = (nValue + 63) / 127;
	nValue += ParameterList[Parameter].nMinimum;

	if (nValue > ParameterList[Parameter].nMaximum)
	{
		nValue = ParameterList[Parameter].nMaximum;
	}

	m_Value[Parameter] = nValue;
}

// One "Key=Value" line, without its end of line
static bool ParseLine (CPatch *pPatch, const char *pLine, size_t nLength,
		       unsigned *pVersion, char *pName)
{
	// leading spaces
	while (nLength > 0 && (*pLine == ' ' || *pLine == '\t'))
	{
		pLine++;
		nLength--;
	}

	if (nLength == 0 || *pLine == '#')
	{
		return false;
	}

	const char *pEqual = (const char *) memchr (pLine, '=', nLength);
	if (!pEqual)
	{
		return false;
	}

	size_t nKeyLength = pEqual - pLine;
	while (nKeyLength > 0 && (pLine[nKeyLength-1] == ' ' || pLine[nKeyLength-1] == '\t'))
	{
		nKeyLength--;
	}

	const char *pValue = pEqual + 1;
	size_t nValueLength = nLength - (pValue - pLine);
	while (nValueLength > 0 && (pValue[nValueLength-1] == ' ' || pValue[nValueLength-1] == '\t'
				    || pValue[nValueLength-1] == '\r'))
	{
		nValueLength--;
	}

	if (nKeyLength == 4 && memcmp (pLine, "Name", 4) == 0)
	{
		size_t n = nValueLength < CPatch::NameLength ? nValueLength : CPatch::NameLength;
		memcpy (pName, pValue, n);
		pName[n] = '\0';

		return true;
	}

	// a number, as Circle's properties read it: decimal digits only
	if (nValueLength == 0)
	{
		return false;
	}

	unsigned nNumber = 0;
	for (size_t i = 0; i < nValueLength; i++)
	{
		if (pValue[i] < '0' || pValue[i] > '9' || nNumber > 100000000)
		{
			return false;
		}

		nNumber = nNumber * 10 + (pValue[i] - '0');
	}

	if (nKeyLength == 7 && memcmp (pLine, "Version", 7) == 0)
	{
		*pVersion = nNumber;

		return true;
	}

	for (unsigned i = 0; i < SynthParameterUnknown; i++)
	{
		if (   strlen (ParameterList[i].pName) == nKeyLength
		    && memcmp (ParameterList[i].pName, pLine, nKeyLength) == 0)
		{
			pPatch->SetParameter ((TSynthParameter) i, nNumber);

			return true;
		}
	}

	return false;
}

bool CPatch::LoadText (const char *pText, size_t nSize)
{
	assert (pText != 0 || nSize == 0);

	SetDefaults ();

	unsigned nVersion = 1;		// a file without "Version" is version 1
	bool bAny = false;

	size_t nStart = 0;
	while (nStart < nSize)
	{
		size_t nEnd = nStart;
		while (nEnd < nSize && pText[nEnd] != '\n')
		{
			nEnd++;
		}

		if (ParseLine (this, pText + nStart, nEnd - nStart, &nVersion, m_Name))
		{
			bAny = true;
		}

		nStart = nEnd + 1;
	}

	if (nVersion == 1)		// correct v1 parameters (MiniSynth Pi)
	{
		// decrease VCF cutoff frequency, because v1 VCF LFO depth had this influence
		SetParameter (VCFCutoffFrequency,   GetParameter (VCFCutoffFrequency)
						  - GetParameter (VCFModulationVolume));
		// reset VCF LFO frequency and depth
		SetParameter (LFOVCFFrequency, ParameterList[LFOVCFFrequency].nDefault);
		SetParameter (VCFModulationVolume, ParameterList[VCFModulationVolume].nDefault);

		// decrease master volume, because v1 VCA LFO depth had this influence
		SetParameter (SynthVolume,   GetParameter (SynthVolume)
					   - GetParameter (VCAModulationVolume));
		// reset VCA LFO frequency and depth
		SetParameter (LFOVCAFrequency, ParameterList[LFOVCAFrequency].nDefault);
		SetParameter (VCAModulationVolume, ParameterList[VCAModulationVolume].nDefault);
	}

	return bAny;
}

} // namespace MiniSynth
