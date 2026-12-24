//
// mt32synth.cpp
//
// mt32-pi - A baremetal MIDI synthesizer for Raspberry Pi
// Copyright (C) 2020-2023 Dale Whinham <daleyo@gmail.com>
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
#include <circle/timer.h>

#include "config.h"
#include "lcd/ui.h"
#include "synth/mt32synth.h"
#include "utility.h"

LOGMODULE("mt32synth");

constexpr size_t ROMOffsetVersionStringOld  = 0x4015;
constexpr size_t ROMOffsetVersionString1_07 = 0x4011;
constexpr size_t ROMOffsetVersionStringNew  = 0x2206;
constexpr u32 MemoryAddressMIDIChannels     = 0x4000D;
constexpr u32 MemoryAddressMasterVolume     = 0x40016;

// SysEx commands for setting MIDI channel assignment (no SysEx framing, just 3-byte address and 9 channel values)
const u8 CMT32Synth::StandardMIDIChannelsSysEx[] = { 0x10, 0x00, 0x0D, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09 };
const u8 CMT32Synth::AlternateMIDIChannelsSysEx[] = { 0x10, 0x00, 0x0D, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x09 };

CMT32Synth::CMT32Synth(unsigned nSampleRate, float nGain, float nReverbGain, TResamplerQuality ResamplerQuality)
	: CSynthBase(nSampleRate),

	  m_pSynth(nullptr),

	  m_nGain(nGain),
	  m_nReverbGain(nReverbGain),

	  m_ResamplerQuality(ResamplerQuality),
	  m_MIDIChannels(TMIDIChannels::Standard),
	  m_nMasterVolume(100),
	  m_bReversedStereo(false),
	  m_nReverbMode(0),
	  m_pSampleRateConverter(nullptr),

	  m_CurrentROMSet(TMT32ROMSet::Any),
	  m_pControlROMImage(nullptr),
	  m_pPCMROMImage(nullptr),

	  m_LCDTextBuffer{'\0'}
{
}

CMT32Synth::~CMT32Synth()
{
	if (m_pSynth)
		delete m_pSynth;

	if (m_pSampleRateConverter)
		delete m_pSampleRateConverter;
}

bool CMT32Synth::Initialize()
{
	if (!m_ROMManager.ScanROMs())
		return false;

	// Try to load user's preferred initial ROM set, otherwise fall back on first available
	TMT32ROMSet InitialROMSet = CConfig::Get()->MT32EmuROMSet;
	if (!m_ROMManager.HaveROMSet(InitialROMSet))
		InitialROMSet = TMT32ROMSet::Any;

	if (!m_ROMManager.GetROMSet(InitialROMSet, m_CurrentROMSet, m_pControlROMImage, m_pPCMROMImage))
		return false;

	m_pSynth = new MT32Emu::Synth(this);

	if (!m_pSynth->open(*m_pControlROMImage, *m_pPCMROMImage))
		return false;

	ApplyOutputGain();
	CreateConverter();

	return true;
}

// Munt renders at 32 kHz; the converter takes it to the output rate
void CMT32Synth::CreateConverter()
{
	if (m_pSampleRateConverter)
	{
		delete m_pSampleRateConverter;
		m_pSampleRateConverter = nullptr;
	}

	if (m_ResamplerQuality != TResamplerQuality::None)
	{
		auto quality = MT32Emu::SamplerateConversionQuality_GOOD;
		switch (m_ResamplerQuality)
		{
			case TResamplerQuality::Fastest:
				quality = MT32Emu::SamplerateConversionQuality_FASTEST;
				break;

			case TResamplerQuality::Fast:
				quality = MT32Emu::SamplerateConversionQuality_FAST;
				break;

			case TResamplerQuality::Good:
				quality = MT32Emu::SamplerateConversionQuality_GOOD;
				break;

			case TResamplerQuality::Best:
				quality = MT32Emu::SamplerateConversionQuality_BEST;
				break;

			default:
				break;
		}

		m_pSampleRateConverter = new MT32Emu::SampleRateConverter(*m_pSynth, m_nSampleRate, quality);
	}
}

void CMT32Synth::SetReversedStereo(bool bEnabled)
{
	m_bReversedStereo = bEnabled;
	m_pSynth->setReversedStereoEnabled(bEnabled);
}

void CMT32Synth::ReadMemory(u32 nAddress, size_t nSize, u8* pOut)
{
	// What the music has queued first (a write just before this read is in
	// the queue), under the render lock so the memory does not change halfway
	m_Lock.Acquire();
	m_pSynth->flushMIDIQueue();
	m_pSynth->readMemory(nAddress, static_cast<MT32Emu::Bit32u>(nSize), pOut);
	m_Lock.Release();
}

void CMT32Synth::SetGains(float nGain, float nReverbGain)
{
	m_nGain       = nGain;
	m_nReverbGain = nReverbGain;
	ApplyOutputGain();
}

