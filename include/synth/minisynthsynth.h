//
// minisynthsynth.h
//
// mt32-pi - A baremetal MIDI synthesizer for Raspberry Pi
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
// Golem: MiniSynth Pi (R. Stange, GPL-3.0-or-later), a virtual analogue
// synthesizer, as a fourth engine. Its sound is in include/minisynth.
//

#ifndef _minisynthsynth_h
#define _minisynthsynth_h

#include <circle/types.h>

#include "minisynth/engine.h"
#include "synth/synthbase.h"

class CMiniSynthSynth : public CSynthBase
{
public:
	CMiniSynthSynth(unsigned int nSampleRate);
	virtual ~CMiniSynthSynth() override;

	// CSynthBase
	virtual bool Initialize() override;
	virtual void HandleMIDIShortMessage(u32 nMessage) override;
	virtual void HandleMIDISysExMessage(const u8* pData, size_t nSize) override;
	virtual bool IsActive() override { return m_bActive; }
	virtual void AllSoundOff() override;
	virtual void SetMasterVolume(u8 nVolume) override;
	virtual size_t Render(s16* pOutBuffer, size_t nFrames) override;
	virtual size_t Render(float* pOutBuffer, size_t nFrames) override;
	virtual void ReportStatus() const override;
	virtual void UpdateLCD(CLCD& LCD, unsigned int nTicks) override;

	// The patch playing (Program Change 0-47 on the patch's channel)
	unsigned GetPatch() const { return m_pEngine ? m_pEngine->GetProgram() : 0; }
	void SetPatch(unsigned nPatch);
	unsigned GetPatchCount() const { return MiniSynth::CEngine::Patches; }
	// The files read from SD:minisynth at start-up (patch0.txt to patch47.txt)
	unsigned GetPatchFiles() const { return m_nPatchFiles; }

private:
	void LoadPatches();

	MiniSynth::CEngine* m_pEngine;
	u8 m_nVolume;
	float m_nGain;
	unsigned m_nPatchFiles;
	volatile bool m_bActive;
	unsigned int m_nSilentFrames;
};

#endif
