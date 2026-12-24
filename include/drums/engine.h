//
// engine.h
//
// Golem's drum machine: one-shot samples played by MIDI note, General MIDI's
// drum map, without any operating system, so the firmware and the host
// tests share it.
//
// Copyright (C) 2026 malandante
//
// This file is part of mt32-pi (GPL-3.0-or-later).
//
// Kits: kit 0 is Golem's own (include/drums/analogue.h), made at start-up;
// the caller adds the others, a sample per note (WAV files decoded by
// DecodeWAV). A note a kit lacks plays kit 0's.
//
// MIDI on every channel it receives (the mixer chooses which):
// - Note On: the note's sound from the start, louder with the velocity
//   (squared, as General MIDI's volume). Note Off does nothing: one-shots.
//   The same note again on the channel fades the previous one out (5 ms);
//   closed and pedal hi-hat (42, 44) cut the open one (46).
// - Program Change: the channel's kit, if there is one with that number.
// - CC 7 volume, 10 pan (added to each note's own place), 11 expression,
//   120 All Sound Off, 121 Reset All Controllers.
//

#ifndef _golem_drums_engine_h
#define _golem_drums_engine_h

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "drums/analogue.h"

namespace Drums
{

constexpr unsigned Notes = 128;
constexpr unsigned MaxKits = 32;
constexpr unsigned MaxVoices = 64;
constexpr unsigned KitNameSize = 24;

struct TSample
{
	int16_t* pData = nullptr;	// interleaved when stereo
	uint32_t nFrames = 0;
	uint8_t nChannels = 0;	// 0: none
};

// The note a kit file is for: the number its name starts with ("36_kick.wav",
// "36.wav"), 0-127, and a .wav name. -1 otherwise.
inline int NoteFromFileName(const char* pName)
{
	int nNote = 0, nDigits = 0;
	const char* p = pName;
	while (*p >= '0' && *p <= '9')
	{
		nNote = nNote * 10 + (*p++ - '0');
		if (++nDigits > 3)
			return -1;
	}
	const size_t nLength = strlen(pName);
	if (!nDigits || nNote > 127 || nLength < 4)
		return -1;
	const char* const e = pName + nLength - 4;
	if (e[0] != '.' || (e[1] | 0x20) != 'w' || (e[2] | 0x20) != 'a' || (e[3] | 0x20) != 'v')
		return -1;
	return nNote;
}

// A WAV file (PCM 8, 16, 24 or 32 bits, or 32-bit float; mono or stereo; any
// rate) to 16-bit samples at nRate, resampled linearly. Allocates *ppOut with
// new[]; false if the file is not one it reads. At most nMaxFrames frames.
inline bool DecodeWAV(const uint8_t* pFile, size_t nSize, unsigned nRate, uint32_t nMaxFrames, int16_t** ppOut,
                      uint32_t* pFrames, uint8_t* pChannels)
{
	auto U16 = [](const uint8_t* p) { return static_cast<uint32_t>(p[0] | (p[1] << 8)); };
	auto U32 = [](const uint8_t* p) { return static_cast<uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16)) | (static_cast<uint32_t>(p[3]) << 24); };

	if (nSize < 12 || memcmp(pFile, "RIFF", 4) != 0 || memcmp(pFile + 8, "WAVE", 4) != 0)
		return false;

	unsigned nFormat = 0, nChannels = 0, nBits = 0;
	uint32_t nFileRate = 0;
	const uint8_t* pData = nullptr;
	size_t nDataSize = 0;
	for (size_t nPos = 12; nPos + 8 <= nSize;)
	{
		const uint8_t* const pChunk = pFile + nPos;
		const size_t nChunkSize = U32(pChunk + 4);
		const size_t nBody = nSize - nPos - 8;
		if (memcmp(pChunk, "fmt ", 4) == 0 && nChunkSize >= 16 && nChunkSize <= nBody)
		{
			nFormat = U16(pChunk + 8);
			nChannels = U16(pChunk + 10);
			nFileRate = U32(pChunk + 12);
			nBits = U16(pChunk + 22);
			if (nFormat == 0xFFFE && nChunkSize >= 40)	// extensible: its sub-format
				nFormat = U16(pChunk + 32);
		}
		else if (memcmp(pChunk, "data", 4) == 0)
		{
			pData = pChunk + 8;
			nDataSize = nChunkSize <= nBody ? nChunkSize : nBody;	// cut short: what there is
		}
		nPos += 8 + nChunkSize + (nChunkSize & 1);
	}

	const bool bPCM = nFormat == 1 && (nBits == 8 || nBits == 16 || nBits == 24 || nBits == 32);
	const bool bFloat = nFormat == 3 && nBits == 32;
	if (!pData || (!bPCM && !bFloat) || nChannels < 1 || nChannels > 2 || nFileRate < 1000 || nFileRate > 384000)
		return false;

	const unsigned nBytes = nBits / 8;
	const uint32_t nInFrames = static_cast<uint32_t>(nDataSize / (nBytes * nChannels));
	if (nInFrames == 0)
		return false;

	auto Sample = [&](uint32_t nFrame, unsigned nChannel) -> float {
		const uint8_t* p = pData + (static_cast<size_t>(nFrame) * nChannels + nChannel) * nBytes;
		switch (nBits)
		{
			case 8: return (p[0] - 128) / 128.0f;
			case 16: return static_cast<int16_t>(U16(p)) / 32768.0f;
			case 24: return static_cast<int32_t>((static_cast<uint32_t>(p[2]) << 24) | (p[1] << 16) | (p[0] << 8)) / 2147483648.0f;
			default:
				if (bFloat)
				{
					float f;
					memcpy(&f, p, 4);
					return f != f ? 0.0f : f;	// NaN: silence
				}
				return static_cast<int32_t>(U32(p)) / 2147483648.0f;
		}
	};

	const double nStep = static_cast<double>(nFileRate) / nRate;
	uint64_t nOutFrames = static_cast<uint64_t>((nInFrames - 1) / nStep) + 1;
	if (nOutFrames > nMaxFrames)
		nOutFrames = nMaxFrames;

	int16_t* const pOut = new int16_t[nOutFrames * nChannels];
	if (!pOut)
		return false;
	for (uint32_t i = 0; i < nOutFrames; ++i)
	{
		const double x = i * nStep;
		const uint32_t n = static_cast<uint32_t>(x);
		const float k = static_cast<float>(x - n);
		for (unsigned c = 0; c < nChannels; ++c)
		{
			const float a = Sample(n, c);
			const float b = n + 1 < nInFrames ? Sample(n + 1, c) : a;
			float v = (a + (b - a) * k) * 32768.0f;
			v = v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v;
			pOut[i * nChannels + c] = static_cast<int16_t>(lrintf(v));
		}
	}

	*ppOut = pOut;
	*pFrames = static_cast<uint32_t>(nOutFrames);
	*pChannels = static_cast<uint8_t>(nChannels);
	return true;
}

