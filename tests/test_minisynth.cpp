// Host test for the MiniSynth engine (include/minisynth/engine.h and the DSP in
// src/minisynth): tuning, notes, sustain, voice stealing, channels, programs,
// patch files, pitch bend, and how fast it renders.
// Build: g++ -std=c++14 -O2 -Wall -Wextra -Werror -Iinclude tests/test_minisynth.cpp src/minisynth/*.cpp -o test_minisynth

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "minisynth/engine.h"

using namespace MiniSynth;

static int g_nFailures = 0;

static void Check(bool bOk, const char* pName)
{
	std::printf("%s %s\n", bOk ? "PASS" : "FAIL", pName);
	if (!bOk)
		++g_nFailures;
}

static uint32_t Msg(uint8_t nStatus, uint8_t nData1 = 0, uint8_t nData2 = 0)
{
	return nStatus | (nData1 << 8) | (nData2 << 16);
}

// The engine is large (32 voices and the reverb's delay lines): on the heap
static std::unique_ptr<CEngine> NewEngine(unsigned nSampleRate, unsigned nVoices = CEngine::DefaultVoices)
{
	SampleRate = nSampleRate;
	return std::unique_ptr<CEngine>(new CEngine(nVoices));
}

static float Render(CEngine& Engine, std::vector<float>& Out, size_t nFrames)
{
	Out.assign(nFrames * 2, 0.0f);
	float nPeak = 0.0f;
	for (size_t nDone = 0; nDone < nFrames; nDone += 256)
	{
		const size_t n = nFrames - nDone < 256 ? nFrames - nDone : 256;
		nPeak = std::fmax(nPeak, Engine.Render(&Out[nDone * 2], n, 1.0f));
	}
	return nPeak;
}

// A plain sine with a steady level: no filter sweep, no LFOs, no reverb
static void PlainSine(CPatch& Patch)
{
	Patch.SetDefaults();
	Patch.SetParameter(VCOWaveform, WaveformSine);
	Patch.SetParameter(VCFCutoffFrequency, 100);
	Patch.SetParameter(VCFResonance, 0);
	Patch.SetParameter(EGVCFAttack, 0);
	Patch.SetParameter(EGVCFSustain, 100);
	Patch.SetParameter(EGVCAAttack, 0);
	Patch.SetParameter(EGVCASustain, 100);
	Patch.SetParameter(ReverbVolume, 0);
	Patch.SetParameter(SynthVolume, 100);
}

// Frequency from the upward zero crossings of the left channel
static double Frequency(const std::vector<float>& Out, unsigned nSampleRate)
{
	const size_t nFrames = Out.size() / 2;
	size_t nFirst = 0, nLast = 0, nCrossings = 0;
	for (size_t i = 1; i < nFrames; ++i)
	{
		if (Out[(i - 1) * 2] < 0.0f && Out[i * 2] >= 0.0f)
		{
			if (!nCrossings)
				nFirst = i;
			nLast = i;
			++nCrossings;
		}
	}
	if (nCrossings < 2)
		return 0.0;
	return (nCrossings - 1) * static_cast<double>(nSampleRate) / (nLast - nFirst);
}

static double Cents(double nFrequency, double nExpected)
{
	return 1200.0 * std::log2(nFrequency / nExpected);
}

static double ToneFrequency(unsigned nSampleRate, uint8_t nKey, int nBend = -1)
{
	auto Engine = NewEngine(nSampleRate);
	PlainSine(Engine->GetPatch(0));
	Engine->ApplyPatch();
	if (nBend >= 0)
		Engine->ShortMessage(Msg(0xE0, nBend & 0x7F, nBend >> 7));
	Engine->ShortMessage(Msg(0x90, nKey, 127));
	std::vector<float> Out;
	Render(*Engine, Out, nSampleRate);	// one second
	return Frequency(Out, nSampleRate);
}

static const char DigiPiano[] =		// MiniSynth Pi's config/patch0.txt
	"Version=2\nName=DIGI-PIANO\nAuthor=rsta2\nComment=Example patch\nLFOVCOWaveform=0\n"
	"LFOVCOFrequency=20\nVCOWaveform=5\nVCOModulationVolume=0\nVCODetune=100\nLFOVCFWaveform=0\n"
	"LFOVCFFrequency=20\nVCFCutoffFrequency=60\nVCFResonance=50\nEGVCFAttack=0\nEGVCFDecay=3000\n"
	"EGVCFSustain=0\nEGVCFRelease=300\nVCFModulationVolume=0\nLFOVCAWaveform=0\nLFOVCAFrequency=20\n"
	"EGVCAAttack=0\nEGVCADecay=3000\nEGVCASustain=0\nEGVCARelease=300\nVCAModulationVolume=0\n"
	"ReverbDecay=20\nReverbVolume=0\nSynthVolume=60\n";

