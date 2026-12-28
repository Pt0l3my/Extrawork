// The bridge's game-free parts, tested without the game.

#include "core/LogTail.h"
#include "core/Text.h"
#include "core/TouchLog.h"
#include "core/TouchStory.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Check(bool ok, const char* what, int line) {
    if (ok) return;
    ++failures;
    std::printf("line %d: %s\n", line, what);
}
void Same(const std::string& got, const std::string& want, int line) {
    if (got == want) return;
    ++failures;
    std::printf("line %d:\n  got  %s\n  want %s\n", line, got.c_str(), want.c_str());
}
#define CHECK(x) Check((x), #x, __LINE__)
#define SAME(a, b) Same((a), (b), __LINE__)

using namespace bridge;
namespace t = bridge::touch;

double TimeOf(const std::string& line) {
    int h = 0, m = 0, s = 0, ms = 0;
    std::sscanf(line.c_str(), "[%d:%d:%d.%d]", &h, &m, &s, &ms);
    return h * 3600.0 + m * 60.0 + s + ms / 1000.0;
}

// Plays the fixture as the game would, a tick each 0.25 s between lines.
std::vector<t::Event> Play(t::Story& story) {
    std::vector<t::Event> all;
    std::ifstream file(BRIDGE_FIXTURES "/hcInteraction.log.txt");
    CHECK(file.good());
    std::string line;
    double clock = 0;
    const auto add = [&](std::vector<t::Event> more) { all.insert(all.end(), more.begin(), more.end()); };
    while (std::getline(file, line)) {
        const double at = TimeOf(line);
        if (clock == 0) clock = at;
        for (; clock < at; clock += 0.25) add(story.Tick(clock));
        if (const auto parsed = t::ParseLine(line)) add(story.Feed(*parsed, at));
    }
    for (int i = 0; i < 80; ++i, clock += 0.25) add(story.Tick(clock));
    return all;
}

t::Line L(const char* text) {
    const auto line = t::ParseLine(std::string("[12:00:00.000] [ 1] [I] ") + text);
    CHECK(line.has_value());
    return line.value_or(t::Line{});
}
bool Ignored(const char* text) { return !t::ParseLine(std::string("[12:00:00.000] [ 1] [I] ") + text); }

void TestText() {
    SAME(JsonString("a\"b\\c\n\x01"), "\"a\\\"b\\\\c\\n\\u0001\"");
    SAME(JsonString("\xE9t\xC3\xA9"), "\"\xEF\xBF\xBDt\xC3\xA9\"");
    SAME(JoinWords({"a"}), "a");
    SAME(JoinWords({"a", "b", "c"}), "a, b and c");
    SAME(Possessive("Lydia"), "Lydia's");
    SAME(Possessive("Aventus"), "Aventus'");
    SAME(PlainLine("a {b}\nc"), "a b c");
    SAME(Replace("x <i> <i>", "<i>", "<i><i>"), "x <i><i> <i><i>");
}

void TestLog() {
    const auto start = L("[View] START Lydia [000A2C94] rank=1 dist=92 turnNeeded=40deg canMove=true scene=none");
    CHECK(start.kind == t::LineKind::ViewStart && start.who.id == 0xA2C94);
    SAME(start.who.name, "Lydia");
    const auto bracket = L("[Touch] THROWN hit Nazeem [Rich] [00013BBF] speed=812.4");
    SAME(bracket.who.name, "Nazeem [Rich]");
    const auto touch = L("[View]   KNEAD Shoulder (NPC L Clavicle [LClv]) rank=2 touches=9 -> WELCOME (high) | said=true idle= face=0 disliked=false");
    CHECK(touch.kind == t::LineKind::ViewGesture && touch.reaction == t::Reaction::Welcome);
    SAME(touch.gesture + "/" + touch.part, "KNEAD/shoulder");
    const auto grip = L("[Grab] END reason=grip broke, too far elapsed=12.50s npcMoved=1 playerMoved=2 maxDist=3 reissues=0");
    SAME(grip.reason, "grip broke, too far");
    CHECK(grip.seconds > 12.4F && grip.seconds < 12.6F);
    const auto item = L("[Wardrobe] 00013105 equip=false ok=true");
    CHECK(item.kind == t::LineKind::Garment && item.form == 0x13105 && !item.on);
    CHECK(L("[Gauge] 000A2C94 request privacy").kind == t::LineKind::PrivacyAsked);
    CHECK(L("[Gauge] 000A2C94 level=4 value=0.95 threshold=0.9 witnesses=0 event=invite").kind == t::LineKind::Invited);
    CHECK(L("[OStim] target=000A2C94 token=3 result=1").kind == t::LineKind::SceneStarted);
    CHECK(Ignored("[OStim] target=000A2C94 token=3 result=0"));
    CHECK(Ignored("[Wardrobe] 00013105 equip=false ok=false"));
    CHECK(Ignored("[Wardrobe] weapon 00013105 left=true equip=false ok=true"));
    CHECK(Ignored("[Gauge] 000A2C94 level=2 value=0.5 threshold=0.9 witnesses=0 event=level"));
    CHECK(Ignored("[View]   STROKE cheek: felt, but the last reaction is still running"));
    CHECK(Ignored("[View]   TAP hand (NPC R Hand [RHnd]): taking the hand"));
    CHECK(Ignored("[View] START Nobody rank=1"));
    CHECK(Ignored("[View] START Zero [00000000] rank=1"));
    CHECK(Ignored("[Touch] THROWN hit Braith [0001A6D9] speed=500.0 skipped: child (always excluded)"));
    for (const char* broken : {"", "[", "[]", "[a] [b]", "[a] [b] [c]", "[a] [b] [c] ", "[a] [b] [c] [View]", "[a] [b] [c] [View]   ", "[a] [b] [c] [Grab] START [", "plain text"})
        CHECK(!t::ParseLine(broken));
}