bool CMT32Synth::SetResamplerQuality(TResamplerQuality Quality)
{
	if (Quality == TResamplerQuality::None && m_nSampleRate != MT32Emu::SAMPLE_RATE)
		return false;
	m_Lock.Acquire();
	m_ResamplerQuality = Quality;
	CreateConverter();
	m_Lock.Release();
	return true;
}

void CMT32Synth::SetReverbMode(u8 nMode)
{
	m_nReverbMode = nMode;
	m_Lock.Acquire();
	ApplyEngineSettings();
	m_Lock.Release();
}

// Settings Munt forgets when it is opened again (a ROM set change)
void CMT32Synth::ApplyEngineSettings()
{
	m_pSynth->setReversedStereoEnabled(m_bReversedStereo);
	if (m_nReverbMode == 0)
	{
		// Back to the music's own reverb: enabling it reads the system area
		m_pSynth->setReverbOverridden(false);
		m_pSynth->setReverbEnabled(true);
	}
	else
	{
		m_pSynth->setReverbOverridden(false);
		m_pSynth->setReverbEnabled(m_nReverbMode == 2);
		m_pSynth->setReverbOverridden(true);
	}
}

void CMT32Synth::HandleMIDIShortMessage(u32 nMessage)
{
	m_pSynth->playMsg(nMessage);

	// Update MIDI monitor
	CSynthBase::HandleMIDIShortMessage(nMessage);
}

// A Roland DT1 to the MT-32 starting at 09 00 00-0B 7F 7F. Munt takes 08 00 00
// to 0B 7F 7F as its timbre memory but writes 128 timbres further on, as for
// 08 (the user timbres), so these land past the end of its memory, over its
// copy of the factory settings: the next reset (every .golem play sends one)
// then reads a timbre far outside memory and the Pi stops (found in a host
// soak, 2026-12-25). An MT-32 has nothing there.
static bool IsUnmappedTimbreWrite(const u8* pData, size_t nSize)
{
	return nSize >= 10 && pData[0] == 0xF0 && pData[1] == 0x41 && pData[3] == 0x16 && pData[4] == 0x12 &&
	       pData[5] >= 0x09 && pData[5] <= 0x0B;
}

void CMT32Synth::HandleMIDISysExMessage(const u8* pData, size_t nSize)
{
	if (IsUnmappedTimbreWrite(pData, nSize))
	{
		LOGWARN("Ignored a DT1 to %02X %02X %02X, outside the MT-32's memory", pData[5], pData[6], pData[7]);
		return;
	}

	// Munt cuts its reverb tail at the reset: fade it out first (a click
	// otherwise, louder with the loudness gain)
	const bool bReset = IsResetSysEx(pData, nSize);
	if (bReset)
		FadeOutAndWait();

	m_pSynth->playSysex(pData, nSize);

	// The reset restores the factory channels; queue the kept ones right
	// behind it so the notes that follow already use them. A song (or game)
	// that writes the channel assignment itself, as Sierra and LucasArts
	// drivers do, gets the alternate map back right after it too.
	if (bReset ||
	    (m_MIDIChannels == TMIDIChannels::Alternate && WritesMIDIChannels(pData, nSize)))
		QueueKeptSettings();

	if (bReset)
		FadeIn();
}

// Roland DT1 to the MT-32 whose data covers part of the MIDI channel
// assignment (system area 10 00 0D-15)
bool CMT32Synth::WritesMIDIChannels(const u8* pData, size_t nSize)
{
	if (nSize < 11 || pData[1] != 0x41 || (pData[2] & 0xF0) != 0x10 || pData[3] != 0x16 || pData[4] != 0x12)
		return false;

	const u32 nStart  = pData[5] << 14 | pData[6] << 7 | pData[7];
	const u32 nLength = nSize - 10;	// F0 41 dd 16 12 a a a ... sum F7
	const u32 nFirst  = 0x10 << 14 | 0x0D;
	const u32 nLast   = 0x10 << 14 | 0x15;
	return nStart <= nLast && nStart + nLength > nFirst;
}

// The master volume (buttons, encoder, Golem SET_PARAMETER) scales the output,
// so a song's own MT-32 master volume SysEx cannot undo it
void CMT32Synth::ApplyOutputGain()
{
	const float nScale = m_nMasterVolume / 100.0f;
	m_pSynth->setOutputGain(m_nGain * nScale);
	m_pSynth->setReverbOutputGain(m_nReverbGain * nScale);
}

// Roland DT1 to the MT-32 reset area: F0 41 dd 16 12 7F ...
bool CMT32Synth::IsResetSysEx(const u8* pData, size_t nSize)
{
	return nSize >= 7 &&
	       pData[1] == 0x41 &&
	       (pData[2] & 0xF0) == 0x10 &&
	       pData[3] == 0x16 &&
	       pData[4] == 0x12 &&
	       pData[5] == 0x7F;
}

