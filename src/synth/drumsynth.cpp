//
// drumsynth.cpp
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
#include "drums/engine.h"
#include "lcd/ui.h"
#include "synth/drumsynth.h"

LOGMODULE("drums");

// Below this peak a rendered buffer counts as silence
constexpr float SilencePeak = 1.0f / 32768.0f;

const char KitDirectory[] = "SD:drums";
constexpr FSIZE_t MaxFileSize = 8 * 1024 * 1024;	// one sample file
constexpr unsigned MaxSeconds = 10;			// one sample, after decoding
// Circle's allocator keeps freed blocks for reuse up to 512 KB; a bigger one
// is lost when freed, so the files over it share one buffer
constexpr FSIZE_t LargeFileSize = 512 * 1024;

CDrumSynth::CDrumSynth(unsigned int nSampleRate)
	: CSynthBase(nSampleRate),
	  m_pEngine(nullptr),
	  m_pLargeFileBuffer(nullptr),
	  m_nVolume(100),
	  m_nGain(0.6f),
	  m_bActive(false),
	  m_nSilentFrames(0)
{
}

CDrumSynth::~CDrumSynth()
{
	delete m_pEngine;
}

bool CDrumSynth::Initialize()
{
	const CConfig* const pConfig = CConfig::Get();
	m_nGain = pConfig->DrumsGain;

	// Kit 0 is made here, by synthesis
	m_pEngine = new Drums::CEngine(pConfig->DrumsVoices, m_nSampleRate);
	if (!m_pEngine)
	{
		LOGERR("Out of memory");
		return false;
	}

	LoadKits();

	if (pConfig->DrumsKit > 0)
		m_pEngine->SetKitAll(pConfig->DrumsKit);

	LOGNOTE("%u kit(s), %u KB of samples, kit %u: %s", m_pEngine->GetKitCount(),
	        static_cast<unsigned>(m_pEngine->GetBytes() / 1024), GetKit(), m_pEngine->GetKitName(GetKit()));
	return true;
}

// The folders of SD:drums in name order, kits 1 onwards, while they fit in
// [drums] memory
void CDrumSynth::LoadKits()
{
	static CString Folders[Drums::MaxKits];
	unsigned nFolders = 0;

	DIR Dir;
	FILINFO FileInfo;
	FRESULT Result = f_findfirst(&Dir, &FileInfo, KitDirectory, "*");
	while (Result == FR_OK && *FileInfo.fname && nFolders < Drums::MaxKits - 1)
	{
		if ((FileInfo.fattrib & AM_DIR) && !(FileInfo.fattrib & (AM_HID | AM_SYS)) && FileInfo.fname[0] != '.')
			Folders[nFolders++] = FileInfo.fname;
		Result = f_findnext(&Dir, &FileInfo);
	}
	f_closedir(&Dir);

	for (unsigned i = 1; i < nFolders; ++i)
		for (unsigned j = i; j > 0 && strcasecmp(Folders[j - 1], Folders[j]) > 0; --j)
		{
			CString Swap = static_cast<const char*>(Folders[j]);
			Folders[j] = static_cast<const char*>(Folders[j - 1]);
			Folders[j - 1] = static_cast<const char*>(Swap);
		}

	int nMemory = CConfig::Get()->DrumsMemory;
	if (nMemory < 1)
		nMemory = 1;
	const size_t nMaxBytes = static_cast<size_t>(nMemory) * 1024 * 1024;

	for (unsigned i = 0; i < nFolders; ++i)
	{
		CString Path;
		Path.Format("%s/%s", KitDirectory, static_cast<const char*>(Folders[i]));
		const unsigned nNotes = LoadKit(Path, Folders[i], nMaxBytes);
		if (nNotes)
			LOGNOTE("Kit %u: %s, %u note(s)", m_pEngine->GetKitCount() - 1, static_cast<const char*>(Path), nNotes);
		else
			LOGWARN("%s: no sample read, left out", static_cast<const char*>(Path));
		if (m_pEngine->GetBytes() >= nMaxBytes)
		{
			LOGWARN("[drums] memory (%d MB) full: no more kits", nMemory);
			break;
		}
	}

	delete[] m_pLargeFileBuffer;
	m_pLargeFileBuffer = nullptr;
}

