//
// patch.h
//
// The parameters of a MiniSynth Pi patch, and its patch files.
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
// Golem (2026): written again without Circle's properties classes. The
// parameter list, its ranges and defaults, the file format (MiniSynth Pi's
// patchN.txt, "Key=Value" lines) and the version 1 correction are MiniSynth
// Pi's; the GUI help and edit strings are left out.
//
#ifndef _minisynth_patch_h
#define _minisynth_patch_h

#include <stddef.h>
#include <stdint.h>

namespace MiniSynth
{

enum TSynthParameter			// the parameters of a patch
{
	// VCO
	LFOVCOWaveform,
	LFOVCOFrequency,

	VCOWaveform,
	VCOModulationVolume,
	VCODetune,

	// VCF
	LFOVCFWaveform,
	LFOVCFFrequency,

	VCFCutoffFrequency,
	VCFResonance,

	EGVCFAttack,
	EGVCFDecay,
	EGVCFSustain,
	EGVCFRelease,

	VCFModulationVolume,

	// VCA
	LFOVCAWaveform,
	LFOVCAFrequency,

	EGVCAAttack,
	EGVCADecay,
	EGVCASustain,
	EGVCARelease,

	VCAModulationVolume,

	// Effects
	ReverbDecay,
	ReverbVolume,

	// Synth
	SynthVolume,
	MIDIChannel,

	SynthParameterUnknown
};

struct TParameterInfo
{
	const char *pName;		// the key in a patch file
	unsigned nMinimum;
	unsigned nMaximum;
	unsigned nDefault;
};

const TParameterInfo &GetParameterInfo (TSynthParameter Parameter);

class CPatch
{
public:
	static const unsigned NameLength = 10;

	CPatch (void);

	void SetDefaults (void);

	// The text of a MiniSynth Pi patch file. Unknown keys and values out of
	// range are ignored (the parameter keeps its value), as in MiniSynth Pi.
	// Returns false if no key was recognised.
	bool LoadText (const char *pText, size_t nSize);

	unsigned GetParameter (TSynthParameter Parameter) const;
	void SetParameter (TSynthParameter Parameter, unsigned nValue);	// ignored if out of range

	// A MIDI controller value (0-127) scaled to the parameter's range
	void SetMIDIParameter (TSynthParameter Parameter, uint8_t ucValue);

	const char *GetName (void) const	{ return m_Name; }

private:
	unsigned m_Value[SynthParameterUnknown];
	char m_Name[NameLength+1];
};

} // namespace MiniSynth

#endif
