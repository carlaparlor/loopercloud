#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Minimal RIFF/WAVE decoder for the VST3 processor: PCM 8/16/24/32-bit and
// IEEE float 32/64, mono or stereo (extra channels are downmixed to the
// first two). Returns interleaved float samples in [-1, 1].
struct WavData
{
	std::vector<float> samples; // interleaved L,R
	uint32_t sampleRate {44100};
	int32_t channels {2};
};

bool loadWavFile (const std::string& path, WavData& out);
