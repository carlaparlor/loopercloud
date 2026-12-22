#include "wavreader.h"

#include <cstring>
#include <fstream>

namespace
{
uint16_t readU16 (const unsigned char* p)
{
	return static_cast<uint16_t> (p[0] | (p[1] << 8));
}

uint32_t readU32 (const unsigned char* p)
{
	return static_cast<uint32_t> (p[0]) | (static_cast<uint32_t> (p[1]) << 8) |
	       (static_cast<uint32_t> (p[2]) << 16) | (static_cast<uint32_t> (p[3]) << 24);
}

int32_t readI32 (const unsigned char* p)
{
	return static_cast<int32_t> (readU32 (p));
}

float readF32 (const unsigned char* p)
{
	float value;
	std::memcpy (&value, p, sizeof (value));
	return value;
}

double readF64 (const unsigned char* p)
{
	double value;
	std::memcpy (&value, p, sizeof (value));
	return value;
}
} // namespace

bool loadWavFile (const std::string& path, WavData& out)
{
	std::ifstream in (path, std::ios::binary);
	if (!in)
		return false;

	std::vector<unsigned char> bytes ((std::istreambuf_iterator<char> (in)),
	                                  std::istreambuf_iterator<char> ());
	if (bytes.size() < 44)
		return false;
	if (std::memcmp (bytes.data(), "RIFF", 4) != 0 || std::memcmp (bytes.data() + 8, "WAVE", 4) != 0)
		return false;

	uint16_t audioFormat = 0;
	uint16_t channels = 0;
	uint32_t sampleRate = 0;
	uint16_t bitsPerSample = 0;
	const unsigned char* dataChunk = nullptr;
	uint32_t dataSize = 0;

	size_t offset = 12;
	while (offset + 8 <= bytes.size())
	{
		const unsigned char* chunkId = bytes.data() + offset;
		uint32_t chunkSize = readU32 (bytes.data() + offset + 4);
		size_t chunkStart = offset + 8;
		if (chunkStart + chunkSize > bytes.size())
			break;
		if (std::memcmp (chunkId, "fmt ", 4) == 0 && chunkSize >= 16)
		{
			const unsigned char* fmt = bytes.data() + chunkStart;
			audioFormat = readU16 (fmt);
			channels = readU16 (fmt + 2);
			sampleRate = readU32 (fmt + 4);
			bitsPerSample = readU16 (fmt + 14);
			// WAVE_FORMAT_EXTENSIBLE: the real format lives in the sub-format GUID.
			if (audioFormat == 0xFFFE && chunkSize >= 40)
			{
				audioFormat = readU16 (fmt + 24);
			}
		}
		else if (std::memcmp (chunkId, "data", 4) == 0)
		{
			dataChunk = bytes.data() + chunkStart;
			dataSize = chunkSize;
			break;
		}
		offset = chunkStart + chunkSize + (chunkSize & 1); // chunks are word-aligned
	}

	if (!dataChunk || channels == 0 || sampleRate == 0)
		return false;
	if (audioFormat != 1 && audioFormat != 3) // PCM or IEEE float only
		return false;

	const int32_t bytesPerSample = (bitsPerSample + 7) / 8;
	if (bytesPerSample <= 0)
		return false;
	const uint32_t frames = dataSize / (static_cast<uint32_t> (channels) * static_cast<uint32_t> (bytesPerSample));
	if (frames == 0)
		return false;

	out.sampleRate = sampleRate;
	out.channels = channels > 1 ? 2 : 1;
	out.samples.resize (static_cast<size_t> (frames) * static_cast<size_t> (out.channels));

	for (uint32_t frame = 0; frame < frames; ++frame)
	{
		for (int32_t ch = 0; ch < out.channels; ++ch)
		{
			const unsigned char* sample = dataChunk + (static_cast<size_t> (frame) * channels + static_cast<size_t> (ch)) * static_cast<size_t> (bytesPerSample);
			float value = 0.f;
			if (audioFormat == 3)
			{
				if (bitsPerSample == 32)
					value = readF32 (sample);
				else if (bitsPerSample == 64)
					value = static_cast<float> (readF64 (sample));
				else
					return false;
			}
			else // PCM
			{
				switch (bitsPerSample)
				{
					case 8: value = (static_cast<float> (sample[0]) - 128.f) / 128.f; break;
					case 16: value = static_cast<float> (readI32 (sample) & 0xFFFF) / 32768.f; break;
					case 24: {
						int32_t v = sample[0] | (sample[1] << 8) | (sample[2] << 16);
						if (v & 0x800000) v |= ~0xFFFFFF;
						value = static_cast<float> (v) / 8388608.f;
					} break;
					case 32: value = static_cast<float> (readI32 (sample)) / 2147483648.f; break;
					default: return false;
				}
			}
			// 16-bit: reinterpret the low 16 bits as a signed value.
			if (audioFormat == 1 && bitsPerSample == 16)
			{
				int16_t v;
				std::memcpy (&v, sample, sizeof (v));
				value = static_cast<float> (v) / 32768.f;
			}
			out.samples[static_cast<size_t> (frame) * static_cast<size_t> (out.channels) + static_cast<size_t> (ch)] = value;
		}
	}
	return true;
}
