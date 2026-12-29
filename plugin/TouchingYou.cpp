// The Touching You bridge: tells SkyrimNet what Touching You (hcInteraction.dll) does.
//
// Touching You has no API and sends no events, so the bridge reads the log it writes and flushes line by line
// (core/TouchLog.h). A worker thread reads the log four times a second or so, turns it into a few sentences
// (core/TouchStory.h), hands each to the main thread to find out who may know of it, and sends it. An NPC who decides to
// pull away does it with the mod's own touch key, which lets go of a hand and closes the touch screen. The page's settings
// of the mod itself go into its ini (OwnSettings.h). Its code is never patched.

#include "plugin/PCH.h"

#include "core/LogTail.h"
#include "core/Text.h"
#include "core/TouchLog.h"
#include "core/TouchStory.h"
#include "plugin/Game.h"
#include "plugin/OwnSettings.h"
#include "plugin/Papyrus.h"
#include "plugin/SkyrimNet.h"

namespace {

using namespace bridge;
namespace touch = bridge::touch;

constexpr const char* kPlugin = "TouchingYou";   // the settings page, settings/TouchingYou.yaml
constexpr const char* kEvent = "touchingyou_touch";
constexpr const char* kPullAway = "TouchingYou.PullAway";   // the action's nativeHandler
constexpr std::uint32_t kPlayer = 0x14;
constexpr std::uint64_t kUnreadable = 200;   // so many lines of the mod's log and none understood: its format has changed

enum class Answers { Never, Strong, Always };

struct Settings {
    bool enabled = true;
    touch::StorySettings story;
    bool witnesses = true;
    float range = 1500.0F;
    Answers answers = Answers::Strong;
    int cooldown = 45;
    bool pullAway = true;
    touch::IniMode iniMode = touch::IniMode::Changes;
    bool showEvents = false;
};

struct Outgoing {
    std::string text;
    std::uint32_t npc = 0;
    bool answer = false;
    std::vector<std::uint32_t> audience;
};

std::mutex g_lock;   // guards the six below
std::vector<Outgoing> g_outgoing;
std::string g_player;
struct {
    std::string line;
    std::uint64_t npc = 0, player = 0;
} g_now;
std::set<std::uint64_t> g_adults;   // who may be told g_now's line: nobody else is, whoever they are
bool g_mayPull = false;             // the setting
struct {
    std::uint32_t npc = 0;          // who wants to pull away; 0 for nobody
    double until = 0;
    bool pressed = false;           // the key has been pressed for them
} g_pull;

std::atomic<bool> g_reset{true};
std::atomic<bool> g_playing{false};
double g_lastAnswer = -1000;   // main thread

Settings ReadSettings() {
    Settings s;
    s.enabled = sn::Switch(kPlugin, "enabled", true);
    s.story.touches = sn::Switch(kPlugin, "tellTouches", true);
    s.story.hands = sn::Switch(kPlugin, "tellHands", true);
    s.story.thrown = sn::Switch(kPlugin, "tellThrown", true);
    s.story.clothes = sn::Switch(kPlugin, "tellClothes", true);
    s.story.wording = game::ToWording(sn::Setting(kPlugin, "intimateDetails", "Blurred"));
    s.story.quiet = sn::Number(kPlugin, "mergeSeconds", 4, 1, 15);
    s.witnesses = sn::Setting(kPlugin, "whoKnows", "Whoever can see it") != "Only the two of them";
    s.range = static_cast<float>(sn::Number(kPlugin, "witnessRange", 1500, 200, 6000));
    const std::string answers = sn::Setting(kPlugin, "answers", "Strong moments");
    s.answers = answers == "Never" ? Answers::Never : answers == "Every touch" ? Answers::Always : Answers::Strong;
    s.cooldown = sn::Number(kPlugin, "answerCooldown", 45, 5, 600);
    s.pullAway = sn::Switch(kPlugin, "pullAway", true);
    const std::string ini = sn::Setting(kPlugin, "iniMode", "What I change here");
    s.iniMode = ini == "The whole page" ? touch::IniMode::Page : ini == "Nothing" ? touch::IniMode::Nothing : touch::IniMode::Changes;
    s.showEvents = sn::Switch(kPlugin, "logEvents", false);
    return s;
}

std::string Items(const std::vector<std::uint32_t>& forms) {
    std::vector<std::string> names;
    for (const std::uint32_t id : forms) {
        const auto* form = RE::TESForm::LookupByID(id);
        const char* name = form ? form->GetName() : nullptr;
        if (name && *name && std::find(names.begin(), names.end(), name) == names.end()) names.emplace_back(name);
    }
    if (names.size() > 4) {
        names.resize(3);
        names.emplace_back("more");
    }
    return names.empty() ? "clothes" : JoinWords(names);
}

// Main thread: who may know of it, and whether the NPC answers.
void Prepare(const touch::Event& event, const Settings& settings) {
    auto* npc = game::Find(event.who.id);
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || game::Refused(npc) || game::Refused(player) || npc->IsDead()) return;
    Outgoing out;
    out.npc = event.who.id;
    out.text = event.items.empty() ? event.text : Replace(event.text, "<items>", Items(event.items));
    out.audience = {event.who.id, kPlayer};
    if (settings.witnesses)
        for (const std::uint32_t id : game::Witnesses(npc, player, settings.range, event.intimate)) out.audience.push_back(id);
    const double now = game::Seconds();
    // who pulled away has said what they had to say as they decided on it
    const bool wanted = event.kind != touch::EventKind::PulledAway && (settings.answers == Answers::Always || (settings.answers == Answers::Strong && event.strong));
    if (wanted && now - g_lastAnswer >= settings.cooldown) {
        out.answer = true;
        g_lastAnswer = now;
    }
    const std::scoped_lock lock(g_lock);
    g_outgoing.push_back(std::move(out));
}

