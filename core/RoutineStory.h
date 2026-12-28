#pragma once
// Follows Immersive Nudity's routines (a bath, a wash, a visit to the privy) from the values the mod keeps for each
// NPC, and turns their turning points into the sentences SkyrimNet is told. The values are read every second or so;
// what happened is worked out from how they changed.

#include "core/Wording.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bridge::routine {

enum class Kind { None, Bath, Wash, Privy };
enum class Place { Unknown, Privy, Commode, Pot, Outdoors };

struct Facts {
    std::uint32_t id = 0;
    std::string name;
    bool female = false;
    std::string kind;        // IN_rtKind: "bath", "wash" or "pee"; empty when nothing is going on
    int phase = 0;           // IN_rtPhase: 1 on the way, 2 under way
    int generation = 0;      // IN_rtGen: one more for each routine
    Place place = Place::Unknown;
    bool covering = false;   // IN_coverPending: someone walked in and the NPC covers up
    std::string intruder;    // who walked in, when known
    std::uint32_t intruderId = 0;
    std::string doneKind;    // IN_dirtDoneKind and IN_dirtDoneGen: the last wash or bath that was finished
    int doneGeneration = -1;
    int caughtGeneration = -1;   // IN_caughtGen: a routine the mod stopped because someone came too near
    bool fighting = false;
    bool undressed = false;      // nothing worn on the body
};

enum class EventKind { SetOut, Started, WalkedIn, Finished, BrokenOff };

struct Event {
    EventKind kind{};
    Kind routine{};
    std::uint32_t id = 0;
    std::uint32_t other = 0;   // WalkedIn: the intruder, 0 when unknown
    std::string text;
    bool strong = false;       // a moment the NPC may answer out loud
};

struct RoutineSettings {
    bool baths = true;
    bool washing = true;
    bool privy = true;
    Wording wording = Wording::Blurred;
};

class Story {
public:
    void Use(const RoutineSettings& settings) { settings_ = settings; }
    // One reading of everyone in a routine now and of everyone in Watched(). Anyone watched and not in it has gone out of
    // reach and is forgotten, untold.
    std::vector<Event> Update(const std::vector<Facts>& facts, double now);
    std::vector<std::uint32_t> Watched() const;
    std::optional<std::string> Current(std::uint32_t id) const;
    void Reset() { actors_.clear(); }

private:
    struct State {
        Kind kind = Kind::None;
        Facts facts;
        bool started = false, walkedIn = false;
        double startedAt = 0;
    };
    bool Told(Kind kind) const noexcept;
    void End(const State& state, const Facts& last, double now, std::vector<Event>& out) const;

    RoutineSettings settings_;
    std::map<std::uint32_t, State> actors_;
};

Kind ParseKind(std::string_view word) noexcept;

}  // namespace bridge::routine
