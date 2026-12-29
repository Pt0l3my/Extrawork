#pragma once
// Turns Touching You's log lines into the few sentences SkyrimNet is told, and into the one line that says what is
// going on right now. Touches that follow each other are told as one event, so a minute at the touch screen is a
// handful of events in an NPC's history and never a hundred. Times are seconds on any steady clock.

#include "core/TouchLog.h"
#include "core/Wording.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace bridge::touch {

struct StorySettings {
    bool touches = true;
    bool hands = true;
    bool thrown = true;
    bool clothes = true;
    Wording wording = Wording::Blurred;
    double quiet = 4.0;   // seconds without a new touch before the ones so far are told
};

enum class EventKind { Touch, Kiss, HandTaken, HandLetGo, HadEnough, Thrown, Undressed, Dressed, PrivacyAsked, Invited, PulledAway };

struct Event {
    EventKind kind{};
    Who who;
    std::string text;                   // "<items>" stands for the names of the items below
    std::vector<std::uint32_t> items;   // Undressed: the garments
    bool intimate = false;              // never told to, or about, anyone the child guard refuses
    bool strong = false;                // a moment the NPC may answer out loud
};

struct Now {
    Who who;
    std::string line;
    bool intimate = false;
};

class Story {
public:
    void Player(std::string name) { player_ = std::move(name); }
    void Use(const StorySettings& settings) { settings_ = settings; }

    std::vector<Event> Feed(const Line& line, double now);
    std::vector<Event> Tick(double now);
    // The NPC has decided to end it, and the touch key is being pressed for them: the end that follows is theirs.
    void PullAway(std::uint32_t npc, double now);
    std::optional<Now> Current(double now) const;
    void Reset();

private:
    struct Contact {
        std::string gesture, part;
        bool operator==(const Contact&) const = default;
    };

    void Add(const Who& who, Contact contact, Reaction reaction, double now, std::vector<Event>& out);
    void FlushTouches(std::vector<Event>& out);
    void FlushGarments(std::vector<Event>& out);
    std::string TouchText(const Who& who) const;
    bool Theirs(const Who& who, double now);

    std::string player_ = "The player";
    StorySettings settings_;

    Who view_, grab_, quick_, dresser_;
    bool self_ = false;
    std::string quickPart_;
    std::uint32_t pulling_ = 0;
    double pulledAt_ = -100;
    Who thrownAt_;
    double thrownTime_ = -100;

    Who pendingWho_;
    std::vector<Contact> pending_;
    Reaction pendingReaction_ = Reaction::None;
    bool pendingSwat_ = false;
    double pendingSince_ = 0, pendingDue_ = 0;

    std::vector<std::uint32_t> off_;
    bool on_ = false;
    std::vector<std::uint32_t> wornOff_;   // told as taken off and not yet back on
    bool toldOff_ = false;
    double garmentsDue_ = 0;

    std::optional<Contact> last_;
    Reaction lastReaction_ = Reaction::None;
    double lastTime_ = -100;
};

bool IntimatePart(std::string_view part) noexcept;

}  // namespace bridge::touch
