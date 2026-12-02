//
// engine.h
//
// The Yamaha DX7 sound as a Golem engine: Synth_Dexed (the music synthesizer
// for Android's FM core, through Dexed and MicroDexed; GPL-3.0) with a part
// per MIDI channel, DX7 cartridges and MIDI, without any operating system, so
// the firmware and the host tests share it.
//
// Copyright (C) 2026 malandante
//
// This file is part of mt32-pi (GPL-3.0-or-later).
//
// Sixteen parts, one per MIDI channel, each a Synth_Dexed instance with its
// own voice (the 155 DX7 voice parameters), volume, expression and pan. The
// cartridges are DX7 32-voice bulk dumps (4104 bytes, or the 4096 bytes of
// voices alone), numbered in the order the caller adds them.
//
// MIDI on each channel:
// - Program Change 0-127: voice 0-31 of the channel's cartridge and the three
//   after it (so a General MIDI file reaches four cartridges).
// - Bank Select (CC 0 and 32, MSB * 128 + LSB): the cartridge, from the next
//   Program Change on; cartridges that are not there are ignored.
// - CC 1 modulation wheel, 2 breath, 4 foot (pitch and amplitude, as MiniDexed),
//   7 volume, 10 pan, 11 expression, 64 sustain, 66 sostenuto, RPN 0 (pitch
//   bend range, 2 semitones by default), 120 All Sound Off, 121 Reset All
//   Controllers, 123 All Notes Off; channel pressure; pitch bend.
// - SysEx, Yamaha with the device number as the channel: a voice (163 bytes)
//   plays on that channel; a cartridge (4104 bytes) takes the place of the
//   channel's cartridge in memory; a voice parameter change (7 bytes) changes
//   that channel's voice.
// Voice data from files and SysEx is clamped to the DX7's ranges first:
// Synth_Dexed trusts it.
//
// Render: 64-frame blocks (Synth_Dexed's), any length to the caller. Parts
// with no voice sounding are skipped.
//

#ifndef _golem_dx7_engine_h
#define _golem_dx7_engine_h

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dexed.h"