class CEngine
{
public:
	CEngine(unsigned nVoices, unsigned nSampleRate)
		: m_nRate(nSampleRate),
		  m_nVoices(nVoices < 1 ? 1 : nVoices > MaxVoices ? MaxVoices : nVoices),
		  m_nKits(0),
		  m_nAge(0),
		  m_nBytes(0)
	{
		for (unsigned i = 0; i < MaxVoices; ++i)
			m_Voices[i].pSample = nullptr;
		for (unsigned i = 0; i < 16; ++i)
			m_nKit[i] = 0;
		ResetControllers();

		// Kit 0: Golem's own. One float buffer for all its notes: the
		// kernel's allocator never reuses a freed block over 512 KB, and a
		// buffer per note lost about 2 MB at every start.
		const int nKit = AddKit("Golem analogue");
		CAnalogue Analogue(nSampleRate);
		size_t nLongest = 0;
		for (unsigned nNote = 0; nNote < Notes; ++nNote)
			nLongest = Analogue.Length(nNote) > nLongest ? Analogue.Length(nNote) : nLongest;
		float* const pFloat = nLongest ? new float[nLongest] : nullptr;
		for (unsigned nNote = 0; pFloat && nNote < Notes; ++nNote)
		{
			const size_t nFrames = Analogue.Length(nNote);
			if (!nFrames)
				continue;
			int16_t* const pData = new int16_t[nFrames];
			if (!pData)
				continue;
			Analogue.Render(nNote, pFloat);
			for (size_t i = 0; i < nFrames; ++i)
				pData[i] = static_cast<int16_t>(lrintf(pFloat[i] * 32767.0f));
			SetSample(nKit, nNote, pData, static_cast<uint32_t>(nFrames), 1);
		}
		delete[] pFloat;
	}

	~CEngine()
	{
		for (unsigned k = 0; k < m_nKits; ++k)
			for (unsigned n = 0; n < Notes; ++n)
				delete[] m_Kits[k].Samples[n].pData;
	}

	CEngine(const CEngine&) = delete;
	CEngine& operator=(const CEngine&) = delete;

