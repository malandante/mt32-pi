//
// dx7synth.cpp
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

#include <circle/logger.h>
#include <circle/string.h>
#include <circle/util.h>
#include <fatfs/ff.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "config.h"
#include "dx7/engine.h"
#include "lcd/ui.h"
#include "synth/dx7synth.h"

LOGMODULE("dx7");

// Below this peak a rendered buffer counts as silence
constexpr float SilencePeak = 1.0f / 32768.0f;

const char CartridgeDirectory[] = "SD:dx7";

CDX7Synth::CDX7Synth(unsigned int nSampleRate)
	: CSynthBase(nSampleRate),
	  m_pEngine(nullptr),
	  m_nVolume(100),
	  m_nGain(1.0f),
	  m_bActive(false),
	  m_nSilentFrames(0)
{
}

CDX7Synth::~CDX7Synth()
{
	delete m_pEngine;
}

bool CDX7Synth::Initialize()
{
	const CConfig* const pConfig = CConfig::Get();

	int nVoices = pConfig->DX7Voices;
	if (nVoices < 1)
		nVoices = 1;
	else if (nVoices > static_cast<int>(DX7::MaxVoicesPerPart))
		nVoices = DX7::MaxVoicesPerPart;
	m_nGain = pConfig->DX7Gain;

	m_pEngine = new DX7::CEngine(nVoices, m_nSampleRate);
	if (!m_pEngine)
	{
		LOGERR("Out of memory");
		return false;
	}

	LoadCartridges();

	if (pConfig->DX7Cartridge > 0)
		m_pEngine->SetCartridgeAll(pConfig->DX7Cartridge);
	m_pEngine->SetProgramAll(pConfig->DX7Patch >= 0 && pConfig->DX7Patch < 128 ? pConfig->DX7Patch : 0);

	char Name[11];
	m_pEngine->GetVoiceName(0, Name);
	LOGNOTE("%d voices per channel, %u cartridge(s), cartridge %u, patch %u: %s", nVoices,
	        m_pEngine->GetCartridgeCount(), m_pEngine->GetCartridge(0), m_pEngine->GetProgram(0), Name);
	return true;
}

// The .syx files of SD:dx7 in name order (as MiniDexed's sysex folder, so its
// 000_name.syx files keep their numbers), up to 128
void CDX7Synth::LoadCartridges()
{
	static CString Paths[DX7::MaxCartridges];
	unsigned nFiles = 0;

	DIR Dir;
	FILINFO FileInfo;
	FRESULT Result = f_findfirst(&Dir, &FileInfo, CartridgeDirectory, "*");
	while (Result == FR_OK && *FileInfo.fname && nFiles < DX7::MaxCartridges)
	{
		const size_t nLength = strlen(FileInfo.fname);
		if (!(FileInfo.fattrib & (AM_DIR | AM_HID | AM_SYS)) && FileInfo.fname[0] != '.' && nLength > 4
		    && strcasecmp(FileInfo.fname + nLength - 4, ".syx") == 0)
			Paths[nFiles++].Format("%s/%s", CartridgeDirectory, FileInfo.fname);
		Result = f_findnext(&Dir, &FileInfo);
	}
	f_closedir(&Dir);

	for (unsigned i = 1; i < nFiles; ++i)
		for (unsigned j = i; j > 0 && strcasecmp(Paths[j - 1], Paths[j]) > 0; --j)
		{
			CString Swap = static_cast<const char*>(Paths[j]);
			Paths[j] = static_cast<const char*>(Paths[j - 1]);
			Paths[j - 1] = static_cast<const char*>(Swap);
		}

	static u8 Buffer[DX7::CartridgeDumpSize];
	for (unsigned i = 0; i < nFiles; ++i)
	{
		const char* const pPath = Paths[i];
		FIL File;
		if (f_open(&File, pPath, FA_READ) != FR_OK)
		{
			LOGWARN("Cannot open %s", pPath);
			continue;
		}

		const FSIZE_t nSize = f_size(&File);
		UINT nRead = 0;
		const bool bRead = nSize <= sizeof(Buffer) && f_read(&File, Buffer, nSize, &nRead) == FR_OK && nRead == nSize;
		f_close(&File);

		if (bRead && m_pEngine->AddCartridge(Buffer, nRead))
			LOGNOTE("Cartridge %u: %s", m_pEngine->GetCartridgeCount() - 1, pPath);
		else
			LOGWARN("%s is not a DX7 32-voice cartridge, left out", pPath);
	}
}

