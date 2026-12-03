//
// analogue.h
//
// Golem's own drum kit, made at start-up by synthesis in the manner of the
// analogue drum machines of the early 1980s: sine drums with a falling pitch,
// filtered noise, six square-wave oscillators at unrelated frequencies for
// the metal. Every General MIDI drum note from 35 to 81 gets a sound. No
// samples from anyone: written for the Golem.
//
// Copyright (C) 2026 malandante
//
// This file is part of mt32-pi (GPL-3.0-or-later).
//

#ifndef _golem_drums_analogue_h
#define _golem_drums_analogue_h

#include <math.h>
#include <stddef.h>
#include <stdint.h>

namespace Drums
{

class CAnalogue
{
public:
	explicit CAnalogue(unsigned nSampleRate) : m_nRate(static_cast<float>(nSampleRate)), m_nNoise(0x12345678u) {}

	// The length of a note's sound in frames; 0 if the kit has none
	size_t Length(unsigned nNote) const
	{
		const TRecipe* const p = Find(nNote);
		return p ? static_cast<size_t>(p->nSeconds * m_nRate) : 0;
	}

	// Renders a note's sound into pOut (Length frames), peak at its level
	void Render(unsigned nNote, float* pOut)
	{
		const TRecipe* const p = Find(nNote);
		if (!p)
			return;
		const size_t nFrames = Length(nNote);
		for (size_t i = 0; i < nFrames; ++i)
			pOut[i] = 0.0f;
		m_nNoise = 0x12345678u + nNote * 7919u;	// the same sound every start

		switch (p->Kind)
		{
			case TKind::Kick:     Kick(pOut, nFrames, p->a, p->b, p->c); break;
			case TKind::Snare:    Snare(pOut, nFrames, p->a, p->b, p->c); break;
			case TKind::Clap:     Clap(pOut, nFrames); break;
			case TKind::Tom:      Tom(pOut, nFrames, p->a, p->b, p->c); break;
			case TKind::Hat:      Metal(pOut, nFrames, p->a, p->b, p->c, 0.0f); break;
			case TKind::Cymbal:   Metal(pOut, nFrames, p->a, p->b, p->c, 0.45f); break;
			case TKind::Cowbell:  Cowbell(pOut, nFrames, p->a); break;
			case TKind::Rim:      Rim(pOut, nFrames); break;
			case TKind::Wood:     Wood(pOut, nFrames, p->a, p->b); break;
			case TKind::Shaker:   Shaker(pOut, nFrames, p->a, p->b, p->c); break;
		}

		Normalise(pOut, nFrames, p->nLevel);
	}

	// Stereo position (0 left, 64 centre, 127 right), as a drummer seen from
	// the audience
	static uint8_t Pan(unsigned nNote)
	{
		switch (nNote)
		{
			case 41: return 40;	// toms from low (left) to high (right)
			case 43: return 48;
			case 45: return 56;
			case 47: return 68;
			case 48: return 76;
			case 50: return 84;
			case 42: case 44: case 46: return 84;	// hi-hat
			case 49: case 52: case 55: return 80;
			case 51: case 53: case 59: return 44;
			case 57: return 48;
			case 62: case 63: return 72;	// congas
			case 64: return 56;
			default: return 64;
		}
	}

private:
	enum class TKind : uint8_t { Kick, Snare, Clap, Tom, Hat, Cymbal, Cowbell, Rim, Wood, Shaker };

	struct TRecipe
	{
		uint8_t nNote;
		TKind Kind;
		float nSeconds;
		float nLevel;
		float a, b, c;	// what each kind takes
	};

