#include "core/TouchLog.h"

#include "core/Text.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <iterator>

namespace bridge::touch {
namespace {

bool Take(std::string_view& s, std::string_view prefix) noexcept {
    if (!s.starts_with(prefix)) return false;
    s.remove_prefix(prefix.size());
    return true;
}

std::optional<std::uint32_t> Hex(std::string_view s) noexcept {
    std::uint32_t value = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value, 16);
    if (error != std::errc{} || end != s.data() + s.size() || s.empty()) return std::nullopt;
    return value;
}

// "Lydia [000A2C94] rest": the name may hold brackets of its own, so the first "[8 hex digits]" decides.
std::optional<Who> TakeWho(std::string_view& s) {
    for (std::size_t open = s.find('['); open != std::string_view::npos; open = s.find('[', open + 1)) {
        if (open + 9 >= s.size() || s[open + 9] != ']') continue;
        const auto id = Hex(s.substr(open + 1, 8));
        if (!id || *id == 0) continue;
        Who who{std::string(Trim(s.substr(0, open))), *id};
        s.remove_prefix(open + 10);
        s = Trim(s);
        return who;
    }
    return std::nullopt;
}

constexpr std::string_view kTags[] = {"View", "Grab", "Touch", "Keys", "Gauge", "OStim", "Wardrobe", "Swat", "SelfView"};

// "[12:34:56:789] [info] [View] START ...": the time and the level come first. How many brackets do is the log format's
// business and has two answers in the mod's own code, so whatever stands before the first tag is skipped.
bool TakeHead(std::string_view& line) noexcept {
    line = line.substr(0, line.find_last_not_of("\r\n") + 1);
    for (int i = 0; i < 5; ++i) {
        const auto close = line.find(']');
        if (!line.starts_with('[') || close == std::string_view::npos) return false;
        const std::string_view inside = line.substr(1, close - 1);
        if (std::find(std::begin(kTags), std::end(kTags), inside) != std::end(kTags)) return i > 0;
        line.remove_prefix(close + 1);
        if (!Take(line, " ")) return false;
    }
    return false;
}

std::string_view Word(std::string_view s) noexcept {
    const auto end = s.find(' ');
    return end == std::string_view::npos ? s : s.substr(0, end);
}

// The value after "key=", up to the next space.
std::string_view Value(std::string_view s, std::string_view key) noexcept {
    for (std::size_t at = s.find(key); at != std::string_view::npos; at = s.find(key, at + 1)) {
        if (at > 0 && s[at - 1] != ' ') continue;
        return Word(s.substr(at + key.size()));
    }
    return {};
}

float Seconds(std::string_view s) noexcept {
    const std::string text(s);
    return static_cast<float>(std::strtod(text.c_str(), nullptr));
}

// The text between two marks: reasons hold spaces.
std::string_view Between(std::string_view s, std::string_view from, std::string_view to) noexcept {
    const auto start = s.find(from);
    if (start == std::string_view::npos) return {};
    s.remove_prefix(start + from.size());
    const auto end = s.find(to);
    return Trim(end == std::string_view::npos ? s : s.substr(0, end));
}

std::string Lower(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

bool GestureWord(std::string_view w) noexcept { return w == "TAP" || w == "STROKE" || w == "TICKLE" || w == "PULL" || w == "KNEAD"; }

std::optional<Line> View(std::string_view s) {
    Line line;
    if (Take(s, " START ")) {
        const auto who = TakeWho(s);
        if (!who) return std::nullopt;
        line.kind = LineKind::ViewStart;
        line.who = *who;
        return line;
    }
    if (Take(s, " END reason=")) {
        line.kind = LineKind::ViewEnd;
        line.reason = std::string(Between(s, "", " touches="));
        return line;
    }
    if (!Take(s, "   ")) return std::nullopt;
    if (s.starts_with("kiss: start")) {
        line.kind = LineKind::ViewKiss;
        return line;
    }
    // "STROKE cheek (NPC Head [Head]) rank=1 touches=2 -> WELCOME (high) | said=true ..."
    const std::string_view gesture = Word(s);
    if (!GestureWord(gesture)) return std::nullopt;
    line.gesture = std::string(gesture);
    s = Trim(s.substr(gesture.size()));
    line.part = Lower(Word(s));
    const auto arrow = s.find(" -> ");
    if (arrow == std::string_view::npos || line.part.empty()) return std::nullopt;   // "felt, but ..." and "taking the hand"
    line.kind = LineKind::ViewGesture;
    line.reaction = ParseReaction(Word(s.substr(arrow + 4)));
    return line;
}

std::optional<Line> Grab(std::string_view s) {
    Line line;
    if (Take(s, " START ")) {
        const auto who = TakeWho(s);
        if (!who) return std::nullopt;
        line.kind = LineKind::GrabStart;
        line.who = *who;
        if (const auto arrow = s.find("-> "); arrow != std::string_view::npos) line.reaction = ParseReaction(Word(s.substr(arrow + 3)));
        return line;
    }
    if (Take(s, " END reason=")) {
        line.kind = LineKind::GrabEnd;
        line.reason = std::string(Between(s, "", " elapsed="));
        line.seconds = Seconds(Value(s, "elapsed="));
        return line;
    }
    return std::nullopt;
}

std::optional<Line> Touch(std::string_view s) {
    Line line;
    if (Take(s, " START ")) {
        const auto who = TakeWho(s);
        if (!who) return std::nullopt;
        line.kind = LineKind::TouchStart;
        line.who = *who;
        return line;
    }
    if (Take(s, " PART ")) {
        line.kind = LineKind::TouchPart;
        line.part = Lower(Word(s));
        return line;
    }
    if (Take(s, " REACT ")) {
        const auto arrow = s.find(" -> ");
        if (arrow == std::string_view::npos) return std::nullopt;
        line.kind = LineKind::TouchReact;
        line.reaction = ParseReaction(Word(s.substr(arrow + 4)));
        return line;
    }
    if (Take(s, " END ")) {
        line.kind = LineKind::TouchEnd;
        if (const auto who = TakeWho(s)) line.who = *who;
        line.reason = std::string(Between(s, "reason=", " elapsed="));
        return line;
    }
    if (Take(s, " THROWN hit ")) {
        const auto who = TakeWho(s);
        if (!who || s.find("skipped:") != std::string_view::npos) return std::nullopt;
        line.kind = LineKind::Thrown;
        line.who = *who;
        return line;
    }
    return std::nullopt;
}

// "[Gauge] 000A2C94 request privacy" and "[Gauge] 000A2C94 level=3 ... event=invite"
std::optional<Line> Gauge(std::string_view s) {
    s = Trim(s);
    const auto id = Hex(Word(s));
    if (!id || Word(s).size() != 8) return std::nullopt;
    Line line;
    line.form = *id;
    s = Trim(s.substr(8));
    if (s.starts_with("request privacy")) {
        line.kind = LineKind::PrivacyAsked;
        return line;
    }
    if (Value(s, "event=") == "invite") {
        line.kind = LineKind::Invited;
        return line;
    }
    return std::nullopt;
}

// "[OStim] target=000A2C94 token=3 result=1"
std::optional<Line> OStim(std::string_view s) {
    s = Trim(s);
    if (!s.starts_with("target=")) return std::nullopt;
    const auto id = Hex(Value(s, "target="));
    if (!id || Value(s, "result=") != "1") return std::nullopt;
    Line line;
    line.kind = LineKind::SceneStarted;
    line.form = *id;
    return line;
}

// "[Wardrobe] 00013105 equip=false ok=true": the form is the item
std::optional<Line> Wardrobe(std::string_view s) {
    s = Trim(s);
    const std::string_view word = Word(s);
    if (word.size() != 8) return std::nullopt;   // "weapon ..." is told by nothing: a drawn or put away weapon is in the equipment list
    const auto id = Hex(word);
    if (!id || Value(s, "ok=") != "true") return std::nullopt;
    const std::string_view equip = Value(s, "equip=");
    if (equip != "true" && equip != "false") return std::nullopt;
    Line line;
    line.kind = LineKind::Garment;
    line.form = *id;
    line.on = equip == "true";
    return line;
}

}  // namespace

Reaction ParseReaction(std::string_view word) noexcept {
    if (word == "MILD") return Reaction::Mild;
    if (word == "WELCOME") return Reaction::Welcome;
    if (word == "WARN") return Reaction::Warn;
    if (word == "REFUSE") return Reaction::Refuse;
    return Reaction::None;
}

bool Readable(std::string_view line) noexcept { return TakeHead(line); }

std::optional<int> ParseKey(std::string_view line) {
    if (!TakeHead(line)) return std::nullopt;
    int key = 0;
    if (Take(line, "[Touch] settings: key=0x")) {
        const std::string_view hex = Word(line);
        std::from_chars(hex.data(), hex.data() + hex.size(), key, 16);
    } else if (Take(line, "[Keys] open=")) {
        const std::string_view number = Word(line);
        std::from_chars(number.data(), number.data() + number.size(), key);
    }
    return key > 0 && key < 256 ? std::optional(key) : std::nullopt;
}

std::optional<std::string> ParseSkipped(std::string_view line) {
    if (!TakeHead(line) || !(Take(line, "[View] ") || Take(line, "[Grab] "))) return std::nullopt;
    if (line != "no NPC under the crosshair" && line.find(" skipped: ") == std::string_view::npos) return std::nullopt;
    return std::string(line);
}

std::optional<Line> ParseLine(std::string_view line) {
    if (!TakeHead(line)) return std::nullopt;
    if (Take(line, "[View]")) return View(line);
    if (Take(line, "[Grab]")) return Grab(line);
    if (Take(line, "[Touch]")) return Touch(line);
    if (Take(line, "[Gauge]")) return Gauge(line);
    if (Take(line, "[OStim]")) return OStim(line);
    if (Take(line, "[Wardrobe]")) return Wardrobe(line);
    Line out;
    if (Take(line, "[Swat]")) {
        if (line.find("arm swats the hand") == std::string_view::npos) return std::nullopt;
        out.kind = LineKind::Swat;
        return out;
    }
    if (Take(line, "[SelfView]")) {
        if (line.starts_with(" begin")) out.kind = LineKind::SelfViewStart;
        else if (line.starts_with(" end")) out.kind = LineKind::SelfViewEnd;
        else return std::nullopt;
        return out;
    }
    return std::nullopt;
}

}  // namespace bridge::touch