// Written straight away: after open() or a host setting
void CMT32Synth::ApplyKeptSettings()
{
	if (m_MIDIChannels == TMIDIChannels::Alternate)
		m_pSynth->writeSysex(0x10, AlternateMIDIChannelsSysEx, sizeof(AlternateMIDIChannelsSysEx));
}

// Queued: in order with the MIDI stream, behind a reset
void CMT32Synth::QueueKeptSettings()
{
	if (m_MIDIChannels == TMIDIChannels::Alternate)
		QueueRolandWrite(AlternateMIDIChannelsSysEx, sizeof(AlternateMIDIChannelsSysEx));
}

void CMT32Synth::QueueRolandWrite(const u8* pAddressAndData, size_t nSize)
{
	u8 Message[24];	// the channel map is 3 + 9 bytes: 19 with the frame
	if (nSize + 7 > sizeof(Message))
		return;

	size_t n = 0;
	u8 nSum = 0;
	Message[n++] = 0xF0;
	Message[n++] = 0x41;
	Message[n++] = 0x10;
	Message[n++] = 0x16;
	Message[n++] = 0x12;
	for (size_t i = 0; i < nSize; ++i)
	{
		Message[n++] = pAddressAndData[i];
		nSum += pAddressAndData[i];
	}
	Message[n++] = (128 - (nSum & 0x7F)) & 0x7F;
	Message[n++] = 0xF7;

	m_pSynth->playSysex(Message, n);
}

void CMT32Synth::AllSoundOff()
{
	// Stop all sound immediately; mt32emu treats CC 0x7C like "All Sound Off", ignoring pedal
	for (uint8_t i = 0; i < 8; ++i)
		m_pSynth->playMsgOnPart(i, 0x0B, 0x7C, 0);

	// Reset MIDI monitor
	CSynthBase::AllSoundOff();
}

void CMT32Synth::SetMasterVolume(u8 nVolume)
{
	m_nMasterVolume = nVolume;
	ApplyOutputGain();
}

size_t CMT32Synth::Render(s16* pOutBuffer, size_t nFrames)
{
	m_Lock.Acquire();
	if (m_pSampleRateConverter)
		m_pSampleRateConverter->getOutputSamples(pOutBuffer, nFrames);
	else
		m_pSynth->render(pOutBuffer, nFrames);
	m_Lock.Release();

	return nFrames;
}

size_t CMT32Synth::Render(float* pOutBuffer, size_t nFrames)
{
	m_Lock.Acquire();
	if (m_pSampleRateConverter)
		m_pSampleRateConverter->getOutputSamples(pOutBuffer, nFrames);
	else
		m_pSynth->render(pOutBuffer, nFrames);
	m_Lock.Release();

	return nFrames;
}

void CMT32Synth::ReportStatus() const
{
	if (m_pUI)
		m_pUI->ShowSystemMessage(GetControlROMName());
}

void CMT32Synth::UpdateLCD(CLCD& LCD, unsigned int nTicks)
{
	bool bNarrowPartStateText = false;

	const u8 nWidth = LCD.Width();
	const u8 nHeight = LCD.Height();
	u8 nStatusRow, nBarHeight;

	if (LCD.GetType() == CLCD::TType::Character)
	{
		nStatusRow = nHeight - 1;
		nBarHeight = nHeight - 1;

		// For 16-character wide LCDs
		if (nWidth < 20)
			bNarrowPartStateText = true;
	}
	else
	{
		nStatusRow = nHeight / 16 - 1;
		nBarHeight = nHeight - 16;
	}

	float PartLevels[9], PartPeaks[9];
	GetPartLevels(nTicks, PartLevels, PartPeaks);
	CUserInterface::DrawChannelLevels(LCD, nBarHeight, PartLevels, PartPeaks, 9, false);

	m_pSynth->getDisplayState(m_LCDTextBuffer, bNarrowPartStateText);

	// Remap active part indicator character
	for (size_t i = 0; i < Utility::ArraySize(m_LCDTextBuffer) - 1; ++i)
		if (m_LCDTextBuffer[i] == 1)
			m_LCDTextBuffer[i] = '\xFF';

	LCD.Print(m_LCDTextBuffer, 0, nStatusRow, true, false);
}

void CMT32Synth::SetMIDIChannels(TMIDIChannels Channels)
{
	m_MIDIChannels = Channels;
	if (Channels == TMIDIChannels::Standard)
		m_pSynth->writeSysex(0x10, StandardMIDIChannelsSysEx, sizeof(StandardMIDIChannelsSysEx));
	else
		m_pSynth->writeSysex(0x10, AlternateMIDIChannelsSysEx, sizeof(AlternateMIDIChannelsSysEx));
}