	static const TRecipe* Find(unsigned nNote)
	{
		// Kick: end pitch, start pitch, decay. Snare: tone pitch, tone decay,
		// noise decay. Tom: pitch, decay, noise. Hat and cymbal: band centre,
		// decay, high-pass. Wood: pitch, decay. Shaker: high-pass, attack, decay.
		static const TRecipe Recipes[] = {
			{35, TKind::Kick, 1.2f, 0.95f, 44.0f, 120.0f, 0.55f},	// acoustic bass drum: long
			{36, TKind::Kick, 0.8f, 0.95f, 52.0f, 160.0f, 0.32f},	// bass drum
			{37, TKind::Rim, 0.08f, 0.6f, 0, 0, 0},			// side stick
			{38, TKind::Snare, 0.5f, 0.85f, 180.0f, 0.06f, 0.13f},	// snare
			{39, TKind::Clap, 0.6f, 0.75f, 0, 0, 0},		// hand clap
			{40, TKind::Snare, 0.35f, 0.85f, 230.0f, 0.035f, 0.08f},	// electric snare: tight
			{41, TKind::Tom, 0.9f, 0.85f, 78.0f, 0.38f, 0.05f},
			{42, TKind::Hat, 0.15f, 0.5f, 10000.0f, 0.022f, 7000.0f},	// closed hi-hat
			{43, TKind::Tom, 0.9f, 0.85f, 96.0f, 0.35f, 0.05f},
			{44, TKind::Hat, 0.3f, 0.4f, 9000.0f, 0.05f, 7000.0f},	// pedal hi-hat
			{45, TKind::Tom, 0.8f, 0.85f, 116.0f, 0.32f, 0.05f},
			{46, TKind::Hat, 1.2f, 0.45f, 9500.0f, 0.28f, 6500.0f},	// open hi-hat
			{47, TKind::Tom, 0.7f, 0.85f, 138.0f, 0.28f, 0.05f},
			{48, TKind::Tom, 0.7f, 0.85f, 164.0f, 0.26f, 0.05f},
			{49, TKind::Cymbal, 2.8f, 0.5f, 7000.0f, 0.7f, 4500.0f},	// crash
			{50, TKind::Tom, 0.6f, 0.85f, 196.0f, 0.24f, 0.05f},
			{51, TKind::Cymbal, 2.8f, 0.4f, 5200.0f, 0.9f, 3000.0f},	// ride
			{52, TKind::Cymbal, 2.0f, 0.5f, 4000.0f, 0.5f, 2500.0f},	// Chinese
			{53, TKind::Cowbell, 1.0f, 0.45f, 1.6f, 0, 0},		// ride bell
			{54, TKind::Shaker, 0.4f, 0.45f, 6000.0f, 0.002f, 0.09f},	// tambourine
			{55, TKind::Cymbal, 1.2f, 0.45f, 8000.0f, 0.25f, 5000.0f},	// splash
			{56, TKind::Cowbell, 0.6f, 0.55f, 1.0f, 0, 0},		// cowbell
			{57, TKind::Cymbal, 2.8f, 0.5f, 7600.0f, 0.75f, 5000.0f},	// crash 2
			{59, TKind::Cymbal, 2.8f, 0.4f, 5800.0f, 0.95f, 3400.0f},	// ride 2
			{60, TKind::Wood, 0.3f, 0.7f, 420.0f, 0.06f, 0},		// bongos
			{61, TKind::Wood, 0.3f, 0.7f, 300.0f, 0.07f, 0},
			{62, TKind::Tom, 0.25f, 0.8f, 330.0f, 0.04f, 0.02f},	// mute high conga
			{63, TKind::Tom, 0.6f, 0.8f, 330.0f, 0.16f, 0.02f},	// open high conga
			{64, TKind::Tom, 0.7f, 0.8f, 225.0f, 0.18f, 0.02f},	// low conga
			{65, TKind::Tom, 0.6f, 0.8f, 260.0f, 0.15f, 0.03f},	// timbales
			{66, TKind::Tom, 0.6f, 0.8f, 190.0f, 0.16f, 0.03f},
			{67, TKind::Wood, 0.3f, 0.55f, 1450.0f, 0.05f, 0},		// agogo
			{68, TKind::Wood, 0.3f, 0.55f, 1100.0f, 0.05f, 0},
			{69, TKind::Shaker, 0.25f, 0.4f, 4500.0f, 0.01f, 0.05f},	// cabasa
			{70, TKind::Shaker, 0.2f, 0.45f, 5500.0f, 0.004f, 0.03f},	// maracas
			{75, TKind::Wood, 0.2f, 0.6f, 2500.0f, 0.025f, 0},		// claves
			{76, TKind::Wood, 0.2f, 0.6f, 1800.0f, 0.03f, 0},		// high wood block
			{77, TKind::Wood, 0.2f, 0.6f, 1250.0f, 0.035f, 0},		// low wood block
			{80, TKind::Wood, 0.15f, 0.4f, 3600.0f, 0.02f, 0},		// mute triangle
			{81, TKind::Wood, 1.5f, 0.4f, 3600.0f, 0.5f, 0},		// open triangle
		};
		for (const TRecipe& r : Recipes)
			if (r.nNote == nNote)
				return &r;
		return nullptr;
	}

	// A biquad (RBJ's cookbook), transposed direct form II
	struct TBiquad
	{
		float b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
		float Process(float x)
		{
			const float y = b0 * x + z1;
			z1 = b1 * x - a1 * y + z2;
			z2 = b2 * x - a2 * y;
			return y;
		}
	};