namespace DX7
{

constexpr unsigned Parts = 16;
constexpr unsigned CartridgeVoices = 32;
constexpr unsigned VoiceSize = 155;	// unpacked, as Synth_Dexed and the voice SysEx
constexpr unsigned PackedVoiceSize = 128;
constexpr unsigned CartridgeSize = CartridgeVoices * PackedVoiceSize;	// 4096
constexpr unsigned CartridgeDumpSize = CartridgeSize + 8;			// 4104 with the SysEx
constexpr unsigned VoiceDumpSize = VoiceSize + 8;				// 163
constexpr unsigned MaxCartridges = 128;
constexpr unsigned MaxVoicesPerPart = 32;
constexpr unsigned BlockFrames = _N_;	// 64

// The largest value of each of the 155 voice parameters
inline uint8_t VoiceParameterMax(unsigned nParameter)
{
	static const uint8_t OperatorMax[21] = {99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
	                                        3,  3,  7,  3,  7,  99, 1,  31, 99, 14};
	static const uint8_t CommonMax[19] = {99, 99, 99, 99, 99, 99, 99, 99,	// pitch EG
	                                      31, 7,  1,			// algorithm, feedback, key sync
	                                      99, 99, 99, 99, 1, 5, 7,		// LFO
	                                      48};				// transpose
	if (nParameter < 126)
		return OperatorMax[nParameter % 21];
	if (nParameter < 145)
		return CommonMax[nParameter - 126];
	return 127;	// the name
}

// In the DX7's ranges, the name printable
inline void ClampVoice(uint8_t Voice[VoiceSize])
{
	for (unsigned i = 0; i < VoiceSize; ++i)
	{
		const uint8_t nMax = VoiceParameterMax(i);
		if (Voice[i] > nMax)
			Voice[i] = nMax;
		if (i >= 145 && Voice[i] < 32)
			Voice[i] = ' ';
	}
}

// The 4096 voice bytes of a cartridge file: a bulk dump (header checked, the
// checksum not: many files on the net have it wrong) or the bytes alone.
// nullptr if it is neither.
inline const uint8_t* CartridgeVoiceData(const uint8_t* pData, size_t nSize)
{
	if (nSize == CartridgeSize)
		return pData;
	if (nSize == CartridgeDumpSize && pData[0] == 0xF0 && pData[1] == 0x43 && (pData[2] & 0xF0) == 0x00
	    && pData[3] == 0x09 && pData[4] == 0x20 && pData[5] == 0x00 && pData[nSize - 1] == 0xF7)
		return pData + 6;
	return nullptr;
}

// One packed voice of a cartridge to the 155 parameters (the DX7's own packing)
inline void UnpackVoice(const uint8_t* pPacked, uint8_t Voice[VoiceSize])
{
	for (unsigned nOp = 0; nOp < 6; ++nOp)
	{
		const uint8_t* const p = pPacked + nOp * 17;
		uint8_t* const v = Voice + nOp * 21;
		memcpy(v, p, 11);	// EG rates and levels, break point, depths
		v[11] = p[11] & 0x03;
		v[12] = (p[11] >> 2) & 0x03;
		v[13] = p[12] & 0x07;
		v[14] = p[13] & 0x03;
		v[15] = (p[13] >> 2) & 0x07;
		v[16] = p[14];
		v[17] = p[15] & 0x01;
		v[18] = (p[15] >> 1) & 0x1F;
		v[19] = p[16];
		v[20] = (p[12] >> 3) & 0x0F;
	}
	memcpy(Voice + 126, pPacked + 102, 8);	// pitch EG
	Voice[134] = pPacked[110] & 0x1F;
	Voice[135] = pPacked[111] & 0x07;
	Voice[136] = (pPacked[111] >> 3) & 0x01;
	memcpy(Voice + 137, pPacked + 112, 4);	// LFO speed, delay, depths
	Voice[141] = pPacked[116] & 0x01;
	Voice[142] = (pPacked[116] >> 1) & 0x07;
	Voice[143] = (pPacked[116] >> 4) & 0x07;
	Voice[144] = pPacked[117];
	memcpy(Voice + 145, pPacked + 118, 10);
	ClampVoice(Voice);
}

// The DX7's INIT VOICE: one sine, operator 1 (Synth_Dexed's has the transpose
// two octaves up and the operators detuned)
inline void InitVoice(uint8_t Voice[VoiceSize])
{
	static const uint8_t Operator[21] = {99, 99, 99, 99, 99, 99, 99, 0, 39, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 7};
	for (unsigned nOp = 0; nOp < 6; ++nOp)
		memcpy(Voice + nOp * 21, Operator, 21);
	Voice[5 * 21 + 16] = 99;	// operator 1 (the last) output level
	static const uint8_t Common[19] = {99, 99, 99, 99, 50, 50, 50, 50, 0, 0, 1, 35, 0, 0, 0, 1, 0, 3, 24};
	memcpy(Voice + 126, Common, 19);
	memcpy(Voice + 145, "INIT VOICE", 10);
}

class CPart : public Dexed
{
public:
	CPart(uint8_t nVoices, uint32_t nSampleRate) : Dexed(nVoices, nSampleRate) {}
	using Dexed::getSamples;
	using Dexed::data;
};

class CEngine
{
public:
	CEngine(unsigned nVoicesPerPart, unsigned nSampleRate)
		: m_nCartridges(0),
		  m_nBlockPos(BlockFrames)
	{
		if (nVoicesPerPart < 1)
			nVoicesPerPart = 1;
		else if (nVoicesPerPart > MaxVoicesPerPart)
			nVoicesPerPart = MaxVoicesPerPart;

		for (unsigned i = 0; i < MaxCartridges; ++i)
			m_pCartridges[i] = nullptr;

		for (unsigned nPart = 0; nPart < Parts; ++nPart)
		{
			m_pParts[nPart] = new CPart(nVoicesPerPart, nSampleRate);
			m_pParts[nPart]->activate();
			m_State[nPart].nCartridge = 0;
			m_State[nPart].nProgram = 0;
			m_State[nPart].nBankSelect = 0;
		}

		Reset();
		SetProgramAll(0);
	}

