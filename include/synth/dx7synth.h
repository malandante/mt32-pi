//
// dx7synth.h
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
// Golem: a Yamaha DX7 (Synth_Dexed, GPL-3.0) as the fifth engine, a part per
// MIDI channel. Its sound is in include/dx7/engine.h; the cartridges are the
// .syx files in SD:dx7 (32-voice bulk dumps), in name order.
//

#ifndef _dx7synth_h
#define _dx7synth_h

#include <circle/types.h>

#include "synth/synthbase.h"

// Not here: its header needs Synth_Dexed's include paths
namespace DX7
{
class CEngine;
}

class CDX7Synth : public CSynthBase
{
public:
	CDX7Synth(unsigned int nSampleRate);
	virtual ~CDX7Synth() override;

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

	// Channel 1's; the setters change all 16 channels. Program 0-127: voice
	// 0-31 of the cartridge and the three after it. A cartridge that is not
	// there changes nothing.
	unsigned GetCartridge() const;
	void SetCartridge(unsigned nCartridge);
	unsigned GetCartridgeCount() const;
	unsigned GetProgram() const;
	void SetProgram(unsigned nProgram);

private:
	void LoadCartridges();

	DX7::CEngine* m_pEngine;
	u8 m_nVolume;
	float m_nGain;
	volatile bool m_bActive;
	unsigned int m_nSilentFrames;
};

#endif