// Share of a note's power that is not at its harmonics (aliasing): Goertzel
// over a Hann window at each harmonic below Nyquist, against the total
static double AliasShare(const std::vector<float>& Out, unsigned nSampleRate, double nF0)
{
	const size_t n = Out.size() / 2;
	std::vector<double> x(n);
	double nMean = 0.0;		// a pulse wave has a DC offset: not aliasing
	for (size_t i = 0; i < n; ++i)
		nMean += Out[i * 2];
	nMean /= n;
	double nTotal = 0.0;
	for (size_t i = 0; i < n; ++i)
	{
		const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / (n - 1));
		x[i] = (Out[i * 2] - nMean) * w;
		nTotal += x[i] * x[i];
	}
	double nHarmonic = 0.0;
	for (double f = nF0; f < nSampleRate / 2.0; f += nF0)
	{
		const long nCentre = std::lround(f * n / nSampleRate);
		for (long b = nCentre - 4; b <= nCentre + 4; ++b)
		{
			const double c = 2.0 * std::cos(2.0 * M_PI * b / n);
			double s1 = 0.0, s2 = 0.0;
			for (size_t i = 0; i < n; ++i)
			{
				const double s0 = x[i] + c * s1 - s2;
				s2 = s1;
				s1 = s0;
			}
			nHarmonic += (s1 * s1 + s2 * s2 - c * s1 * s2) * 2.0 / n;
		}
	}
	return nTotal > 0.0 ? 1.0 - nHarmonic / nTotal : 0.0;
}