unsigned CDX7Synth::GetCartridge() const { return m_pEngine ? m_pEngine->GetCartridge(0) : 0; }
unsigned CDX7Synth::GetCartridgeCount() const { return m_pEngine ? m_pEngine->GetCartridgeCount() : 0; }
unsigned CDX7Synth::GetProgram() const { return m_pEngine ? m_pEngine->GetProgram(0) : 0; }

void CDX7Synth::SetCartridge(unsigned nCartridge)
{
	m_Lock.Acquire();
	m_pEngine->SetCartridgeAll(nCartridge);
	m_Lock.Release();
}

void CDX7Synth::SetProgram(unsigned nProgram)
{
	m_Lock.Acquire();
	m_pEngine->SetProgramAll(nProgram);
	m_Lock.Release();
}

void CDX7Synth::HandleMIDIShortMessage(u32 nMessage)
{
	m_Lock.Acquire();
	m_pEngine->ShortMessage(nMessage);
	m_Lock.Release();

	// Note On from silence: active straight away for the power-save logic
	if ((nMessage & 0xF0) == 0x90 && ((nMessage >> 16) & 0x7F))
		m_bActive = true;

	// Channel 1's voice on the display
	if ((nMessage & 0xFF) == 0xC0)
		ReportStatus();

	CSynthBase::HandleMIDIShortMessage(nMessage);
}

void CDX7Synth::HandleMIDISysExMessage(const u8* pData, size_t nSize)
{
	// GM System On (.golem reset, and play before each song): as a System
	// Reset, so nothing from the previous song is left; the voices stay
	const u8 GMSystemOn[] = {0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7};

	m_Lock.Acquire();
	if (nSize == sizeof(GMSystemOn) && memcmp(pData, GMSystemOn, nSize) == 0)
		m_pEngine->ShortMessage(0xFF);
	else
		m_pEngine->SysEx(pData, nSize);
	m_Lock.Release();
}

void CDX7Synth::AllSoundOff()
{
	m_Lock.Acquire();
	m_pEngine->AllSoundOff();
	m_Lock.Release();

	CSynthBase::AllSoundOff();
}

void CDX7Synth::SetMasterVolume(u8 nVolume)
{
	m_nVolume = nVolume;
}

size_t CDX7Synth::Render(float* pOutBuffer, size_t nFrames)
{
	m_Lock.Acquire();
	const float nPeak = m_pEngine->Render(pOutBuffer, nFrames, m_nGain * m_nVolume / 100.0f);
	m_Lock.Release();

	// Active until half a second of silence
	if (nPeak > SilencePeak)
	{
		m_nSilentFrames = 0;
		m_bActive = true;
	}
	else if (m_bActive)
	{
		m_nSilentFrames += nFrames;
		if (m_nSilentFrames > m_nSampleRate / 2)
			m_bActive = false;
	}

	return nFrames;
}

size_t CDX7Synth::Render(s16* pOutBuffer, size_t nFrames)
{
	// Not used by the audio task; through floats in small blocks
	float Buffer[256 * 2];
	size_t nDone = 0;
	while (nDone < nFrames)
	{
		size_t nBlock = nFrames - nDone;
		if (nBlock > 256)
			nBlock = 256;
		Render(Buffer, nBlock);
		for (size_t i = 0; i < nBlock * 2; ++i)
		{
			float nSample = Buffer[i];
			nSample = nSample > 1.0f ? 1.0f : nSample < -1.0f ? -1.0f : nSample;
			pOutBuffer[nDone * 2 + i] = static_cast<s16>(nSample * 32767.0f);
		}
		nDone += nBlock;
	}
	return nFrames;
}

void CDX7Synth::ReportStatus() const
{
	if (!m_pUI || !m_pEngine)
		return;

	char Name[11];
	m_pEngine->GetVoiceName(0, Name);
	char Text[32];
	snprintf(Text, sizeof(Text), "%02u:%03u %s", m_pEngine->GetCartridge(0), m_pEngine->GetProgram(0), Name);
	m_pUI->ShowSystemMessage(Text);
}

void CDX7Synth::UpdateLCD(CLCD& LCD, unsigned int nTicks)
{
	const u8 nBarHeight = LCD.Height();
	float ChannelLevels[16], PeakLevels[16];
	// No drum channel: channel 10 is a voice like the others
	m_MIDIMonitor.GetChannelLevels(nTicks, ChannelLevels, PeakLevels, 0);
	CUserInterface::DrawChannelLevels(LCD, nBarHeight, ChannelLevels, PeakLevels, 16, true);
}
