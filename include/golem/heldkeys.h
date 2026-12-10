//
// heldkeys.h
//
// Which keys are down on each MIDI channel, from the messages the synth gets.
// For Active Sensing: when the sender goes quiet (the Next reset with F4 in
// the middle of a song), the Golem cuts the sound only if keys are still
// down, or a sustain pedal (which would hold an organ for ever). A song that
// ended normally has let go of every key and pedal, and its last
// notes and reverb fade out as they should. No operating system needed, so
// the host tests share it.
//
// This file is part of mt32-pi (GPL-3.0-or-later).
//

#ifndef _golem_heldkeys_h
#define _golem_heldkeys_h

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

	bool Any() const
	{
		if (m_nPedals)
			return true;
		for (unsigned c = 0; c < 16; ++c)
			for (unsigned i = 0; i < 16; ++i)
				if (m_Keys[c][i])
					return true;
		return false;
	}

private:
	uint8_t m_Keys[16][16];
	uint16_t m_nPedals;
};

} // namespace golem

#endif