	~CEngine()
	{
		for (unsigned nPart = 0; nPart < Parts; ++nPart)
			delete m_pParts[nPart];
		for (unsigned i = 0; i < m_nCartridges; ++i)
			delete[] m_pCartridges[i];
	}

	CEngine(const CEngine&) = delete;
	CEngine& operator=(const CEngine&) = delete;

	// A cartridge file's bytes; false if it is not one or there is no room.
	// The parts keep their voices until their next Program Change.
	bool AddCartridge(const uint8_t* pData, size_t nSize)
	{
		const uint8_t* const pVoices = CartridgeVoiceData(pData, nSize);
		if (!pVoices || m_nCartridges >= MaxCartridges)
			return false;

		uint8_t* const pCopy = new uint8_t[CartridgeSize];
		if (!pCopy)
			return false;
		memcpy(pCopy, pVoices, CartridgeSize);
		m_pCartridges[m_nCartridges++] = pCopy;
		return true;
	}

	unsigned GetCartridgeCount() const { return m_nCartridges; }

	// All channels: the cartridge (0-127) and the program (0-127, see above).
	// A cartridge that is not there changes nothing.
	void SetCartridgeAll(unsigned nCartridge)
	{
		if (nCartridge >= m_nCartridges)
			return;
		for (unsigned nPart = 0; nPart < Parts; ++nPart)
		{
			m_State[nPart].nCartridge = nCartridge;
			m_State[nPart].nBankSelect = nCartridge;
			LoadProgram(nPart, m_State[nPart].nProgram);
		}
	}

	void SetProgramAll(unsigned nProgram)
	{
		for (unsigned nPart = 0; nPart < Parts; ++nPart)
			LoadProgram(nPart, nProgram & 0x7F);
	}

	unsigned GetCartridge(unsigned nChannel) const { return m_State[nChannel & 0x0F].nCartridge; }
	unsigned GetProgram(unsigned nChannel) const { return m_State[nChannel & 0x0F].nProgram; }

	// The name of the channel's voice: 10 characters and the terminator
	void GetVoiceName(unsigned nChannel, char Name[11]) const
	{
		memcpy(Name, m_pParts[nChannel & 0x0F]->data + 145, 10);
		Name[10] = '\0';
	}

	void ShortMessage(uint32_t nMessage)
	{
		const uint8_t nStatus = nMessage & 0xFF;
		const uint8_t nData1 = (nMessage >> 8) & 0x7F;
		const uint8_t nData2 = (nMessage >> 16) & 0x7F;

		// System Reset
		if (nStatus == 0xFF)
		{
			AllSoundOff();
			Reset();
			return;
		}
		if (nStatus < 0x80 || nStatus >= 0xF0)
			return;

		const unsigned nPart = nStatus & 0x0F;
		CPart* const pPart = m_pParts[nPart];
		TPartState& State = m_State[nPart];

		switch (nStatus & 0xF0)
		{
			case 0x80:
				pPart->keyup(nData1);
				break;

			case 0x90:
				pPart->keydown(nData1, nData2);	// velocity 0: key up
				break;

			case 0xB0:
				ControlChange(nPart, nData1, nData2);
				break;

			case 0xC0:
				if (State.nBankSelect < m_nCartridges)
					State.nCartridge = State.nBankSelect;
				LoadProgram(nPart, nData1);
				break;

			case 0xD0:
				pPart->setAftertouch(nData1);
				pPart->ControllersRefresh();
				break;

			case 0xE0:
				pPart->setPitchbend(nData1, nData2);
				break;
		}
	}

