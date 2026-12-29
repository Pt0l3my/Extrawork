#pragma once
// Touching You's own settings, from the bridge's page into hcInteraction.ini (core/IniSettings.h says when), and the touch
// key in force.

#include "core/IniSettings.h"

namespace bridge::own {

// Main thread, once, before anything else here: finds the file and reads the touch key.
void Start(const char* plugin);

// The worker, now and then: looks whether the page has changed and has the main thread write what the player changed.
// playing: a game is loaded, so scripts run.
void Tick(double now, bool playing, touch::IniMode mode);

// The touch key's scan code, as the mod has it now. Any thread.
int TouchKey() noexcept;
void TouchKeyIs(int scanCode) noexcept;   // from the mod's log

}  // namespace bridge::own
