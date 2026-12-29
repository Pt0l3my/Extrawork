// The bridge's game-free parts, tested without the game.

#include "core/RoutineStory.h"
#include "core/Text.h"

#include <cstdio>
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
namespace r = bridge::routine;

r::Facts F(const char* kind, int phase, int generation) {
    r::Facts f;
    f.id = 0x1A696;
    f.name = "Ysolda";
    f.female = true;
    f.kind = kind;
    f.phase = phase;
    f.generation = generation;
    return f;
}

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

void TestRoutine() {
    r::Story story;
    auto events = story.Update({F("bath", 1, 3)}, 0);
    CHECK(events.size() == 1 && events[0].kind == r::EventKind::SetOut);
    SAME(*story.Current(0x1A696), "Ysolda is on the way to bathe.");
    CHECK(story.Update({F("bath", 1, 3)}, 1).empty());
    auto under = F("bath", 2, 3);
    under.undressed = true;
    events = story.Update({under}, 2);
    CHECK(events.size() == 1 && events[0].kind == r::EventKind::Started);
    SAME(events[0].text, "Ysolda starts to bathe.");
    SAME(*story.Current(0x1A696), "Ysolda is bathing right now, undressed.");
    CHECK(story.Watched().size() == 1);
    auto done = F("", 0, 3);
    done.doneKind = "bath";
    done.doneGeneration = 3;
    events = story.Update({done}, 60);
    CHECK(events.size() == 1 && events[0].kind == r::EventKind::Finished);
    SAME(events[0].text, "Ysolda finishes bathing and dresses again, clean and refreshed.");
    CHECK(story.Watched().empty() && !story.Current(0x1A696));

    // broken off by a fight, by a child coming near, or without the wash being done
    for (int why = 0; why < 3; ++why) {
        r::Story broken;
        broken.Update({F("wash", 2, 7)}, 0);
        auto end = F("", 0, 7);
        end.doneKind = "wash";
        end.doneGeneration = why == 2 ? 6 : 7;
        end.fighting = why == 0;
        end.caughtGeneration = why == 1 ? 7 : -1;
        events = broken.Update({end}, 30);
        CHECK(events.size() == 1 && events[0].kind == r::EventKind::BrokenOff);
    }

    // walked in on, once
    r::Story privy;
    auto visit = F("pee", 2, 1);
    visit.place = r::Place::Privy;
    privy.Update({visit}, 0);
    visit.covering = true;
    visit.intruder = "Dov";
    visit.intruderId = 0x14;
    events = privy.Update({visit}, 3);
    CHECK(events.size() == 1 && events[0].strong && events[0].other == 0x14);
    if (!events.empty()) SAME(events[0].text, "Dov walks in on Ysolda using the privy. Ysolda is startled and covers up.");
    CHECK(privy.Update({visit}, 4).empty());
    events = privy.Update({F("", 0, 1)}, 9);
    CHECK(events.size() == 1 && events[0].kind == r::EventKind::Finished);

    // abandoned on the way, or out of reach: nothing to tell
    r::Story gone;
    gone.Update({F("wash", 1, 1)}, 0);
    CHECK(gone.Update({F("", 0, 1)}, 5).empty());
    gone.Update({F("wash", 2, 2)}, 6);
    CHECK(gone.Update({}, 7).empty() && gone.Watched().empty());

    // one routine straight after another
    r::Story chain;
    chain.Update({F("pee", 2, 1)}, 0);
    events = chain.Update({F("wash", 1, 2)}, 20);
    CHECK(events.size() == 2 && events[0].kind == r::EventKind::Finished && events[1].kind == r::EventKind::SetOut);

    r::RoutineSettings off;
    off.wording = Wording::LeftOut;
    r::Story quiet;
    quiet.Use(off);
    CHECK(quiet.Update({visit}, 0).empty() && !quiet.Current(0x1A696));
    CHECK(quiet.Update({F("bath", 2, 5)}, 1).size() == 1);

    CHECK(quiet.Update({F("dance", 2, 6)}, 2).size() == 1);   // an unknown routine is none: the bath ended
}

}  // namespace

int main() {
    TestText();
    TestRoutine();
    if (failures == 0) std::puts("all core tests passed");
    return failures == 0 ? 0 : 1;
}