// One folder: the WAV files whose names start with a note number. The
// number of notes read; the kit is added only if there is at least one.
unsigned CDrumSynth::LoadKit(const char* pFolder, const char* pName, size_t nMaxBytes)
{
	int nKit = -1;
	unsigned nNotes = 0;

	DIR Dir;
	FILINFO FileInfo;
	FRESULT Result = f_findfirst(&Dir, &FileInfo, pFolder, "*");
	while (Result == FR_OK && *FileInfo.fname)
	{
		const int nNote = Drums::NoteFromFileName(FileInfo.fname);
		if (nNote >= 0 && !(FileInfo.fattrib & (AM_DIR | AM_HID | AM_SYS)))
		{
			CString Path;
			Path.Format("%s/%s", pFolder, FileInfo.fname);

			bool bOk = false;
			FIL File;
			const FSIZE_t nSize = FileInfo.fsize;
			if (nSize > 0 && nSize <= MaxFileSize && m_pEngine->GetBytes() + nSize / 2 < nMaxBytes
			    && f_open(&File, Path, FA_READ) == FR_OK)
			{
				const bool bLarge = nSize > LargeFileSize;
				if (bLarge && !m_pLargeFileBuffer)
					m_pLargeFileBuffer = new u8[MaxFileSize];
				u8* const pBuffer = bLarge ? m_pLargeFileBuffer : new u8[nSize];
				UINT nRead = 0;
				if (pBuffer && f_read(&File, pBuffer, nSize, &nRead) == FR_OK && nRead == nSize)
				{
					int16_t* pData = nullptr;
					uint32_t nFrames = 0;
					uint8_t nChannels = 0;
					if (Drums::DecodeWAV(pBuffer, nSize, m_nSampleRate, MaxSeconds * m_nSampleRate, &pData, &nFrames,
					                     &nChannels))
					{
						if (nKit < 0)
							nKit = m_pEngine->AddKit(pName);
						m_pEngine->SetSample(nKit, nNote, pData, nFrames, nChannels);
						bOk = nKit >= 0;
					}
				}
				if (!bLarge)
					delete[] pBuffer;
				f_close(&File);
			}

			if (bOk)
				++nNotes;
			else
				LOGWARN("%s not read (not a PCM WAV, too big, or memory full)", static_cast<const char*>(Path));
		}
		Result = f_findnext(&Dir, &FileInfo);
	}
	f_closedir(&Dir);

	return nNotes;
}

unsigned CDrumSynth::GetKit() const { return m_pEngine ? m_pEngine->GetKit(9) : 0; }
unsigned CDrumSynth::GetKitCount() const { return m_pEngine ? m_pEngine->GetKitCount() : 0; }

void CDrumSynth::SetKit(unsigned nKit)
{
	m_Lock.Acquire();
	m_pEngine->SetKitAll(nKit);
	m_Lock.Release();
}

void CDrumSynth::HandleMIDIShortMessage(u32 nMessage)
{
	m_Lock.Acquire();
	m_pEngine->ShortMessage(nMessage);
	m_Lock.Release();

	// Note On from silence: active straight away for the power-save logic
	if ((nMessage & 0xF0) == 0x90 && ((nMessage >> 16) & 0x7F))
		m_bActive = true;

	// Channel 10's kit on the display
	if ((nMessage & 0xFF) == 0xC9)
		ReportStatus();

	CSynthBase::HandleMIDIShortMessage(nMessage);
}

void CDrumSynth::HandleMIDISysExMessage(const u8* pData, size_t nSize)
{
	// GM System On (.golem reset, and play before each song): as a System
	// Reset; the kits stay
	const u8 GMSystemOn[] = {0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7};
	if (nSize == sizeof(GMSystemOn) && memcmp(pData, GMSystemOn, nSize) == 0)
	{
		m_Lock.Acquire();
		m_pEngine->ShortMessage(0xFF);
		m_Lock.Release();
	}
}

void CDrumSynth::AllSoundOff()
{
	m_Lock.Acquire();
	m_pEngine->AllSoundOff();
	m_Lock.Release();

	CSynthBase::AllSoundOff();
}

void CDrumSynth::SetMasterVolume(u8 nVolume)
{
	m_nVolume = nVolume;
}

size_t CDrumSynth::Render(float* pOutBuffer, size_t nFrames)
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

size_t CDrumSynth::Render(s16* pOutBuffer, size_t nFrames)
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

void CDrumSynth::ReportStatus() const
{
	if (!m_pUI || !m_pEngine)
		return;

	char Text[32];
	snprintf(Text, sizeof(Text), "Kit %02u %s", GetKit(), m_pEngine->GetKitName(GetKit()));
	m_pUI->ShowSystemMessage(Text);
}

void CDrumSynth::UpdateLCD(CLCD& LCD, unsigned int nTicks)
{
	const u8 nBarHeight = LCD.Height();
	float ChannelLevels[16], PeakLevels[16];
	// Every channel as percussion: one-shots, no held notes
	m_MIDIMonitor.GetChannelLevels(nTicks, ChannelLevels, PeakLevels, 0xFFFF);
	CUserInterface::DrawChannelLevels(LCD, nBarHeight, ChannelLevels, PeakLevels, 16, true);
}
