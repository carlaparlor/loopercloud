#pragma once

#include "public.sdk/source/vst/vstaudioeffect.h"
#include "wavreader.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Steinberg {
namespace Vst {

// LooperCloud: plays free WAV loops downloaded by the LoopCloud bridge.
// No audio input, one stereo output, one MIDI event input. Samples are
// loaded on a worker thread and swapped in atomically, so process() never
// touches the disk.
class LooperCloudProcessor : public AudioEffect
{
public:
	LooperCloudProcessor ();
	~LooperCloudProcessor () override;

	static FUnknown* createInstance (void* /*context*/)
	{
		return (IAudioProcessor*) new LooperCloudProcessor;
	}

	tresult PLUGIN_API initialize (FUnknown* context) SMTG_OVERRIDE;
	tresult PLUGIN_API terminate () SMTG_OVERRIDE;
	tresult PLUGIN_API setActive (TBool state) SMTG_OVERRIDE;
	tresult PLUGIN_API process (ProcessData& data) SMTG_OVERRIDE;
	tresult PLUGIN_API setupProcessing (ProcessSetup& newSetup) SMTG_OVERRIDE;
	tresult PLUGIN_API setBusArrangements (SpeakerArrangement* inputs, int32 numIns,
	                                       SpeakerArrangement* outputs,
	                                       int32 numOuts) SMTG_OVERRIDE;
	tresult PLUGIN_API canProcessSampleSize (int32 symbolicSampleSize) SMTG_OVERRIDE;
	tresult PLUGIN_API setState (IBStream* state) SMTG_OVERRIDE;
	tresult PLUGIN_API getState (IBStream* state) SMTG_OVERRIDE;

	// Exposed for tests and debugging.
	const std::vector<std::string>& libraryFiles () const { return files; }
	void rescan ();

protected:
	void requestLoad (int32 index);
	void startPlayback ();
	void stopPlayback ();
	void render (ProcessData& data);

	float volume {0.8f};
	float pan {0.f}; // -1..1
	float rateNorm {0.5f}; // 0..1 -> 0.5x..2.0x
	bool loopEnabled {true};
	bool playing {false};
	bool bypass {false};
	int32 trackIndex {0};
	int32 hostSampleRate {44100};

	std::vector<std::string> files;
	// C++17 has no atomic<shared_ptr>; a short mutex guard around the
	// pointer swap is enough — the file load itself happens off-thread.
	std::shared_ptr<const WavData> currentSample;
	std::mutex sampleMutex;
	std::thread loaderThread;
	std::mutex loaderMutex;
	bool loaderRunning {false};
	double position {0.0};
	float velocityGain {1.f};
	float fade {0.f}; // short fade-in envelope to avoid clicks on start
};

} // namespace Vst
} // namespace Steinberg
