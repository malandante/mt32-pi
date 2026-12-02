// Host test for include/dx7/engine.h (the DX7 engine over Synth_Dexed).
// Build: the Synth_Dexed sources as the kernel builds them, Circle's timer
// stubbed (tests/host), then this file; the CI step in .github/workflows/ci.yml.

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "dx7/engine.h"

static int g_nFailures = 0;

static void Check(bool bOk, const char* pName)
{
	std::printf("%s %s\n", bOk ? "PASS" : "FAIL", pName);
	if (!bOk)
		++g_nFailures;
}

constexpr unsigned SampleRate = 48000;

static std::vector<float> Render(DX7::CEngine& Engine, size_t nFrames, float* pPeak = nullptr)
{
	std::vector<float> Out(nFrames * 2);
	const float nPeak = Engine.Render(Out.data(), nFrames, 1.0f);
	if (pPeak)
		*pPeak = nPeak;
	return Out;
}

// Frequency of one side by rising zero crossings, after the attack
static double Frequency(const std::vector<float>& Stereo, unsigned nSide)
{
	const size_t nFrames = Stereo.size() / 2;
	size_t nCount = 0, nFirst = 0, nLast = 0;
	for (size_t i = nFrames / 10; i < nFrames; ++i)
		if (Stereo[(i - 1) * 2 + nSide] < 0 && Stereo[i * 2 + nSide] >= 0)
		{
			if (!nCount)
				nFirst = i;
			nLast = i;
			++nCount;
		}
	return nCount > 1 ? (nCount - 1) * double(SampleRate) / (nLast - nFirst) : 0.0;
}

static double Cents(double nHz, double nRef) { return 1200.0 * std::log2(nHz / nRef); }

static float Peak(const std::vector<float>& Stereo, unsigned nSide)
{
	float nPeak = 0;
	for (size_t i = nSide; i < Stereo.size(); i += 2)
		nPeak = std::fmax(nPeak, std::fabs(Stereo[i]));
	return nPeak;
}

static uint32_t Msg(uint8_t nStatus, uint8_t nData1, uint8_t nData2 = 0)
{
	return nStatus | (nData1 << 8) | (nData2 << 16);
}

// The DX7's packing of the 155 parameters into 128 bytes (UnpackVoice's inverse)
static void PackVoice(const uint8_t* v, uint8_t* p)
{
	for (unsigned nOp = 0; nOp < 6; ++nOp)
	{
		const uint8_t* o = v + nOp * 21;
		uint8_t* q = p + nOp * 17;
		std::memcpy(q, o, 11);
		q[11] = (o[12] << 2) | o[11];
		q[12] = (o[20] << 3) | o[13];
		q[13] = (o[15] << 2) | o[14];
		q[14] = o[16];
		q[15] = (o[18] << 1) | o[17];
		q[16] = o[19];
	}
	std::memcpy(p + 102, v + 126, 8);
	p[110] = v[134];
	p[111] = (v[136] << 3) | v[135];
	std::memcpy(p + 112, v + 137, 4);
	p[116] = (v[143] << 4) | (v[142] << 1) | v[141];
	p[117] = v[144];
	std::memcpy(p + 118, v + 145, 10);
}

// INIT VOICE named NAME, with operator 1 at a coarse frequency ratio
static void NamedVoice(uint8_t Voice[DX7::VoiceSize], const char* pName, uint8_t nCoarse = 1)
{
	DX7::InitVoice(Voice);
	char Name[32];
	std::snprintf(Name, sizeof(Name), "%-10.10s", pName);
	std::memcpy(Voice + 145, Name, 10);
	Voice[5 * 21 + 18] = nCoarse;
}

// A cartridge of 32 voices "C<c> V<v>", voice v at ratio 1 + v % 4
static std::vector<uint8_t> Cartridge(unsigned nCartridge, bool bDump)
{
	std::vector<uint8_t> Data(bDump ? DX7::CartridgeDumpSize : DX7::CartridgeSize);
	uint8_t* p = Data.data();
	if (bDump)
	{
		const uint8_t Header[6] = {0xF0, 0x43, 0x00, 0x09, 0x20, 0x00};
		std::memcpy(p, Header, 6);
		p += 6;
	}
	for (unsigned v = 0; v < 32; ++v)
	{
		uint8_t Voice[DX7::VoiceSize];
		char Name[16];
		std::snprintf(Name, sizeof(Name), "C%u V%u", nCartridge, v);
		NamedVoice(Voice, Name, 1 + v % 4);
		PackVoice(Voice, p + v * DX7::PackedVoiceSize);
	}
	if (bDump)
	{
		int nSum = 0;
		for (unsigned i = 0; i < DX7::CartridgeSize; ++i)
			nSum -= Data[6 + i];
		Data[6 + DX7::CartridgeSize] = nSum & 0x7F;
		Data[7 + DX7::CartridgeSize] = 0xF7;
	}
	return Data;
}