	TBiquad Filter(int nType, float nFreq, float nQ) const	// 0 low-pass, 1 high-pass, 2 band-pass
	{
		if (nFreq > m_nRate * 0.45f)
			nFreq = m_nRate * 0.45f;
		const float w = 2.0f * 3.14159265f * nFreq / m_nRate, c = cosf(w), s = sinf(w), alpha = s / (2.0f * nQ);
		const float a0 = 1.0f + alpha;
		TBiquad f;
		if (nType == 0)
		{
			f.b0 = (1 - c) / 2 / a0; f.b1 = (1 - c) / a0; f.b2 = f.b0;
		}
		else if (nType == 1)
		{
			f.b0 = (1 + c) / 2 / a0; f.b1 = -(1 + c) / a0; f.b2 = f.b0;
		}
		else
		{
			f.b0 = alpha / a0; f.b1 = 0; f.b2 = -alpha / a0;
		}
		f.a1 = -2 * c / a0;
		f.a2 = (1 - alpha) / a0;
		return f;
	}

	float Noise()
	{
		m_nNoise = m_nNoise * 1664525u + 1013904223u;
		return static_cast<int32_t>(m_nNoise) * (1.0f / 2147483648.0f);
	}

	// Rises in a millisecond, so no sound starts with a click
	float Attack(size_t i) const
	{
		const float t = i / m_nRate;
		return t < 0.001f ? t / 0.001f : 1.0f;
	}

	void Kick(float* p, size_t n, float nEnd, float nStart, float nDecay)
	{
		float nPhase = 0;
		TBiquad Click = Filter(0, 3000.0f, 0.7f);
		for (size_t i = 0; i < n; ++i)
		{
			const float t = i / m_nRate;
			const float f = nEnd + (nStart - nEnd) * expf(-t / 0.035f);
			nPhase += 2.0f * 3.14159265f * f / m_nRate;
			float x = sinf(nPhase) * expf(-t / nDecay);
			if (t < 0.004f)
				x += Click.Process(Noise()) * 0.5f * (1.0f - t / 0.004f);
			p[i] = tanhf(1.6f * x) * Attack(i);
		}
	}

	void Snare(float* p, size_t n, float nPitch, float nToneDecay, float nNoiseDecay)
	{
		float a = 0, b = 0;
		TBiquad High = Filter(1, 1800.0f, 0.7f), Low = Filter(0, 9000.0f, 0.7f);
		for (size_t i = 0; i < n; ++i)
		{
			const float t = i / m_nRate;
			a += 2.0f * 3.14159265f * nPitch * (1.0f + 0.5f * expf(-t / 0.01f)) / m_nRate;
			b += 2.0f * 3.14159265f * nPitch * 1.8f / m_nRate;
			const float Tone = (0.6f * sinf(a) + 0.35f * sinf(b)) * expf(-t / nToneDecay);
			const float Snares = Low.Process(High.Process(Noise())) * expf(-t / nNoiseDecay);
			p[i] = (Tone + 1.1f * Snares) * Attack(i);
		}
	}

	void Clap(float* p, size_t n)
	{
		TBiquad Band = Filter(2, 1100.0f, 1.2f), High = Filter(1, 600.0f, 0.7f);
		for (size_t i = 0; i < n; ++i)
		{
			const float t = i / m_nRate;
			float nEnvelope = 0;
			for (int k = 0; k < 3; ++k)	// three hands, 11 ms apart
				if (t >= k * 0.011f)
					nEnvelope += expf(-(t - k * 0.011f) / 0.004f) * (t < (k + 1) * 0.011f ? 1.0f : 0.0f);
			if (t >= 0.033f)
				nEnvelope += 0.8f * expf(-(t - 0.033f) / 0.13f);
			p[i] = High.Process(Band.Process(Noise())) * nEnvelope * 3.0f;
		}
	}

	void Tom(float* p, size_t n, float nPitch, float nDecay, float nNoise)
	{
		float nPhase = 0;
		TBiquad Band = Filter(2, nPitch * 3.0f, 1.0f);
		for (size_t i = 0; i < n; ++i)
		{
			const float t = i / m_nRate;
			const float f = nPitch * (1.0f + 0.35f * expf(-t / 0.06f));
			nPhase += 2.0f * 3.14159265f * f / m_nRate;
			const float x = sinf(nPhase) * expf(-t / nDecay) + nNoise * 8.0f * Band.Process(Noise()) * expf(-t / 0.02f);
			p[i] = tanhf(1.2f * x) * Attack(i);
		}
	}