	// Yamaha SysEx (F0 ... F7); others are ignored
	void SysEx(const uint8_t* pData, size_t nSize)
	{
		if (nSize < 7 || pData[0] != 0xF0 || pData[1] != 0x43 || pData[nSize - 1] != 0xF7)
			return;

		const unsigned nPart = pData[2] & 0x0F;
		const uint8_t nSubStatus = pData[2] & 0x70;
		CPart* const pPart = m_pParts[nPart];

		// Voice parameter change: F0 43 1n gg pp vv F7 (group 0, parameter
		// 0-155 split over gg's low bits and pp)
		if (nSubStatus == 0x10 && nSize == 7)
		{
			if ((pData[3] & 0x7C) != 0)
				return;	// function parameters, not the voice
			const unsigned nParameter = ((pData[3] & 0x03) << 7) | (pData[4] & 0x7F);
			if (nParameter >= VoiceSize)
				return;
			uint8_t nValue = pData[5] & 0x7F;
			if (nValue > VoiceParameterMax(nParameter))
				nValue = VoiceParameterMax(nParameter);
			if (nParameter >= 145 && nValue < 32)
				nValue = ' ';
			pPart->setVoiceDataElement(nParameter, nValue);
			return;
		}

		if (nSubStatus != 0x00)
			return;

		// One voice: F0 43 0n 00 01 1B <155> checksum F7
		if (nSize == VoiceDumpSize && pData[3] == 0x00 && pData[4] == 0x01 && pData[5] == 0x1B)
		{
			uint8_t Voice[VoiceSize];
			memcpy(Voice, pData + 6, VoiceSize);
			ClampVoice(Voice);
			pPart->loadVoiceParameters(Voice);
			return;
		}

		// A cartridge: the channel's, in memory, or the first if there is none
		const uint8_t* const pVoices = CartridgeVoiceData(pData, nSize);
		if (pVoices)
		{
			if (m_nCartridges == 0)
			{
				AddCartridge(pData, nSize);
				m_State[nPart].nCartridge = 0;
			}
			else
				memcpy(m_pCartridges[m_State[nPart].nCartridge], pVoices, CartridgeSize);
			LoadProgram(nPart, m_State[nPart].nProgram);
		}
	}

	void AllSoundOff()
	{
		for (unsigned nPart = 0; nPart < Parts; ++nPart)
			m_pParts[nPart]->panic();
	}

	// Controllers to their defaults on every channel; the voices stay
	void Reset()
	{
		for (unsigned nPart = 0; nPart < Parts; ++nPart)
		{
			CPart* const pPart = m_pParts[nPart];
			pPart->resetControllers();
			pPart->setPBController(2, 0);
			pPart->setMWController(99, 1, 0);
			pPart->setFCController(99, 1, 0);
			pPart->setBCController(99, 1, 0);
			pPart->setATController(99, 1, 0);
			pPart->setSustain(false);
			pPart->setSostenuto(false);
			pPart->ControllersRefresh();

			TPartState& State = m_State[nPart];
			State.nVolume = 100;
			State.nExpression = 127;
			State.nRPN = 0x3FFF;
			State.nBankSelect = State.nCartridge;
			SetPan(nPart, 64);
		}
	}

	// Whether any voice of a channel is sounding
	bool IsChannelSounding(unsigned nChannel) { return m_pParts[nChannel & 0x0F]->getNumNotesPlaying() > 0; }

	// Interleaved stereo, written (not added). Returns the peak.
	float Render(float* pOut, size_t nFrames, float nGain)
	{
		float nPeak = 0.0f;
		for (size_t i = 0; i < nFrames; ++i)
		{
			if (m_nBlockPos == BlockFrames)
			{
				RenderBlock();
				m_nBlockPos = 0;
			}

			const float L = m_Block[m_nBlockPos * 2] * nGain;
			const float R = m_Block[m_nBlockPos * 2 + 1] * nGain;
			++m_nBlockPos;
			pOut[i * 2] = L;
			pOut[i * 2 + 1] = R;
			const float A = fabsf(L) > fabsf(R) ? fabsf(L) : fabsf(R);
			if (A > nPeak)
				nPeak = A;
		}
		return nPeak;
	}

private:
	struct TPartState
	{
		unsigned nCartridge;
		unsigned nProgram;
		unsigned nBankSelect;	// MSB * 128 + LSB, taken at the next Program Change
		uint8_t nVolume;
		uint8_t nExpression;
		uint16_t nRPN;		// 14 bits; 0x3FFF none
		float nPanLeft;
		float nPanRight;
	};