static bool NameIs(DX7::CEngine& Engine, unsigned nChannel, const char* pName)
{
	char Name[11], Want[32];
	Engine.GetVoiceName(nChannel, Name);
	std::snprintf(Want, sizeof(Want), "%-10.10s", pName);
	return std::strcmp(Name, Want) == 0;
}

int main()
{
	// Tuning and the init voice
	{
		DX7::CEngine Engine(16, SampleRate);
		Check(Engine.GetCartridgeCount() == 0 && NameIs(Engine, 0, "INIT VOICE"), "no cartridge: INIT VOICE");
		Engine.ShortMessage(Msg(0x90, 69, 100));
		const auto Out = Render(Engine, SampleRate);
		Check(std::fabs(Cents(Frequency(Out, 0), 440.0)) < 1.0, "A4 is 440 Hz");
		Check(std::fabs(Peak(Out, 0) - Peak(Out, 1)) < 1e-4f && Peak(Out, 0) > 0.05f, "centre pan: both sides equal");

		Engine.ShortMessage(Msg(0x90, 69, 0));
		Render(Engine, SampleRate / 2);
		Check(!Engine.IsChannelSounding(0), "velocity 0 is a key up; the voice finishes");

		Engine.ShortMessage(Msg(0x90, 105, 100));
		Check(std::fabs(Cents(Frequency(Render(Engine, SampleRate), 0), 3520.0)) < 2.0, "A7 is 3520 Hz");
		Engine.ShortMessage(Msg(0x80, 105));
	}

	// Pitch bend and RPN 0
	{
		DX7::CEngine Engine(16, SampleRate);
		Engine.ShortMessage(Msg(0xE0, 0x7F, 0x7F));
		Engine.ShortMessage(Msg(0x90, 69, 100));
		Check(std::fabs(Cents(Frequency(Render(Engine, SampleRate), 0), 440.0) - 200.0) < 3.0,
		      "bend up: two semitones");
		Engine.ShortMessage(Msg(0xB0, 101, 0));
		Engine.ShortMessage(Msg(0xB0, 100, 0));
		Engine.ShortMessage(Msg(0xB0, 6, 12));
		Check(std::fabs(Cents(Frequency(Render(Engine, SampleRate), 0), 440.0) - 1200.0) < 3.0,
		      "RPN 0 = 12: an octave");
		Engine.ShortMessage(Msg(0xB0, 121, 0));
		Engine.ShortMessage(Msg(0xE0, 0x7F, 0x7F));
		Check(std::fabs(Cents(Frequency(Render(Engine, SampleRate), 0), 440.0) - 1200.0) < 3.0,
		      "Reset All Controllers keeps the bend range");
		Engine.ShortMessage(0xFF);
		Engine.ShortMessage(Msg(0x90, 69, 100));
		Engine.ShortMessage(Msg(0xE0, 0x7F, 0x7F));
		Check(std::fabs(Cents(Frequency(Render(Engine, SampleRate), 0), 440.0) - 200.0) < 3.0,
		      "System Reset: two semitones again");
	}

	// Volume, expression, pan, channels
	{
		DX7::CEngine Engine(16, SampleRate);
		Engine.ShortMessage(Msg(0x93, 60, 100));
		const float nFull = Peak(Render(Engine, SampleRate / 4), 0);
		Engine.ShortMessage(Msg(0xB3, 7, 50));
		const float nHalf = Peak(Render(Engine, SampleRate / 4), 0);
		Check(std::fabs(nHalf / nFull - 0.5f) < 0.02f, "volume 50 of 100: half");
		Engine.ShortMessage(Msg(0xB3, 11, 0));
		Check(Peak(Render(Engine, SampleRate / 4), 0) == 0.0f, "expression 0: silence");
		Engine.ShortMessage(Msg(0xB3, 11, 127));
		Engine.ShortMessage(Msg(0xB3, 10, 0));
		auto Out = Render(Engine, SampleRate / 4);
		Check(Peak(Out, 0) > 0.01f && Peak(Out, 1) < 1e-6f, "pan 0: left only");
		Engine.ShortMessage(Msg(0xB3, 10, 127));
		Out = Render(Engine, SampleRate / 4);
		Check(Peak(Out, 1) > 0.01f && Peak(Out, 0) < 1e-6f, "pan 127: right only");
		Check(Engine.IsChannelSounding(3) && !Engine.IsChannelSounding(0), "only channel 4 sounds");
	}

	// Sustain, All Notes Off, All Sound Off
	{
		DX7::CEngine Engine(16, SampleRate);
		Engine.ShortMessage(Msg(0xB0, 64, 127));
		Engine.ShortMessage(Msg(0x90, 60, 100));
		Engine.ShortMessage(Msg(0x80, 60));
		Render(Engine, SampleRate);
		Check(Engine.IsChannelSounding(0), "sustain holds a released key");
		Engine.ShortMessage(Msg(0xB0, 64, 0));
		Render(Engine, SampleRate / 2);
		Check(!Engine.IsChannelSounding(0), "pedal up: it finishes");

		Engine.ShortMessage(Msg(0xB0, 64, 127));
		Engine.ShortMessage(Msg(0x90, 60, 100));
		Engine.ShortMessage(Msg(0x90, 64, 100));
		Engine.ShortMessage(Msg(0xB0, 123, 0));
		Render(Engine, SampleRate / 2);
		Check(!Engine.IsChannelSounding(0), "All Notes Off releases keys and pedal");

		Engine.ShortMessage(Msg(0x90, 60, 100));
		Render(Engine, 1000);
		Engine.ShortMessage(Msg(0xB0, 120, 0));
		Check(!Engine.IsChannelSounding(0), "All Sound Off: silent at once");
	}

	// Cartridges, Program Change, Bank Select
	{
		DX7::CEngine Engine(16, SampleRate);
		const auto C0 = Cartridge(0, true), C1 = Cartridge(1, false), C2 = Cartridge(2, true);
		std::vector<uint8_t> Bad = C0;
		Bad[3] = 0x00;
		Check(Engine.AddCartridge(C0.data(), C0.size()) && Engine.AddCartridge(C1.data(), C1.size())
		          && Engine.AddCartridge(C2.data(), C2.size()) && !Engine.AddCartridge(Bad.data(), Bad.size())
		          && !Engine.AddCartridge(C0.data(), 1000) && Engine.GetCartridgeCount() == 3,
		      "cartridges: bulk dumps and bare 4096 bytes; others refused");

		Engine.ShortMessage(Msg(0xC0, 5));
		Check(NameIs(Engine, 0, "C0 V5") && Engine.GetProgram(0) == 5, "Program Change 5: cartridge 0, voice 5");
		Engine.ShortMessage(Msg(0xC0, 33));
		Check(NameIs(Engine, 0, "C1 V1"), "Program Change 33: the next cartridge, voice 1");
		Engine.ShortMessage(Msg(0xC0, 100));
		Check(NameIs(Engine, 0, "C0 V4"), "Program Change 100: wraps round the three cartridges");

		Engine.ShortMessage(Msg(0xB1, 0, 0));
		Engine.ShortMessage(Msg(0xB1, 32, 2));
		Check(NameIs(Engine, 1, "INIT VOICE"), "bank select alone changes nothing yet");
		Engine.ShortMessage(Msg(0xC1, 7));
		Check(NameIs(Engine, 1, "C2 V7") && Engine.GetCartridge(1) == 2, "bank 2 then Program Change 7");
		Engine.ShortMessage(Msg(0xB1, 32, 9));
		Engine.ShortMessage(Msg(0xC1, 8));
		Check(NameIs(Engine, 1, "C2 V8"), "a bank that is not there is ignored");
		Check(NameIs(Engine, 2, "INIT VOICE"), "other channels keep their voice");

		Engine.ShortMessage(Msg(0xC2, 2));
		Engine.ShortMessage(Msg(0x92, 69, 100));
		Check(std::fabs(Cents(Frequency(Render(Engine, SampleRate), 0), 1320.0)) < 2.0,
		      "the cartridge voice plays (ratio 3: 1320 Hz)");

		Engine.SetCartridgeAll(1);
		Check(NameIs(Engine, 0, "C1 V4") && NameIs(Engine, 1, "C1 V8") && NameIs(Engine, 15, "C1 V0"),
		      "all channels to cartridge 1, programs kept");
		Engine.SetCartridgeAll(3);
		Check(Engine.GetCartridge(0) == 1, "a cartridge that is not there changes nothing");
		Engine.SetProgramAll(31);
		Check(NameIs(Engine, 0, "C1 V31") && NameIs(Engine, 9, "C1 V31"), "all channels to program 31");
	}

	// SysEx: a voice, a parameter, a cartridge
	{
		DX7::CEngine Engine(16, SampleRate);
		uint8_t Dump[DX7::VoiceDumpSize] = {0xF0, 0x43, 0x05, 0x00, 0x01, 0x1B};
		NamedVoice(Dump + 6, "SYSEX ONE");
		Dump[6 + 5 * 21 + 16] = 127;	// operator 1 output level beyond 99
		Dump[DX7::VoiceDumpSize - 1] = 0xF7;
		Engine.SysEx(Dump, sizeof(Dump));
		Check(NameIs(Engine, 5, "SYSEX ONE") && NameIs(Engine, 0, "INIT VOICE"), "a voice dump plays on its channel");

		const uint8_t Name[7] = {0xF0, 0x43, 0x15, 0x01, 0x11, 'Z', 0xF7};	// parameter 145
		Engine.SysEx(Name, sizeof(Name));
		Check(NameIs(Engine, 5, "ZYSEX ONE"), "a parameter change (the name's first letter)");
		const uint8_t Beyond[7] = {0xF0, 0x43, 0x15, 0x01, 0x1C, 0x00, 0xF7};	// parameter 156
		Engine.SysEx(Beyond, sizeof(Beyond));
		Check(NameIs(Engine, 5, "ZYSEX ONE"), "a parameter past the voice is ignored");

		const auto C = Cartridge(4, true);
		Engine.SysEx(C.data(), C.size());
		Check(Engine.GetCartridgeCount() == 1 && NameIs(Engine, 0, "C4 V0"), "a cartridge dump with none loaded");

		Engine.ShortMessage(Msg(0x95, 69, 100));
		Check(std::fabs(Cents(Frequency(Render(Engine, SampleRate), 0), 440.0)) < 1.0, "the clamped voice plays");
	}

	// The voice unpacking agrees with Synth_Dexed's own (PMS up to 3: Synth_Dexed
	// reads two of its three bits)
	{
		uint8_t Voice[DX7::VoiceSize];
		unsigned nSeed = 12345;
		for (unsigned i = 0; i < DX7::VoiceSize; ++i)
		{
			nSeed = nSeed * 1103515245 + 12345;
			Voice[i] = (nSeed >> 16) % (DX7::VoiceParameterMax(i) + 1);
			if (i >= 145)
				Voice[i] = 'A' + (nSeed >> 16) % 26;
		}
		Voice[143] &= 3;
		uint8_t Packed[DX7::PackedVoiceSize], Mine[DX7::VoiceSize], Theirs[DX7::VoiceSize + 1];
		PackVoice(Voice, Packed);
		DX7::UnpackVoice(Packed, Mine);
		DX7::CPart Part(1, SampleRate);
		Part.decodeVoice(Theirs, Packed);
		Check(std::memcmp(Mine, Voice, DX7::VoiceSize) == 0 && std::memcmp(Mine, Theirs, DX7::VoiceSize) == 0,
		      "unpacking: as packed, and as Synth_Dexed");
		Voice[143] = 7;
		PackVoice(Voice, Packed);
		DX7::UnpackVoice(Packed, Mine);
		Check(Mine[143] == 7, "pitch modulation sensitivity: all three bits");
	}

	// Render in odd sizes: the same as in Synth_Dexed's 64-frame blocks
	{
		DX7::CEngine A(16, SampleRate), B(16, SampleRate);
		A.ShortMessage(Msg(0x90, 60, 100));
		B.ShortMessage(Msg(0x90, 60, 100));
		const auto Whole = Render(A, 64 * 20);
		std::vector<float> Pieces;
		const size_t Sizes[] = {1, 37, 64, 100, 3, 500, 575};
		for (size_t n : Sizes)
		{
			const auto Piece = Render(B, n);
			Pieces.insert(Pieces.end(), Piece.begin(), Piece.end());
		}
		Check(Pieces == Whole, "any render length gives the same sound");
	}

	// Cost: 16 channels of 16 notes
	{
		DX7::CEngine Engine(16, SampleRate);
		for (unsigned nChannel = 0; nChannel < 16; ++nChannel)
			for (unsigned nNote = 0; nNote < 16; ++nNote)
				Engine.ShortMessage(Msg(0x90 | nChannel, 40 + nNote * 3, 100));
		const auto Start = std::chrono::steady_clock::now();
		float nPeak = 0;
		Render(Engine, SampleRate * 2, &nPeak);
		const double nSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
		std::printf("INFO 256 notes: %.1f%% of real time on this host, peak %.2f\n", nSeconds / 2 * 100, nPeak);
		unsigned nSounding = 0;
		for (unsigned nChannel = 0; nChannel < 16; ++nChannel)
			nSounding += Engine.IsChannelSounding(nChannel);
		Check(nSounding == 16, "256 notes: all 16 channels sound");
	}

	std::printf("%s\n", g_nFailures ? "FAILED" : "ALL PASSED");
	return g_nFailures ? 1 : 0;
}