void TestTail() {
    const auto path = std::filesystem::temp_directory_path() / "bridge_tail_test.log";
    const auto write = [&](const char* text, bool anew) { std::ofstream(path, std::ios::binary | (anew ? std::ios::trunc : std::ios::app)) << text; };
    write("old\n", true);
    bridge::LogTail tail(path);
    tail.ToEnd();
    CHECK(tail.Read().empty());
    write("one\r\ntw", false);
    auto lines = tail.Read();
    CHECK(lines.size() == 1 && lines[0] == "one");
    write("o\nthree\n", false);
    lines = tail.Read();
    CHECK(lines.size() == 2 && lines[0] == "two" && lines[1] == "three");
    write("new\n", true);   // the mod starts its log anew
    lines = tail.Read();
    CHECK(lines.size() == 1 && lines[0] == "new");
    std::filesystem::remove(path);
    CHECK(tail.Read().empty());
}

void TestTouchStory() {
    t::Story story;
    story.Player("Dov");
    auto events = Play(story);
    CHECK(events.size() == 6);
    if (events.size() == 6) {
        SAME(events[0].text, "Dov strokes Lydia's cheek and shoulder and tickles their side. Lydia lets it happen.");
        CHECK(!events[0].intimate && !events[0].strong);
        SAME(events[1].text, "Dov touches Lydia intimately. Lydia swats the hand away.");
        CHECK(events[1].intimate && events[1].strong);
        SAME(events[2].text, "Lydia has had enough and steps back from Dov.");
        SAME(events[3].text, "Dov takes Lydia's hand. Lydia welcomes it.");
        SAME(events[4].text, "Dov lets go of Lydia's hand.");
        SAME(events[5].text, "Dov throws something and it hits Nazeem [Rich].");
        CHECK(events[5].who.id == 0x13BBF && events[5].strong);
    }

    t::StorySettings settings;
    settings.wording = Wording::Plain;
    t::Story plain;
    plain.Player("Dov");
    plain.Use(settings);
    events = Play(plain);
    CHECK(events.size() == 6);
    if (events.size() == 6) SAME(events[1].text, "Dov strokes Lydia's chest. Lydia swats the hand away.");

    settings.wording = Wording::LeftOut;
    t::Story out;
    out.Player("Dov");
    out.Use(settings);
    events = Play(out);
    for (const auto& event : events) CHECK(!event.intimate);
    CHECK(events.size() == 5);

    // the settings survive a load, the moment doesn't
    out.Feed(L("[View] START Lydia [000A2C94] rank=1"), 1);
    CHECK(out.Current(1).has_value());
    out.Reset();
    CHECK(!out.Current(1).has_value());
    out.Feed(L("[View] START Lydia [000A2C94] rank=1"), 1);
    out.Feed(L("[View]   STROKE groin (x) rank=1 touches=1 -> MILD (low) | said=false"), 2);
    CHECK(out.Current(2) && !out.Current(2)->intimate);
    CHECK(out.Tick(60).empty());
}

