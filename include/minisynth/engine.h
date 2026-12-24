//
// engine.h
//
// The MiniSynth Pi sound as a Golem engine: voices, MIDI and render, without
// any operating system, so the firmware and the host tests share it.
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
// Golem (2026): takes the place of MiniSynth Pi's CMiniSynthesizer and
// CVoiceManager. The same voices, reverb, volume curve and default MIDI CC map
// (its midi-cc.txt); all voices on the caller's core (MiniSynth Pi spread them
// over the four cores, waiting for them on every sample, which needs the whole
// Pi). Golem additions: a voice is stolen from the oldest note (MiniSynth Pi
// took the voice of the last note played), sustain pedal (CC 64), pitch bend
// (2 semitones), All Sound Off (CC 120), Reset All Controllers (CC 121) and All
// Notes Off (CC 123). Volume (CC 7) and expression (CC 11) are each channel's,
// on top of the patch's volume, with the General MIDI curve.
//
#ifndef _minisynth_engine_h
#define _minisynth_engine_h

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "minisynth/msconfig.h"
#include "minisynth/patch.h"
#include "minisynth/reverbmodule.h"
#include "minisynth/voice.h"

namespace MiniSynth
{

class CEngine
{
public:
	static constexpr unsigned Patches = 48;		// MiniSynth Pi's patch0.txt to patch47.txt
	static constexpr unsigned MaxVoices = 32;
	static constexpr unsigned DefaultVoices = 16;

	// SampleRate must be set before
	explicit CEngine (unsigned nVoices = DefaultVoices)
	:	m_nProgram (0),
		m_nVoices (nVoices < 1 ? 1 : nVoices > MaxVoices ? MaxVoices : nVoices),
		m_nAge (0),
		m_bSustain (false),
		m_fVolume (0.0f),
		m_fDCBlock (1.0f - 2.0f * 3.14159265f * 10.0f / SAMPLE_RATE),
		m_fDCInLeft (0.0f), m_fDCOutLeft (0.0f),
		m_fDCInRight (0.0f), m_fDCOutRight (0.0f)
	{
		for (unsigned i = 0; i < MaxVoices; i++)
		{
			m_nVoiceAge[i] = 0;
			m_bHeld[i] = false;
			m_ucVoiceChannel[i] = 0;
		}

		ResetChannelVolumes ();
		ApplyPatch ();
	}

	unsigned GetVoices (void) const		{ return m_nVoices; }

	CPatch &GetPatch (unsigned nPatch)		{ return m_Patch[nPatch < Patches ? nPatch : 0]; }
	const CPatch &GetPatch (unsigned nPatch) const	{ return m_Patch[nPatch < Patches ? nPatch : 0]; }

	unsigned GetProgram (void) const	{ return m_nProgram; }

	void SetProgram (unsigned nProgram)
	{
		if (nProgram < Patches)
		{
			m_nProgram = nProgram;
			ApplyPatch ();
		}
	}

	// After a change to the active patch
	void ApplyPatch (void)
	{
		const CPatch &Patch = m_Patch[m_nProgram];

		for (unsigned i = 0; i < m_nVoices; i++)
		{
			m_Voice[i].SetPatch (&Patch);
		}

		m_Reverb.SetDecay (Patch.GetParameter (ReverbDecay) / 100.0f);
		m_Reverb.SetWetDryRatio (Patch.GetParameter (ReverbVolume) / 100.0f);

		m_fVolume = powf (Patch.GetParameter (SynthVolume) / 100.0f, 3.3f);	// MiniSynth Pi's curve
	}

	// A short message as mt32-pi passes it: status in the low byte, then the
	// data bytes
	void ShortMessage (uint32_t nMessage)
	{
		const uint8_t nStatus  = nMessage & 0xFF;
		const uint8_t nData1   = (nMessage >> 8) & 0x7F;
		const uint8_t nData2   = (nMessage >> 16) & 0x7F;

		if (nStatus == 0xFF)		// System Reset
		{
			AllSoundOff ();
			ResetControllers ();
			ResetChannelVolumes ();
			return;
		}

		if (nStatus < 0x80 || nStatus >= 0xF0 || !Listens (nStatus & 0x0F))
		{
			return;
		}

		switch (nStatus & 0xF0)
		{
		case 0x80:
			NoteOff (nData1);
			break;

		case 0x90:
			if (nData2)
			{
				NoteOn (nData1, nData2, nStatus & 0x0F);
			}
			else
			{
				NoteOff (nData1);
			}
			break;

		case 0xB0:
			ControlChange (nData1, nData2, nStatus & 0x0F);
			break;

		case 0xC0:
			SetProgram (nData1);
			break;

		case 0xE0:
			SetBend ((nData2 << 7) | nData1);
			break;

		default:
			break;
		}
	}

	// Silent at once: voices and the reverb's input (its tail fades out)
	void AllSoundOff (void)
	{
		for (unsigned i = 0; i < m_nVoices; i++)
		{
			m_Voice[i].Kill ();
			m_bHeld[i] = false;
		}
	}

