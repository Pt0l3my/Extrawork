// The Immersive Nudity bridge: tells SkyrimNet of the baths, washes and visits to the privy Immersive Nudity
// (ImmersiveNudity.esp) gives NPCs, and lets NPCs decide on one themselves through SkyrimNet's Actions V2.
//
// The mod sends no events, but keeps each NPC's routine in PapyrusUtil's StorageUtil under keys of its own (IN_rtKind,
// IN_rtPhase and so on). Once a second the bridge reads them, for the NPCs on the mod's own list of active ones, and works
// out what changed (core/RoutineStory.h). The actions call the mod's own command functions, so every one of its checks
// stays in force. The page's settings of the mod itself are set as its MCM sets them (OwnSettings.h).

#include "plugin/PCH.h"

#include "core/RoutineStory.h"
#include "core/Text.h"
#include "plugin/Game.h"
#include "plugin/OwnSettings.h"
#include "plugin/Papyrus.h"
#include "plugin/SkyrimNet.h"
#include "plugin/Storage.h"

namespace {

using namespace bridge;
namespace routine = bridge::routine;

constexpr const char* kPlugin = "ImmersiveNudity";   // the settings page, settings/ImmersiveNudity.yaml
constexpr const char* kEvent = "immersivenudity_routine";
constexpr const char* kFile = "ImmersiveNudity.esp";
constexpr const char* kScript = "HC_BathAIManagerScript";
constexpr std::uint32_t kPlayer = 0x14;
constexpr RE::FormID kManager = 0x809, kEnabled = 0x801, kPrivySeat = 0x844, kCommode = 0x84D;
constexpr double kPollTimeout = 15.0;

struct Settings {
    bool enabled = true;
    routine::RoutineSettings routines;
    bool player = true;
    bool witnesses = true;
    float range = 1500.0F;
    bool answers = true;
    int cooldown = 45;
    bool actions = true;
    bool showEvents = false;
};

struct Outgoing {
    std::string text;
    std::uint32_t from = 0, to = 0;
    bool answer = false;
    std::vector<std::uint32_t> audience;
};

std::mutex g_lock;   // guards the five below
Settings g_settings;
std::vector<Outgoing> g_outgoing;
std::map<std::uint64_t, std::string> g_lines;   // what each character in a routine is doing
std::set<std::uint64_t> g_adults;               // who may be told of somebody else's: nobody else is, whoever they are
std::set<std::uint64_t> g_free;                 // who could be sent on a routine now

std::atomic<bool> g_playing{false};

// The main thread's own.
routine::Story g_story;
RE::TESQuest* g_manager = nullptr;
RE::TESGlobal* g_enabled = nullptr;
RE::TESForm *g_privySeat = nullptr, *g_commode = nullptr;
double g_lastAnswer = -1000;
int g_playerVisit = 0;
bool g_keysAnswer = false;   // the keys kept on NPCs have been read at least once
bool g_playerSat = false;

// ------------------------------------------------------------------ one reading of the mod's state

struct Reading {
    std::mutex lock;
    int open = 0;            // answers still to come, and one for the main thread while it asks
    std::function<void()> next;
    std::map<std::uint32_t, routine::Facts> facts;
    std::map<std::string, int> counts;
    std::map<std::uint32_t, std::uint32_t> shells;
    std::set<std::uint32_t> active;                    // on IN_rtActive
    std::map<std::uint32_t, std::string> listKinds;   // the kind another list gives them
    bool keyed = false;                               // an NPC's own IN_rtKind answered
    double since = 0;
};
using ReadingPtr = std::shared_ptr<Reading>;
ReadingPtr g_reading;   // main thread

// The mod's global lists of who is active: the first holds everyone, the others say in which routine. The others stand in
// for the NPCs' own keys, and only until those have answered once: an entry can outlive its routine there.
struct List {
    const char* key;
    const char* kind;
};
constexpr std::array<List, 4> kLists{{{"IN_rtActive", ""}, {"IN_bathActive", "bath"}, {"IN_washActive", "wash"}, {"IN_peeActive", "pee"}}};
std::size_t ListsToRead() { return g_keysAnswer ? 1 : kLists.size(); }

void Close(const ReadingPtr& reading) {
    std::function<void()> next;
    {
        const std::scoped_lock lock(reading->lock);
        if (--reading->open > 0) return;
        next = std::move(reading->next);
        reading->next = nullptr;
    }
    // never from the script engine's own callback: the next questions are asked on the main thread
    if (next) game::Main(std::move(next));
}

// Asks a question whose answer is stored under the reading's lock; the last answer brings on the next step.
template <class Question, class Store>
void Ask(const ReadingPtr& reading, Question question, Store store) {
    {
        const std::scoped_lock lock(reading->lock);
        ++reading->open;
    }
    const bool asked = question([reading, store](const papyrus::Answer& answer) {
        {
            const std::scoped_lock lock(reading->lock);
            store(*reading, answer);
        }
        Close(reading);
    });
    if (!asked) Close(reading);
}

template <class Questions>
void Step(const ReadingPtr& reading, std::function<void()> next, Questions questions) {
    {
        const std::scoped_lock lock(reading->lock);
        reading->open = 1;
        reading->next = std::move(next);
    }
    questions();
    Close(reading);
}

void Finish(const ReadingPtr& reading);

// Step 4: who walked in on whom
void AskIntruders(const ReadingPtr& reading) {
    if (reading != g_reading) return;
    std::vector<std::pair<std::uint32_t, RE::TESForm*>> disturbed;
    for (const auto& [id, shell] : reading->shells)
        if (auto* form = RE::TESForm::LookupByID(shell); form && reading->facts[id].covering) disturbed.emplace_back(id, form);
    Step(reading, [reading] { Finish(reading); }, [&] {
        for (const auto& [id, shell] : disturbed) {
            RE::TESForm* form = shell;
            Ask(reading, [&](papyrus::Reply reply) { return storage::Form(form, "IN_faceIntruder", std::move(reply)); },
                [id = id](Reading& r, const papyrus::Answer& a) { r.facts[id].intruderId = a.form; });
        }
    });
}

// Step 3: the keys of each NPC on a list, and of each the story still follows
void AskActors(const ReadingPtr& reading) {
    if (reading != g_reading) return;
    std::vector<std::pair<std::uint32_t, RE::Actor*>> actors;
    std::set<std::uint32_t> ids = reading->active;
    for (const std::uint32_t id : g_story.Watched())
        if (id != kPlayer) ids.insert(id);
    for (const std::uint32_t id : ids)
        if (auto* actor = game::Find(id); actor && !game::Refused(actor)) actors.emplace_back(id, actor);

    Step(reading, [reading] { AskIntruders(reading); }, [&] {
        for (const auto& [actorId, actor] : actors) {
            const std::uint32_t id = actorId;
            RE::TESForm* form = actor;
            {
                const std::scoped_lock lock(reading->lock);
                reading->facts[id].id = id;
            }
            const auto number = [&](const char* key, int missing, auto store) {
                Ask(reading, [&](papyrus::Reply reply) { return storage::Int(form, key, missing, std::move(reply)); },
                    [id, store](Reading& r, const papyrus::Answer& a) { store(r.facts[id], a.number); });
            };
            const auto place = [&](const char* key, routine::Place where) {
                // the privy itself, told by its shell, wins over the seat inside it
                number(key, 0, [where](routine::Facts& f, int n) { if (n == 1 && f.place != routine::Place::Privy) f.place = where; });
            };
            Ask(reading, [&](papyrus::Reply reply) { return storage::String(form, "IN_rtKind", std::move(reply)); },
                [id](Reading& r, const papyrus::Answer& a) {
                    r.facts[id].kind = a.text;
                    r.keyed = r.keyed || !a.text.empty();
                });
            Ask(reading, [&](papyrus::Reply reply) { return storage::String(form, "IN_dirtDoneKind", std::move(reply)); },
                [id](Reading& r, const papyrus::Answer& a) { r.facts[id].doneKind = a.text; });
            Ask(reading, [&](papyrus::Reply reply) { return storage::Form(form, "IN_privyShellRef", std::move(reply)); },
                [id](Reading& r, const papyrus::Answer& a) {
                    if (a.form == 0) return;
                    r.shells[id] = a.form;
                    r.facts[id].place = routine::Place::Privy;
                });
            number("IN_rtPhase", 0, [](routine::Facts& f, int n) { f.phase = std::max(f.phase, n); });
            number("IN_rtGen", 0, [](routine::Facts& f, int n) { f.generation = n; });
            number("IN_coverPending", 0, [](routine::Facts& f, int n) { f.covering = n == 1; });
            number("IN_dirtDoneGen", -1, [](routine::Facts& f, int n) { f.doneGeneration = n; });
            number("IN_caughtGen", -1, [](routine::Facts& f, int n) { f.caughtGeneration = n; });
            place("IN_peeToilet", routine::Place::Commode);
            place("IN_peeReceptacle", routine::Place::Pot);
            place("IN_peeNatural", routine::Place::Outdoors);
        }
    });
}

// Step 2: who is on the lists
void AskLists(const ReadingPtr& reading) {
    if (reading != g_reading) return;
    const auto counts = reading->counts;
    Step(reading, [reading] { AskActors(reading); }, [&] {
        for (std::size_t l = 0; l < ListsToRead(); ++l) {
            const List& list = kLists[l];
            const auto count = counts.find(list.key);
            for (int i = 0; count != counts.end() && i < std::min(count->second, 24); ++i)
                Ask(reading, [&](papyrus::Reply reply) { return storage::ListAt(list.key, i, std::move(reply)); },
                    [kind = std::string(list.kind)](Reading& r, const papyrus::Answer& a) {
                        if (a.form == 0) return;
                        if (kind.empty()) r.active.insert(a.form);
                        else r.listKinds[a.form] = kind;
                    });
        }
    });
}

// Step 1: how many are on each
void Poll() {
    const double now = game::Seconds();
    if (g_reading && now - g_reading->since < kPollTimeout) return;   // the last reading is still under way
    if (auto* ui = RE::UI::GetSingleton(); !ui || ui->GameIsPaused()) return;
    if (!g_manager) return;
    const auto reading = std::make_shared<Reading>();
    reading->since = now;
    g_reading = reading;
    Step(reading, [reading] { AskLists(reading); }, [&] {
        for (std::size_t l = 0; l < ListsToRead(); ++l) {
            const char* key = kLists[l].key;
            Ask(reading, [&](papyrus::Reply reply) { return storage::ListCount(key, std::move(reply)); },
                [key](Reading& r, const papyrus::Answer& a) { r.counts[key] = a.number; });
        }
    });
}

// ------------------------------------------------------------------ what it means

bool Bare(RE::Actor* actor) { return actor->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) == nullptr; }

