//
// oscillator.cpp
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
// rate is set at run time; a fractional phase instead of whole samples per
// period (see oscillator.h); white noise from a small linear congruential
// generator instead of rand_r(), the same on every platform.
//
#include "minisynth/oscillator.h"
#include "minisynth/msconfig.h"
#include <math.h>
#include <assert.h>

namespace MiniSynth
{

#define SINE_POINTS	360

const float COscillator::s_SineTable[SINE_POINTS] =
{
0.00000000, 0.01745241, 0.03489950, 0.05233596, 0.06975647, 0.08715574, 0.10452846, 0.12186934,
0.13917310, 0.15643447, 0.17364818, 0.19080900, 0.20791169, 0.22495105, 0.24192190, 0.25881905,
0.27563736, 0.29237170, 0.30901699, 0.32556815, 0.34202014, 0.35836795, 0.37460659, 0.39073113,
0.40673664, 0.42261826, 0.43837115, 0.45399050, 0.46947156, 0.48480962, 0.50000000, 0.51503807,
0.52991926, 0.54463904, 0.55919290, 0.57357644, 0.58778525, 0.60181502, 0.61566148, 0.62932039,
0.64278761, 0.65605903, 0.66913061, 0.68199836, 0.69465837, 0.70710678, 0.71933980, 0.73135370,
0.74314483, 0.75470958, 0.76604444, 0.77714596, 0.78801075, 0.79863551, 0.80901699, 0.81915204,
0.82903757, 0.83867057, 0.84804810, 0.85716730, 0.86602540, 0.87461971, 0.88294759, 0.89100652,
0.89879405, 0.90630779, 0.91354546, 0.92050485, 0.92718385, 0.93358043, 0.93969262, 0.94551858,
0.95105652, 0.95630476, 0.96126170, 0.96592583, 0.97029573, 0.97437006, 0.97814760, 0.98162718,
0.98480775, 0.98768834, 0.99026807, 0.99254615, 0.99452190, 0.99619470, 0.99756405, 0.99862953,
0.99939083, 0.99984770, 1.00000000, 0.99984770, 0.99939083, 0.99862953, 0.99756405, 0.99619470,
0.99452190, 0.99254615, 0.99026807, 0.98768834, 0.98480775, 0.98162718, 0.97814760, 0.97437006,
0.97029573, 0.96592583, 0.96126170, 0.95630476, 0.95105652, 0.94551858, 0.93969262, 0.93358043,
0.92718385, 0.92050485, 0.91354546, 0.90630779, 0.89879405, 0.89100652, 0.88294759, 0.87461971,
0.86602540, 0.85716730, 0.84804810, 0.83867057, 0.82903757, 0.81915204, 0.80901699, 0.79863551,
0.78801075, 0.77714596, 0.76604444, 0.75470958, 0.74314483, 0.73135370, 0.71933980, 0.70710678,
0.69465837, 0.68199836, 0.66913061, 0.65605903, 0.64278761, 0.62932039, 0.61566148, 0.60181502,
0.58778525, 0.57357644, 0.55919290, 0.54463904, 0.52991926, 0.51503807, 0.50000000, 0.48480962,
0.46947156, 0.45399050, 0.43837115, 0.42261826, 0.40673664, 0.39073113, 0.37460659, 0.35836795,
0.34202014, 0.32556815, 0.30901699, 0.29237170, 0.27563736, 0.25881905, 0.24192190, 0.22495105,
0.20791169, 0.19080900, 0.17364818, 0.15643447, 0.13917310, 0.12186934, 0.10452846, 0.08715574,
0.06975647, 0.05233596, 0.03489950, 0.01745241, 0.00000000, -0.01745241, -0.03489950, -0.05233596,
-0.06975647, -0.08715574, -0.10452846, -0.12186934, -0.13917310, -0.15643447, -0.17364818, -0.19080900,
-0.20791169, -0.22495105, -0.24192190, -0.25881905, -0.27563736, -0.29237170, -0.30901699, -0.32556815,
-0.34202014, -0.35836795, -0.37460659, -0.39073113, -0.40673664, -0.42261826, -0.43837115, -0.45399050,
-0.46947156, -0.48480962, -0.50000000, -0.51503807, -0.52991926, -0.54463904, -0.55919290, -0.57357644,
-0.58778525, -0.60181502, -0.61566148, -0.62932039, -0.64278761, -0.65605903, -0.66913061, -0.68199836,
-0.69465837, -0.70710678, -0.71933980, -0.73135370, -0.74314483, -0.75470958, -0.76604444, -0.77714596,
-0.78801075, -0.79863551, -0.80901699, -0.81915204, -0.82903757, -0.83867057, -0.84804810, -0.85716730,
-0.86602540, -0.87461971, -0.88294759, -0.89100652, -0.89879405, -0.90630779, -0.91354546, -0.92050485,
-0.92718385, -0.93358043, -0.93969262, -0.94551858, -0.95105652, -0.95630476, -0.96126170, -0.96592583,
-0.97029573, -0.97437006, -0.97814760, -0.98162718, -0.98480775, -0.98768834, -0.99026807, -0.99254615,
-0.99452190, -0.99619470, -0.99756405, -0.99862953, -0.99939083, -0.99984770, -1.00000000, -0.99984770,
-0.99939083, -0.99862953, -0.99756405, -0.99619470, -0.99452190, -0.99254615, -0.99026807, -0.98768834,
-0.98480775, -0.98162718, -0.97814760, -0.97437006, -0.97029573, -0.96592583, -0.96126170, -0.95630476,
-0.95105652, -0.94551858, -0.93969262, -0.93358043, -0.92718385, -0.92050485, -0.91354546, -0.90630779,
-0.89879405, -0.89100652, -0.88294759, -0.87461971, -0.86602540, -0.85716730, -0.84804810, -0.83867057,
-0.82903757, -0.81915204, -0.80901699, -0.79863551, -0.78801075, -0.77714596, -0.76604444, -0.75470958,
-0.74314483, -0.73135370, -0.71933980, -0.70710678, -0.69465837, -0.68199836, -0.66913061, -0.65605903,
-0.64278761, -0.62932039, -0.61566148, -0.60181502, -0.58778525, -0.57357644, -0.55919290, -0.54463904,
-0.52991926, -0.51503807, -0.50000000, -0.48480962, -0.46947156, -0.45399050, -0.43837115, -0.42261826,
-0.40673664, -0.39073113, -0.37460659, -0.35836795, -0.34202014, -0.32556815, -0.30901699, -0.29237170,
-0.27563736, -0.25881905, -0.24192190, -0.22495105, -0.20791169, -0.19080900, -0.17364818, -0.15643447,
-0.13917310, -0.12186934, -0.10452846, -0.08715574, -0.06975647, -0.05233596, -0.03489950, -0.01745241
};

COscillator::COscillator (CSynthModule *pModulator)
:	m_pModulator (pModulator),
	m_Waveform (WaveformSine),
	m_fFrequency (20.0),
	m_fMidFrequency (m_fFrequency),
	m_fDetune (0.0),
	m_fModulationVolume (0.0),
	m_fPhase (0.0f),
	m_fOutputLevel (0.0),
	m_nRandSeed (1)
{
}

COscillator::~COscillator (void)
{
	m_pModulator = 0;
}

void COscillator::SetWaveform (TWaveform Waveform)
{
	assert (Waveform < WaveformUnknown);
	m_Waveform = Waveform;
}

void COscillator::SetFrequency (float fFrequency)
{
	assert (fFrequency > 0.0);
	m_fMidFrequency = fFrequency;

	m_fFrequency = exp2f (log2f (m_fMidFrequency) + m_fDetune);
}

void COscillator::SetDetune (float fDetune)
{
	assert (-1.0 <= fDetune && fDetune <= 1.0);
	m_fDetune = fDetune / 12.0;

	m_fFrequency = exp2f (log2f (m_fMidFrequency) + m_fDetune);
}

void COscillator::SetModulationVolume (float fVolume)
{
	assert (0.0 <= fVolume && fVolume <= 1.0);
	m_fModulationVolume = fVolume;
}

// The step of a band-limited edge at phase 0, as a correction around it
// (two samples wide): t is the phase, dt the phase step per sample
float COscillator::PolyBLEP (float t, float dt)
{
	if (dt <= 0.0f || dt >= 0.5f)
	{
		return 0.0f;
	}
	if (t < dt)
	{
		t /= dt;
		return t + t - t * t - 1.0f;
	}
	if (t > 1.0f - dt)
	{
		t = (t - 1.0f) / dt;
		return t * t + t + t + 1.0f;
	}
	return 0.0f;
}

float COscillator::Wrap (float fPhase)
{
	return fPhase >= 1.0f ? fPhase - 1.0f : fPhase;
}

void COscillator::NextSample (void)
{
	float fFrequency = m_fFrequency;

	if (m_pModulator != 0 && m_fModulationVolume != 0.0f)	// Golem: skipped at 0
	{
		fFrequency += m_pModulator->GetOutputLevel () * m_fModulationVolume * 20.0f;
		if (fFrequency <= 0.0f)
		{
			return;
		}
	}

	// Golem: square, sawtooth and pulse are band-limited with PolyBLEP, and
	// the sine table is interpolated. The plain edges folded back above
	// half the sample rate: on high notes (C7, C8) that sounded as a buzz
	// of clicks that are not harmonics of the note.
	const float fStep = fFrequency / SAMPLE_RATE;

	m_fPhase += fStep;
	if (m_fPhase >= 1.0f)
	{
		m_fPhase -= floorf (m_fPhase);
	}

	switch (m_Waveform)
	{
	case WaveformSine: {
		const float fPos = m_fPhase * SINE_POINTS;
		unsigned nIndex = (unsigned) fPos;
		if (nIndex >= SINE_POINTS)
		{
			nIndex = SINE_POINTS-1;
		}
		const unsigned nNext = nIndex + 1 < SINE_POINTS ? nIndex + 1 : 0;
		const float fFrac = fPos - nIndex;
		m_fOutputLevel = s_SineTable[nIndex] + (s_SineTable[nNext] - s_SineTable[nIndex]) * fFrac;
		} break;

	case WaveformSquare:
		m_fOutputLevel = m_fPhase < 0.5f ? 1.0f : -1.0f;
		m_fOutputLevel += PolyBLEP (m_fPhase, fStep);
		m_fOutputLevel -= PolyBLEP (Wrap (m_fPhase + 0.5f), fStep);
		break;

	case WaveformSawtooth:
		m_fOutputLevel = -1.0f + 2.0f * m_fPhase;
		m_fOutputLevel -= PolyBLEP (m_fPhase, fStep);
		break;

	case WaveformTriangle:
		m_fOutputLevel =   m_fPhase < 0.5f
				 ? -1.0f + 4.0f * m_fPhase
				 : 1.0f - 4.0f * (m_fPhase - 0.5f);
		break;

	case WaveformPulse12:
	case WaveformPulse25: {
		float fPulseWidth = m_Waveform == WaveformPulse12 ? 0.125f : 0.25f;
		m_fOutputLevel = m_fPhase < fPulseWidth ? 1.0f : -1.0f;
		m_fOutputLevel += PolyBLEP (m_fPhase, fStep);
		m_fOutputLevel -= PolyBLEP (Wrap (m_fPhase + 1.0f - fPulseWidth), fStep);
		} break;

	case WaveformWhiteNoise:
		m_nRandSeed = m_nRandSeed * 1664525u + 1013904223u;
		m_fOutputLevel = (int32_t) m_nRandSeed * (1.0f / 2147483648.0f);
		break;

	default:
		assert (0);
		break;
	}
}

float COscillator::GetOutputLevel (void) const
{
	return m_fOutputLevel;
}

} // namespace MiniSynth