// Main thread: the line about this moment, for the prompts of the two.
void Publish(const std::optional<touch::Now>& now) {
    std::string line;
    std::uint64_t npcUuid = 0, playerUuid = 0;
    std::set<std::uint64_t> adults;
    if (now) {
        auto* npc = game::Find(now->who.id);
        if (!game::Refused(npc) && !game::Refused(RE::PlayerCharacter::GetSingleton())) {
            line = PlainLine(now->line);
            npcUuid = sn::Uuid(now->who.id);
            playerUuid = sn::Uuid(kPlayer);
            adults = sn::Uuids(game::Adults());
        }
    }
    const std::scoped_lock lock(g_lock);
    g_now.line = std::move(line);
    g_now.npc = npcUuid;
    g_now.player = playerUuid;
    g_adults = std::move(adults);
}

std::string LineFor(std::uint64_t uuid) {
    const std::scoped_lock lock(g_lock);
    return uuid != 0 && (uuid == g_now.npc || uuid == g_now.player) ? g_now.line : std::string();
}

std::string GrownFor(std::uint64_t uuid) {
    const std::scoped_lock lock(g_lock);
    return g_adults.contains(uuid) ? "yes" : "";
}

// ------------------------------------------------------------------ pulling away

bool CanPullAway(std::uint64_t uuid) {
    const std::scoped_lock lock(g_lock);
    return g_mayPull && uuid != 0 && uuid == g_now.npc && !g_now.line.empty() && g_pull.npc == 0;
}

// Main thread, from SkyrimNet: only asks. The worker knows from the log whether the touch is still going on.
bool PullAway(std::uint64_t uuid) {
    if (!CanPullAway(uuid)) return false;
    const std::uint32_t id = sn::FormId(uuid);
    auto* npc = game::Find(id);
    if (game::Refused(npc) || npc->IsPlayerRef() || npc->IsDead()) return false;
    const std::scoped_lock lock(g_lock);
    g_pull = {id, game::Seconds() + 8, false};
    return true;
}

// Main thread. SKSE's own Input.TapKey, so the mod sees its key pressed as if the player had done it. Not while the game
// is paused, when the key would go to a menu and Touching You doesn't listen.
void PressFor(std::uint32_t npc) {
    auto* ui = RE::UI::GetSingleton();
    if (!ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME)) return;
    {
        const std::scoped_lock lock(g_lock);
        if (g_pull.npc != npc || g_pull.pressed) return;
        g_pull.pressed = true;
    }
    if (!papyrus::Global("Input", "TapKey", {papyrus::Value::Number(own::TouchKey())})) SKSE::log::warn("SKSE's Input.TapKey couldn't be called: the touch goes on");
}