// The player's own visit: seated on the mod's privy seat or commode. The mod keeps no routine for the player.
std::optional<routine::Facts> PlayerFacts(RE::Actor* player) {
    const auto seat = player->GetOccupiedFurniture().get();
    const auto* base = seat ? seat->GetBaseObject() : nullptr;
    const bool sitting = base && (base == g_privySeat || base == g_commode) && player->AsActorState()->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSitting;
    if (sitting && !g_playerSat) ++g_playerVisit;
    if (!sitting && !g_playerSat) return std::nullopt;
    g_playerSat = sitting;
    routine::Facts f;
    f.id = kPlayer;
    f.generation = g_playerVisit;
    if (sitting) {
        f.kind = "pee";
        f.phase = 2;
        f.place = base == g_commode ? routine::Place::Commode : routine::Place::Privy;
    }
    return f;
}

void Prepare(const routine::Event& event, const Settings& settings) {
    // setting off is told by nothing: the NPC's own prompt has the line, and nobody else can know where they are going
    if (event.kind == routine::EventKind::SetOut) return;
    auto* actor = game::Find(event.id);
    if (game::Refused(actor)) return;
    Outgoing out;
    out.from = event.id;
    out.text = event.text;
    out.audience = {event.id};
    auto* other = game::Find(event.other);
    if (other && !game::Refused(other)) {
        out.to = event.other;
        out.audience.push_back(event.other);
    }
    if (settings.witnesses)
        for (const std::uint32_t id : game::Witnesses(actor, nullptr, settings.range, true))
            if (id != event.other) out.audience.push_back(id);
    const double now = game::Seconds();
    if (settings.answers && event.strong && event.id != kPlayer && now - g_lastAnswer >= settings.cooldown) {
        out.answer = true;
        g_lastAnswer = now;
    }
    const std::scoped_lock lock(g_lock);
    g_outgoing.push_back(std::move(out));
}