	// Six square waves at the frequencies of the classic analogue metal
	// voice, band-passed and high-passed; with noise for the cymbals
	void Metal(float* p, size_t n, float nBand, float nDecay, float nHighPass, float nNoise)
	{
		static const float Freqs[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
		float Phase[6] = {0, 0, 0, 0, 0, 0};
		TBiquad Band = Filter(2, nBand, 1.0f), High1 = Filter(1, nHighPass, 0.7f), High2 = Filter(1, nHighPass, 0.7f);
		for (size_t i = 0; i < n; ++i)
		{
			const float t = i / m_nRate;
			float x = 0;
			for (int k = 0; k < 6; ++k)
			{
				Phase[k] += Freqs[k] / m_nRate;
				Phase[k] -= floorf(Phase[k]);
				x += Phase[k] < 0.5f ? 1.0f : -1.0f;
			}
			x = x / 6.0f + nNoise * Noise();
			// Cymbals: a short burst over the long tail
			const float nEnvelope = expf(-t / nDecay) + (nNoise > 0 ? 0.6f * expf(-t / 0.03f) : 0.0f);
			p[i] = High2.Process(High1.Process(Band.Process(x))) * nEnvelope * Attack(i);
		}
	}

	void Cowbell(float* p, size_t n, float nLength)
	{
		float a = 0, b = 0;
		TBiquad Band = Filter(2, 2600.0f, 1.5f);
		for (size_t i = 0; i < n; ++i)
		{
			const float t = i / m_nRate;
			a += 540.0f / m_nRate;
			b += 800.0f / m_nRate;
			a -= floorf(a);
			b -= floorf(b);
			const float x = (a < 0.5f ? 1.0f : -1.0f) + (b < 0.5f ? 1.0f : -1.0f);
			const float nEnvelope = 0.75f * expf(-t / 0.012f) + 0.25f * expf(-t / (0.12f * nLength));
			p[i] = Band.Process(x) * nEnvelope * Attack(i);
		}
	}

	void Rim(float* p, size_t n)
	{
		float a = 0, b = 0;
		TBiquad High = Filter(1, 2000.0f, 0.7f);
		for (size_t i = 0; i < n; ++i)
		{
			const float t = i / m_nRate;
			a += 2.0f * 3.14159265f * 1700.0f / m_nRate;
			b += 2.0f * 3.14159265f * 460.0f / m_nRate;
			p[i] = ((0.6f * sinf(a) + 0.4f * sinf(b)) * expf(-t / 0.009f) + High.Process(Noise()) * expf(-t / 0.003f)) * Attack(i);
		}
	}

	void Wood(float* p, size_t n, float nPitch, float nDecay)
	{
		float a = 0;
		for (size_t i = 0; i < n; ++i)
		{
			const float t = i / m_nRate;
			a += 2.0f * 3.14159265f * nPitch / m_nRate;
			p[i] = (sinf(a) + 0.2f * sinf(2.7f * a)) * expf(-t / nDecay) * Attack(i);
		}
	}

	void Shaker(float* p, size_t n, float nHighPass, float nAttack, float nDecay)
	{
		TBiquad High1 = Filter(1, nHighPass, 0.7f), High2 = Filter(1, nHighPass, 0.7f), Low = Filter(0, 13000.0f, 0.7f);
		for (size_t i = 0; i < n; ++i)
		{
			const float t = i / m_nRate;
			const float nEnvelope = (t < nAttack ? t / nAttack : expf(-(t - nAttack) / nDecay));
			p[i] = Low.Process(High2.Process(High1.Process(Noise()))) * nEnvelope;
		}
	}

	static void Normalise(float* p, size_t n, float nLevel)
	{
		float nPeak = 0;
		for (size_t i = 0; i < n; ++i)
			nPeak = fabsf(p[i]) > nPeak ? fabsf(p[i]) : nPeak;
		if (nPeak <= 0)
			return;
		const float k = nLevel / nPeak;
		// The last 2 % down to zero: no sound ends with a click
		const size_t nFade = n / 50 > 0 ? n / 50 : 1;
		for (size_t i = 0; i < n; ++i)
		{
			p[i] *= k;
			if (i + nFade >= n)
				p[i] *= static_cast<float>(n - i) / nFade;
		}
	}

	float m_nRate;
	uint32_t m_nNoise;
};

} // namespace Drums

#endif
