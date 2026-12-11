// Host test for include/drums/engine.h (the drum machine) and
// include/drums/analogue.h (its own kit).
// Build: g++ -std=c++14 -O2 -Wall -Wextra -Werror -Iinclude tests/test_drums.cpp -o test_drums

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "drums/engine.h"

static int g_nFailures = 0;

static void Check(bool bOk, const char* pName)
{
	std::printf("%s %s\n", bOk ? "PASS" : "FAIL", pName);
	if (!bOk)
		++g_nFailures;
}

constexpr unsigned SampleRate = 48000;

static uint32_t Msg(uint8_t nStatus, uint8_t nData1, uint8_t nData2 = 0)
{
	return nStatus | (nData1 << 8) | (nData2 << 16);
}

static std::vector<float> Render(Drums::CEngine& Engine, size_t nFrames)
{
	std::vector<float> Out(nFrames * 2);
	Engine.Render(Out.data(), nFrames, 1.0f);
	return Out;
}

static float Peak(const std::vector<float>& Stereo, int nSide = -1)
{
	float nPeak = 0;
	for (size_t i = 0; i < Stereo.size(); ++i)
		if (nSide < 0 || static_cast<int>(i % 2) == nSide)
			nPeak = std::fmax(nPeak, std::fabs(Stereo[i]));
	return nPeak;
}

// A WAV file in memory
static std::vector<uint8_t> WAV(unsigned nFormat, unsigned nChannels, unsigned nRate, unsigned nBits,
                                const std::vector<uint8_t>& Data, bool bExtensible = false, bool bOddChunk = false)
{
	std::vector<uint8_t> f;
	auto Put = [&](const char* s) { f.insert(f.end(), s, s + 4); };
	auto U16 = [&](unsigned v) { f.push_back(v & 255); f.push_back(v >> 8); };
	auto U32 = [&](uint32_t v) { U16(v & 0xFFFF); U16(v >> 16); };
	Put("RIFF");
	U32(0);
	Put("WAVE");
	if (bOddChunk)
	{
		Put("LIST");
		U32(3);
		f.push_back('a'); f.push_back('b'); f.push_back('c'); f.push_back(0);	// pad byte
	}
	Put("fmt ");
	U32(bExtensible ? 40 : 16);
	U16(bExtensible ? 0xFFFE : nFormat);
	U16(nChannels);
	U32(nRate);
	U32(nRate * nChannels * nBits / 8);
	U16(nChannels * nBits / 8);
	U16(nBits);
	if (bExtensible)
	{
		U16(22); U16(nBits); U32(0);
		U16(nFormat);
		for (int i = 0; i < 14; ++i)
			f.push_back(0);
	}
	Put("data");
	U32(static_cast<uint32_t>(Data.size()));
	f.insert(f.end(), Data.begin(), Data.end());
	return f;
}

static std::vector<uint8_t> Bytes16(const std::vector<int16_t>& v)
{
	std::vector<uint8_t> b;
	for (int16_t x : v) { b.push_back(x & 255); b.push_back((x >> 8) & 255); }
	return b;
}

struct TDecoded
{
	bool bOk = false;
	int16_t* p = nullptr;
	uint32_t nFrames = 0;
	uint8_t nChannels = 0;
	~TDecoded() { delete[] p; }
};

static void Decode(const std::vector<uint8_t>& File, TDecoded& D, uint32_t nMax = 1000000)
{
	D.bOk = Drums::DecodeWAV(File.data(), File.size(), SampleRate, nMax, &D.p, &D.nFrames, &D.nChannels);
}

