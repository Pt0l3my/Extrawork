#pragma once
// Asks PapyrusUtil's StorageUtil, where Immersive Nudity keeps its state, and calls the mod's own command functions.
// Main thread only; the answers come back later, on a thread of the script engine, and must only store what they bring.

#include <functional>

namespace bridge::papyrus {

struct Answer {
    int number = 0;
    std::string text;
    std::uint32_t form = 0;
};
using Reply = std::function<void(const Answer&)>;

// The keys of no form (nullptr) are the global ones. False when the call couldn't be made; reply is then never called.
bool Int(RE::TESForm* of, const char* key, int missing, Reply reply);
bool String(RE::TESForm* of, const char* key, Reply reply);
bool Form(RE::TESForm* of, const char* key, Reply reply);
bool ListCount(const char* key, Reply reply);
bool ListAt(const char* key, int index, Reply reply);

// function(actor) or function(actor, second) on the script of a quest
bool Command(RE::TESQuest* quest, const char* script, const char* function, RE::Actor* actor, std::optional<bool> second, Reply reply);

}  // namespace bridge::papyrus
