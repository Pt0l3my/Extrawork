#pragma once
// Reads the lines Touching You (hcInteraction.dll 0.4.0) writes to hcInteraction.log. The mod has no API and
// sends no events; it logs every touch at info level and flushes each line, so its log is the one outward sign
// of what it does that needs no change to the mod. Only the lines below are read; every other line is ignored.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace bridge::touch {

struct Who {
    std::string name;
    std::uint32_t id = 0;
    explicit operator bool() const noexcept { return id != 0; }
    bool operator==(const Who& other) const noexcept { return id == other.id; }
};

enum class LineKind {
    ViewStart,      // the touch screen opened on an NPC
    ViewGesture,    // a touch, with what the NPC did about it
    ViewKiss,
    ViewEnd,
    GrabStart,      // the NPC's hand was taken
    GrabEnd,
    TouchStart,     // a quick touch outside the touch screen
    TouchPart,
    TouchReact,
    TouchEnd,
    Thrown,         // a thrown object hit the NPC
    PrivacyAsked,   // the NPC wants to be somewhere private
    Invited,        // the NPC invites the player to go on
    SceneStarted,   // handed over to an OStim scene
    Garment,        // a piece of the NPC's clothing came off or went back on
    Swat,           // the NPC swats the hand away
    SelfViewStart,
    SelfViewEnd,
};

enum class Reaction { None, Mild, Welcome, Warn, Refuse };

struct Line {
    LineKind kind{};
    Who who;                // where the line names an NPC
    std::string gesture;    // TAP, STROKE, TICKLE, PULL, KNEAD
    std::string part;       // head, cheek, mouth, shoulder, hand, torso, chest, nipple, groin, butt, thigh, leg, refused
    Reaction reaction = Reaction::None;
    std::string reason;     // why something ended
    float seconds = 0;      // how long a grip lasted
    std::uint32_t form = 0; // the item of Garment; the NPC of Gauge and OStim lines
    bool on = false;        // Garment: put on
};

std::optional<Line> ParseLine(std::string_view line);

// Whether a line is one of those the mod writes about touching, told something or not. A log with many lines and none of
// these is written in a way this version can't read.
bool Readable(std::string_view line) noexcept;

// The touch key's scan code, from the lines that say which one is in force: when the mod reads its ini, and when a new
// key is saved.
std::optional<int> ParseKey(std::string_view line);

// Why the mod did nothing on a press of the touch key, in its own words: "Lydia [000A2C94] skipped: sleeping".
std::optional<std::string> ParseSkipped(std::string_view line);

// "WELCOME" and so on; None for a word this version doesn't know.
Reaction ParseReaction(std::string_view word) noexcept;

}  // namespace bridge::touch