int main()
{
	// File names
	Check(Drums::NoteFromFileName("36_kick.wav") == 36 && Drums::NoteFromFileName("36.WAV") == 36
	          && Drums::NoteFromFileName("042 hat.Wav") == 42 && Drums::NoteFromFileName("0.wav") == 0
	          && Drums::NoteFromFileName("127x.wav") == 127,
	      "file names: the note they start with");
	Check(Drums::NoteFromFileName("kick.wav") == -1 && Drums::NoteFromFileName("128.wav") == -1
	          && Drums::NoteFromFileName("36_kick.aif") == -1 && Drums::NoteFromFileName("0036.wav") == -1
	          && Drums::NoteFromFileName("36") == -1,
	      "file names: no number, past 127, not WAV: none");

	// WAV decoding
	{
		const std::vector<int16_t> Ramp = {0, 1000, -1000, 32767, -32768, 12345};
		TDecoded D;
		Decode(WAV(1, 1, SampleRate, 16, Bytes16(Ramp)), D);
		Check(D.bOk && D.nFrames == 6 && D.nChannels == 1 && std::memcmp(D.p, Ramp.data(), 12) == 0,
		      "16-bit mono at the engine's rate: as it is");
	}
	{
		TDecoded D;
		Decode(WAV(1, 2, SampleRate, 16, Bytes16({100, -100, 200, -200})), D);
		Check(D.bOk && D.nFrames == 2 && D.nChannels == 2 && D.p[1] == -100 && D.p[2] == 200, "16-bit stereo");
	}
	{
		TDecoded D8, D24, DF, DX;
		Decode(WAV(1, 1, SampleRate, 8, {128, 192, 64, 255}), D8);
		Decode(WAV(1, 1, SampleRate, 24, {0, 0, 0x40, 0, 0, 0xC0}), D24);
		std::vector<uint8_t> Float(8);
		const float F[2] = {0.5f, -0.25f};
		std::memcpy(Float.data(), F, 8);
		Decode(WAV(3, 1, SampleRate, 32, Float), DF);
		Decode(WAV(1, 1, SampleRate, 16, Bytes16({1234}), true, true), DX);
		Check(D8.bOk && D8.p[0] == 0 && D8.p[1] == 16384 && D8.p[2] == -16384, "8-bit unsigned");
		Check(D24.bOk && D24.p[0] == 16384 && D24.p[1] == -16384, "24-bit");
		Check(DF.bOk && DF.p[0] == 16384 && DF.p[1] == -8192, "32-bit float");
		Check(DX.bOk && DX.nFrames == 1 && DX.p[0] == 1234, "extensible format, an odd-sized chunk before");
	}
	{
		TDecoded D;
		Decode(WAV(1, 1, SampleRate / 2, 16, Bytes16({0, 1000, 2000})), D);
		Check(D.bOk && D.nFrames == 5 && D.p[1] == 500 && D.p[2] == 1000 && D.p[3] == 1500 && D.p[4] == 2000,
		      "24 kHz to 48 kHz: interpolated");
		TDecoded C;
		Decode(WAV(1, 1, SampleRate, 16, Bytes16(std::vector<int16_t>(1000, 7))), C, 100);
		Check(C.bOk && C.nFrames == 100, "cut at the longest allowed");
	}
	{
		std::vector<uint8_t> Short = WAV(1, 1, SampleRate, 16, Bytes16({5, 6, 7, 8}));
		Short.resize(Short.size() - 4);	// the data chunk says 8 bytes, 4 are there
		TDecoded D;
		Decode(Short, D);
		Check(D.bOk && D.nFrames == 2 && D.p[1] == 6, "data cut short: what there is");
	}
	{
		TDecoded A, B, C, E, F;
		std::vector<uint8_t> NotRIFF = WAV(1, 1, SampleRate, 16, Bytes16({1}));
		NotRIFF[0] = 'X';
		Decode(NotRIFF, A);
		Decode(WAV(1, 1, SampleRate, 12, {1, 2}), B);
		Decode(WAV(1, 3, SampleRate, 16, Bytes16({1, 2, 3})), C);
		Decode(WAV(2, 1, SampleRate, 16, Bytes16({1})), E);	// ADPCM
		Decode(WAV(1, 1, SampleRate, 16, {}), F);
		Check(!A.bOk && !B.bOk && !C.bOk && !E.bOk && !F.bOk, "refused: not RIFF, 12 bits, 3 channels, ADPCM, empty");
	}

	// Golem's own kit
	{
		const auto Start = std::chrono::steady_clock::now();
		Drums::CEngine Engine(32, SampleRate);
		const double nMs = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count() * 1000;
		unsigned nNotes = 0;
		for (unsigned n = 35; n <= 81; ++n)
			nNotes += Engine.HasSample(0, n);
		std::printf("INFO kit 0: %u notes, %zu KB, made in %.0f ms on this host\n", nNotes, Engine.GetBytes() / 1024, nMs);
		Check(Engine.GetKitCount() == 1 && std::strcmp(Engine.GetKitName(0), "Golem analogue") == 0, "kit 0 is Golem's own");
		Check(nNotes >= 40 && Engine.HasSample(0, 36) && Engine.HasSample(0, 38) && Engine.HasSample(0, 42)
		          && Engine.HasSample(0, 49) && !Engine.HasSample(0, 34) && !Engine.HasSample(0, 82),
		      "kit 0: the General MIDI drum notes");

		// Every sound clean: within full scale, starts and ends quietly
		bool bClean = true;
		for (unsigned n = 35; n <= 81; ++n)
		{
			if (!Engine.HasSample(0, n))
				continue;
			Engine.AllSoundOff();
			Engine.ShortMessage(Msg(0x99, n, 127));
			const auto Out = Render(Engine, SampleRate * 3);
			const float nPeak = Peak(Out);
			const bool bOk = nPeak > 0.2f && nPeak <= 1.42f && std::fabs(Out[0]) < 0.05f && Engine.GetActiveVoices() == 0;
			if (!bOk)
				std::printf("     note %u: peak %.3f first %.3f voices %u\n", n, nPeak, Out[0], Engine.GetActiveVoices());
			bClean = bClean && bOk;
		}
		Check(bClean, "kit 0: every sound has level, starts quietly and ends");

		// The bass drum settles near its pitch
		Engine.ShortMessage(Msg(0x99, 36, 127));
		const auto Kick = Render(Engine, SampleRate / 2);
		size_t nCount = 0, nFirst = 0, nLast = 0;
		for (size_t i = SampleRate / 5; i < SampleRate / 2; ++i)
			if (Kick[(i - 1) * 2] < 0 && Kick[i * 2] >= 0)
			{
				if (!nCount)
					nFirst = i;
				nLast = i;
				++nCount;
			}
		const double nHz = nCount > 1 ? (nCount - 1) * double(SampleRate) / (nLast - nFirst) : 0;
		Check(nHz > 48 && nHz < 58, "bass drum: about 52 Hz once it settles");
	}

	// Playing
	{
		Drums::CEngine Engine(4, SampleRate);
		Engine.ShortMessage(Msg(0x99, 38, 127));
		const float nLoud = Peak(Render(Engine, SampleRate / 10));
		Engine.AllSoundOff();
		Engine.ShortMessage(Msg(0x99, 38, 64));
		const float nSoft = Peak(Render(Engine, SampleRate / 10));
		Check(std::fabs(nSoft / nLoud - (64.0f / 127) * (64.0f / 127)) < 0.01f, "velocity 64: a quarter (squared)");

		Engine.AllSoundOff();
		Engine.ShortMessage(Msg(0x99, 49, 100));
		Engine.ShortMessage(Msg(0x89, 49, 0));
		Engine.ShortMessage(Msg(0x99, 49, 0));
		Render(Engine, 1000);
		Check(Engine.GetActiveVoices() == 1, "Note Off and velocity 0 do nothing: one-shots");

		Engine.ShortMessage(Msg(0x99, 49, 100));
		Check(Engine.GetActiveVoices() == 2, "the same note again: both, for a moment");
		Render(Engine, SampleRate / 100);
		Check(Engine.GetActiveVoices() == 1, "then the earlier one has faded out");

		Engine.AllSoundOff();
		Engine.ShortMessage(Msg(0x99, 46, 100));
		Engine.ShortMessage(Msg(0x99, 42, 100));
		Render(Engine, SampleRate / 100);
		Engine.ShortMessage(Msg(0x99, 46, 100));
		Engine.ShortMessage(Msg(0x99, 44, 100));
		Render(Engine, SampleRate / 100);
		Check(Engine.GetActiveVoices() == 2, "closed and pedal hi-hat cut the open one");

		Engine.AllSoundOff();
		for (unsigned n : {49u, 51u, 57u, 59u, 55u, 52u})
			Engine.ShortMessage(Msg(0x99, n, 100));
		Check(Engine.GetActiveVoices() == 4, "four voices: the oldest give way");

		Engine.AllSoundOff();
		Engine.ShortMessage(Msg(0x99, 49, 100));
		Engine.ShortMessage(Msg(0x93, 49, 100));
		Engine.ShortMessage(Msg(0xB9, 120, 0));
		Check(Engine.GetActiveVoices() == 1, "All Sound Off: its channel only");
	}

	// Pan, volume
	{
		Drums::CEngine Engine(8, SampleRate);
		Engine.ShortMessage(Msg(0x99, 38, 127));
		auto Out = Render(Engine, SampleRate / 10);
		Check(std::fabs(Peak(Out, 0) - Peak(Out, 1)) < 1e-4f, "snare in the centre");
		Engine.AllSoundOff();
		Engine.ShortMessage(Msg(0xB9, 10, 0));
		Engine.ShortMessage(Msg(0x99, 38, 127));
		Out = Render(Engine, SampleRate / 10);
		Check(Peak(Out, 1) < 1e-3f && Peak(Out, 0) > 0.3f, "channel pan 0: left");
		Engine.AllSoundOff();
		Engine.ShortMessage(Msg(0xB9, 10, 64));
		Engine.ShortMessage(Msg(0x99, 42, 127));
		Out = Render(Engine, SampleRate / 20);
		Check(Peak(Out, 1) > Peak(Out, 0) * 1.2f, "hi-hat a little to the right");
		Engine.ShortMessage(Msg(0xB9, 7, 0));
		Engine.ShortMessage(Msg(0x99, 38, 127));
		Render(Engine, SampleRate / 10);	// the earlier ones end
		Engine.ShortMessage(Msg(0x99, 38, 127));
		Check(Peak(Render(Engine, SampleRate / 10)) == 0.0f, "volume 0: silence");
		Engine.ShortMessage(0xFF);
		Engine.ShortMessage(Msg(0x99, 38, 127));
		Check(Peak(Render(Engine, SampleRate / 10)) > 0.3f, "System Reset: volume back");
	}

	// Kits
	{
		Drums::CEngine Engine(8, SampleRate);
		const int nKit = Engine.AddKit("Test kit");
		int16_t* const pSquare = new int16_t[480];
		for (int i = 0; i < 480; ++i)
			pSquare[i] = (i / 24) % 2 ? 16384 : -16384;
		Engine.SetSample(nKit, 36, pSquare, 480, 1);
		Check(nKit == 1 && Engine.GetKitCount() == 2 && Engine.HasSample(1, 36) && !Engine.HasSample(1, 38),
		      "a kit added, with a note");

		Engine.ShortMessage(Msg(0xC9, 1));
		Check(Engine.GetKit(9) == 1 && Engine.GetKit(0) == 0, "Program Change: that channel's kit");
		Engine.ShortMessage(Msg(0x99, 36, 127));
		auto Out = Render(Engine, 600);
		Check(std::fabs(Out[0] + 0.5f * 100 / 127) < 1e-3f && Out[480 * 2] == 0.0f, "the kit's sample plays (at volume 100), and ends");
		Engine.ShortMessage(Msg(0x99, 38, 127));
		Check(Peak(Render(Engine, SampleRate / 10)) > 0.3f, "a note the kit lacks: kit 0's");
		Engine.ShortMessage(Msg(0xC9, 5));
		Check(Engine.GetKit(9) == 1, "a kit that is not there is ignored");
		Engine.SetKitAll(0);
		Check(Engine.GetKit(9) == 0 && Engine.GetKit(3) == 0, "all channels to kit 0");

		for (int i = 2; i < 40; ++i)
			Engine.AddKit("more");
		Check(Engine.GetKitCount() == Drums::MaxKits && Engine.AddKit("one too many") == -1, "at most 32 kits");
	}

	// Render in pieces: the same
	{
		Drums::CEngine A(16, SampleRate), B(16, SampleRate);
		for (unsigned n : {36u, 42u, 49u})
		{
			A.ShortMessage(Msg(0x99, n, 100));
			B.ShortMessage(Msg(0x99, n, 100));
		}
		const auto Whole = Render(A, 1280);
		std::vector<float> Pieces;
		for (size_t n : {1u, 37u, 64u, 100u, 3u, 500u, 575u})
		{
			const auto Piece = Render(B, n);
			Pieces.insert(Pieces.end(), Piece.begin(), Piece.end());
		}
		Check(Pieces == Whole, "any render length gives the same sound");
	}

	std::printf("%s\n", g_nFailures ? "FAILED" : "ALL PASSED");
	return g_nFailures ? 1 : 0;
}
