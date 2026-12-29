#pragma once
// SkyrimNet's C++ API, looked up at run time: only the functions the bridge uses, declared here with the signatures
// of SkyrimNet's MIT-licensed CppAPI/PublicAPI.h (API v22). std::string and std::function cross the DLL boundary, so
// the bridge is built with MSVC v143 and the static runtime, as that header asks.

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace bridge::sn {

// At kDataLoaded. False when SkyrimNet isn't loaded or is older than the bridge needs; the log says which.
bool Connect();
int Version() noexcept;

// A stored event type of one text field, which draws no reaction of its own.
bool EventType(const char* type, const char* name, const char* description);

// Stores an event of the type for the audience named, which must not be empty. Any thread; everyone must be loaded.
bool Tell(const char* type, const std::string& text, std::uint32_t from, std::uint32_t to, const std::vector<std::uint32_t>& audience);

// The same as a direct narration: it is stored, and the NPC it comes from answers it aloud.
bool TellAndAnswer(const std::string& text, std::uint32_t from, std::uint32_t to, const std::vector<std::uint32_t>& audience);

std::uint64_t Uuid(std::uint32_t formId) noexcept;
std::set<std::uint64_t> Uuids(const std::vector<std::uint32_t>& formIds);
std::uint32_t FormId(std::uint64_t uuid) noexcept;

// A value of the bridge's page under Settings > Plugins.
std::string Setting(const char* plugin, const char* key, const char* fallback);
bool Switch(const char* plugin, const char* key, bool fallback);
int Number(const char* plugin, const char* key, int fallback, int lowest, int highest);
// The same, but nothing when the page has no such value, as before SkyrimNet has read it.
std::optional<std::string> Stored(const char* plugin, const char* key);
// Everything the page says, as JSON: compared, never parsed. "" when SkyrimNet can't say.
std::string Page(const char* plugin);

// The callbacks run on SkyrimNet's workers: no game calls in them.
bool Decorator(const char* name, const char* description, std::function<std::string(std::uint64_t)> callback);
// can: a worker thread. run: the game's main thread. False when this SkyrimNet has no native action handlers (before v22).
bool Action(const char* handler, std::function<bool(std::uint64_t)> can, std::function<bool(std::uint64_t, const char*)> run);

}  // namespace bridge::sn
