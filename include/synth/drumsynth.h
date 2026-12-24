//
// drumsynth.h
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
// Golem: a drum machine as the sixth engine. Its sound is in
// include/drums/engine.h; kit 0 is its own, made at start-up, and the folders
// of SD:drums are kits 1 onwards, in name order: a WAV file per note, its name
// starting with the note's number ("36_kick.wav").
//

#ifndef _drumsynth_h
#define _drumsynth_h

#include <circle/types.h>

#include "synth/synthbase.h"

namespace Drums
{
class CEngine;
}

class CDrumSynth : public CSynthBase
{
public:
	CDrumSynth(unsigned int nSampleRate);
	virtual ~CDrumSynth() override;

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

	// Channel 10's kit; SetKit changes all 16 channels (a kit that is not
	// there changes nothing)
	unsigned GetKit() const;
	void SetKit(unsigned nKit);
	unsigned GetKitCount() const;

private:
	void LoadKits();
	unsigned LoadKit(const char* pFolder, const char* pName, size_t nMaxBytes);

	Drums::CEngine* m_pEngine;
	u8* m_pLargeFileBuffer;	// while the kits load: one buffer for the files over 512 KB
	u8 m_nVolume;
	float m_nGain;
	volatile bool m_bActive;
	unsigned int m_nSilentFrames;
};

#endif