	// A new, empty kit: its number, or -1 if there is no room
	int AddKit(const char* pName)
	{
		if (m_nKits >= MaxKits)
			return -1;
		TKit& Kit = m_Kits[m_nKits];
		strncpy(Kit.Name, pName, KitNameSize - 1);
		Kit.Name[KitNameSize - 1] = '\0';
		return static_cast<int>(m_nKits++);
	}

	// A note's sound in a kit; the engine owns pData (new[]) from now on
	void SetSample(int nKit, unsigned nNote, int16_t* pData, uint32_t nFrames, uint8_t nChannels)
	{
		if (nKit < 0 || static_cast<unsigned>(nKit) >= m_nKits || nNote >= Notes || !pData || !nFrames
		    || nChannels < 1 || nChannels > 2)
		{
			delete[] pData;
			return;
		}
		TSample& Sample = m_Kits[nKit].Samples[nNote];
		if (Sample.pData)
			m_nBytes -= Sample.nFrames * Sample.nChannels * sizeof(int16_t);
		delete[] Sample.pData;
		Sample.pData = pData;
		Sample.nFrames = nFrames;
		Sample.nChannels = nChannels;
		m_nBytes += static_cast<size_t>(nFrames) * nChannels * sizeof(int16_t);
	}

	unsigned GetKitCount() const { return m_nKits; }
	const char* GetKitName(unsigned nKit) const { return nKit < m_nKits ? m_Kits[nKit].Name : ""; }
	bool HasSample(unsigned nKit, unsigned nNote) const
	{
		return nKit < m_nKits && nNote < Notes && m_Kits[nKit].Samples[nNote].pData != nullptr;
	}
	// The samples' memory, in bytes
	size_t GetBytes() const { return m_nBytes; }

	unsigned GetKit(unsigned nChannel) const { return m_nKit[nChannel & 0x0F]; }
	void SetKitAll(unsigned nKit)
	{
		if (nKit >= m_nKits)
			return;
		for (unsigned i = 0; i < 16; ++i)
			m_nKit[i] = nKit;
	}

	void ShortMessage(uint32_t nMessage)
	{
		const uint8_t nStatus = nMessage & 0xFF;
		const uint8_t nData1 = (nMessage >> 8) & 0x7F;
		const uint8_t nData2 = (nMessage >> 16) & 0x7F;

		if (nStatus == 0xFF)	// System Reset: silence, controllers; kits stay
		{
			AllSoundOff();
			ResetControllers();
			return;
		}
		if (nStatus < 0x80 || nStatus >= 0xF0)
			return;

		const unsigned nChannel = nStatus & 0x0F;
		switch (nStatus & 0xF0)
		{
			case 0x90:
				if (nData2)
					NoteOn(nChannel, nData1, nData2);
				break;

			case 0xB0:
				switch (nData1)
				{
					case 7: m_nVolume[nChannel] = nData2; break;
					case 10: m_nPan[nChannel] = nData2; break;
					case 11: m_nExpression[nChannel] = nData2; break;
					case 120:
						for (unsigned i = 0; i < m_nVoices; ++i)
							if (m_Voices[i].pSample && m_Voices[i].nChannel == nChannel)
								m_Voices[i].pSample = nullptr;
						break;
					case 121:
						m_nExpression[nChannel] = 127;
						break;
				}
				break;

			case 0xC0:
				if (nData1 < m_nKits)
					m_nKit[nChannel] = nData1;
				break;
		}
	}

	void AllSoundOff()
	{
		for (unsigned i = 0; i < m_nVoices; ++i)
			m_Voices[i].pSample = nullptr;
	}

	unsigned GetActiveVoices() const
	{
		unsigned n = 0;
		for (unsigned i = 0; i < m_nVoices; ++i)
			n += m_Voices[i].pSample != nullptr;
		return n;
	}

