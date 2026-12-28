#include "core/RoutineStory.h"

namespace bridge::routine {
namespace {

constexpr double kShortestVisit = 5.0;   // a visit to the privy that ended sooner was broken off

std::string Doing(Kind kind, Place place, bool female, Wording wording) {
    const std::string self = female ? "herself" : "himself";
    switch (kind) {
        case Kind::Bath: return "bathing";
        case Kind::Wash: return "washing";
        case Kind::Privy:
            switch (place) {
                case Place::Privy: return "using the privy";
                case Place::Commode: return "using the commode";
                case Place::Pot: return "using a chamber pot";
                case Place::Outdoors: return wording == Wording::Plain ? "relieving " + self + " out of sight" : "taking a private moment out of sight";
                case Place::Unknown: return wording == Wording::Plain ? "relieving " + self : "taking a private moment";
            }
            break;
        case Kind::None: break;
    }
    return "busy";
}

std::string Start(Kind kind, const Facts& f, Wording wording) {
    const std::string self = f.female ? "herself" : "himself";
    switch (kind) {
        case Kind::Bath: return wording == Wording::Plain ? f.name + " undresses and starts to bathe." : f.name + " starts to bathe.";
        case Kind::Wash: return wording == Wording::Plain ? f.name + " undresses and starts to wash." : f.name + " starts to wash.";
        case Kind::Privy:
            switch (f.place) {
                case Place::Privy: return f.name + " uses the privy.";
                case Place::Commode: return f.name + " uses the commode.";
                case Place::Pot: return f.name + " uses a chamber pot.";
                case Place::Outdoors:
                case Place::Unknown: return wording == Wording::Plain ? f.name + " slips out of sight to relieve " + self + "." : f.name + " slips away for a private moment.";
            }
            break;
        case Kind::None: break;
    }
    return "";
}

}  // namespace

Kind ParseKind(std::string_view word) noexcept {
    if (word == "bath") return Kind::Bath;
    if (word == "wash") return Kind::Wash;
    if (word == "pee") return Kind::Privy;
    return Kind::None;
}

bool Story::Told(Kind kind) const noexcept {
    switch (kind) {
        case Kind::Bath: return settings_.baths;
        case Kind::Wash: return settings_.washing;
        case Kind::Privy: return settings_.privy && settings_.wording != Wording::LeftOut;
        case Kind::None: break;
    }
    return false;
}

void Story::End(const State& state, const Facts& last, double now, std::vector<Event>& out) const {
    if (!state.started || !Told(state.kind)) return;
    const Facts& f = state.facts;
    const std::string her = f.female ? "her" : "his";
    bool finished = !last.fighting && last.caughtGeneration != f.generation;
    if (finished) finished = state.kind == Kind::Privy ? now - state.startedAt >= kShortestVisit : last.doneGeneration == f.generation && ParseKind(last.doneKind) == state.kind;
    Event event{finished ? EventKind::Finished : EventKind::BrokenOff, state.kind, f.id, 0, "", false};
    switch (state.kind) {
        case Kind::Bath: event.text = finished ? f.name + " finishes bathing and dresses again, clean and refreshed." : f.name + " breaks off " + her + " bath and dresses in a hurry."; break;
        case Kind::Wash: event.text = finished ? f.name + " finishes washing and dresses again, clean and refreshed." : f.name + " stops washing and dresses in a hurry."; break;
        case Kind::Privy: event.text = finished ? f.name + " is done and straightens " + her + " clothes." : f.name + " breaks off and straightens " + her + " clothes in a hurry."; break;
        case Kind::None: return;
    }
    out.push_back(std::move(event));
}

std::vector<Event> Story::Update(const std::vector<Facts>& facts, double now) {
    std::vector<Event> out;
    std::map<std::uint32_t, State> next;
    for (const Facts& f : facts) {
        if (f.id == 0 || f.name.empty()) continue;
        const Kind kind = ParseKind(f.kind);
        const auto known = actors_.find(f.id);
        const bool same = known != actors_.end() && known->second.facts.generation == f.generation && known->second.kind == kind;
        if (known != actors_.end() && !same) End(known->second, f, now, out);
        if (kind == Kind::None) continue;

        State state = same ? known->second : State{};
        state.kind = kind;
        state.facts = f;
        const bool told = Told(kind);
        if (!same && f.phase < 2 && told) {
            const std::string where = kind == Kind::Bath ? " sets off to bathe." : kind == Kind::Wash ? " sets off to wash." : " steps away for a private moment.";
            out.push_back({EventKind::SetOut, kind, f.id, 0, f.name + where, false});
        }
        if (f.phase >= 2 && !state.started) {
            state.started = true;
            state.startedAt = now;
            if (told) out.push_back({EventKind::Started, kind, f.id, 0, Start(kind, f, settings_.wording), false});
        }
        if (state.started && f.covering && !state.walkedIn) {
            state.walkedIn = true;
            if (told) {
                const std::string who = f.intruder.empty() ? std::string("Someone") : f.intruder;
                out.push_back({EventKind::WalkedIn, kind, f.id, f.intruderId,
                               who + " walks in on " + f.name + " " + Doing(kind, f.place, f.female, settings_.wording) + ". " + f.name + " is startled and covers up.", true});
            }
        }
        next.emplace(f.id, std::move(state));
    }
    actors_ = std::move(next);
    return out;
}

std::vector<std::uint32_t> Story::Watched() const {
    std::vector<std::uint32_t> out;
    for (const auto& [id, state] : actors_) out.push_back(id);
    return out;
}

std::optional<std::string> Story::Current(std::uint32_t id) const {
    const auto at = actors_.find(id);
    if (at == actors_.end() || !Told(at->second.kind)) return std::nullopt;
    const State& s = at->second;
    const Facts& f = s.facts;
    if (!s.started) {
        switch (s.kind) {
            case Kind::Bath: return f.name + " is on the way to bathe.";
            case Kind::Wash: return f.name + " is on the way to wash.";
            default: return f.name + " is slipping away for a private moment.";
        }
    }
    std::string line = f.name + " is " + Doing(s.kind, f.place, f.female, settings_.wording) + " right now";
    if (f.undressed) line += ", undressed";
    line += ".";
    if (s.walkedIn) line += " " + (f.intruder.empty() ? std::string("Someone") : f.intruder) + " walked in.";
    return line;
}

}  // namespace bridge::routine