// The worker, before it reads the log: what the key ends from here on is the NPC's doing. Returns whom it was pressed for.
std::uint32_t HelpPull(touch::Story& story, double now) {
    std::uint32_t npc = 0;
    bool pressed = false, late = false;
    {
        const std::scoped_lock lock(g_lock);
        npc = g_pull.npc;
        pressed = g_pull.pressed;
        late = now > g_pull.until;
        if (npc == 0) return 0;
        if (pressed || late) g_pull = {};
    }
    if (pressed) {
        story.PullAway(npc, now);
        return npc;
    }
    const auto current = story.Current(now);
    if (late || !current || current->who.id != npc) {
        SKSE::log::info("{:08X} wanted to pull away, but {}", npc, late ? "the game was paused too long" : "it was over already");
        const std::scoped_lock lock(g_lock);
        g_pull = {};
        return 0;
    }
    game::Main([npc] { PressFor(npc); });
    return 0;
}

void Work(std::filesystem::path path) {
    LogTail tail(std::move(path));
    tail.ToEnd();
    touch::Story story;
    Settings settings;
    double nextSettings = 0, nextPublish = 0;
    std::string shown;
    std::uint32_t puller = 0;   // whom the touch key was last pressed for, and when
    double pulledAt = 0;
    std::uint64_t unread = 0;   // lines since the start that say nothing to this version
    bool readable = false, landed = false;
    for (;; std::this_thread::sleep_for(200ms)) {
        try {
            const double now = game::Seconds();
            if (now >= nextSettings) {
                nextSettings = now + 3;
                settings = ReadSettings();
                story.Use(settings.story);
                const std::scoped_lock lock(g_lock);
                g_mayPull = settings.enabled && settings.pullAway;
                if (!g_player.empty()) story.Player(g_player);
            }
            own::Tick(now, g_playing, settings.iniMode);
            if (g_reset.exchange(false)) {
                story.Reset();
                nextSettings = 0;
            }
            std::vector<touch::Event> events;
            const auto add = [&](std::vector<touch::Event> more) { std::move(more.begin(), more.end(), std::back_inserter(events)); };
            if (const std::uint32_t npc = HelpPull(story, now)) puller = npc, pulledAt = now;
            for (const std::string& line : tail.Read()) {
                if (!readable) {
                    readable = touch::Readable(line);
                    if (readable) SKSE::log::info("Reading what Touching You writes about touches");
                    else if (++unread == kUnreadable) SKSE::log::warn("Touching You writes its log in a way this version can't read: no touch reaches SkyrimNet");
                }
                if (const auto parsed = touch::ParseLine(line)) add(story.Feed(*parsed, now));
                else if (const auto key = touch::ParseKey(line)) own::TouchKeyIs(*key);
                else if (const auto why = touch::ParseSkipped(line)) SKSE::log::info("The touch key did nothing: {}", *why);
            }
            add(story.Tick(now));
            if (puller != 0 && now - pulledAt > 2.5) {
                if (const auto still = story.Current(now); still && still->who.id == puller) SKSE::log::warn("{:08X} pulled away, but Touching You didn't answer its key ({}): the touch goes on", puller, own::TouchKey());
                puller = 0;
            }

            const auto current = settings.enabled ? story.Current(now) : std::nullopt;
            if (const std::string line = current ? current->line : ""; line != shown || (current && now >= nextPublish)) {
                shown = line;
                nextPublish = now + 2;   // who is near changes while it lasts
                game::Main([current] { Publish(current); });
            }
            if (settings.enabled)
                for (auto& event : events) game::Main([event = std::move(event), settings] { Prepare(event, settings); });

            std::vector<Outgoing> outgoing;
            {
                const std::scoped_lock lock(g_lock);
                outgoing.swap(g_outgoing);
            }
            for (const Outgoing& out : outgoing) {
                const bool stored = out.answer ? sn::TellAndAnswer(out.text, out.npc, kPlayer, out.audience) : sn::Tell(kEvent, out.text, out.npc, kPlayer, out.audience);
                if (!stored) SKSE::log::warn("SkyrimNet didn't store an event (its events may be switched off)");
                else if (!std::exchange(landed, true)) SKSE::log::info("The first touch has reached SkyrimNet");
                if (settings.showEvents) SKSE::log::info("{}{} ({} know)", out.answer ? "[answered] " : "", out.text, out.audience.size());
            }
        } catch (const std::exception& error) {
            SKSE::log::error("The worker: {}", error.what());
        } catch (...) {
            SKSE::log::error("The worker: an unknown error");
        }
    }
}

