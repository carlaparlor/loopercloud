#pragma once

enum
{
	/** parameter ID */
	kVolumeId = 0,	///< 0..1 linear gain (automatable)
	kPanId,			///< 0..1 normalized, -1..1 pan (automatable)
	kRateId,		///< 0..1 normalized -> 0.5x..2.0x playback rate (automatable)
	kLoopId,		///< toggle: loop the sample (automatable)
	kPlayId,		///< toggle: free-running playback (editor/host set)
	kTrackId,		///< 0..1 normalized -> index into the scanned library
	kRefreshId,		///< momentary: rescan the library folder
	kBypassId		///< standard bypass (automatable)
};