	void LoadProgram(unsigned nPart, unsigned nProgram)
	{
		TPartState& State = m_State[nPart];
		State.nProgram = nProgram;

		uint8_t Voice[VoiceSize];
		if (m_nCartridges == 0)
			InitVoice(Voice);
		else
		{
			const unsigned nCartridge = (State.nCartridge + nProgram / CartridgeVoices) % m_nCartridges;
			UnpackVoice(m_pCartridges[nCartridge] + (nProgram % CartridgeVoices) * PackedVoiceSize, Voice);
		}
		m_pParts[nPart]->loadVoiceParameters(Voice);
	}

	void SetPan(unsigned nPart, uint8_t nPan)
	{
		// Constant power, as MiniDexed: the centre (64) 3 dB down on each side
		const float nPosition = nPan >= 64 ? 0.5f + (nPan - 64) / 126.0f : nPan / 128.0f;
		const float nAngle = nPosition * 1.5707963f;
		m_State[nPart].nPanLeft = cosf(nAngle);
		m_State[nPart].nPanRight = sinf(nAngle);
	}

	void ControlChange(unsigned nPart, uint8_t nController, uint8_t nValue)
	{
		CPart* const pPart = m_pParts[nPart];
		TPartState& State = m_State[nPart];

		switch (nController)
		{
			case 0:	State.nBankSelect = (nValue << 7) | (State.nBankSelect & 0x7F); break;
			case 32: State.nBankSelect = (State.nBankSelect & ~0x7Fu) | nValue; break;

			case 1: pPart->setModWheel(nValue); pPart->ControllersRefresh(); break;
			case 2: pPart->setBreathController(nValue); pPart->ControllersRefresh(); break;
			case 4: pPart->setFootController(nValue); pPart->ControllersRefresh(); break;

			case 7: State.nVolume = nValue; break;
			case 10: SetPan(nPart, nValue); break;
			case 11: State.nExpression = nValue; break;

			case 64: pPart->setSustain(nValue >= 64); break;
			case 66: pPart->setSostenuto(nValue >= 64); break;

			// RPN 0, pitch bend range (semitones, up to 12)
			case 101: State.nRPN = (nValue << 7) | (State.nRPN & 0x7F); break;
			case 100: State.nRPN = (State.nRPN & 0x3F80) | nValue; break;
			case 6:
				if (State.nRPN == 0)
				{
					pPart->setPitchbendRange(nValue > 12 ? 12 : nValue);
					pPart->ControllersRefresh();
				}
				break;

			case 120: pPart->panic(); break;

			case 121:
			{
				// Synth_Dexed's reset also zeroes the bend range: kept
				const uint8_t nRange = pPart->getPitchbendRange();
				pPart->resetControllers();
				pPart->setPBController(nRange, 0);
				pPart->setSustain(false);
				pPart->setSostenuto(false);
				pPart->ControllersRefresh();
				State.nExpression = 127;
				State.nRPN = 0x3FFF;
				break;
			}

			case 123:
				pPart->setSustain(false);
				pPart->setSostenuto(false);
				for (uint8_t nNote = 0; nNote < 128; ++nNote)
					pPart->keyup(nNote);
				break;
		}
	}

	void RenderBlock()
	{
		memset(m_Block, 0, sizeof(m_Block));

		for (unsigned nPart = 0; nPart < Parts; ++nPart)
		{
			CPart* const pPart = m_pParts[nPart];
			// Also lets go of the voices that have finished
			if (pPart->getNumNotesPlaying() == 0)
				continue;

			pPart->getSamples(m_Mono, BlockFrames);

			const TPartState& State = m_State[nPart];
			const float nLevel = (State.nVolume / 127.0f) * (State.nExpression / 127.0f);
			const float L = nLevel * State.nPanLeft;
			const float R = nLevel * State.nPanRight;
			for (unsigned i = 0; i < BlockFrames; ++i)
			{
				m_Block[i * 2] += m_Mono[i] * L;
				m_Block[i * 2 + 1] += m_Mono[i] * R;
			}
		}
	}

	CPart* m_pParts[Parts];
	TPartState m_State[Parts];
	uint8_t* m_pCartridges[MaxCartridges];
	unsigned m_nCartridges;

	float m_Mono[BlockFrames];
	float m_Block[BlockFrames * 2];
	unsigned m_nBlockPos;
};

} // namespace DX7

#endif
