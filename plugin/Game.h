#pragma once
// What the bridge asks the game. Main thread only, but for Log, Main and Seconds.

#include "core/Wording.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bridge::game {

// The bridge's log in SKSE's folder.
void OpenLog(std::string_view name);

// Runs on the game's main thread, soon. Safe from any thread; an exception is logged and goes no further.
void Main(std::function<void()> work);

// Seconds on a steady clock.
double Seconds() noexcept;

// The loaded actor of a form ID, or null.
RE::Actor* Find(std::uint32_t formId);

// THE CHILD GUARD. True for anyone the game flags as a child, anyone of a child race, and whoever can't be read: no event,
// no line and no action of the bridge is ever about them, and none that is intimate reaches them.
bool Refused(RE::Actor* actor);

std::string Name(RE::Actor* actor);

// Everyone awake and near enough who can see either of the two (the second may be null), never the two themselves.
// adultsOnly leaves out everyone the child guard refuses.
std::vector<std::uint32_t> Witnesses(RE::Actor* first, RE::Actor* second, float range, bool adultsOnly);

// Every loaded NPC near enough to talk, and the player, whom the child guard doesn't refuse.
std::vector<std::uint32_t> Adults();

// The "wording" setting's value.
Wording ToWording(std::string_view value) noexcept;

}  // namespace bridge::game
