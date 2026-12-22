#include "bridgeclient.h"

#include <array>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstring>

#if SMTG_OS_WINDOWS
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{
#if SMTG_OS_WINDOWS
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

void closeSocket (SocketHandle socket)
{
#if SMTG_OS_WINDOWS
	closesocket (socket);
#else
	::close (socket);
#endif
}

std::string urlEncode (const std::string& value)
{
	static const char* hex = "0123456789ABCDEF";
	std::string out;
	for (unsigned char c : value)
	{
		if (std::isalnum (c) || c == '-' || c == '_' || c == '.' || c == '~')
			out += static_cast<char> (c);
		else
		{
			out += '%';
			out += hex[(c >> 4) & 0xF];
			out += hex[c & 0xF];
		}
	}
	return out;
}

} // namespace

BridgeClient& BridgeClient::instance ()
{
	static BridgeClient client;
	return client;
}

std::string BridgeClient::httpRequest (const std::string& method, const std::string& path,
                                       const std::string& body, int timeoutSeconds)
{
#if SMTG_OS_WINDOWS
	WSADATA data {};
	WSStartup (MAKEWORD (2, 2), &data);
#endif
	SocketHandle socket = kInvalidSocket;
	addrinfo hints {};
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	addrinfo* result = nullptr;
	if (getaddrinfo ("127.0.0.1", "8765", &hints, &result) != 0)
		return "";
	for (addrinfo* ai = result; ai; ai = ai->ai_next)
	{
		socket = ::socket (ai->ai_family, ai->ai_socktype, ai->ai_protocol);
		if (socket == kInvalidSocket)
			continue;
		// Short connect timeout so a stopped bridge fails fast.
		struct timeval tv {2, 0};
#if SMTG_OS_WINDOWS
		setsockopt (socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*> (&tv), sizeof (tv));
		setsockopt (socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*> (&tv), sizeof (tv));
#else
		setsockopt (socket, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof (tv));
		setsockopt (socket, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof (tv));
#endif
		if (::connect (socket, ai->ai_addr, static_cast<int> (ai->ai_addrlen)) == 0)
			break;
		closeSocket (socket);
		socket = kInvalidSocket;
	}
	freeaddrinfo (result);
	if (socket == kInvalidSocket)
		return "";

	std::string request = method + " " + path + " HTTP/1.1\r\n"
	                      "Host: 127.0.0.1:8765\r\n"
	                      "Accept: application/json\r\n"
	                      "Connection: close\r\n";
	if (!body.empty())
	{
		request += "Content-Type: application/json\r\n";
		request += "Content-Length: " + std::to_string (body.size ()) + "\r\n";
	}
	request += "\r\n";
	request += body;

	if (send (socket, request.data(), static_cast<int> (request.size()), 0) <= 0)
	{
		closeSocket (socket);
		return "";
	}
	std::string response;
	std::array<char, 8192> buffer {};
	for (;;)
	{
		const int received = recv (socket, buffer.data(), static_cast<int> (buffer.size()), 0);
		if (received <= 0)
			break;
		response.append (buffer.data(), static_cast<size_t> (received));
	}
	closeSocket (socket);
#if SMTG_OS_WINDOWS
	WSACleanup ();
#endif

	// Strip the status line + headers; keep the JSON body.
	const size_t headerEnd = response.find ("\r\n\r\n");
	if (headerEnd == std::string::npos)
		return "";
	const std::string statusLine = response.substr (0, response.find ("\r\n"));
	if (statusLine.find (" 200 ") == std::string::npos && statusLine.find (" 200\r") == std::string::npos)
	{
		// Keep the error body readable for the editor's status label.
		return response.substr (headerEnd + 4);
	}
	return response.substr (headerEnd + 4);
}

std::string jsonStringField (const std::string& json, const std::string& key)
{
	const std::string needle = "\"" + key + "\"";
	const size_t keyPos = json.find (needle);
	if (keyPos == std::string::npos)
		return "";
	const size_t colon = json.find (':', keyPos + needle.size());
	if (colon == std::string::npos)
		return "";
	size_t pos = colon + 1;
	while (pos < json.size() && std::isspace (static_cast<unsigned char> (json[pos])))
		++pos;
	if (pos >= json.size() || json[pos] != '"')
		return ""; // numbers/bools/null are not needed as strings here
	++pos;
	std::string value;
	while (pos < json.size() && json[pos] != '"')
	{
		if (json[pos] == '\\' && pos + 1 < json.size())
			++pos;
		value += json[pos++];
	}
	return value;
}

BridgeItem parseItemObject (const std::string& object)
{
	BridgeItem item;
	item.id = BridgeClient::jsonStringField (object, "id");
	item.kind = BridgeClient::jsonStringField (object, "kind");
	item.title = BridgeClient::jsonStringField (object, "title");
	item.author = BridgeClient::jsonStringField (object, "author");
	item.bpm = BridgeClient::jsonStringField (object, "bpm");
	item.key = BridgeClient::jsonStringField (object, "key");
	item.genre = BridgeClient::jsonStringField (object, "genre");
	item.category = BridgeClient::jsonStringField (object, "category");
	item.cached = object.find ("\"cached\": true") != std::string::npos ||
	              object.find ("\"cached\":true") != std::string::npos ||
	              object.find ("\"playable\": true") != std::string::npos;
	return item;
}