int main()
{
	// Tuning: A4 and C8 at 48 kHz (C8 was about 70 cents sharp before the
	// fractional phase), and at 32 kHz
	{
		const double nA4 = ToneFrequency(48000, 69);
		const double nC8 = ToneFrequency(48000, 108);
		const double nA4at32 = ToneFrequency(32000, 69);
		std::printf("     A4 %.2f Hz (%+.1f cents), C8 %.1f Hz (%+.1f cents), A4 at 32 kHz %.2f Hz\n",
		            nA4, Cents(nA4, 440.0), nC8, Cents(nC8, 4186.01), nA4at32);
		Check(std::fabs(Cents(nA4, 440.0)) < 3.0, "tuning: A4 within 3 cents at 48 kHz");
		Check(std::fabs(Cents(nC8, 4186.01)) < 3.0, "tuning: C8 within 3 cents at 48 kHz");
		Check(std::fabs(Cents(nA4at32, 440.0)) < 3.0, "tuning: A4 within 3 cents at 32 kHz");
	}

	// Pitch bend: full up is two semitones
	{
		const double nBent = ToneFrequency(48000, 69, 16383);
		Check(std::fabs(Cents(nBent, 493.88)) < 5.0, "pitch bend: full up is two semitones");
	}

	// Silence before any note, sound with one, idle after its release
	{
		auto Engine = NewEngine(48000);
		std::vector<float> Out;
		Check(Render(*Engine, Out, 4800) == 0.0f, "silent before any note");

		Engine->ShortMessage(Msg(0x90, 60, 100));
		Check(Render(*Engine, Out, 4800) > 0.01f, "a note sounds");
		Check(Engine->GetActiveVoices() == 1, "one note, one voice");

		Engine->ShortMessage(Msg(0x80, 60, 0));
		Render(*Engine, Out, 48000);	// default release is 100 ms
		Check(Engine->GetActiveVoices() == 0, "the voice is idle after its release");

		Engine->ShortMessage(Msg(0x90, 62, 100));
		Engine->ShortMessage(Msg(0x90, 62, 0));
		Render(*Engine, Out, 48000);
		Check(Engine->GetActiveVoices() == 0, "Note On with velocity 0 is a Note Off");
	}

	// Sustain pedal
	{
		auto Engine = NewEngine(48000);
		std::vector<float> Out;
		Engine->ShortMessage(Msg(0x90, 60, 100));
		Engine->ShortMessage(Msg(0xB0, 64, 127));
		Engine->ShortMessage(Msg(0x80, 60, 0));
		Render(*Engine, Out, 24000);
		Check(Engine->IsKeySounding(60), "sustain: the key sounds after its Note Off");
		Engine->ShortMessage(Msg(0xB0, 64, 0));
		Render(*Engine, Out, 48000);
		Check(Engine->GetActiveVoices() == 0, "sustain: released with the pedal");
	}

	// All Sound Off and All Notes Off
	{
		auto Engine = NewEngine(48000);
		std::vector<float> Out;
		for (uint8_t nKey = 60; nKey < 64; ++nKey)
			Engine->ShortMessage(Msg(0x90, nKey, 100));
		Engine->ShortMessage(Msg(0xB0, 120, 0));
		Check(Engine->GetActiveVoices() == 0, "All Sound Off: silent at once");

		Engine->ShortMessage(Msg(0x90, 60, 100));
		Engine->ShortMessage(Msg(0xB0, 64, 127));
		Engine->ShortMessage(Msg(0xB0, 123, 0));
		Render(*Engine, Out, 48000);
		Check(Engine->GetActiveVoices() == 0, "All Notes Off: released, pedal or not");
	}

	// Voice stealing: the oldest note gives up its voice
	{
		auto Engine = NewEngine(48000, 4);
		for (uint8_t nKey = 60; nKey < 65; ++nKey)
			Engine->ShortMessage(Msg(0x90, nKey, 100));
		Check(!Engine->IsKeySounding(60) && Engine->IsKeySounding(64) && Engine->IsKeySounding(61),
		      "stealing: the oldest note goes, the newest stays");
	}

	// A stolen voice does not drop to zero in one sample (a click)
	{
		auto Engine = NewEngine(48000, 1);
		PlainSine(Engine->GetPatch(0));
		Engine->GetPatch(0).SetParameter(EGVCAAttack, 50);	// a slow attack, as an organ's
		Engine->ApplyPatch();
		Engine->ShortMessage(Msg(0x90, 60, 100));
		std::vector<float> Out;
		const float nPeak = Render(*Engine, Out, 9600);
		const float nLast = Out[Out.size() - 2];
		Engine->ShortMessage(Msg(0x90, 64, 100));	// takes the only voice
		Render(*Engine, Out, 480);
		float nJump = std::fabs(Out[0] - nLast);
		for (size_t i = 2; i < 96; i += 2)
			nJump = std::fmax(nJump, std::fabs(Out[i] - Out[i - 2]));
		std::printf("     stealing: largest step %.3f of a peak of %.3f\n", nJump, nPeak);
		Check(nJump < 0.1f * nPeak, "stealing: no jump to silence");
	}

	// Band-limited square, sawtooth and pulse: little aliasing on a C8
	{
		static const unsigned Waves[] = {WaveformSquare, WaveformSawtooth, WaveformPulse25};
		static const char* const Names[] = {"square", "sawtooth", "pulse 25%"};
		for (unsigned w = 0; w < 3; ++w)
		{
			auto Engine = NewEngine(48000, 1);
			PlainSine(Engine->GetPatch(0));
			Engine->GetPatch(0).SetParameter(VCOWaveform, Waves[w]);
			Engine->ApplyPatch();
			Engine->ShortMessage(Msg(0x90, 108, 127));
			std::vector<float> Out;
			Render(*Engine, Out, 4800);	// past the attack
			Render(*Engine, Out, 48000);
			const double nShare = AliasShare(Out, 48000, 440.0 * std::pow(2.0, (108 - 69) / 12.0));
			std::printf("     C8 %s: %.2f%% of the power is aliasing\n", Names[w], nShare * 100.0);
			char Name[64];
			std::snprintf(Name, sizeof Name, "C8 %s: aliasing under 1%%", Names[w]);
			Check(nShare < 0.01, Name);
		}
	}

	// The patch's MIDI channel, program change
	{
		auto Engine = NewEngine(48000);
		Engine->GetPatch(0).SetParameter(MIDIChannel, 2);
		Engine->ApplyPatch();
		Engine->ShortMessage(Msg(0x90, 60, 100));
		Check(Engine->GetActiveVoices() == 0, "channel 2 patch: channel 1 is ignored");
		Engine->ShortMessage(Msg(0x91, 60, 100));
		Check(Engine->GetActiveVoices() == 1, "channel 2 patch: channel 2 plays");

		Engine->ShortMessage(Msg(0xC1, 5));
		Check(Engine->GetProgram() == 5, "Program Change selects the patch");
		Engine->ShortMessage(Msg(0xC1, 60));
		Check(Engine->GetProgram() == 5, "a program past patch 47 is ignored");
	}

	// Patch files
	{
		CPatch Patch;
		Check(Patch.LoadText(DigiPiano, sizeof DigiPiano - 1), "patch file: read");
		Check(std::strcmp(Patch.GetName(), "DIGI-PIANO") == 0, "patch file: name");
		Check(Patch.GetParameter(VCOWaveform) == WaveformPulse25 && Patch.GetParameter(EGVCADecay) == 3000
		      && Patch.GetParameter(SynthVolume) == 60, "patch file: values");

		static const char Version1[] = "VCFCutoffFrequency=70\r\nVCFModulationVolume=20\r\nSynthVolume=80\r\n"
		                               "VCAModulationVolume=30\r\nLFOVCFFrequency=40\r\n";
		Patch.LoadText(Version1, sizeof Version1 - 1);
		Check(Patch.GetParameter(VCFCutoffFrequency) == 50 && Patch.GetParameter(SynthVolume) == 50
		      && Patch.GetParameter(VCFModulationVolume) == 0 && Patch.GetParameter(LFOVCFFrequency) == 20,
		      "patch file: version 1 corrected as in MiniSynth Pi");

		static const char Bad[] = "# comment\nVCFResonance=101\nName=A-VERY-LONG-NAME\nNoSuchKey=5\n";
		Patch.LoadText(Bad, sizeof Bad - 1);
		Check(Patch.GetParameter(VCFResonance) == 50, "patch file: a value out of range is ignored");
		Check(std::strcmp(Patch.GetName(), "A-VERY-LON") == 0, "patch file: name cut to 10 characters");
	}

	// A controller from MiniSynth Pi's midi-cc.txt edits the patch
	{
		auto Engine = NewEngine(48000);
		Engine->ShortMessage(Msg(0xB0, 74, 0));
		Check(Engine->GetPatch(0).GetParameter(VCFCutoffFrequency) == 10, "CC 74 sets the cutoff");
	}

	// The parts a voice leaves out (an LFO at modulation volume 0, the second
	// VCO in unison) come back when a controller changes the patch: CC 94
	// detunes the second VCO mid-note and the two beat against each other
	{
		auto Engine = NewEngine(48000);
		CPatch& Patch = Engine->GetPatch(0);
		PlainSine(Patch);
		Patch.SetParameter(VCODetune, 100);
		Patch.SetParameter(VCOModulationVolume, 0);
		Patch.SetParameter(VCFModulationVolume, 0);
		Patch.SetParameter(VCAModulationVolume, 0);
		Engine->ApplyPatch();
		Engine->ShortMessage(Msg(0x90, 69, 100));
		std::vector<float> Out;
		Render(*Engine, Out, 4800);
		auto Swing = [](const std::vector<float>& Buffer)
		{
			// Peak of each 10 ms window: steady for one sine, rising and
			// falling when two beat
			float nMin = 10.0f, nMax = 0.0f;
			for (size_t w = 0; w + 960 <= Buffer.size(); w += 960)
			{
				float nPeak = 0.0f;
				for (size_t i = w; i < w + 960; i += 2)
					nPeak = std::fmax(nPeak, std::fabs(Buffer[i]));
				nMin = std::fmin(nMin, nPeak);
				nMax = std::fmax(nMax, nPeak);
			}
			return nMin / nMax;
		};
		Check(Swing(Out) > 0.95f, "unison: one steady sine");
		Engine->ShortMessage(Msg(0xB0, 94, 127));
		Render(*Engine, Out, 48000);
		Check(Swing(Out) < 0.5f, "CC 94 mid-note: the second VCO runs again and beats");
	}

	// No offset on the output: a chord of 12.5 % pulses averages -0.75 a
	// voice before the DC blocker (it drove the limiter and the Next's input
	// to silence on STRNG-MACH)
	{
		auto Engine = NewEngine(48000);
		CPatch& Patch = Engine->GetPatch(0);
		PlainSine(Patch);
		Patch.SetParameter(VCOWaveform, WaveformPulse12);
		Patch.SetParameter(SynthVolume, 40);	// well under clipping
		Engine->ApplyPatch();
		for (uint8_t k = 60; k < 67; ++k)
			Engine->ShortMessage(Msg(0x90, k, 100));
		std::vector<float> Out;
		Render(*Engine, Out, 48000);
		double fSum = 0.0, fSquares = 0.0;
		const size_t nFrom = Out.size() / 2;	// the second half second
		for (size_t i = nFrom; i < Out.size(); ++i)
		{
			fSum += Out[i];
			fSquares += Out[i] * Out[i];
		}
		const double fMean = fSum / (Out.size() - nFrom);
		const double fRMS = std::sqrt(fSquares / (Out.size() - nFrom));
		std::printf("  pulse 12.5%% chord: mean %.5f, rms %.4f\n", fMean, fRMS);
		Check(std::fabs(fMean) < 0.01 * fRMS, "pulse chord: no offset on the output");
	}

	// CC 7 is the channel's volume, on top of the patch's: it leaves the
	// patch alone and the other channels too (a General MIDI song's CC 7 on
	// every channel made MiniSynth 13 to 20 dB louder than the other engines)
	{
		auto Engine = NewEngine(48000);
		CPatch& Patch = Engine->GetPatch(0);
		PlainSine(Patch);
		Patch.SetParameter(SynthVolume, 50);
		Engine->ApplyPatch();
		auto Level = [&](void)
		{
			std::vector<float> Out;
			Render(*Engine, Out, 9600);
			double fSquares = 0.0;
			for (size_t i = Out.size() / 2; i < Out.size(); ++i)
				fSquares += Out[i] * Out[i];
			return std::sqrt(fSquares / (Out.size() - Out.size() / 2));
		};
		Engine->ShortMessage(Msg(0x90, 60, 100));		// channel 1
		Engine->ShortMessage(Msg(0x91, 67, 100));		// channel 2
		const double fBoth = Level();
		Engine->ShortMessage(Msg(0xB1, 7, 0));
		const double fFirst = Level();
		Check(Patch.GetParameter(SynthVolume) == 50, "CC 7: the patch's volume stays");
		Check(fFirst > 0.6 * fBoth && fFirst < 0.8 * fBoth, "CC 7 = 0 on channel 2: channel 1 still sounds");
		Engine->ShortMessage(Msg(0xB0, 7, 127));
		const double fLoud = Level();
		std::printf("  CC 7: both %.4f, channel 1 at 100 %.4f, at 127 %.4f\n", fBoth, fFirst, fLoud);
		Check(std::fabs(fLoud / fFirst - (127.0 * 127.0) / (100.0 * 100.0)) < 0.05, "CC 7: the General MIDI curve");
		Engine->ShortMessage(Msg(0xFF));		// silences the voices too
		Engine->ShortMessage(Msg(0x90, 60, 100));
		Engine->ShortMessage(Msg(0x91, 67, 100));
		Check(std::fabs(Level() / fBoth - 1.0) < 0.05, "System Reset: volumes back to 100");
	}

	// Speed: all 16 voices of a bright patch, as a fraction of real time
	{
		auto Engine = NewEngine(48000, 16);
		CPatch& Patch = Engine->GetPatch(0);
		Patch.SetParameter(VCOWaveform, WaveformSawtooth);
		Patch.SetParameter(VCFModulationVolume, 50);
		Patch.SetParameter(VCAModulationVolume, 20);
		Patch.SetParameter(ReverbVolume, 30);
		Engine->ApplyPatch();
		for (uint8_t nKey = 48; nKey < 64; ++nKey)
			Engine->ShortMessage(Msg(0x90, nKey, 100));
		std::vector<float> Out;
		const auto Start = std::chrono::steady_clock::now();
		Render(*Engine, Out, 48000 * 5);
		const double nSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
		std::printf("     16 voices: 5 s of sound in %.3f s on this machine (%.1f%% of real time)\n",
		            nSeconds, nSeconds / 5.0 * 100.0);
		Check(Engine->GetActiveVoices() == 16, "speed test: 16 voices sounding");
	}

	std::printf("%s\n", g_nFailures ? "FAILED" : "ALL PASSED");
	return g_nFailures ? 1 : 0;
}