void TestTouchDetails() {
    t::Story story;
    story.Player("Dov");
    // a long burst is told while it goes on
    story.Feed(L("[View] START Lydia [000A2C94] rank=1"), 0);
    std::vector<t::Event> all;
    for (double at = 1; at < 30; at += 1) {
        for (auto& e : story.Feed(L("[View]   STROKE cheek (x) rank=1 touches=1 -> WELCOME (high) | said=false"), at)) all.push_back(e);
        for (auto& e : story.Tick(at + 0.5)) all.push_back(e);
    }
    CHECK(all.size() == 2);
    SAME(story.Current(30)->line, "Dov is stroking Lydia's cheek. Lydia welcomes it.");
    SAME(story.Current(60)->line, "Dov is standing close to Lydia, face to face.");
    story.Feed(L("[View] END reason=touch screen closed touches=30"), 61);
    CHECK(!story.Current(61));

    // clothes: off as one event, back on as one, and nothing when nothing had been told
    t::Story clothes;
    clothes.Player("Dov");
    CHECK(clothes.Feed(L("[Wardrobe] 00013105 equip=false ok=true"), 0).empty() && clothes.Tick(10).empty());
    clothes.Feed(L("[View] START Lydia [000A2C94] rank=4"), 20);
    clothes.Feed(L("[Wardrobe] 00013105 equip=false ok=true"), 21);
    clothes.Feed(L("[Wardrobe] 00013106 equip=false ok=true"), 22);
    CHECK(clothes.Tick(23).empty());
    auto events = clothes.Tick(25);
    CHECK(events.size() == 1 && events[0].items.size() == 2 && events[0].intimate);
    if (!events.empty()) SAME(events[0].text, "Dov helps Lydia out of some of their clothes.");
    clothes.Feed(L("[View] END reason=touch screen closed touches=2"), 26);
    clothes.Feed(L("[Wardrobe] 00013105 equip=true ok=true"), 27);
    clothes.Feed(L("[Wardrobe] 00013106 equip=true ok=true"), 27.1);
    events = clothes.Tick(30);
    CHECK(events.size() == 1);
    if (!events.empty()) SAME(events[0].text, "Lydia is dressed again.");
    CHECK(clothes.Tick(40).empty());

    // the player's own body is nobody's business
    t::Story self;
    self.Feed(L("[SelfView] begin restoreFirst=false"), 0);
    CHECK(self.Feed(L("[View]   STROKE thigh (x) rank=1 touches=1 -> MILD (low) | said=false"), 1).empty());
    self.Feed(L("[Wardrobe] 00013105 equip=false ok=true"), 2);
    CHECK(self.Tick(30).empty() && !self.Current(3));

    // another NPC's gauge never speaks for the one being touched
    t::Story gauge;
    gauge.Player("Dov");
    gauge.Feed(L("[View] START Lydia [000A2C94] rank=4"), 0);
    CHECK(gauge.Feed(L("[Gauge] 000A2C95 request privacy"), 1).empty());
    CHECK(gauge.Feed(L("[Gauge] 000A2C94 request privacy"), 1).size() == 1);
    // handed over to a scene: over, without a word
    CHECK(gauge.Feed(L("[OStim] target=000A2C94 token=3 result=1"), 2).empty() && !gauge.Current(2));

    // a quick touch
    t::Story quick;
    quick.Player("Dov");
    quick.Feed(L("[Touch] START Lydia [000A2C94] dist=80"), 0);
    quick.Feed(L("[Touch] PART shoulder (NPC L Clavicle [LClv])"), 0);
    quick.Feed(L("[Touch] REACT rank=1 teammate=true touches=1 -> WARN | topic=0"), 0);
    events = quick.Tick(1);
    CHECK(events.size() == 1);
    if (!events.empty()) SAME(events[0].text, "Dov touches Lydia's shoulder. Lydia warns Dov to stop.");

    // a hand pulled free is told however short the hold was; a short hold let go is not
    t::Story hand;
    hand.Player("Dov");
    hand.Feed(L("[Grab] START Lydia [000A2C94] rank=0 touches=1 -> REFUSE dist=80"), 0);
    SAME(hand.Current(0)->line, "Dov is holding Lydia's hand and leading the way.");
    CHECK(hand.Feed(L("[Grab] END reason=shaken off elapsed=1.00s npcMoved=0"), 1).size() == 1);
    hand.Feed(L("[Grab] START Lydia [000A2C94] rank=0 touches=1 -> MILD dist=80"), 5);
    CHECK(hand.Feed(L("[Grab] END reason=key released elapsed=1.00s npcMoved=0"), 6).empty());
}

}  // namespace

int main() {
    TestText();
    TestLog();
    TestTail();
    TestTouchStory();
    TestTouchDetails();
    if (failures == 0) std::puts("all core tests passed");
    return failures == 0 ? 0 : 1;
}