// The format strings of the lines the bridge reads, looked for in the mod's own image: a version that words its log
// otherwise shows here, at the start, instead of as a bridge that says nothing.
bool SpeaksOurLanguage(HMODULE module) {
    const auto* base = reinterpret_cast<const char*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    std::string_view data;
    const auto* section = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
        if (std::memcmp(section->Name, ".rdata", 6) == 0) data = {base + section->VirtualAddress, section->Misc.VirtualSize};
    bool all = !data.empty();
    for (const std::string_view needed : {"[View] START {} rank="sv, "[View]   {} {} ({}) rank={} touches={} -> {} ({})"sv, "[View] END reason={}"sv, "[Grab] START {} rank="sv,
                                          "[Grab] END reason={} elapsed="sv, "[Touch] THROWN hit {} speed="sv, "[Wardrobe] {:08X} equip={} ok={}"sv}) {
        if (data.find(needed) != std::string_view::npos) continue;
        all = false;
        SKSE::log::warn("Touching You no longer logs \"{}\": what that line told is lost until this bridge is updated", needed);
    }
    return all;
}

void Start() {
    if (!sn::Connect()) return;
    // first of all, and whatever fails after it: the prompt that ships with the bridge calls this decorator
    sn::Decorator("touchingyou_now", "What Touching You is doing with this character right now, in one sentence; empty when nothing", LineFor);
    sn::Decorator("touchingyou_grown", "yes when this character is a grown-up who may be told touchingyou_now's sentence about somebody else, else empty", GrownFor);
    const HMODULE mod = ::GetModuleHandleW(L"hcInteraction.dll");
    if (!mod) {
        SKSE::log::error("Touching You (hcInteraction.dll) isn't loaded: nothing to do");
        return;
    }
    const auto folder = SKSE::log::log_directory();
    if (!folder) {
        SKSE::log::error("SKSE's log folder can't be found, and Touching You's log with it");
        return;
    }
    if (SpeaksOurLanguage(mod)) SKSE::log::info("Touching You found, its log readable");
    own::Start(kPlugin);
    if (sn::Action(kPullAway, CanPullAway, [](std::uint64_t uuid, const char*) { return PullAway(uuid); })) SKSE::log::info("The action is ready");
    else SKSE::log::info("No action: NPCs' own decisions need SkyrimNet 1.5 or later");
    if (!sn::EventType(kEvent, "Touch", "The player touches an NPC, takes their hand or undresses them, and what the NPC does about it (Touching You)")) return;
    std::thread(Work, *folder / "hcInteraction.log").detach();
    SKSE::log::info("Listening");
}

void OnGame(bool playing) {
    g_reset = true;
    g_playing = playing;
    game::Main([] {
        Publish(std::nullopt);
        g_lastAnswer = -1000;
        const std::string name = game::Name(RE::PlayerCharacter::GetSingleton());
        const std::scoped_lock lock(g_lock);
        g_player = name;
        g_outgoing.clear();
        g_pull = {};
    });
}

void OnSkse(SKSE::MessagingInterface::Message* message) {
    if (!message) return;
    switch (message->type) {
        case SKSE::MessagingInterface::kDataLoaded: Start(); break;
        case SKSE::MessagingInterface::kPreLoadGame: OnGame(false); break;
        case SKSE::MessagingInterface::kPostLoadGame:
        case SKSE::MessagingInterface::kNewGame: OnGame(true); break;
        default: break;
    }
}

}  // namespace

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    SKSE::Init(skse);
    game::OpenLog("TouchingYouSkyrimNet");
    SKSE::log::info("Touching You for SkyrimNet {}", BRIDGE_VERSION);
    const auto* messaging = SKSE::GetMessagingInterface();
    if (!messaging || !messaging->RegisterListener(OnSkse)) SKSE::log::critical("SKSE's messaging interface isn't there: the bridge stays off");
    return true;
}