	bool IsKeySounding (uint8_t ucKeyNumber) const
	{
		for (unsigned i = 0; i < m_nVoices; i++)
		{
			if (m_Voice[i].GetKeyNumber () == ucKeyNumber)
			{
				return true;
			}
		}

		return false;
	}

	unsigned GetActiveVoices (void) const
	{
		unsigned nActive = 0;
		for (unsigned i = 0; i < m_nVoices; i++)
		{
			if (m_Voice[i].GetState () != VoiceStateIdle)
			{
				nActive++;
			}
		}

		return nActive;
	}

	// Interleaved stereo, nFrames frames; returns the peak level (before
	// clipping), so the caller can tell silence
	float Render (float *pOut, size_t nFrames, float fGain)
	{
		const float fLevel = m_fVolume * fGain;
		float fPeak = 0.0f;

		for (size_t n = 0; n < nFrames; n++)
		{
			float fSum = 0.0f;
			for (unsigned i = 0; i < m_nVoices; i++)
			{
				if (m_Voice[i].GetState () != VoiceStateIdle)
				{
					m_Voice[i].NextSample ();
					fSum += m_Voice[i].GetOutputLevel () * m_fChannelGain[m_ucVoiceChannel[i]];
				}
			}

			m_Reverb.NextSample (fSum);

			// Golem: DC blocker, a 10 Hz high-pass on each side. A pulse wave
			// sits off centre (a 12.5 % pulse averages -0.75), and the low-pass
			// keeps that offset while it takes the high notes away: a chord of
			// pulses on STRNG-MACH was almost all offset (-0.2 of full scale
			// at seven notes, -0.01 of sound). That much offset drove the
			// loudness limiter and the Next's input to silence, and on any
			// output it pushes the sound against one end of the scale.
			const float fInLeft = m_Reverb.GetOutputLevelLeft ();
			const float fInRight = m_Reverb.GetOutputLevelRight ();
			m_fDCOutLeft = fInLeft - m_fDCInLeft + m_fDCBlock * m_fDCOutLeft;
			m_fDCOutRight = fInRight - m_fDCInRight + m_fDCBlock * m_fDCOutRight;
			m_fDCInLeft = fInLeft;
			m_fDCInRight = fInRight;

			const float fLeft = m_fDCOutLeft * fLevel;
			const float fRight = m_fDCOutRight * fLevel;

			const float fAbsLeft = fabsf (fLeft), fAbsRight = fabsf (fRight);
			if (fAbsLeft > fPeak)
			{
				fPeak = fAbsLeft;
			}
			if (fAbsRight > fPeak)
			{
				fPeak = fAbsRight;
			}

			*pOut++ = Clip (fLeft);
			*pOut++ = Clip (fRight);
		}

		return fPeak;
	}

private:
	// The patch's MIDIChannel: 0 = all channels, 1-16 = that one
	bool Listens (uint8_t nChannel) const
	{
		const unsigned nWanted = m_Patch[m_nProgram].GetParameter (MIDIChannel);
		return nWanted == 0 || nWanted == nChannel + 1u;
	}

	void NoteOn (uint8_t ucKeyNumber, uint8_t ucVelocity, uint8_t ucChannel = 0)
	{
		// the voice already playing this key, else a free one, else the
		// oldest released one, else the oldest
		unsigned nVoice = m_nVoices;
		for (unsigned i = 0; i < m_nVoices && nVoice == m_nVoices; i++)
		{
			if (m_Voice[i].GetKeyNumber () == ucKeyNumber)
			{
				nVoice = i;
			}
		}

		for (unsigned i = 0; i < m_nVoices && nVoice == m_nVoices; i++)
		{
			if (m_Voice[i].GetState () == VoiceStateIdle)
			{
				nVoice = i;
			}
		}

		if (nVoice == m_nVoices)
		{
			nVoice = Oldest (true);
		}

		if (nVoice == m_nVoices)
		{
			nVoice = Oldest (false);
		}

		m_Voice[nVoice].NoteOn (ucKeyNumber, ucVelocity);
		m_nVoiceAge[nVoice] = ++m_nAge;
		m_bHeld[nVoice] = false;
		m_ucVoiceChannel[nVoice] = ucChannel & 0x0F;
	}

	// Golem: General MIDI's start: volume 100, expression 127
	void ResetChannelVolumes (void)
	{
		for (unsigned i = 0; i < 16; i++)
		{
			m_ucChannelVolume[i] = 100;
			m_ucChannelExpression[i] = 127;
			UpdateChannelGain (i);
		}
	}

	// The General MIDI curve, as FluidSynth's: (volume x expression / 127^2)^2,
	// -4 dB at volume 100
	void UpdateChannelGain (unsigned nChannel)
	{
		const float fLevel = m_ucChannelVolume[nChannel] * m_ucChannelExpression[nChannel] / (127.0f * 127.0f);
		m_fChannelGain[nChannel] = fLevel * fLevel;
	}

