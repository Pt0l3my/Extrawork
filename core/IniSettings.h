#pragma once
// Touching You's own settings (hcInteraction.ini, version 0.4.0) on the bridge's page, and what the page changes in the
// file. The mod reads the file when the game starts and most of it again each time the touch screen opens, and saves some
// values into it itself (keys, sounds and hands from its MCM, what the wheel sets). So the page writes a value only when
// the player changes it there: what it last said is kept in a section of its own at the end of the file, and a value the
// player set by hand, or in the game, stays. A new copy of the file has no such section, so after an update of the mod
// everything the page says beside its defaults is written again.

#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bridge::touch {

enum class Kind { Switch, Whole, Number, Text, Key, Choice };

struct IniSetting {
    const char* section;
    const char* key;
    Kind kind;
    const char* standard;     // the page's default, which is the value the mod ships with, as the page says it
    double lowest, highest;   // Whole and Number
    const char* choices;      // Choice: "page=ini|page=ini"
};

std::span<const IniSetting> IniSettings() noexcept;

// The setting's key on the page: "Touch_fHoldTime".
std::string PageKey(const IniSetting& setting);

// The page's value as the mod reads it, or nothing when the mod couldn't use it (a mouse button as the touch key).
std::optional<std::string> ToIni(const IniSetting& setting, std::string_view page);

// Two of the ini's values that mean the same to the mod.
bool SameValue(const IniSetting& setting, std::string_view a, std::string_view b);

// A Windows virtual-key code, as SkyrimNet's page keeps a key, as the DirectInput scan code the mod wants; 0 for none.
int ScanCode(int virtualKey) noexcept;

// Everything the page says of these settings. ask(key, standard) gives the saved value, or standard where none is saved.
std::map<std::string, std::string> PageValues(const std::function<std::string(const char* key, const char* standard)>& ask);

enum class IniMode { Changes, Page, Nothing };

struct IniUpdate {
    std::string text;                    // the whole file as it should be
    std::vector<std::string> changed;    // "[Touch] fHoldTime: 0.500000 -> 0.700000"
    std::vector<std::string> refused;    // "[Touch] iKey"
    std::vector<std::string> kept;       // the file has a value of its own, which stays: "[Touch] iKey = 34"
    bool keys = false;                   // one of the two keys is among the changed
};

// page: what the page says, by PageKey; a setting it doesn't hold is left alone.
IniUpdate UpdateIni(std::string_view text, const std::map<std::string, std::string>& page, IniMode mode);

inline constexpr std::string_view kPageSection = "SkyrimNetPage";

}  // namespace bridge::touch
