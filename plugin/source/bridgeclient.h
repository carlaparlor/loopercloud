#pragma once

#include <string>
#include <vector>

// Talks to the local LoopCloud bridge (http://127.0.0.1:8765) over a raw
// socket — no libcurl dependency inside the plugin. All calls run on the
// GUI thread and carry a short timeout, so a stopped bridge degrades to an
// error label instead of hanging the DAW.
struct BridgeItem
{
	std::string id;
	std::string kind;
	std::string title;
	std::string author;
	std::string bpm;
	std::string key;
	std::string genre;
	std::string category;
	bool cached {false};
};

struct BridgeResult
{
	bool ok {false};
	std::string error;
	std::vector<BridgeItem> items;
	std::string libraryDir;
	bool loggedIn {false};
};

class BridgeClient
{
public:
	static BridgeClient& instance ();

	BridgeResult health ();
	BridgeResult search (const std::string& query, const std::string& kind);
	BridgeResult library ();
	bool download (const std::string& kind, const std::string& id, std::string& error);

	// Helpers (used by the item parser below).
	static std::string jsonStringField (const std::string& json, const std::string& key);
	static std::vector<std::string> splitTopLevel (const std::string& json, char separator);

private:
	BridgeClient () = default;
	std::string httpRequest (const std::string& method, const std::string& path,
	                         const std::string& body, int timeoutSeconds = 6);
};
