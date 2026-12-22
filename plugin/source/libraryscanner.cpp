#include "libraryscanner.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

#if SMTG_OS_WINDOWS
#include <windows.h>
#endif

namespace
{
std::string envValue (const char* name)
{
	const char* value = std::getenv (name);
	return value ? std::string (value) : std::string ();
}

std::string homeDir ()
{
#if SMTG_OS_WINDOWS
	const std::string userProfile = envValue ("USERPROFILE");
	if (!userProfile.empty())
		return userProfile;
	return envValue ("HOME");
#else
	return envValue ("HOME");
#endif
}
} // namespace

std::vector<std::string> LibraryScanner::libraryDirs ()
{
	std::vector<std::string> dirs;
	if (const std::string overrideDir = envValue ("LOOPER_CLOUD_LIBRARY"); !overrideDir.empty())
		dirs.push_back (overrideDir);

#if SMTG_OS_WINDOWS
	if (const std::string appData = envValue ("APPDATA"); !appData.empty())
		dirs.push_back (appData + "\\LoopCloud\\library");
	const std::string home = homeDir ();
	if (!home.empty())
		dirs.push_back (home + "\\LoopCloud\\library");
#elif SMTG_OS_MACOS
	const std::string home = homeDir ();
	if (!home.empty())
		dirs.push_back (home + "/Library/Application Support/LoopCloud/library");
#else
	if (const std::string xdg = envValue ("XDG_DATA_HOME"); !xdg.empty())
		dirs.push_back (xdg + "/LoopCloud/library");
	const std::string home = homeDir ();
	if (!home.empty())
		dirs.push_back (home + "/.local/share/LoopCloud/library");
#endif

	dirs.push_back ("library");
	return dirs;
}

bool LibraryScanner::hasWavExtension (const std::string& path)
{
	const std::string lower = [&] {
		std::string result = path;
		std::transform (result.begin(), result.end(), result.begin(), [](unsigned char c) {
			return static_cast<char> (std::tolower (c));
		});
		return result;
	} ();
	return lower.size() >= 4 && lower.compare (lower.size() - 4, 4, ".wav") == 0;
}

std::vector<std::string> LibraryScanner::scanWavFiles ()
{
	std::vector<std::string> files;
	for (const std::string& dir : libraryDirs ())
	{
		std::error_code ec;
		if (!std::filesystem::is_directory (std::filesystem::path (dir), ec))
			continue;
		for (const auto& entry : std::filesystem::directory_iterator (dir, ec))
		{
			if (ec || !entry.is_regular_file (ec))
				continue;
			if (hasWavExtension (entry.path().string()))
				files.push_back (entry.path().string());
		}
		if (!files.empty())
			break; // first directory that actually contains loops wins
	}
	std::sort (files.begin(), files.end());
	files.erase (std::unique (files.begin(), files.end()), files.end());
	return files;
}
