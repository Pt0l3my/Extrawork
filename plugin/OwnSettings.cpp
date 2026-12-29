#include "plugin/PCH.h"

#include "plugin/OwnSettings.h"

#include "core/IniFile.h"
#include "core/Text.h"
#include "plugin/Game.h"
#include "plugin/Papyrus.h"
#include "plugin/SkyrimNet.h"

namespace bridge::own {
namespace {

constexpr double kEvery = 3.0;   // seconds between two looks at the page

const char* g_plugin = "";
std::filesystem::path g_file;     // set once at the start
std::atomic<int> g_key{37};
std::atomic<bool> g_bind{false};   // new keys are in the file, and not yet in force
int g_bindTries = 0;               // main thread

// The worker's own.
double g_next = 0;
std::string g_seen, g_done = "not looked yet";
bool g_first = true;

std::optional<std::string> Load() {
    std::ifstream file(g_file, std::ios::binary);
    if (!file) return std::nullopt;
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file.bad()) return std::nullopt;
    return text;
}

// In place, as the mod itself saves it: a new file in its stead could end up outside the mod's folder under a mod manager.
bool Save(const std::filesystem::path& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    file.flush();
    return file.good();
}

// "34 (G)": the scan code and what the player's keyboard calls it.
std::string KeyName(int code) {
    wchar_t name[64]{};
    char text[128]{};
    const LONG where = static_cast<LONG>((code & 0x7F) << 16) | (code & 0x80 ? 1L << 24 : 0L);
    const int length = ::GetKeyNameTextW(where, name, static_cast<int>(std::size(name)));
    const int bytes = length > 0 ? ::WideCharToMultiByte(CP_UTF8, 0, name, length, text, static_cast<int>(sizeof text), nullptr, nullptr) : 0;
    return std::to_string(code) + (bytes > 0 ? " (" + std::string(text, static_cast<std::size_t>(bytes)) + ")" : "");
}

int KeyIn(const std::string& text, const char* key, int missing) {
    const auto value = IniFile(text).Get("Touch", key);
    const int code = value ? std::atoi(value->c_str()) : 0;
    return code > 0 && code < 256 ? code : missing;
}

void Log(const char* what, const std::vector<std::string>& names) {
    for (const std::string& name : names) SKSE::log::info("{} {}", what, name);
}

// Main thread, where the mod reads and saves the file too.
void Apply(const std::map<std::string, std::string>& page, touch::IniMode mode, bool first) {
    const auto old = Load();
    if (!old) {
        SKSE::log::warn("hcInteraction.ini can't be read: Touching You's own settings on the page do nothing");
        return;
    }
    const touch::IniUpdate update = touch::UpdateIni(*old, page, mode);
    if (first && !update.kept.empty()) SKSE::log::info("hcInteraction.ini has {} values of its own, which stay until you change them on the page:", update.kept.size());
    if (first) Log("  ", update.kept);
    Log("Touching You can't use the page's value of", update.refused);
    if (update.text == *old) return;
    if (!IniFile(*old).Has(touch::kPageSection))
        if (const auto folder = SKSE::log::log_directory(); !folder || !Save(*folder / "hcInteraction before SkyrimNet.ini", *old))
            SKSE::log::warn("No copy of hcInteraction.ini could be kept");
    if (!Save(g_file, update.text)) {
        SKSE::log::warn("hcInteraction.ini can't be written: is it write-protected?");
        return;
    }
    Log("Changed", update.changed);
    if (update.keys) g_bind = true;
}

// Main thread: the keys are the one thing the player needs before the touch screen opens the next time, so they go
// through the function of Touching You's own MCM, which puts them in force at once.
void Bind() {
    const auto text = Load();
    if (!text) return;
    const int start = KeyIn(*text, "iKey", 37), both = KeyIn(*text, "iBothKey", 42);
    const bool called = papyrus::Global("TYKeyMenu", "WriteBindings", {papyrus::Value::Number(start), papyrus::Value::Number(both)}, [start](const papyrus::Answer& answer) {
        if (answer.number != 0) {
            g_key = start;
            SKSE::log::info("The touch key is now {}", KeyName(start));
        } else SKSE::log::warn("Touching You didn't take the new keys: they count once the game has been restarted");
    });
    if (called || ++g_bindTries >= 5) {
        g_bind = false;
        g_bindTries = 0;
        if (!called) SKSE::log::warn("Touching You's MCM script can't be called (it needs SkyUI): the new keys count once the game has been restarted");
    }
}

}  // namespace

void Start(const char* plugin) {
    g_plugin = plugin;
    wchar_t exe[MAX_PATH * 4]{};
    const DWORD length = ::GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
    if (length == 0 || length >= std::size(exe)) return;
    g_file = std::filesystem::path(exe).parent_path() / L"Data" / L"SKSE" / L"Plugins" / L"hcInteraction.ini";
    if (const auto text = Load()) {
        g_key = KeyIn(*text, "iKey", 37);
        SKSE::log::info("The touch key is {}", KeyName(g_key));
    } else SKSE::log::warn("hcInteraction.ini isn't where Touching You reads it");
}

void Tick(double now, bool playing, touch::IniMode mode) {
    if (g_file.empty() || now < g_next) return;
    g_next = now + kEvery;
    if (playing && g_bind) game::Main(Bind);
    // the page must have stayed the same from one look to the next: the player may be in the middle of a slider
    const std::string page = sn::Page(g_plugin);
    if (page != g_seen) {
        g_seen = page;
        return;
    }
    if (page == g_done || !HoldsSettings(page)) return;
    if (g_first) SKSE::log::info("SkyrimNet's page is read");
    auto values = touch::PageValues([](const char* key, const char* standard) { return sn::Setting(g_plugin, key, standard); });
    g_done = page;
    game::Main([values = std::move(values), mode, first = std::exchange(g_first, false)] { Apply(values, mode, first); });
}

int TouchKey() noexcept { return g_key; }
void TouchKeyIs(int scanCode) noexcept { g_key = scanCode; }

}  // namespace bridge::own
