//
// minisynthsynth.cpp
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
#include <circle/util.h>
#include <fatfs/ff.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "lcd/ui.h"
#include "synth/minisynthsynth.h"

LOGMODULE("minisynth");

// Below this peak a rendered buffer counts as silence
constexpr float SilencePeak = 1.0f / 32768.0f;

// MiniSynth Pi's patch files, with its names: SD:minisynth/patch0.txt to
// patch47.txt. A patch file is a few hundred bytes.
const char PatchDirectory[] = "SD:minisynth";
constexpr FSIZE_t MaxPatchFileSize = 4096;

CMiniSynthSynth::CMiniSynthSynth(unsigned int nSampleRate)
	: CSynthBase(nSampleRate),
	  m_pEngine(nullptr),
	  m_nVolume(100),
	  m_nGain(1.0f),
	  m_nPatchFiles(0),
	  m_bActive(false),
	  m_nSilentFrames(0)
{
}

CMiniSynthSynth::~CMiniSynthSynth()
{
	delete m_pEngine;
}

bool CMiniSynthSynth::Initialize()
{
	const CConfig* const pConfig = CConfig::Get();

	int nVoices = pConfig->MiniSynthVoices;
	if (nVoices < 1)
		nVoices = 1;
	else if (nVoices > static_cast<int>(MiniSynth::CEngine::MaxVoices))
		nVoices = MiniSynth::CEngine::MaxVoices;
	m_nGain = pConfig->MiniSynthGain;

	// Its modules read the rate on every sample: set before any is made
	MiniSynth::SampleRate = m_nSampleRate;
	m_pEngine = new MiniSynth::CEngine(nVoices);
	if (!m_pEngine)
	{
		LOGERR("Out of memory");
		return false;
	}

	LoadPatches();

	const int nPatch = pConfig->MiniSynthPatch;
	m_pEngine->SetProgram(nPatch >= 0 && nPatch < static_cast<int>(GetPatchCount()) ? nPatch : 0);

	LOGNOTE("%d voices, %u patch file(s), patch %u: %s", nVoices, m_nPatchFiles, m_pEngine->GetProgram(),
	        m_pEngine->GetPatch(m_pEngine->GetProgram()).GetName());
	return true;
}

void CMiniSynthSynth::LoadPatches()
{
	static char Buffer[MaxPatchFileSize];

	for (unsigned nPatch = 0; nPatch < GetPatchCount(); ++nPatch)
	{
		char Path[64];
		snprintf(Path, sizeof(Path), "%s/patch%u.txt", PatchDirectory, nPatch);

		FIL File;
		if (f_open(&File, Path, FA_READ) != FR_OK)
			continue;

		const FSIZE_t nSize = f_size(&File);
		UINT nRead = 0;
		const bool bRead = nSize > 0 && nSize <= MaxPatchFileSize
		                   && f_read(&File, Buffer, nSize, &nRead) == FR_OK && nRead == nSize;
		f_close(&File);

		if (bRead && m_pEngine->GetPatch(nPatch).LoadText(Buffer, nRead))
			++m_nPatchFiles;
		else
			LOGWARN("Cannot read %s", Path);
	}
}

void CMiniSynthSynth::SetPatch(unsigned nPatch)
{
	if (!m_pEngine || nPatch >= GetPatchCount())
		return;

	m_Lock.Acquire();
	m_pEngine->SetProgram(nPatch);
	m_Lock.Release();
}

void CMiniSynthSynth::HandleMIDIShortMessage(u32 nMessage)
{
	const unsigned nBefore = GetPatch();

	m_Lock.Acquire();
	m_pEngine->ShortMessage(nMessage);
	m_Lock.Release();

	// Note On from silence: active straight away for the power-save logic
	if ((nMessage & 0xF0) == 0x90 && ((nMessage >> 16) & 0x7F))
		m_bActive = true;

	if (GetPatch() != nBefore)
		ReportStatus();

	CSynthBase::HandleMIDIShortMessage(nMessage);
}

void CMiniSynthSynth::HandleMIDISysExMessage(const u8* pData, size_t nSize)
{
	// GM System On (.golem reset, and play before each song): as a System
	// Reset, so nothing from the previous song is left
	const u8 GMSystemOn[] = {0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7};
	if (nSize == sizeof(GMSystemOn) && memcmp(pData, GMSystemOn, nSize) == 0)
	{
		m_Lock.Acquire();
		m_pEngine->ShortMessage(0xFF);
		m_Lock.Release();
	}
}

void CMiniSynthSynth::AllSoundOff()
{
	m_Lock.Acquire();
	m_pEngine->AllSoundOff();
	m_Lock.Release();

	CSynthBase::AllSoundOff();
}

void CMiniSynthSynth::SetMasterVolume(u8 nVolume)
{
	m_nVolume = nVolume;
}

size_t CMiniSynthSynth::Render(float* pOutBuffer, size_t nFrames)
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

size_t CMiniSynthSynth::Render(s16* pOutBuffer, size_t nFrames)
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
			pOutBuffer[nDone * 2 + i] = static_cast<s16>(Buffer[i] * 32767.0f);
		nDone += nBlock;
	}
	return nFrames;
}

void CMiniSynthSynth::ReportStatus() const
{
	if (!m_pUI || !m_pEngine)
		return;

	const unsigned nPatch = m_pEngine->GetProgram();
	const char* pName = m_pEngine->GetPatch(nPatch).GetName();
	char Text[32];
	snprintf(Text, sizeof(Text), "%02u %s", nPatch, *pName ? pName : "(default)");
	m_pUI->ShowSystemMessage(Text);
}

void CMiniSynthSynth::UpdateLCD(CLCD& LCD, unsigned int nTicks)
{
	const u8 nBarHeight = LCD.Height();
	float ChannelLevels[16], PeakLevels[16];
	m_MIDIMonitor.GetChannelLevels(nTicks, ChannelLevels, PeakLevels, 1 << 9);
	CUserInterface::DrawChannelLevels(LCD, nBarHeight, ChannelLevels, PeakLevels, 16, true);
}
