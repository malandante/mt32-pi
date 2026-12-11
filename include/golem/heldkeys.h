//
// heldkeys.h
//
// Which keys are down on each MIDI channel, from the messages the synth gets.
// For Active Sensing: when the sender goes quiet (the Next reset with F4 in
// the middle of a song), the Golem cuts the sound only if keys are still
// down. Sustain pedals still down are lifted instead, so what they hold
// fades out as it should: many MIDI files end without lifting the pedal, and
// cutting for it clipped every later tail (1.4.0 test session). A song that
// ended normally has let go of every key, and its last notes and reverb fade
// out. General MIDI, GS and MT-32 resets clear everything. No operating system needed, so
// the host tests share it.
//
// This file is part of mt32-pi (GPL-3.0-or-later).
//

#ifndef _golem_heldkeys_h
#define _golem_heldkeys_h

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace golem
{

class CHeldKeys
{
public:
	CHeldKeys() { Clear(); }

	void Clear()
	{
		memset(m_Keys, 0, sizeof(m_Keys));
		m_nPedals = 0;
	}

	// A short message: status in bits 0-7, data in 8-14 and 16-22
	void Update(uint32_t nMessage)
	{
		const uint8_t nStatus = nMessage & 0xFF;
		const uint8_t nData1 = (nMessage >> 8) & 0x7F;
		const uint8_t nData2 = (nMessage >> 16) & 0x7F;
		const uint8_t nChannel = nStatus & 0x0F;
		uint8_t& nByte = m_Keys[nChannel][nData1 >> 3];
		const uint8_t nBit = 1 << (nData1 & 7);

		switch (nStatus & 0xF0)
		{
			case 0x80:
				nByte &= ~nBit;
				break;

			case 0x90:
				if (nData2)
					nByte |= nBit;
				else
					nByte &= ~nBit;
				break;

			case 0xB0:
				if (nData1 == 64)	// sustain pedal
				{
					if (nData2 >= 64)
						m_nPedals |= 1u << nChannel;
					else
						m_nPedals &= ~(1u << nChannel);
				}
				// All Sound Off, All Notes Off: the keys; Reset All
				// Controllers: the pedal too
				if (nData1 == 120 || nData1 == 121 || nData1 == 123)
					memset(m_Keys[nChannel], 0, sizeof(m_Keys[nChannel]));
				if (nData1 == 120 || nData1 == 121)
					m_nPedals &= ~(1u << nChannel);
				break;

			case 0xF0:
				if (nStatus == 0xFF)	// System Reset
					Clear();
				break;
		}
	}

	// Keys down on any channel
	bool AnyKeys() const
	{
		for (unsigned c = 0; c < 16; ++c)
			for (unsigned i = 0; i < 16; ++i)
				if (m_Keys[c][i])
					return true;
		return false;
	}

	// Bit n: the sustain pedal of channel n + 1 is down
	uint16_t GetPedals() const { return m_nPedals; }

	// A SysEx that resets the synth: General MIDI 1 and 2 System On, GS reset,
	// MT-32 reset all
	static bool IsReset(const uint8_t* pData, size_t nSize)
	{
		static const uint8_t GS[] = {0xF0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7F, 0x00, 0x41, 0xF7};
		static const uint8_t MT32[] = {0xF0, 0x41, 0x10, 0x16, 0x12, 0x7F, 0x00, 0x00};
		// Any device number
		if (nSize == 6 && pData[0] == 0xF0 && pData[1] == 0x7E && pData[3] == 0x09
		    && (pData[4] == 0x01 || pData[4] == 0x03) && pData[5] == 0xF7)
			return true;
		if (nSize == sizeof(GS) && memcmp(pData + 3, GS + 3, sizeof(GS) - 3) == 0 && pData[0] == 0xF0 && pData[1] == 0x41)
			return true;
		return nSize >= sizeof(MT32) && pData[0] == 0xF0 && pData[1] == 0x41 && memcmp(pData + 3, MT32 + 3, 5) == 0;
	}

private:
	uint8_t m_Keys[16][16];
	uint16_t m_nPedals;
};

} // namespace golem

#endif
