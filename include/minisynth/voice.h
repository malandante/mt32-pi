//
// voice.h
//
// One voice in a polyphonic choir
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
// Modified for Golem (2026): builds without Circle (see msconfig.h); SetPatch()
// takes a const patch; SetBend() (pitch bend) and Kill() (All Sound Off) added.
//
#ifndef _voice_h
#define _voice_h

#include "oscillator.h"
#include "mixer.h"
#include "envelopegenerator.h"
#include "filter.h"
#include "amplifier.h"
#include "patch.h"
#include "msconfig.h"
#include <stdint.h>

namespace MiniSynth
{

enum TVoiceState
{
	VoiceStateIdle,
	VoiceStateActive,
	VoiceStateRelease,
	VoiceStateUnknown
};

class CVoice
{
public:
	CVoice (void);
	~CVoice (void);

	void SetPatch (const CPatch *pPatch);

	void NoteOn (uint8_t ucKeyNumber, uint8_t ucVelocity);	// MIDI key number and velocity
	void NoteOff (void);

	// Golem: pitch bend as a frequency factor (1.0 = none), also for sounding notes
	void SetBend (float fFactor);
	// Golem: silent and idle at once (All Sound Off)
	void Kill (void);

	TVoiceState GetState (void) const;
	uint8_t GetKeyNumber (void) const;			// returns KEY_NUMBER_NONE if voice is unused
#define KEY_NUMBER_NONE		255

	void NextSample (void);
	float GetOutputLevel (void) const;

private:
	// VCO
	COscillator m_LFO_VCO;
	COscillator m_VCO;
	COscillator m_VCO2;
	CMixer m_VCO_Mixer;

	// VCF
	COscillator m_LFO_VCF;
	CEnvelopeGenerator m_EG_VCF;
	CFilter m_VCF;

	// VCA
	COscillator m_LFO_VCA;
	CEnvelopeGenerator m_EG_VCA;
	CAmplifier m_VCA;

	uint8_t m_ucKeyNumber;
	float m_fBend;

	// Golem: parts of the voice NextSample runs (set by SetPatch)
	bool m_bLFO_VCO;
	bool m_bLFO_VCF;
	bool m_bLFO_VCA;
	bool m_bUnison;
};

} // namespace MiniSynth

#endif