// Who could be sent on a routine: what SkyrimNet's action menu asks for each NPC, worked out ahead because it asks on a
// thread of its own. The mod checks all of it again, and more, when the action runs.
std::set<std::uint64_t> Free(const Settings& settings) {
    std::set<std::uint64_t> out;
    if (!settings.enabled || !settings.actions || !g_manager || !g_enabled || g_enabled->value == 0) return out;
    auto* player = RE::PlayerCharacter::GetSingleton();
    auto* lists = RE::ProcessLists::GetSingleton();
    if (!player || !lists) return out;
    const auto busy = g_story.Watched();
    for (auto& handle : lists->highActorHandles) {
        const auto pointer = handle.get();
        auto* actor = pointer.get();
        if (!actor || game::Refused(actor) || actor->IsDead() || !actor->Is3DLoaded() || actor->IsInCombat() || !actor->HasKeywordString("ActorTypeNPC")) continue;
        if (actor->GetPosition().GetDistance(player->GetPosition()) > 3000.0F) continue;
        if (actor->GetCurrentScene() || std::find(busy.begin(), busy.end(), actor->GetFormID()) != busy.end()) continue;
        if (const std::uint64_t uuid = sn::Uuid(actor->GetFormID())) out.insert(uuid);
    }
    return out;
}

