#pragma once

#include <string>
#include <vector>

// Finds the LoopCloud library folder and lists the .wav files in it.
// Search order: $LOOPER_CLOUD_LIBRARY, then the per-OS default the bridge
// writes to, then ./library next to the working directory.
class LibraryScanner
{
public:
	static std::vector<std::string> libraryDirs ();
	static std::vector<std::string> scanWavFiles ();

private:
	static bool hasWavExtension (const std::string& path);
};
