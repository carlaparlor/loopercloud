#include "loopcloudcontroller.h"
#include "loopcloudcids.h"
#include "loopcloudparamids.h"
#if defined(LOOPCLOUD_HAS_VSTGUI)
#include "loopcloudeditor.h"
#endif

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "base/source/fstring.h"
#include "base/source/fstreamer.h"

using namespace Steinberg;

tresult PLUGIN_API Vst::LooperCloudController::initialize (FUnknown* context)
{
	tresult result = EditControllerEx1::initialize (context);
	if (result != kResultOk)
		return result;

	UnitInfo unitInfo {};
	unitInfo.id = 1;
	unitInfo.parentUnitId = kRootUnitId;
	Steinberg::UString (unitInfo.name, USTRINGSIZE (unitInfo.name)).assign (USTRING ("LooperCloud"));
	unitInfo.programListId = kNoProgramListId;
	addUnit (new Unit (unitInfo));

	// Volume: 0..1 (default 0.8)
	parameters.addParameter (STR16 ("Volume"), nullptr, kStepCountContinuous, 0.8f,
	                         ParameterInfo::kCanAutomate, kVolumeId);
	// Pan: normalized 0..1 maps to -1..1 in the processor.
	parameters.addParameter (STR16 ("Pan"), nullptr, kStepCountContinuous, 0.5f,
	                         ParameterInfo::kCanAutomate, kPanId);
	// Rate: normalized 0..1 maps to 0.5x..2.0x in the processor.
	parameters.addParameter (STR16 ("Rate"), nullptr, kStepCountContinuous, 0.5f,
	                         ParameterInfo::kCanAutomate, kRateId);
	parameters.addParameter (STR16 ("Loop"), nullptr, kStepCountToggle, 1.f,
	                         ParameterInfo::kCanAutomate, kLoopId);
	parameters.addParameter (STR16 ("Play"), nullptr, kStepCountToggle, 0.f,
	                         ParameterInfo::kCanAutomate, kPlayId);
	parameters.addParameter (STR16 ("Track"), nullptr, kStepCountContinuous, 0.f,
	                         ParameterInfo::kCanAutomate, kTrackId);
	parameters.addParameter (STR16 ("Refresh"), nullptr, kStepCountToggle, 0.f,
	                         ParameterInfo::kCanAutomate, kRefreshId);
	parameters.addParameter (STR16 ("Bypass"), nullptr, kStepCountToggle, 0.f,
	                         ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, kBypassId);

	for (int32 i = 0; i < parameters.getParameterCount (); ++i)
		if (auto* param = parameters.getParameter (i))
			param->setUnitID (1);

	return kResultOk;
}

tresult PLUGIN_API Vst::LooperCloudController::terminate ()
{
	return EditControllerEx1::terminate ();
}

tresult PLUGIN_API Vst::LooperCloudController::setComponentState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	IBStreamer streamer (state, kLittleEndian);
	float volume = 0.8f, pan = 0.5f, rate = 0.5f;
	int32 loopValue = 1, playValue = 0, trackValue = 0, bypassValue = 0;
	if (streamer.readFloat (volume) == false)
		return kResultFalse;
	if (streamer.readFloat (pan) == false)
		return kResultFalse;
	if (streamer.readFloat (rate) == false)
		return kResultFalse;
	if (streamer.readInt32 (loopValue) == false)
		return kResultFalse;
	if (streamer.readInt32 (playValue) == false)
		return kResultFalse;
	if (streamer.readInt32 (trackValue) == false)
		return kResultFalse;
	// Bypass was added last; tolerate older states without it.
	streamer.readInt32 (bypassValue);
	setParamNormalized (kVolumeId, volume);
	setParamNormalized (kPanId, pan);
	setParamNormalized (kRateId, rate);
	setParamNormalized (kLoopId, loopValue ? 1.f : 0.f);
	setParamNormalized (kPlayId, playValue ? 1.f : 0.f);
	setParamNormalized (kBypassId, bypassValue ? 1.f : 0.f);
	// Track is normalized against the library size the processor sees;
	// the editor re-applies the index after refreshing its library list.
	(void) trackValue;
	return kResultOk;
}

IPlugView* PLUGIN_API Vst::LooperCloudController::createView (const char* name)
{
#if defined(LOOPCLOUD_HAS_VSTGUI)
	if (ConstString (name) == ViewType::kEditor)
		return new LooperCloudEditor (this);
#else
	(void) name;
#endif
	return nullptr; // headless build: audio-only, no editor
}

tresult PLUGIN_API Vst::LooperCloudController::setState (IBStream* state)
{
	return EditControllerEx1::setState (state);
}

tresult PLUGIN_API Vst::LooperCloudController::getState (IBStream* state)
{
	return EditControllerEx1::getState (state);
}