void Finish(const ReadingPtr& reading) {
    if (reading != g_reading) return;
    g_reading.reset();
    Settings settings;
    {
        const std::scoped_lock lock(g_lock);
        settings = g_settings;
    }
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player) return;

    if (reading->keyed && !g_keysAnswer) {
        g_keysAnswer = true;
        SKSE::log::info("The mod's state is readable");
    }

    std::vector<routine::Facts> facts;
    for (auto& [id, f] : reading->facts) {
        auto* actor = game::Find(id);
        if (game::Refused(actor) || actor->IsPlayerRef()) continue;
        f.id = id;
        f.name = game::Name(actor);
        f.female = actor->GetActorBase()->GetSex() == RE::SEX::kFemale;
        f.fighting = actor->IsInCombat();
        f.undressed = Bare(actor);
        if (f.kind.empty() && !g_keysAnswer && reading->active.contains(id)) {
            // the lists' word alone: undressed, or seated, is under way
            f.kind = reading->listKinds[id];
            f.phase = f.undressed || actor->AsActorState()->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSitting ? 2 : 1;
        }
        if (auto* intruder = game::Find(f.intruderId); intruder && !game::Refused(intruder)) f.intruder = game::Name(intruder);
        else if (intruder) f.covering = false, f.intruderId = 0;   // a child: nothing is told at all
        else f.intruderId = 0;
        facts.push_back(f);
    }
    if (settings.player && !game::Refused(player))
        if (auto own = PlayerFacts(player)) {
            own->name = game::Name(player);
            own->female = player->GetActorBase()->GetSex() == RE::SEX::kFemale;
            own->fighting = player->IsInCombat();
            own->undressed = Bare(player);
            facts.push_back(*own);
        }

    g_story.Use(settings.routines);
    const auto events = g_story.Update(facts, game::Seconds());
    if (settings.enabled)
        for (const auto& event : events) Prepare(event, settings);

    std::map<std::uint64_t, std::string> lines;
    if (settings.enabled)
        for (const std::uint32_t id : g_story.Watched())
            if (const auto line = g_story.Current(id))
                if (const std::uint64_t uuid = sn::Uuid(id)) lines[uuid] = PlainLine(*line);
    auto free = Free(settings);
    auto adults = lines.empty() ? std::set<std::uint64_t>() : sn::Uuids(game::Adults());
    const std::scoped_lock lock(g_lock);
    g_lines = std::move(lines);
    g_adults = std::move(adults);
    g_free = std::move(free);
}

// ------------------------------------------------------------------ the actions

struct Command {
    const char* handler;
    const char* function;
    std::optional<bool> second;
    const char* wish;
};
constexpr std::array<Command, 3> kCommands{{
    {"ImmersiveNudity.Bathe", "CommandAssign", std::nullopt, "take a bath"},
    {"ImmersiveNudity.Wash", "StartWashFor", false, "wash up"},   // false: the mod's own pause between two washes counts
    {"ImmersiveNudity.Privy", "CommandPeePrivate", std::nullopt, "slip away for a private moment"},
}};

// The mod's result codes (its RefusalText), as a reason anyone could give.
const char* Why(int code) {
    switch (code) {
        case 1:
        case 8:
        case 9:
        case 15: return "there is no fitting place for it here";
        case 5:
        case 6:
        case 10:
        case 12:
        case 13: return "someone else is ahead of them";
        default: return "it can't be done just now";
    }
}

