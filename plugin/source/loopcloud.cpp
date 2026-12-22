#include "loopcloud.h"
#include "loopcloudcids.h"
#include "loopcloudparamids.h"
#include "libraryscanner.h"

#include "public.sdk/source/vst/vstaudioprocessoralgo.h"
#include "public.sdk/source/vst/vsthelpers.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/vstpresetkeys.h"

#include "base/source/fstreamer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Steinberg {
namespace Vst {

LooperCloudProcessor::LooperCloudProcessor ()
{
	setControllerClass (LooperCloudControllerUID);
}

LooperCloudProcessor::~LooperCloudProcessor ()
{
	{
		std::lock_guard<std::mutex> lock (loaderMutex);
		loaderRunning = false;
	}
	if (loaderThread.joinable())
		loaderThread.join();
}

tresult PLUGIN_API LooperCloudProcessor::initialize (FUnknown* context)
{
	tresult result = AudioEffect::initialize (context);
	if (result != kResultOk)
		return result;

	addAudioOutput (STR16 ("Stereo Out"), SpeakerArr::kStereo);
	addEventInput (STR16 ("Event In"), 1);
	rescan ();
	return kResultOk;
}

tresult PLUGIN_API LooperCloudProcessor::terminate ()
{
	return AudioEffect::terminate ();
}

tresult PLUGIN_API LooperCloudProcessor::setActive (TBool state)
{
	if (state)
	{
		position = 0.0;
		fade = 0.f;
	}
	return AudioEffect::setActive (state);
}

tresult PLUGIN_API LooperCloudProcessor::setupProcessing (ProcessSetup& newSetup)
{
	hostSampleRate = newSetup.sampleRate > 0 ? static_cast<int32> (newSetup.sampleRate) : 44100;
	position = 0.0;
	return AudioEffect::setupProcessing (newSetup);
}

tresult PLUGIN_API LooperCloudProcessor::setBusArrangements (SpeakerArrangement* /*inputs*/, int32 /*numIns*/,
                                                              SpeakerArrangement* outputs, int32 numOuts)
{
	if (numOuts == 1 && outputs[0] == SpeakerArr::kStereo)
		return kResultOk;
	return kResultFalse;
}

tresult PLUGIN_API LooperCloudProcessor::canProcessSampleSize (int32 symbolicSampleSize)
{
	return (symbolicSampleSize == kSample32 || symbolicSampleSize == kSample64)
	       ? kResultOk
	       : kResultFalse;
}

void LooperCloudProcessor::rescan ()
{
	files = LibraryScanner::scanWavFiles ();
	if (trackIndex >= static_cast<int32> (files.size()))
		trackIndex = 0;
	if (!files.empty())
		requestLoad (trackIndex);
}

void LooperCloudProcessor::requestLoad (int32 index)
{
	if (index < 0 || index >= static_cast<int32> (files.size()))
		return;
	trackIndex = index;
	std::string path = files[static_cast<size_t> (index)];

	// Join the previous load WITHOUT holding the mutex — the loader
	// takes the mutex to report completion, so joining under the lock
	// would deadlock.
	std::thread previous;
	{
		std::lock_guard<std::mutex> lock (loaderMutex);
		if (loaderThread.joinable())
			previous = std::move (loaderThread);
	}
	if (previous.joinable())
		previous.join ();
	loaderRunning = true;
	loaderThread = std::thread ([this, path] {
		WavData loaded;
		if (loadWavFile (path, loaded))
		{
			auto sample = std::make_shared<const WavData> (std::move (loaded));
			std::lock_guard<std::mutex> lock (sampleMutex);
			currentSample = std::move (sample);
		}
		std::lock_guard<std::mutex> lock (loaderMutex);
		loaderRunning = false;
	});
}

void LooperCloudProcessor::startPlayback ()
{
	playing = true;
	position = 0.0;
	fade = 0.f;
}

void LooperCloudProcessor::stopPlayback ()
{
	playing = false;
	position = 0.0;
}

tresult PLUGIN_API LooperCloudProcessor::setState (IBStream* state)
{
	IBStreamer streamer (state, kLittleEndian);
	if (streamer.readFloat (volume) == false)
		return kResultFalse;
	if (streamer.readFloat (pan) == false)
		return kResultFalse;
	if (streamer.readFloat (rateNorm) == false)
		return kResultFalse;
	int32 loopValue = 0, playValue = 0, trackValue = 0;
	if (streamer.readInt32 (loopValue) == false)
		return kResultFalse;
	if (streamer.readInt32 (playValue) == false)
		return kResultFalse;
	if (streamer.readInt32 (trackValue) == false)
		return kResultFalse;
	loopEnabled = loopValue != 0;
	playing = playValue != 0;
	trackIndex = trackValue;
	rescan ();
	return kResultOk;
}

tresult PLUGIN_API LooperCloudProcessor::getState (IBStream* state)
{
	IBStreamer streamer (state, kLittleEndian);
	streamer.writeFloat (volume);
	streamer.writeFloat (pan);
	streamer.writeFloat (rateNorm);
	streamer.writeInt32 (loopEnabled ? 1 : 0);
	streamer.writeInt32 (playing ? 1 : 0);
	streamer.writeInt32 (trackIndex);
	streamer.writeInt32 (bypass ? 1 : 0);
	return kResultOk;
}

tresult PLUGIN_API LooperCloudProcessor::process (ProcessData& data)
{
	// 1) Parameter changes.
	if (IParameterChanges* paramChanges = data.inputParameterChanges)
	{
		const int32 numParams = paramChanges->getParameterCount ();
		for (int32 i = 0; i < numParams; ++i)
		{
			if (IParamValueQueue* queue = paramChanges->getParameterData (i))
			{
				ParamValue value = 0;
				int32 sampleOffset = 0;
				if (queue->getPoint (queue->getPointCount () - 1, sampleOffset, value) != kResultTrue)
					continue;
				switch (queue->getParameterId ())
				{
					case kVolumeId: volume = std::clamp (static_cast<float> (value), 0.f, 1.f); break;
					case kPanId: pan = std::clamp (static_cast<float> (value) * 2.f - 1.f, -1.f, 1.f); break;
					case kRateId: rateNorm = std::clamp (static_cast<float> (value), 0.f, 1.f); break;
					case kLoopId: loopEnabled = value > 0.5; break;
					case kPlayId:
						if (value > 0.5 && !playing)
							startPlayback ();
						else if (value <= 0.5 && playing)
							stopPlayback ();
						break;
					case kTrackId: {
						if (!files.empty())
						{
							const int32 next = static_cast<int32> (std::lround (
								static_cast<float> (value) * static_cast<float> (files.size() - 1)));
							if (next != trackIndex)
								requestLoad (next);
						}
					} break;
					case kRefreshId:
						if (value > 0.5)
							rescan ();
						break;
					case kBypassId: bypass = value > 0.5; break;
					default: break;
				}
			}
		}
	}

	// 2) MIDI events: note-on starts the loop, note-off stops it.
	if (IEventList* eventList = data.inputEvents)
	{
		const int32 numEvents = eventList->getEventCount ();
		for (int32 i = 0; i < numEvents; ++i)
		{
			Event event {};
			if (eventList->getEvent (i, event) != kResultOk)
				continue;
			switch (event.type)
			{
				case Event::kNoteOnEvent:
					velocityGain = static_cast<float> (event.noteOn.velocity) / 127.f;
					startPlayback ();
					break;
				case Event::kNoteOffEvent:
					stopPlayback ();
					break;
				default: break;
			}
		}
	}

	// 3) Render.
	if (data.numOutputs == 0 || bypass)
	{
		if (data.numOutputs > 0)
		{
			const uint32 bytes = getSampleFramesSizeInBytes (processSetup, data.numSamples);
			void** out = getChannelBuffersPointer (processSetup, data.outputs[0]);
			for (int32 ch = 0; ch < data.outputs[0].numChannels; ++ch)
				std::memset (out[ch], 0, bytes);
			data.outputs[0].silenceFlags = getChannelMask (data.outputs[0].numChannels);
		}
		return kResultOk;
	}
	render (data);
	return kResultOk;
}

void LooperCloudProcessor::render (ProcessData& data)
{
	std::shared_ptr<const WavData> sample;
	{
		std::lock_guard<std::mutex> lock (sampleMutex);
		sample = currentSample;
	}
	void** out = getChannelBuffersPointer (processSetup, data.outputs[0]);
	const int32 numChannels = data.outputs[0].numChannels;
	const int32 numSamples = data.numSamples;

	if (!sample || sample->samples.empty() || !playing)
	{
		const uint32 bytes = getSampleFramesSizeInBytes (processSetup, numSamples);
		for (int32 ch = 0; ch < numChannels; ++ch)
			std::memset (out[ch], 0, bytes);
		data.outputs[0].silenceFlags = getChannelMask (numChannels);
		return;
	}

	data.outputs[0].silenceFlags = 0;
	const double rate = std::pow (2.0, static_cast<double> (rateNorm) * 2.0 - 1.0); // 0.5x..2.0x
	const double step = static_cast<double> (sample->sampleRate) / static_cast<double> (hostSampleRate) * rate;
	const double frames = static_cast<double> (sample->samples.size()) / static_cast<double> (sample->channels);
	const float gain = volume * velocityGain;
	// Constant-power pan.
	const float panAngle = (pan * 0.5f + 0.5f) * static_cast<float> (1.57079632679);
	const float panL = std::cos (panAngle);
	const float panR = std::sin (panAngle);

	for (int32 i = 0; i < numSamples; ++i)
	{
		float left = 0.f, right = 0.f;
		if (position >= 0.0 && position < frames)
		{
			const size_t idx0 = static_cast<size_t> (position);
			const size_t idx1 = idx0 + 1 < static_cast<size_t> (frames) ? idx0 + 1 : idx0;
			const float frac = static_cast<float> (position - static_cast<double> (idx0));
			const size_t base0 = idx0 * static_cast<size_t> (sample->channels);
			const size_t base1 = idx1 * static_cast<size_t> (sample->channels);
			left = sample->samples[base0] * (1.f - frac) + sample->samples[base1] * frac;
			right = sample->channels > 1
			            ? sample->samples[base0 + 1] * (1.f - frac) + sample->samples[base1 + 1] * frac
			            : left;
			position += step;
			if (position >= frames)
			{
				if (loopEnabled)
					position -= frames;
				else
				{
					position = 0.0;
					playing = false;
				}
			}
		}
		// 128-sample fade-in on (re)start.
		if (fade < 1.f)
			fade = std::min (1.f, fade + 1.f / 128.f);
		left *= gain * panL * fade;
		right *= gain * panR * fade;

		if (data.symbolicSampleSize == kSample32)
		{
			(static_cast<float*> (out[0]))[i] = left;
			if (numChannels > 1)
				(static_cast<float*> (out[1]))[i] = right;
		}
		else
		{
			(static_cast<double*> (out[0]))[i] = static_cast<double> (left);
			if (numChannels > 1)
				(static_cast<double*> (out[1]))[i] = static_cast<double> (right);
		}
	}
}

} // namespace Vst
} // namespace Steinberg