std::vector<std::string> BridgeClient::splitTopLevel (const std::string& json, char separator)
{
	// Split only at depth 0 outside strings (used for the "items" array).
	std::vector<std::string> parts;
	int depth = 0;
	bool inString = false;
	bool escaped = false;
	size_t start = 0;
	for (size_t i = 0; i < json.size(); ++i)
	{
		const char c = json[i];
		if (escaped)
		{
			escaped = false;
			continue;
		}
		if (c == '\\' && inString)
		{
			escaped = true;
			continue;
		}
		if (c == '"')
			inString = !inString;
		else if (!inString)
		{
			if (c == '{' || c == '[')
				++depth;
			else if (c == '}' || c == ']')
				--depth;
			else if (c == separator && depth == 0)
			{
				parts.push_back (json.substr (start, i - start));
				start = i + 1;
			}
		}
	}
	if (start < json.size())
		parts.push_back (json.substr (start));
	return parts;
}

BridgeResult BridgeClient::health ()
{
	BridgeResult result;
	const std::string body = httpRequest ("GET", "/api/health", "");
	if (body.empty())
	{
		result.error = "Bridge not running — press 'Open Bridge' or run `loopcloud serve`.";
		return result;
	}
	if (body.find ("\"ok\": true") == std::string::npos && body.find ("\"ok\":true") == std::string::npos)
	{
		result.error = jsonStringField (body, "error");
		return result;
	}
	result.ok = true;
	result.loggedIn = body.find ("\"logged_in\": true") != std::string::npos;
	result.libraryDir = jsonStringField (body, "library_dir");
	return result;
}

BridgeResult BridgeClient::search (const std::string& query, const std::string& kind)
{
	BridgeResult result;
	std::string path = "/api/search?kind=" + urlEncode (kind) + "&per_page=25";
	if (!query.empty())
		path += "&q=" + urlEncode (query);
	const std::string body = httpRequest ("GET", path, "");
	if (body.empty())
	{
		result.error = "Bridge not running — start it first.";
		return result;
	}
	if (body.find ("\"items\"") == std::string::npos)
	{
		result.error = jsonStringField (body, "error");
		if (result.error.empty())
			result.error = "Search failed.";
		return result;
	}
	const size_t arrayStart = body.find ('[', body.find ("\"items\""));
	const size_t arrayEnd = body.rfind (']');
	if (arrayStart == std::string::npos || arrayEnd <= arrayStart)
		return result;
	const std::string array = body.substr (arrayStart + 1, arrayEnd - arrayStart - 1);
	for (const std::string& part : splitTopLevel (array, ','))
	{
		// Objects are separated by ", " but top-level splitting at depth 0
		// already kept nested commas inside objects; re-scan braces instead.
		(void) part;
	}
	// Robust object scan: walk braces at depth 1 of the array.
	size_t pos = 0;
	while (pos < array.size())
	{
		const size_t open = array.find ('{', pos);
		if (open == std::string::npos)
			break;
		int depth = 0;
		size_t end = open;
		for (; end < array.size(); ++end)
		{
			if (array[end] == '{')
				++depth;
			else if (array[end] == '}')
			{
				--depth;
				if (depth == 0)
					break;
			}
		}
		if (depth != 0)
			break;
		BridgeItem item = parseItemObject (array.substr (open, end - open + 1));
		if (!item.id.empty())
			result.items.push_back (std::move (item));
		pos = end + 1;
	}
	result.ok = true;
	return result;
}

BridgeResult BridgeClient::library ()
{
	BridgeResult result;
	const std::string body = httpRequest ("GET", "/api/library", "");
	if (body.empty())
	{
		result.error = "Bridge not running — start it first.";
		return result;
	}
	if (body.find ("\"items\"") == std::string::npos)
	{
		result.error = jsonStringField (body, "error");
		return result;
	}
	result.ok = true;
	result.libraryDir = jsonStringField (body, "library_dir");
	const size_t arrayStart = body.find ('[', body.find ("\"items\""));
	const size_t arrayEnd = body.rfind (']');
	if (arrayStart == std::string::npos || arrayEnd <= arrayStart)
		return result;
	const std::string array = body.substr (arrayStart + 1, arrayEnd - arrayStart - 1);
	size_t pos = 0;
	while (pos < array.size())
	{
		const size_t open = array.find ('{', pos);
		if (open == std::string::npos)
			break;
		int depth = 0;
		size_t end = open;
		for (; end < array.size(); ++end)
		{
			if (array[end] == '{')
				++depth;
			else if (array[end] == '}')
			{
				--depth;
				if (depth == 0)
					break;
			}
		}
		if (depth != 0)
			break;
		BridgeItem item = parseItemObject (array.substr (open, end - open + 1));
		if (!item.id.empty())
		{
			item.cached = true;
			result.items.push_back (std::move (item));
		}
		pos = end + 1;
	}
	return result;
}

bool BridgeClient::download (const std::string& kind, const std::string& id, std::string& error)
{
	const std::string bodyJson = "{\"kind\": \"" + kind + "\", \"id\": \"" + id + "\"}";
	const std::string response = httpRequest ("POST", "/api/download", bodyJson, 30);
	if (response.empty())
	{
		error = "Bridge not running — start it first.";
		return false;
	}
	if (response.find ("\"ok\": true") != std::string::npos)
		return true;
	error = jsonStringField (response, "error");
	if (error.empty())
		error = "Download failed.";
	return false;
}
