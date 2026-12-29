#include "core/TouchStory.h"

#include "core/Text.h"

#include <algorithm>
#include <array>

namespace bridge::touch {
namespace {

struct Verb {
    std::string_view gesture, does, doing;
};
constexpr std::array kVerbs{Verb{"TAP", "touches", "touching"}, Verb{"STROKE", "strokes", "stroking"}, Verb{"TICKLE", "tickles", "tickling"},
                            Verb{"PULL", "tugs at", "tugging at"}, Verb{"KNEAD", "kneads", "kneading"}};

const Verb& VerbOf(std::string_view gesture) noexcept {
    for (const auto& verb : kVerbs)
        if (verb.gesture == gesture) return verb;
    return kVerbs.front();
}

// The parts as they are told when nothing is blurred.
std::string PartName(std::string_view part) {
    if (part == "torso") return "side";
    if (part == "nipple") return "chest";
    if (part == "groin") return "lap";
    if (part == "butt") return "backside";
    return std::string(part);
}

bool Strong(Reaction r) noexcept { return r == Reaction::Warn || r == Reaction::Refuse; }

std::string ReactionText(Reaction r, bool swat, const std::string& npc, const std::string& player) {
    if (swat) return " " + npc + " swats the hand away.";
    switch (r) {
        case Reaction::Mild: return " " + npc + " lets it happen.";
        case Reaction::Welcome: return " " + npc + " welcomes it.";
        case Reaction::Warn: return " " + npc + " warns " + player + " to stop.";
        case Reaction::Refuse: return " " + npc + " refuses it.";
        case Reaction::None: break;
    }
    return "";
}

constexpr double kLongestBurst = 12.0;   // a burst is told after this long even while the touching goes on
constexpr double kStrongDelay = 0.8;     // a refusal waits this long for the swat that may follow it
constexpr double kGarmentQuiet = 2.5;
constexpr double kStillTouching = 8.0;   // how long the last touch still counts as going on
constexpr float kShortHold = 5.0F;       // a hand let go sooner than this is not worth telling
constexpr std::size_t kMostContacts = 4;
constexpr double kPullTime = 3.0;        // an end this soon after the NPC pulled away is their doing

}  // namespace

bool IntimatePart(std::string_view part) noexcept {
    return part == "chest" || part == "nipple" || part == "groin" || part == "butt" || part == "thigh" || part == "refused";
}

void Story::Reset() {
    const auto player = player_;
    const auto settings = settings_;
    *this = Story();
    player_ = player;
    settings_ = settings;
}

std::string Story::TouchText(const Who& who) const {
    bool blurred = false, refusedPlace = false;
    std::vector<std::pair<std::string_view, std::vector<std::string>>> byVerb;
    for (const auto& contact : pending_) {
        if (contact.part == "refused") {
            refusedPlace = true;
            continue;
        }
        if (IntimatePart(contact.part) && settings_.wording != Wording::Plain) {
            blurred = true;
            continue;
        }
        const auto& verb = VerbOf(contact.gesture);
        auto at = std::find_if(byVerb.begin(), byVerb.end(), [&](const auto& v) { return v.first == verb.does; });
        if (at == byVerb.end()) at = byVerb.insert(byVerb.end(), {verb.does, {}});
        if (contact.part.empty()) continue;
        const std::string part = PartName(contact.part);
        if (std::find(at->second.begin(), at->second.end(), part) == at->second.end()) at->second.push_back(part);
    }
    std::vector<std::string> phrases;
    bool named = false;
    for (const auto& [verb, parts] : byVerb) {
        std::string phrase(verb);
        if (parts.empty()) phrase += " " + (named ? std::string("them") : who.name);
        else phrase += " " + (named ? std::string("their") : Possessive(who.name)) + " " + JoinWords(parts);
        phrases.push_back(std::move(phrase));
        named = true;
    }
    if (blurred) {
        phrases.push_back("touches " + (named ? std::string("them") : who.name) + " intimately");
        named = true;
    }
    if (refusedPlace) phrases.push_back("reaches for " + (named ? std::string("them") : who.name) + " where they don't want to be touched");
    return player_ + " " + JoinWords(phrases) + "." + ReactionText(pendingReaction_, pendingSwat_, who.name, player_);
}

void Story::FlushTouches(std::vector<Event>& out) {
    if (pending_.empty()) return;
    if (settings_.touches) {
        Event event;
        event.kind = EventKind::Touch;
        event.who = pendingWho_;
        event.intimate = std::any_of(pending_.begin(), pending_.end(), [](const Contact& c) { return IntimatePart(c.part); });
        event.strong = Strong(pendingReaction_) || pendingSwat_;
        event.text = TouchText(pendingWho_);
        out.push_back(std::move(event));
    }
    pending_.clear();
    pendingReaction_ = Reaction::None;
    pendingSwat_ = false;
}

void Story::FlushGarments(std::vector<Event>& out) {
    if (settings_.clothes && settings_.wording != Wording::LeftOut && dresser_) {
        if (!off_.empty()) {
            Event event;
            event.kind = EventKind::Undressed;
            event.who = dresser_;
            event.intimate = true;
            event.items = off_;
            event.text = settings_.wording == Wording::Plain ? player_ + " takes off " + Possessive(dresser_.name) + " <items>."
                                                             : player_ + " helps " + dresser_.name + " out of some of their clothes.";
            out.push_back(std::move(event));
            wornOff_.insert(wornOff_.end(), off_.begin(), off_.end());
        } else if (on_ && wornOff_.empty() && toldOff_) {
            Event event;
            event.kind = EventKind::Dressed;
            event.who = dresser_;
            event.intimate = true;
            event.text = dresser_.name + " is dressed again.";
            out.push_back(std::move(event));
        }
    }
    toldOff_ = !wornOff_.empty();
    off_.clear();
    on_ = false;
}

void Story::Add(const Who& who, Contact contact, Reaction reaction, double now, std::vector<Event>& out) {
    last_ = contact;
    lastReaction_ = reaction;
    lastTime_ = now;
    if (settings_.wording == Wording::LeftOut && IntimatePart(contact.part)) return;
    if (!pending_.empty() && (!(pendingWho_ == who) || pendingReaction_ != reaction)) FlushTouches(out);
    if (pending_.empty()) {
        pendingWho_ = who;
        pendingSince_ = now;
        pendingReaction_ = reaction;
    }
    if (std::find(pending_.begin(), pending_.end(), contact) == pending_.end() && pending_.size() < kMostContacts) pending_.push_back(std::move(contact));
    pendingDue_ = std::min(now + (Strong(reaction) ? kStrongDelay : settings_.quiet), pendingSince_ + kLongestBurst);
}

std::vector<Event> Story::Feed(const Line& line, double now) {
    std::vector<Event> out;
    const auto simple = [&](EventKind kind, const Who& who, std::string text, bool intimate, bool strong) {
        out.push_back(Event{kind, who, std::move(text), {}, intimate, strong});
    };
    switch (line.kind) {
        case LineKind::SelfViewStart:
            self_ = true;
            view_ = {};
            break;
        case LineKind::SelfViewEnd: self_ = false; break;

        case LineKind::ViewStart:
            FlushTouches(out);
            FlushGarments(out);
            self_ = false;
            view_ = line.who;
            if (!(dresser_ == line.who)) wornOff_.clear(), toldOff_ = false;
            dresser_ = line.who;
            last_.reset();
            lastTime_ = -100;
            break;
        case LineKind::ViewGesture:
            // without an NPC on the touch screen the hand is on the player's own body: nobody is told
            if (view_ && !self_) Add(view_, {line.gesture, line.part}, line.reaction, now, out);
            break;
        case LineKind::ViewKiss:
            if (!view_ || self_ || settings_.wording == Wording::LeftOut) break;
            FlushTouches(out);
            if (settings_.touches) simple(EventKind::Kiss, view_, player_ + " and " + view_.name + " kiss.", true, true);
            break;
        case LineKind::ViewEnd:
            FlushTouches(out);
            if (view_ && Theirs(view_, now)) {
                if (settings_.touches) simple(EventKind::PulledAway, view_, view_.name + " pulls away from " + Possessive(player_) + " touch.", false, false);
            } else if (view_ && line.reason == "the NPC had enough" && settings_.touches)
                simple(EventKind::HadEnough, view_, view_.name + " has had enough and steps back from " + player_ + ".", false, true);
            view_ = {};
            self_ = false;
            break;

        case LineKind::GrabStart:
            FlushTouches(out);
            view_ = {};
            grab_ = line.who;
            if (settings_.hands)
                simple(EventKind::HandTaken, grab_, player_ + " takes " + Possessive(grab_.name) + " hand." + ReactionText(line.reaction, false, grab_.name, player_),
                       false, Strong(line.reaction));
            break;
        case LineKind::GrabEnd:
            if (grab_ && Theirs(grab_, now)) {
                if (settings_.hands) simple(EventKind::PulledAway, grab_, grab_.name + " takes their hand out of " + Possessive(player_) + ".", false, false);
            } else if (grab_ && settings_.hands) {
                if (line.reason == "shaken off")
                    simple(EventKind::HandLetGo, grab_, grab_.name + " pulls their hand free from " + Possessive(player_) + " grip.", false, true);
                else if (line.reason.starts_with("grip broke"))
                    simple(EventKind::HandLetGo, grab_, player_ + " and " + grab_.name + " lose hold of each other's hands.", false, false);
                else if (line.seconds >= kShortHold && line.reason != "NPC died" && line.reason != "combat started" && line.reason != "NPC unloaded" &&
                         line.reason != "target no longer available")
                    simple(EventKind::HandLetGo, grab_, player_ + " lets go of " + Possessive(grab_.name) + " hand.", false, false);
            }
            grab_ = {};
            break;

        case LineKind::Thrown:
            thrownAt_ = line.who;
            thrownTime_ = now;
            if (settings_.thrown) simple(EventKind::Thrown, line.who, player_ + " throws something and it hits " + line.who.name + ".", false, true);
            break;
        case LineKind::TouchStart:
            quick_ = line.who;
            break;
        case LineKind::TouchPart: quickPart_ = line.part; break;
        case LineKind::TouchReact:
            // a thrown object goes through the same reaction: it has been told already
            if (quick_ && !(quick_ == thrownAt_ && now - thrownTime_ < 3.0)) Add(quick_, {"TAP", quickPart_}, line.reaction, now, out);
            quickPart_.clear();
            break;
        case LineKind::TouchEnd:
            quick_ = {};
            quickPart_.clear();
            break;

        case LineKind::Swat:
            if (!pending_.empty()) pendingSwat_ = true;
            break;
        case LineKind::PrivacyAsked:
            if (view_ && view_.id == line.form && settings_.touches && settings_.wording != Wording::LeftOut) {
                FlushTouches(out);
                simple(EventKind::PrivacyAsked, view_, view_.name + " would rather be somewhere more private with " + player_ + ".", true, true);
            }
            break;
        case LineKind::Invited:
            if (view_ && view_.id == line.form && settings_.touches && settings_.wording != Wording::LeftOut) {
                FlushTouches(out);
                simple(EventKind::Invited, view_,
                       settings_.wording == Wording::Plain ? view_.name + " invites " + player_ + " to go further." : view_.name + " draws " + player_ + " closer.", true,
                       true);
            }
            break;
        case LineKind::SceneStarted:
            // the scene mod tells SkyrimNet its own part
            FlushTouches(out);
            view_ = {};
            break;

        case LineKind::Garment: {
            if (self_ || !dresser_) break;
            const auto drop = [&](std::vector<std::uint32_t>& from) { from.erase(std::remove(from.begin(), from.end(), line.form), from.end()); };
            if (line.on) {
                drop(off_);
                drop(wornOff_);
                on_ = true;
            } else if (std::find(off_.begin(), off_.end(), line.form) == off_.end()) {
                off_.push_back(line.form);
            }
            garmentsDue_ = now + kGarmentQuiet;
            break;
        }
    }
    return out;
}

void Story::PullAway(std::uint32_t npc, double now) {
    pulling_ = npc;
    pulledAt_ = now;
}

bool Story::Theirs(const Who& who, double now) {
    const bool theirs = pulling_ != 0 && pulling_ == who.id && now - pulledAt_ < kPullTime;
    pulling_ = 0;
    return theirs;
}

std::vector<Event> Story::Tick(double now) {
    std::vector<Event> out;
    if (!pending_.empty() && now >= pendingDue_) FlushTouches(out);
    if ((!off_.empty() || on_) && now >= garmentsDue_) FlushGarments(out);
    return out;
}

std::optional<Now> Story::Current(double now) const {
    if (grab_) return Now{grab_, player_ + " is holding " + Possessive(grab_.name) + " hand and leading the way.", false};
    if (!view_ || self_) return std::nullopt;
    Now result{view_, player_ + " is standing close to " + view_.name + ", face to face.", false};
    if (!last_ || now - lastTime_ > kStillTouching) return result;
    const bool intimate = IntimatePart(last_->part);
    if (intimate && settings_.wording == Wording::LeftOut) return result;
    result.intimate = intimate;
    if (intimate && settings_.wording != Wording::Plain) result.line = player_ + " is touching " + view_.name + " intimately.";
    else if (last_->part.empty() || last_->part == "refused") result.line = player_ + " is touching " + view_.name + ".";
    else result.line = player_ + " is " + std::string(VerbOf(last_->gesture).doing) + " " + Possessive(view_.name) + " " + PartName(last_->part) + ".";
    if (lastReaction_ == Reaction::Welcome) result.line += " " + view_.name + " welcomes it.";
    if (Strong(lastReaction_)) result.line += " " + view_.name + " doesn't want it.";
    return result;
}

}  // namespace bridge::touch