bool CMT32Synth::SwitchROMSet(TMT32ROMSet ROMSet)
{
	const MT32Emu::ROMImage* pControlROMImage;
	const MT32Emu::ROMImage* pPCMROMImage;

	// Is this ROM set already active?
	if (ROMSet == m_CurrentROMSet)
	{
		if (m_pUI)
			m_pUI->ShowSystemMessage("Already selected!");
		return false;
	}

	// Get ROM set if available
	if (!m_ROMManager.GetROMSet(ROMSet, m_CurrentROMSet, pControlROMImage, pPCMROMImage))
	{
		if (m_pUI)
			m_pUI->ShowSystemMessage("ROM set not avail!");
		return false;
	}

	// Reopen synth with new ROMs
	m_Lock.Acquire();
	m_pSynth->close();
	assert(m_pSynth->open(*pControlROMImage, *pPCMROMImage));
	ApplyOutputGain();
	ApplyEngineSettings();
	ApplyKeptSettings();
	m_Lock.Release();

	m_pControlROMImage = pControlROMImage;
	m_pPCMROMImage     = pPCMROMImage;

	return true;
}

TMT32ROMSet CMT32Synth::GetROMSet() const
{
	return m_CurrentROMSet;
}

bool CMT32Synth::NextROMSet()
{
	const u8 nCurrentROMSetIndex = static_cast<u8>(m_CurrentROMSet);
	u8 nNextROMSetIndex = (static_cast<u8>(m_CurrentROMSet) + 1) % 3;

	// Find the next available ROM set
	while (nNextROMSetIndex != nCurrentROMSetIndex && !m_ROMManager.HaveROMSet(static_cast<TMT32ROMSet>(nNextROMSetIndex)))
		nNextROMSetIndex = (nNextROMSetIndex + 1) % 3;

	if (nNextROMSetIndex == nCurrentROMSetIndex)
	{
		if (m_pUI)
			m_pUI->ShowSystemMessage("No other ROM sets!");
		return false;
	}

	return SwitchROMSet(static_cast<TMT32ROMSet>(nNextROMSetIndex));
}

const char* CMT32Synth::GetControlROMName() const
{
	// +5 to skip 'ctrl_'
	const char* pShortName = m_pControlROMImage->getROMInfo()->shortName + 5;
	const MT32Emu::Bit8u* pROMData = m_pControlROMImage->getFile()->getData();
	size_t nOffset;

	// Find version strings from ROMs
	// FIXME: Missing offset for CM-32LN ROM
	if (strstr(pShortName, "cm32l") || strstr(pShortName, "2_04") || strstr(pShortName, "2_06") || strstr(pShortName, "2_07"))
		nOffset = ROMOffsetVersionStringNew;
	else if (strstr(pShortName, "1_07") || strstr(pShortName, "bluer"))
		nOffset = ROMOffsetVersionString1_07;
	else
		nOffset = ROMOffsetVersionStringOld;

	return reinterpret_cast<const char*>(pROMData + nOffset);
}

u8 CMT32Synth::GetMasterVolume() const
{
	u8 nVolume;
	m_pSynth->readMemory(MemoryAddressMasterVolume, 1, &nVolume);
	return nVolume;
}

void CMT32Synth::GetPartLevels(unsigned int nTicks, float PartLevels[9], float PartPeaks[9])
{
	float ChannelLevels[16], ChannelPeaks[16];
	u8 MIDIChannelPartMap[9];
	u16 nPercussionMask;

	// Find which MIDI channels each MT-32 part is mapped to and identify percussion channel
	m_pSynth->readMemory(MemoryAddressMIDIChannels, 9, MIDIChannelPartMap);
	nPercussionMask = 1 << MIDIChannelPartMap[8];

	// Map channel levels to part levels
	m_MIDIMonitor.GetChannelLevels(nTicks, ChannelLevels, ChannelPeaks, nPercussionMask);
	for (u8 nPart = 0; nPart < 9; ++nPart)
	{
		const u8 nChannel = MIDIChannelPartMap[nPart];
		PartLevels[nPart] = ChannelLevels[nChannel];
		PartPeaks[nPart] = ChannelPeaks[nChannel];
	}
}

bool CMT32Synth::onMIDIQueueOverflow()
{
	LOGERR("MIDI queue overflow");
	return false;
}

void CMT32Synth::printDebug(const char* pFmt, va_list pList)
{
	//LOGDBG(pFmt, pList);
}

void CMT32Synth::showLCDMessage(const char* pMessage)
{
	LOGNOTE("LCD: %s", pMessage);
}

void CMT32Synth::onDeviceReset()
{
	LOGDBG("MT-32 reset");
	m_MIDIMonitor.AllNotesOff();
	m_MIDIMonitor.ResetControllers(false);
}
