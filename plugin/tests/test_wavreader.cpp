// Standalone smoke test for wavreader.cpp (no VST3 host needed).
// Build: g++ -std=c++17 -I plugin/source plugin/tests/test_wavreader.cpp plugin/source/wavreader.cpp -o /tmp/test_wavreader
#include "wavreader.h"

#include <cmath>
#include <cstdio>

static int failures = 0;

static void check (bool condition, const char* label)
{
	std::printf ("%s: %s\n", condition ? "PASS" : "FAIL", label);
	if (!condition)
		++failures;
}

static bool near (float a, float b) { return std::fabs (a - b) < 0.01f; }

int main (int argc, char** argv)
{
	if (argc < 6)
	{
		std::printf ("usage: test_wavreader <16bit.wav> <24bit.wav> <float32.wav> <mono.wav> <bad.wav>\n");
		return 2;
	}
	{
		WavData wav;
		check (loadWavFile (argv[1], wav), "16-bit stereo loads");
		check (wav.channels == 2 && wav.sampleRate == 44100, "16-bit stereo metadata");
		check (wav.samples.size() == 200 * 2, "16-bit frame count");
		check (wav.samples.size() >= 2, "16-bit has samples");
		if (wav.samples.size() >= 2) check (near (wav.samples[0], 0.5f) && near (wav.samples[1], -0.5f), "16-bit L/R values");
	}
	{
		WavData wav;
		check (loadWavFile (argv[2], wav), "24-bit stereo loads");
		if (wav.samples.size() >= 2) check (near (wav.samples[0], 0.25f) && near (wav.samples[1], -0.25f), "24-bit L/R values");
	}
	{
		WavData wav;
		check (loadWavFile (argv[3], wav), "float32 stereo loads");
		if (wav.samples.size() >= 2) check (near (wav.samples[0], 0.75f) && near (wav.samples[1], -0.75f), "float32 L/R values");
	}
	{
		WavData wav;
		check (loadWavFile (argv[4], wav), "mono loads");
		check (wav.channels == 1 && wav.samples.size() == 100, "mono frame count");
		if (!wav.samples.empty()) check (near (wav.samples[0], 0.5f), "mono value");
	}
	{
		WavData wav;
		check (!loadWavFile (argv[5], wav), "non-WAV file rejected");
		check (!loadWavFile ("/definitely/not/a/file.wav", wav), "missing file rejected");
	}
	std::printf (failures ? "%d failure(s)\n" : "all wavreader tests passed\n", failures);
	return failures ? 1 : 0;
}
