#include "loopcloud.h"
#include "loopcloudcontroller.h"
#include "loopcloudcids.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"

using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF (stringCompanyName, stringCompanyWeb, stringCompanyEmail)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (LooperCloudProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            "LooperCloud",
	            Vst::kDistributable,
	            LooperCloudVST3Category,
	            FULL_VERSION_STR,
	            kVstVersionString,
	            LooperCloudProcessor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (LooperCloudControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            "LooperCloud Controller",
	            0,
	            "",
	            FULL_VERSION_STR,
	            kVstVersionString,
	            LooperCloudController::createInstance)

END_FACTORY
