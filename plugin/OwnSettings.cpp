#include "plugin/PCH.h"

#include "plugin/OwnSettings.h"

#include "plugin/Game.h"
#include "plugin/Storage.h"

namespace bridge::own {
namespace {

constexpr const char* kFile = "ImmersiveNudity.esp";
constexpr const char* kManagerScript = "HC_BathAIManagerScript";
constexpr const char* kPlacementScript = "IN_Placement";
constexpr RE::FormID kEnabledGlobal = 0x801, kDebugGlobal = 0x802, kScanGlobal = 0x803, kPlacementQuest = 0x85F;
constexpr double kSettle = 8.0;   // seconds after a load, for the mod's own scripts to start first

// What the page last said, in the save: the value and one, so that no answer and none are both 0.
constexpr std::array<const char*, kSettings> kKept{
    "SkyrimNetPage.IN.enabled", "SkyrimNetPage.IN.bathing", "SkyrimNetPage.IN.privy", "SkyrimNetPage.IN.volume", "SkyrimNetPage.IN.protect",
    "SkyrimNetPage.IN.where", "SkyrimNetPage.IN.scan", "SkyrimNetPage.IN.tubs", "SkyrimNetPage.IN.washStands", "SkyrimNetPage.IN.privies",
    "SkyrimNetPage.IN.pots", "SkyrimNetPage.IN.faces", "SkyrimNetPage.IN.logs",
};
constexpr std::array<const char*, kSettings> kNames{
    "the mod", "bathing", "private moments", "the volume", "protection", "where", "the scan", "bath tubs", "wash stands", "privies", "chamber pots", "followers' faces", "detailed logs",
};

struct Kept {
    std::mutex lock;
    std::size_t answers = 0;
    Values values = kStandard;
};

// The main thread's own.
RE::TESQuest *g_manager = nullptr, *g_placement = nullptr;
RE::TESGlobal *g_enabled = nullptr, *g_debug = nullptr, *g_scan = nullptr;
bool g_playing = false;
double g_loaded = 0;
std::shared_ptr<Kept> g_kept;   // nullptr until the save has been asked
std::array<bool, kSettings> g_warned{};
bool g_told = false;

// The worker's own.
std::optional<Values> g_last;

bool Global(RE::TESGlobal* global, int value) {
    if (!global) return false;
    global->value = static_cast<float>(value);
    return true;
}

bool Manager(const char* function, papyrus::Value value) { return papyrus::Method(g_manager, kManagerScript, function, {value}); }
bool Shown(int kind, int on) { return papyrus::Method(g_placement, kPlacementScript, "SetKindEnabled", {papyrus::Value::Number(kind), papyrus::Value::Truth(on != 0)}); }

// As the mod's MCM does each.
bool Set(std::size_t setting, int value) {
    using papyrus::Value;
    switch (setting) {
        case Enabled: return Global(g_enabled, value);
        case Bathing: return Manager("SetNpcBathing", Value::Truth(value != 0));
        case Privy: return Manager("SetPee", Value::Truth(value != 0));
        case Volume: return storage::SetFloat("IN_peeSoundVol", static_cast<float>(value) / 100.0F);
        case Protect: return papyrus::SetProperty(g_manager, kManagerScript, "IN_ProtectActors", value != 0);
        case Where: return Manager("SetWhereAllowed", Value::Number(value));
        case Scan: return Global(g_scan, value);
        case Tubs: return Shown(1, value);
        case WashStands: return Shown(2, value);
        case Privies: return Shown(3, value);
        case Pots: return Shown(4, value);
        case Faces: return storage::SetInt("IN_facesForFollowers", value);
        case Logs: return Global(g_debug, value);
        default: return false;
    }
}

void Ask() {
    const auto kept = std::make_shared<Kept>();
    for (std::size_t i = 0; i < kSettings; ++i)
        if (!storage::Int(nullptr, kKept[i], 0, [kept, i](const papyrus::Answer& answer) {
                const std::scoped_lock lock(kept->lock);
                ++kept->answers;
                if (answer.number > 0) kept->values[i] = answer.number - 1;
            }))
            return;   // PapyrusUtil isn't there, or not yet
    g_kept = kept;
}

void Apply(const Values& page) {
    if (!g_playing || game::Seconds() - g_loaded < kSettle) return;
    if (auto* ui = RE::UI::GetSingleton(); !ui || ui->GameIsPaused()) return;
    if (!g_kept) return Ask();
    Values before;
    {
        const std::scoped_lock lock(g_kept->lock);
        if (g_kept->answers < kSettings) return;
        before = g_kept->values;
    }
    if (!std::exchange(g_told, true)) SKSE::log::info("The page's settings of the mod are read; what you change there is set from here on");
    for (std::size_t i = 0; i < kSettings; ++i) {
        if (page[i] == before[i]) continue;
        if (!Set(i, page[i])) {
            if (!std::exchange(g_warned[i], true)) SKSE::log::warn("Immersive Nudity doesn't take a new value for {} yet", kNames[i]);
            continue;   // tried again at the next reading
        }
        storage::SetInt(kKept[i], page[i] + 1);
        SKSE::log::info("Immersive Nudity's setting for {}: {} -> {}", kNames[i], before[i], page[i]);
        const std::scoped_lock lock(g_kept->lock);
        g_kept->values[i] = page[i];
    }
}

}  // namespace

void Start(RE::TESQuest* manager) {
    g_manager = manager;
    auto* data = RE::TESDataHandler::GetSingleton();
    if (!data) return;
    g_placement = data->LookupForm<RE::TESQuest>(kPlacementQuest, kFile);
    g_enabled = data->LookupForm<RE::TESGlobal>(kEnabledGlobal, kFile);
    g_debug = data->LookupForm<RE::TESGlobal>(kDebugGlobal, kFile);
    g_scan = data->LookupForm<RE::TESGlobal>(kScanGlobal, kFile);
}

void OnLoad(bool playing) {
    g_playing = playing;
    g_loaded = game::Seconds();
    g_kept.reset();
    g_warned = {};
}

void Tick(const Values& page) {
    if (std::exchange(g_last, page) == page) game::Main([page] { Apply(page); });
}

}  // namespace bridge::own