	// Interleaved stereo, written (not added). Returns the peak.
	float Render(float* pOut, size_t nFrames, float nGain)
	{
		for (size_t i = 0; i < nFrames * 2; ++i)
			pOut[i] = 0.0f;

		const unsigned nFadeFrames = m_nRate / 200;
		for (unsigned v = 0; v < m_nVoices; ++v)
		{
			TVoice& Voice = m_Voices[v];
			if (!Voice.pSample)
				continue;
			const TSample& S = *Voice.pSample;
			const float L = Voice.nLeft * nGain * (1.0f / 32768.0f), R = Voice.nRight * nGain * (1.0f / 32768.0f);
			for (size_t i = 0; i < nFrames; ++i)
			{
				if (Voice.nPosition >= S.nFrames || (Voice.nFade && Voice.nFadeLeft == 0))
				{
					Voice.pSample = nullptr;
					break;
				}
				float k = 1.0f;
				if (Voice.nFade)
					k = static_cast<float>(Voice.nFadeLeft--) / nFadeFrames;
				const int16_t* const p = S.pData + Voice.nPosition * S.nChannels;
				pOut[i * 2] += p[0] * L * k;
				pOut[i * 2 + 1] += p[S.nChannels - 1] * R * k;
				++Voice.nPosition;
			}
		}

		float nPeak = 0.0f;
		for (size_t i = 0; i < nFrames * 2; ++i)
			nPeak = fabsf(pOut[i]) > nPeak ? fabsf(pOut[i]) : nPeak;
		return nPeak;
	}

private:
	struct TKit
	{
		char Name[KitNameSize];
		TSample Samples[Notes];
	};

	struct TVoice
	{
		const TSample* pSample;	// nullptr: free
		uint32_t nPosition;
		uint32_t nAge;
		uint8_t nChannel;
		uint8_t nNote;
		bool nFade;
		unsigned nFadeLeft;
		float nLeft, nRight;
	};

	void ResetControllers()
	{
		for (unsigned i = 0; i < 16; ++i)
		{
			m_nVolume[i] = 100;
			m_nExpression[i] = 127;
			m_nPan[i] = 64;
		}
	}

	void FadeOut(unsigned nChannel, unsigned nNote)
	{
		for (unsigned i = 0; i < m_nVoices; ++i)
		{
			TVoice& Voice = m_Voices[i];
			if (Voice.pSample && !Voice.nFade && Voice.nChannel == nChannel && Voice.nNote == nNote)
			{
				Voice.nFade = true;
				Voice.nFadeLeft = m_nRate / 200;
			}
		}
	}

	void NoteOn(unsigned nChannel, unsigned nNote, unsigned nVelocity)
	{
		const unsigned nKit = m_nKit[nChannel];
		const TSample* pSample = &m_Kits[nKit].Samples[nNote];
		if (!pSample->pData)
			pSample = &m_Kits[0].Samples[nNote];
		if (!pSample->pData)
			return;

		FadeOut(nChannel, nNote);
		if (nNote == 42 || nNote == 44)
			FadeOut(nChannel, 46);

		// A free voice, or the oldest
		unsigned nFree = 0;
		uint32_t nOldest = UINT32_MAX;
		bool bFound = false;
		for (unsigned i = 0; i < m_nVoices && !bFound; ++i)
		{
			if (!m_Voices[i].pSample)
			{
				nFree = i;
				bFound = true;
			}
			else if (m_Voices[i].nAge < nOldest)
			{
				nOldest = m_Voices[i].nAge;
				nFree = i;
			}
		}

		// Velocity squared; the note's place in the kit plus the channel's pan
		const float nVelocityGain = (nVelocity / 127.0f) * (nVelocity / 127.0f);
		const float nLevel = nVelocityGain * (m_nVolume[nChannel] / 127.0f) * (m_nExpression[nChannel] / 127.0f);
		int nPan = CAnalogue::Pan(nNote) + m_nPan[nChannel] - 64;
		nPan = nPan < 0 ? 0 : nPan > 127 ? 127 : nPan;
		const float nPosition = nPan >= 64 ? 0.5f + (nPan - 64) / 126.0f : nPan / 128.0f;
		// Constant power, the centre at full level on both sides (a drum kit is
		// mostly in the centre)
		const float nAngle = nPosition * 1.5707963f;

		TVoice& Voice = m_Voices[nFree];
		Voice.pSample = pSample;
		Voice.nPosition = 0;
		Voice.nAge = ++m_nAge;
		Voice.nChannel = static_cast<uint8_t>(nChannel);
		Voice.nNote = static_cast<uint8_t>(nNote);
		Voice.nFade = false;
		Voice.nFadeLeft = 0;
		Voice.nLeft = nLevel * cosf(nAngle) * 1.4142136f;
		Voice.nRight = nLevel * sinf(nAngle) * 1.4142136f;
	}

	unsigned m_nRate;
	unsigned m_nVoices;
	TKit m_Kits[MaxKits];
	unsigned m_nKits;
	TVoice m_Voices[MaxVoices];
	uint32_t m_nAge;
	size_t m_nBytes;

	uint8_t m_nKit[16];
	uint8_t m_nVolume[16];
	uint8_t m_nExpression[16];
	uint8_t m_nPan[16];
};

} // namespace Drums

#endif
