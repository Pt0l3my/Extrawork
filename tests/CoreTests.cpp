// The bridge's game-free parts, tested without the game.

#include "core/IniFile.h"
#include "core/IniSettings.h"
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
    std::sscanf(line.c_str(), "[%d:%d:%d%*c%d]", &h, &m, &s, &ms);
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
    const auto line = t::ParseLine(std::string("[12:00:00:000] [info] ") + text);
    CHECK(line.has_value());
    return line.value_or(t::Line{});
}
bool Ignored(const char* text) { return !t::ParseLine(std::string("[12:00:00:000] [info] ") + text); }

void TestText() {
    SAME(JsonString("a\"b\\c\n\x01"), "\"a\\\"b\\\\c\\n\\u0001\"");
    SAME(JsonString("\xE9t\xC3\xA9"), "\"\xEF\xBF\xBDt\xC3\xA9\"");
    SAME(JoinWords({"a"}), "a");
    SAME(JoinWords({"a", "b", "c"}), "a, b and c");
    SAME(Possessive("Lydia"), "Lydia's");
    SAME(Possessive("Aventus"), "Aventus'");
    SAME(PlainLine("a {b}\nc"), "a b c");
    SAME(Replace("x <i> <i>", "<i>", "<i><i>"), "x <i><i> <i><i>");
    CHECK(!HoldsSettings("") && !HoldsSettings("{}") && !HoldsSettings(" { }\n") && !HoldsSettings("null"));
    CHECK(HoldsSettings("{\"enabled\": true}"));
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
    // the mod's code holds both of these formats, "[%H:%M:%S:%e] [%l] %v" and "[%T.%e] [%=5t] [%L] %v"; it uses the first
    for (const char* head : {"[22:53:28:718] [info] ", "[22:53:28.718] [36576] [I] ", "[22:53:28.718] [ 657 ] [I] "}) {
        const auto line = t::ParseLine(std::string(head) + "[View] START Lydia [000A2C94] rank=1 dist=92");
        CHECK(line && line->kind == t::LineKind::ViewStart && line->who.id == 0xA2C94);
        CHECK(t::Readable(std::string(head) + "[View]   t=1.0 camera off=0.0") && !t::Readable(std::string(head) + "[Voice]   voice given back: true"));
    }
    CHECK(!t::Readable("[View] START Lydia [000A2C94] rank=1") && !t::Readable("") && !t::Readable("[a] [b] [c] [d] [e] [f] [View] x"));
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

void TestPullingAway() {
    t::Story story;
    story.Player("Dov");
    story.Feed(L("[View] START Lydia [000A2C94] rank=4"), 0);
    story.PullAway(0xA2C94, 1);
    auto events = story.Feed(L("[View] END reason=closed by the player touches=0"), 1.3);
    CHECK(events.size() == 1);
    if (!events.empty()) {
        SAME(events[0].text, "Lydia pulls away from Dov's touch.");
        CHECK(events[0].kind == t::EventKind::PulledAway && !events[0].strong && !events[0].intimate);
    }
    // it counts once: the next end is the player's again
    story.Feed(L("[View] START Lydia [000A2C94] rank=4"), 2);
    CHECK(story.Feed(L("[View] END reason=closed by the player touches=0"), 2.5).empty());

    story.Feed(L("[Grab] START Lydia [000A2C94] rank=0 touches=1 -> MILD dist=80"), 5);
    story.PullAway(0xA2C94, 6);
    events = story.Feed(L("[Grab] END reason=key pressed again elapsed=1.00s npcMoved=0"), 6.2);
    CHECK(events.size() == 1);
    if (!events.empty()) SAME(events[0].text, "Lydia takes their hand out of Dov's.");

    // an end long after, or with somebody else, isn't theirs
    story.Feed(L("[Grab] START Lydia [000A2C94] rank=0 touches=1 -> MILD dist=80"), 10);
    story.PullAway(0xA2C94, 11);
    CHECK(story.Feed(L("[Grab] END reason=key pressed again elapsed=1.00s npcMoved=0"), 15).empty());
    story.PullAway(0xA2C94, 16);
    story.Feed(L("[View] START Ysolda [0001A68C] rank=4"), 16.1);
    CHECK(story.Feed(L("[View] END reason=closed by the player touches=0"), 16.5).empty());

    CHECK(t::ParseKey("[12:00:00:000] [info] [Touch] settings: key=0x25 tap=0.4s maxDist=250") == 37);
    CHECK(t::ParseKey("[12:00:00:000] [info] [Keys] open=34 both=42") == 34);
    CHECK(!t::ParseKey("[12:00:00:000] [info] [Touch] START Lydia [000A2C94]") && !t::ParseKey("[Keys] open=34") && !t::ParseKey(""));
    SAME(t::ParseSkipped("[12:00:00:000] [info] [View] no NPC under the crosshair\r\n").value_or("-"), "no NPC under the crosshair");
    SAME(t::ParseSkipped("[12:00:00:000] [info] [Grab] Lydia [000A2C94] skipped: too far dist=300").value_or("-"), "Lydia [000A2C94] skipped: too far dist=300");
    CHECK(!t::ParseLine("[12:00:00:000] [info] [View] no NPC under the crosshair") && !t::ParseLine("[12:00:00:000] [info] [Grab] Lydia [000A2C94] skipped: too far dist=300"));
    CHECK(!t::ParseSkipped("[12:00:00:000] [info] [View] START Lydia [000A2C94] rank=4") && !t::ParseSkipped(""));
}

void TestIniFile() {
    const std::string text = "\xEF\xBB\xBF[One]\r\n; first = no\r\nfA = 1.5\r\nB=2\r\n\r\n; of Two\r\n[Two]\r\nfa = x ; y\r\nempty = \r\n[one]\r\nb = 3\r\n";
    IniFile file(text);
    SAME(file.Text(), text);
    SAME(file.Get("ONE", "FA").value_or("-"), "1.5");
    SAME(file.Get("One", "B").value_or("-"), "3");   // the last one counts
    SAME(file.Get("Two", "fA").value_or("-"), "x ; y");
    SAME(file.Get("Two", "empty").value_or("-"), "");
    CHECK(!file.Get("One", "first") && !file.Get("Three", "fA") && file.Has("two") && !file.Has("Three"));
    file.Set("One", "fA", "2.5");
    file.Set("Two", "empty", " a\r\n[b] ");
    file.Set("Two", "New", "1");
    file.Set("Three", "C", "4");
    SAME(file.Text(), "\xEF\xBB\xBF[One]\r\n; first = no\r\nfA = 2.5\r\nB=2\r\n\r\n; of Two\r\n[Two]\r\nfa = x ; y\r\nempty = a  [b]\r\nNew = 1\r\n[one]\r\nb = 3\r\n\r\n[Three]\r\nC = 4\r\n");
    IniFile bare("[A]\nk=1");
    SAME(bare.Text(), "[A]\nk=1");
    bare.Set("A", "k", "2");
    SAME(bare.Text(), "[A]\nk=2");
    IniFile none("");
    none.Set("A", "k", "2");
    SAME(none.Text(), "[A]\nk = 2\n");
}

// The file as the mod ships it, by the table: the real one isn't the bridge's to copy.
std::string ShippedIni() {
    std::string text, section;
    for (const auto& s : t::IniSettings()) {
        if (section != s.section) text += "[" + std::string(section = s.section) + "]\r\n";
        text += "; about " + std::string(s.key) + "\r\n" + s.key + " = " + t::ToIni(s, s.standard).value_or("?") + "\r\n";
    }
    return text;
}

void TestIniSettings() {
    std::map<std::string, std::string> page;
    for (const auto& s : t::IniSettings()) {
        CHECK(page.emplace(t::PageKey(s), s.standard).second);
        const auto value = t::ToIni(s, s.standard);
        CHECK(value.has_value());
        if (value && !t::SameValue(s, *value, *value)) CHECK(false);
        if (s.kind == t::Kind::Whole || s.kind == t::Kind::Number) CHECK(s.lowest < s.highest && value && t::SameValue(s, *value, s.standard));   // within its limits
    }
    CHECK(page.size() == 177);
    const std::string shipped = ShippedIni();
    using enum t::IniMode;

    // nothing said beside the defaults: not a byte changes, whatever the player has in the file
    for (const auto mode : {Changes, Page, Nothing}) SAME(t::UpdateIni(shipped, page, mode).text, shipped);
    IniFile own(shipped);
    own.Set("Touch", "iKey", "34");
    own.Set("View", "fKissDistance", "60.5");
    auto update = t::UpdateIni(own.Text(), page, Changes);
    SAME(update.text, own.Text());
    CHECK(update.kept.size() == 2 && update.changed.empty());
    if (!update.kept.empty()) SAME(update.kept[0], "[Touch] iKey = 34");

    // a change on the page goes in, and only that
    page["Touch_fHoldTime"] = "0.75";
    page["Grab_fHoldTime"] = "1.25";
    page["Hand_iModel"] = "Female";
    page["View_bCoverUp"] = "false";
    page["TouchSounds_sKiss"] = "";
    update = t::UpdateIni(own.Text(), page, Changes);
    CHECK(update.changed.size() == 5 && !update.keys && update.refused.empty());
    IniFile after(update.text);
    SAME(after.Get("Touch", "fHoldTime").value_or("-"), "0.750000");
    SAME(after.Get("Grab", "fHoldTime").value_or("-"), "1.250000");
    SAME(after.Get("Hand", "iModel").value_or("-"), "2");
    SAME(after.Get("View", "bCoverUp").value_or("-"), "false");
    SAME(after.Get("TouchSounds", "sKiss").value_or("-"), "");
    SAME(after.Get("Touch", "iKey").value_or("-"), "34");
    CHECK(update.text.find("; about fHoldTime") != std::string::npos);
    // the same page again changes nothing
    SAME(t::UpdateIni(update.text, page, Changes).text, update.text);

    // what the player then sets in the game stays, until the page says something new
    after.Set("Touch", "fHoldTime", "0.300000");
    SAME(t::UpdateIni(after.Text(), page, Changes).text, after.Text());
    page["Touch_fHoldTime"] = "0.5";   // back to the default is news too
    update = t::UpdateIni(after.Text(), page, Changes);
    SAME(IniFile(update.text).Get("Touch", "fHoldTime").value_or("-"), "0.500000");
    CHECK(update.changed.size() == 1);

    // a new copy of the file, after an update of the mod, gets the page's changes again
    update = t::UpdateIni(shipped, page, Changes);
    CHECK(update.changed.size() == 4);

    // the whole page: the player's own values give way
    update = t::UpdateIni(own.Text(), page, Page);
    SAME(IniFile(update.text).Get("Touch", "iKey").value_or("-"), "37");
    SAME(IniFile(update.text).Get("View", "fKissDistance").value_or("-"), "79.000000");
    CHECK(update.keys && update.kept.empty());
    // and nothing at all
    SAME(t::UpdateIni(own.Text(), page, Nothing).text, own.Text());

    // keys: G is 34, and a mouse button, N, F6 or none can't be the touch key
    page["Touch_iKey"] = "71";
    page["Touch_iBothKey"] = "Left Alt";
    update = t::UpdateIni(shipped, page, Changes);
    SAME(IniFile(update.text).Get("Touch", "iKey").value_or("-"), "34");
    SAME(IniFile(update.text).Get("Touch", "iBothKey").value_or("-"), "56");
    CHECK(update.keys);
    for (const char* bad : {"5", "78", "117", "-1", "0", "9", "27", "16", "x", ""}) {
        page["Touch_iKey"] = bad;
        update = t::UpdateIni(shipped, page, Changes);
        CHECK(update.refused.size() == 1);
        SAME(IniFile(update.text).Get("Touch", "iKey").value_or("-"), "37");
    }
    // out of range is held to the range; a line break can't start a new line
    page["Touch_fHoldTime"] = "99";
    page["Cheek_sFaceSpots"] = "chin,1,2\n[Touch]\niKey = 1";
    update = t::UpdateIni(shipped, page, Changes);
    SAME(IniFile(update.text).Get("Touch", "fHoldTime").value_or("-"), "5.000000");
    SAME(IniFile(update.text).Get("Cheek", "sFaceSpots").value_or("-"), "chin,1,2 [Touch] iKey = 1");
    SAME(IniFile(update.text).Get("Touch", "iKey").value_or("-"), "37");
    // a page saved by a version that had none of these settings: the one the player has changed since goes in, and only that
    const std::map<std::string, std::string> saved{{"enabled", "true"}, {"answers", "Strong moments"}, {"Touch_iKey", "71"}};
    const auto said = t::PageValues([&](const char* key, const char* standard) {
        const auto at = saved.find(key);
        return at == saved.end() ? std::string(standard) : at->second;
    });
    CHECK(said.size() == t::IniSettings().size());
    update = t::UpdateIni(shipped, said, Changes);
    CHECK(update.keys && update.changed.size() == 1);
    SAME(IniFile(update.text).Get("Touch", "iKey").value_or("-"), "34");
    // a setting that isn't among the values is left alone
    CHECK(t::UpdateIni(own.Text(), {}, Page).text == own.Text());
}

}  // namespace

int main() {
    TestText();
    TestLog();
    TestTail();
    TestTouchStory();
    TestTouchDetails();
    TestPullingAway();
    TestIniFile();
    TestIniSettings();
    if (failures == 0) std::puts("all core tests passed");
    return failures == 0 ? 0 : 1;
}
