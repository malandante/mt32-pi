//
// channelmap.h
//
// Golem mixer: which engine plays each MIDI channel. A channel set to Default
// follows the active engine (SET_SYNTH); one set to an engine plays there,
// whatever the active engine is. Engines with at least one channel, and the
// active one, render and are summed.
//
// In mt32-pi.cfg and golem.cfg: [golem] channel_engines = 1:minisynth,
// 10:soundfont (channels 1-16; the ones not listed are Default). No operating
// system needed, so the host tests share it.
//
// This file is part of mt32-pi (GPL-3.0-or-later).
//

#ifndef _golem_channelmap_h
#define _golem_channelmap_h

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace golem
{

// The engine numbers of SET_SYNTH (TSynth), and Default
constexpr uint8_t ChannelDefault = 0x0F;
constexpr unsigned ChannelEngines = 6;	// MT-32, SoundFont, OPL3, MiniSynth, DX7, drums

// The names of default_synth
inline const char* ChannelEngineName(uint8_t nEngine)
{
	static const char* const Names[ChannelEngines] = {"mt32", "soundfont", "opl3", "minisynth", "dx7", "drums"};
	return nEngine < ChannelEngines ? Names[nEngine] : "default";
}

inline bool ChannelEngineFromName(const char* pName, size_t nLength, uint8_t& nEngine)
{
	for (uint8_t i = 0; i < ChannelEngines; ++i)
	{
		const char* const pKnown = ChannelEngineName(i);
		if (strlen(pKnown) == nLength && strncmp(pKnown, pName, nLength) == 0)
		{
			nEngine = i;
			return true;
		}
	}

	if (nLength == 7 && strncmp(pName, "default", 7) == 0)
	{
		nEngine = ChannelDefault;
		return true;
	}

	return false;
}

inline void ClearChannelMap(uint8_t Map[16])
{
	for (unsigned i = 0; i < 16; ++i)
		Map[i] = ChannelDefault;
}

// "1:minisynth, 10:soundfont": entries separated by commas or spaces. Entries
// that make no sense are skipped. Returns the number of entries taken.
inline unsigned ParseChannelMap(const char* pText, uint8_t Map[16])
{
	ClearChannelMap(Map);
	unsigned nTaken = 0;

	const char* p = pText;
	while (p && *p)
	{
		while (*p == ' ' || *p == ',' || *p == '\t')
			++p;
		if (!*p)
			break;

		const char* const pEntry = p;
		while (*p && *p != ' ' && *p != ',' && *p != '\t')
			++p;
		const size_t nLength = p - pEntry;

		const char* const pColon = static_cast<const char*>(memchr(pEntry, ':', nLength));
		if (!pColon || pColon == pEntry)
			continue;

		unsigned nChannel = 0;
		bool bNumber = true;
		for (const char* d = pEntry; d < pColon; ++d)
		{
			if (*d < '0' || *d > '9' || nChannel > 16)
				bNumber = false;
			else
				nChannel = nChannel * 10 + (*d - '0');
		}

		uint8_t nEngine;
		if (bNumber && nChannel >= 1 && nChannel <= 16
		    && ChannelEngineFromName(pColon + 1, pEntry + nLength - (pColon + 1), nEngine))
		{
			Map[nChannel - 1] = nEngine;
			++nTaken;
		}
	}

	return nTaken;
}

// The text ParseChannelMap reads back; only the channels not on Default.
// Empty when all are Default.
inline void FormatChannelMap(const uint8_t Map[16], char* pOut, size_t nSize)
{
	size_t n = 0;
	if (nSize)
		pOut[0] = '\0';

	for (unsigned i = 0; i < 16; ++i)
	{
		if (Map[i] == ChannelDefault)
			continue;

		const int nWritten = snprintf(pOut + n, nSize - n, "%s%u:%s", n ? ", " : "", i + 1,
		                              ChannelEngineName(Map[i]));
		if (nWritten < 0 || static_cast<size_t>(nWritten) >= nSize - n)
		{
			pOut[n] = '\0';	// whole entries only
			break;
		}
		n += nWritten;
	}
}

// The engine that plays a channel
inline uint8_t ChannelEngine(const uint8_t Map[16], uint8_t nChannel, uint8_t nActive)
{
	const uint8_t nEngine = Map[nChannel & 0x0F];
	return nEngine == ChannelDefault ? nActive : nEngine;
}

// Bit n set: engine n renders. The active one always does.
inline unsigned EnginesInUse(const uint8_t Map[16], uint8_t nActive)
{
	unsigned nMask = nActive < ChannelEngines ? 1u << nActive : 0;
	for (unsigned i = 0; i < 16; ++i)
		if (Map[i] < ChannelEngines)
			nMask |= 1u << Map[i];
	return nMask;
}

} // namespace golem

#endif