bool Run(const Command& command, std::uint64_t uuid) {
    const std::uint32_t id = sn::FormId(uuid);
    auto* actor = game::Find(id);
    if (game::Refused(actor) || actor->IsPlayerRef() || actor->IsDead()) return false;
    papyrus::Reply reply = [id, wish = std::string(command.wish)](const papyrus::Answer& answer) {
        if (answer.number == 0) return;   // under way: the story tells it as it happens
        SKSE::log::info("The mod declined ({}) for {:08X}, result {}", wish, id, answer.number);
        game::Main([id, wish, why = std::string(Why(answer.number))] {
            auto* npc = game::Find(id);
            if (game::Refused(npc)) return;
            Outgoing out;
            out.from = id;
            out.audience = {id};
            out.text = game::Name(npc) + " wanted to " + wish + ", but " + why + ".";
            const std::scoped_lock lock(g_lock);
            g_outgoing.push_back(std::move(out));
        });
    };
    using papyrus::Value;
    const bool called = command.second ? papyrus::Method(g_manager, kScript, command.function, {Value::Form(actor), Value::Truth(*command.second)}, std::move(reply))
                                       : papyrus::Method(g_manager, kScript, command.function, {Value::Form(actor)}, std::move(reply));
    if (!called) SKSE::log::warn("Immersive Nudity's {} couldn't be called", command.function);
    return called;
}

// ------------------------------------------------------------------ the worker: the clock, the settings and the sending

// The mod's own settings, by the names on the page; nothing while SkyrimNet has not read the page yet.
std::optional<own::Values> ReadOwn() {
    if (!sn::Stored(kPlugin, "modEnabled")) return std::nullopt;
    constexpr std::array<std::string_view, 5> kPlaces{"Homes and inns", "Also towns", "Also wilderness", "Also dungeons", "Everywhere"};
    own::Values v = own::kStandard;
    v[own::Enabled] = sn::Switch(kPlugin, "modEnabled", true);
    v[own::Bathing] = sn::Switch(kPlugin, "modBathing", true);
    v[own::Privy] = sn::Switch(kPlugin, "modPrivy", true);
    v[own::Volume] = sn::Number(kPlugin, "modPrivyVolume", 50, 0, 100);
    v[own::Protect] = sn::Switch(kPlugin, "modProtect", false);
    const std::string where = sn::Setting(kPlugin, "modWhere", "Also wilderness");
    if (const auto at = std::find(kPlaces.begin(), kPlaces.end(), where); at != kPlaces.end()) v[own::Where] = static_cast<int>(at - kPlaces.begin());
    v[own::Scan] = sn::Number(kPlugin, "modScanSeconds", 30, 10, 120);
    v[own::Tubs] = sn::Switch(kPlugin, "modTubs", true);
    v[own::WashStands] = sn::Switch(kPlugin, "modWashStands", true);
    v[own::Privies] = sn::Switch(kPlugin, "modPrivies", true);
    v[own::Pots] = sn::Switch(kPlugin, "modPots", true);
    v[own::Faces] = sn::Switch(kPlugin, "modFollowerFaces", false);
    v[own::Logs] = sn::Switch(kPlugin, "modDetailedLogs", false);
    return v;
}

Settings ReadSettings() {
    Settings s;
    s.enabled = sn::Switch(kPlugin, "enabled", true);
    s.routines.baths = sn::Switch(kPlugin, "tellBaths", true);
    s.routines.washing = sn::Switch(kPlugin, "tellWashing", true);
    s.routines.privy = sn::Switch(kPlugin, "tellPrivy", true);
    s.routines.wording = game::ToWording(sn::Setting(kPlugin, "privateDetails", "Blurred"));
    s.player = sn::Switch(kPlugin, "tellPlayer", true);
    s.witnesses = sn::Setting(kPlugin, "whoKnows", "Whoever can see it") != "Only the one concerned";
    s.range = static_cast<float>(sn::Number(kPlugin, "witnessRange", 1500, 200, 6000));
    s.answers = sn::Switch(kPlugin, "answers", true);
    s.cooldown = sn::Number(kPlugin, "answerCooldown", 45, 5, 600);
    s.actions = sn::Switch(kPlugin, "actions", true);
    s.showEvents = sn::Switch(kPlugin, "logEvents", false);
    return s;
}