	unsigned Oldest (bool bReleasedOnly) const
	{
		unsigned nVoice = m_nVoices;
		for (unsigned i = 0; i < m_nVoices; i++)
		{
			if (bReleasedOnly && m_Voice[i].GetState () != VoiceStateRelease)
			{
				continue;
			}

			if (nVoice == m_nVoices || m_nVoiceAge[i] < m_nVoiceAge[nVoice])
			{
				nVoice = i;
			}
		}

		return nVoice;
	}

	void NoteOff (uint8_t ucKeyNumber)
	{
		for (unsigned i = 0; i < m_nVoices; i++)
		{
			if (   m_Voice[i].GetKeyNumber () == ucKeyNumber
			    && m_Voice[i].GetState () != VoiceStateRelease)
			{
				if (m_bSustain)
				{
					m_bHeld[i] = true;
				}
				else
				{
					m_Voice[i].NoteOff ();
				}
			}
		}
	}

	void ReleaseHeld (void)
	{
		for (unsigned i = 0; i < m_nVoices; i++)
		{
			if (m_bHeld[i])
			{
				m_Voice[i].NoteOff ();
				m_bHeld[i] = false;
			}
		}
	}

	void SetBend (unsigned nBend)		// 0-16383, 8192 = none
	{
		const float fFactor = exp2f ((static_cast<int> (nBend) - 8192) / 8192.0f * 2.0f / 12.0f);
		for (unsigned i = 0; i < m_nVoices; i++)
		{
			m_Voice[i].SetBend (fFactor);
		}
	}

	void ResetControllers (void)
	{
		m_bSustain = false;
		ReleaseHeld ();
		SetBend (8192);
	}

	void ControlChange (uint8_t nController, uint8_t nValue, uint8_t ucChannel = 0)
	{
		switch (nController)
		{
		// Golem: volume and expression are the channel's. In MiniSynth Pi
		// CC 7 set the patch's volume (cubic curve): the CC 7 of a General
		// MIDI song (100-127 on every channel) took the patch from its 50 to
		// 80-100, 13 to 20 dB louder than the other engines.
		case 7:
			m_ucChannelVolume[ucChannel & 0x0F] = nValue;
			UpdateChannelGain (ucChannel & 0x0F);
			return;

		case 11:
			m_ucChannelExpression[ucChannel & 0x0F] = nValue;
			UpdateChannelGain (ucChannel & 0x0F);
			return;

		case 64:			// sustain pedal
			m_bSustain = nValue >= 64;
			if (!m_bSustain)
			{
				ReleaseHeld ();
			}
			return;

		case 120:			// All Sound Off
			AllSoundOff ();
			return;

		case 121:			// Reset All Controllers (expression too, not volume)
			ResetControllers ();
			m_ucChannelExpression[ucChannel & 0x0F] = 127;
			UpdateChannelGain (ucChannel & 0x0F);
			return;

		case 123:			// All Notes Off (held notes too)
			m_bSustain = false;
			for (unsigned i = 0; i < m_nVoices; i++)
			{
				m_Voice[i].NoteOff ();
				m_bHeld[i] = false;
			}
			return;

		default:
			break;
		}

		// MiniSynth Pi's default midi-cc.txt: the controller edits the
		// active patch
		TSynthParameter Parameter = SynthParameterUnknown;
		switch (nController)
		{
		case 71:	Parameter = VCFResonance;	break;
		case 74:	Parameter = VCFCutoffFrequency;	break;
		case 91:	Parameter = ReverbVolume;	break;
		case 94:	Parameter = VCODetune;		break;
		default:	return;
		}

		m_Patch[m_nProgram].SetMIDIParameter (Parameter, nValue);
		ApplyPatch ();
	}

	static float Clip (float fLevel)
	{
		return fLevel > 1.0f ? 1.0f : fLevel < -1.0f ? -1.0f : fLevel;
	}

private:
	CPatch m_Patch[Patches];
	unsigned m_nProgram;

	CVoice m_Voice[MaxVoices];
	unsigned m_nVoices;
	unsigned m_nVoiceAge[MaxVoices];
	bool m_bHeld[MaxVoices];		// key released while the pedal is down
	uint8_t m_ucVoiceChannel[MaxVoices];	// Golem: the channel of the voice's note
	uint8_t m_ucChannelVolume[16];		// Golem: CC 7
	uint8_t m_ucChannelExpression[16];	// Golem: CC 11
	float m_fChannelGain[16];
	unsigned m_nAge;

	bool m_bSustain;
	float m_fVolume;

	// Golem: DC blocker on the output (see Render)
	const float m_fDCBlock;
	float m_fDCInLeft, m_fDCOutLeft;
	float m_fDCInRight, m_fDCOutRight;

	CReverbModule m_Reverb;
};

} // namespace MiniSynth

#endif
