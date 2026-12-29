#pragma once
// Immersive Nudity's own settings, from the bridge's page. The mod has no ini: it keeps them in the save, where its MCM
// sets them, so the page sets them the way the MCM does. A setting is set only when the page says something new, and what
// the page last said is kept in the save beside the mod's own state. So whatever the player sets in the MCM stays until
// the page is changed again, and every save gets the page's changes when it is loaded.

#include <array>
#include <cstddef>

namespace bridge::own {

enum Setting : std::size_t { Enabled, Bathing, Privy, Volume, Protect, Where, Scan, Tubs, WashStands, Privies, Pots, Faces, Logs, kSettings };
using Values = std::array<int, kSettings>;   // switches 0 and 1, the volume in per cent, the place 0 to 4, the scan in seconds

inline constexpr Values kStandard{1, 1, 1, 50, 0, 2, 30, 1, 1, 1, 1, 0, 0};   // the mod's own defaults, and the page's

// Main thread, once, when the mod's file is known to be loaded.
void Start(RE::TESQuest* manager);
// Main thread: another game begins or is loaded, or ends (playing false).
void OnLoad(bool playing);
// The worker, at each reading of the page. Has the main thread set what is new, once the page has stayed the same from one
// reading to the next.
void Tick(const Values& page);

}  // namespace bridge::own