void Work() {
    double nextSettings = 0, nextPoll = 0;
    bool show = false;
    for (;; std::this_thread::sleep_for(250ms)) {
        try {
            const double now = game::Seconds();
            if (now >= nextSettings) {
                nextSettings = now + 3;
                const Settings settings = ReadSettings();
                if (const auto values = ReadOwn()) own::Tick(*values);
                show = settings.showEvents;
                const std::scoped_lock lock(g_lock);
                g_settings = settings;
            }
            if (g_playing && now >= nextPoll) {
                nextPoll = now + 1;
                game::Main(Poll);
            }
            std::vector<Outgoing> outgoing;
            {
                const std::scoped_lock lock(g_lock);
                outgoing.swap(g_outgoing);
            }
            for (const Outgoing& out : outgoing) {
                const bool stored = out.answer ? sn::TellAndAnswer(out.text, out.from, out.to, out.audience) : sn::Tell(kEvent, out.text, out.from, out.to, out.audience);
                if (!stored) SKSE::log::warn("SkyrimNet didn't store an event");
                if (show) SKSE::log::info("{}{} ({} know)", out.answer ? "[answered] " : "", out.text, out.audience.size());
            }
        } catch (const std::exception& error) {
            SKSE::log::error("The worker: {}", error.what());
        } catch (...) {
            SKSE::log::error("The worker: an unknown error");
        }
    }
}

std::string LineFor(std::uint64_t uuid) {
    const std::scoped_lock lock(g_lock);
    const auto at = g_lines.find(uuid);
    return at == g_lines.end() ? std::string() : at->second;
}

std::string GrownFor(std::uint64_t uuid) {
    const std::scoped_lock lock(g_lock);
    return g_adults.contains(uuid) ? "yes" : "";
}

bool IsFree(std::uint64_t uuid) {
    const std::scoped_lock lock(g_lock);
    return g_free.contains(uuid);
}

void Start() {
    if (!sn::Connect()) return;
    // first of all, and whatever fails after it: the prompt that ships with the bridge calls this decorator
    sn::Decorator("immersivenudity_now", "The bath, wash or private moment this character is having, in one sentence; empty when none (Immersive Nudity)", LineFor);
    sn::Decorator("immersivenudity_grown", "yes when this character is a grown-up who may be told immersivenudity_now's sentence about somebody else, else empty", GrownFor);
    auto* data = RE::TESDataHandler::GetSingleton();
    g_manager = data ? data->LookupForm<RE::TESQuest>(kManager, kFile) : nullptr;
    if (!g_manager) {
        SKSE::log::error("{} isn't loaded, or no longer has the quest this bridge reads: nothing to do", kFile);
        return;
    }
    if (!::GetModuleHandleW(L"PapyrusUtil.dll")) SKSE::log::warn("PapyrusUtil.dll isn't loaded, and Immersive Nudity keeps its state there: expect no events");
    g_enabled = data->LookupForm<RE::TESGlobal>(kEnabled, kFile);
    g_privySeat = data->LookupForm(kPrivySeat, kFile);
    g_commode = data->LookupForm(kCommode, kFile);
    SKSE::log::info("Immersive Nudity found");
    own::Start(g_manager);
    if (!sn::EventType(kEvent, "Bathing and private moments", "Someone bathes, washes or uses the privy, or is walked in on (Immersive Nudity)")) return;
    int bound = 0;
    for (const Command& command : kCommands)
        bound += sn::Action(command.handler, IsFree, [&command](std::uint64_t uuid, const char*) { return Run(command, uuid); });
    SKSE::log::info("{} of {} actions ready{}", bound, kCommands.size(), sn::Version() < 22 ? ": NPCs' own decisions need SkyrimNet 1.5 or later" : "");
    std::thread(Work).detach();
}

void OnLoad(bool playing) {
    g_playing = false;
    game::Main([playing] {
        g_reading.reset();
        g_story.Reset();
        g_lastAnswer = -1000;
        g_playerSat = false;
        own::OnLoad(playing);
        {
            const std::scoped_lock lock(g_lock);
            g_lines.clear();
            g_adults.clear();
            g_free.clear();
            g_outgoing.clear();
        }
        g_playing = playing;
    });
}

void OnSkse(SKSE::MessagingInterface::Message* message) {
    if (!message) return;
    switch (message->type) {
        case SKSE::MessagingInterface::kDataLoaded: Start(); break;
        case SKSE::MessagingInterface::kPreLoadGame: OnLoad(false); break;
        case SKSE::MessagingInterface::kPostLoadGame:
        case SKSE::MessagingInterface::kNewGame: OnLoad(true); break;
        default: break;
    }
}

}  // namespace

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    SKSE::Init(skse);
    game::OpenLog("ImmersiveNuditySkyrimNet");
    SKSE::log::info("Immersive Nudity for SkyrimNet {}", BRIDGE_VERSION);
    const auto* messaging = SKSE::GetMessagingInterface();
    if (!messaging || !messaging->RegisterListener(OnSkse)) SKSE::log::critical("SKSE's messaging interface isn't there: the bridge stays off");
    return true;
}
