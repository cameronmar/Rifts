// Drives StoryDirector's dialogue with standing (docs/story/DIALOGUE_AND_STANDING.md) on the PC:
// the panel protocol, blue/red locks, approval lines, Red refusal and amends, gifts.
// Build and run with tools/tests/host.sh dialogue.

#include <cstdio>
#include <string>
#include <vector>
#include <iostream>
#include "StoryDirector.h"

std::ostream aout(std::cout.rdbuf());   // the engine's log, to the console

static int failures = 0;
#define CHECK(cond) do { if (cond) std::printf("PASS %s\n", #cond); else { std::printf("FAIL %s (line %d)\n", #cond, __LINE__); failures++; } } while (0)

static bool has(const std::vector<std::string>& v, const std::string& needle) {
    for (const auto& s : v) if (s.find(needle) != std::string::npos) return true;
    return false;
}
static void dump(const std::vector<std::string>& r) {
    std::string s;
    for (const auto& x : r) { std::string y = x; for (auto& c : y) if (c == 31) c = 35; s += "[" + y + "] "; }
    std::printf("  > %s%c", s.c_str(), 10);
}
static std::string at(const std::vector<std::string>& r, size_t i) { return i < r.size() ? r[i] : std::string(); }
static int npcIndex(const StoryDirector& sd, const std::string& name) {
    for (int k = 0; k < 32; k++) if (sd.npcName(k) == name) return k;
    return -1;
}

int main() {
    QuestManager qm;
    StoryDirector sd;
    int iron = 0, steel = 0, mana = 0, parts = 0;
    StoryDirector::Host host;
    host.tag = [](const std::string& t) { return t == "Farmer"; };
    host.giftCount = [&](Standing::Gift g) { int* c[] = {&iron, &steel, &mana, &parts}; return (int) g < 4 ? *c[(int) g] : 0; };
    host.takeGift = [&](Standing::Gift g, int n) { int* c[] = {&iron, &steel, &mana, &parts}; if ((int) g >= 4 || *c[(int) g] < n) return false; *c[(int) g] -= n; return true; };
    long long day = 100;
    host.day = [&] { return day; };
    sd.setHost(host);
    sd.bind(qm, StoryData::kSteppe, 3, "", "");
    sd.debugSkipTo("a1_where_we_sleep");
    // Read through whatever opened (arrival lines, the scene) to Vell's question.
    std::vector<std::string> r = sd.dialogue(StoryDirector::kScene, -1);
    int guard = 0;
    while (!r.empty() && r[0] != "@close" && r[1].find("Or you stay") == std::string::npos && guard++ < 80) r = sd.dialogue(StoryDirector::kScene, 0);
    CHECK(r.size() >= 5 && r[1].find("Or you stay") != std::string::npos);
    CHECK(r[0].find("band=") != std::string::npos);   // Vell is a known NPC: her band rides on the title
    // Pick "I'm staying" (Brave + Kind, notable): Vell loves Kind (+5), Haska likes Brave and loves Kind as a witness.
    r = sd.dialogue(StoryDirector::kScene, 0);
    CHECK(has(r, "ok=Mother Vell approves"));
    CHECK(has(r, "ok=Haska approves"));
    CHECK(qm.standing.npcScore("Mother Vell") == 5);
    CHECK(qm.standing.npcScore("Haska") == (3 + 5) / 2);
    CHECK(qm.standing.mercy() == 3);
    CHECK(qm.hasFlag("stay_resistance"));
    while (!r.empty() && r[0] != "@close" && guard++ < 120) r = sd.dialogue(StoryDirector::kScene, 0);

    // Standing as conditions.
    CHECK(qm.hasFlag("white:Mother Vell") && !qm.hasFlag("green:Mother Vell") && qm.hasFlag("mercy:3") && !qm.hasFlag("mercy:4"));
    CHECK(qm.hasFlag("amber:council") || qm.hasFlag("white:council"));

    // An idle talk with gifts: Haska, with iron to give.
    iron = 2;
    int haska = npcIndex(sd, "Haska");
    CHECK(haska >= 0);
    r = sd.dialogue(StoryDirector::kNpcBase + haska, -1);
    dump(r);
    while (!r.empty() && r[0] != "@close" && !has(r, "Give a gift") && guard++ < 160) { r = sd.dialogue(StoryDirector::kNpcBase + haska, 0); dump(r); }
    CHECK(has(r, "Give a gift") && has(r, "Farewell"));
    r = sd.dialogue(StoryDirector::kNpcBase + haska, 0);   // Give a gift
    CHECK(has(r, "Give iron") && has(r, "Never mind"));
    int before = qm.standing.npcScore("Haska");
    r = sd.dialogue(StoryDirector::kNpcBase + haska, 0);   // Give iron (Haska: no taste for it)
    CHECK(iron == 1 && qm.standing.npcScore("Haska") == before && qm.standing.giftedToday("Haska", day));
    while (!r.empty() && r[0] != "@close" && guard++ < 200) r = sd.dialogue(StoryDirector::kNpcBase + haska, r.size() > 2 ? (int) r.size() - 3 : 0);

    // Red: Tamsin (not main story) refuses everything but "Why don't you like me?", then the amends.
    int tamsin = npcIndex(sd, "Tamsin");
    CHECK(tamsin >= 0);
    const int T = StoryDirector::kNpcBase + tamsin;
    sd.debugStanding("Tamsin=-70");
    r = sd.dialogue(T, -1);
    dump(r);
    CHECK(has(r, "Why don't you like me?") && r.size() == 3);
    CHECK(r[0].find("band=R") != std::string::npos);
    r = sd.dialogue(T, 0);
    CHECK(at(r, 1).find("You frighten the people") != std::string::npos);
    r = sd.dialogue(T, 0);
    CHECK(at(r, 1).find("Bring me 2 parts") != std::string::npos);
    while (!r.empty() && r[0] != "@close" && guard++ < 300) r = sd.dialogue(T, 0);
    r = sd.dialogue(T, -1);   // nothing to hand over yet: only "Not yet."
    CHECK(!has(r, "I brought what you asked for.") && has(r, "Not yet."));
    r = sd.dialogue(T, 0);
    parts = 2;
    r = sd.dialogue(T, -1);
    CHECK(has(r, "I brought what you asked for."));
    r = sd.dialogue(T, 0);
    dump(r);
    CHECK(parts == 0 && qm.standing.npcScore("Tamsin") == Standing::kAmendsScore && !qm.hasFlag("amends:Tamsin"));
    CHECK(has(r, "ok=Tamsin approves:A"));
    while (!r.empty() && r[0] != "@close" && guard++ < 340) r = sd.dialogue(T, 0);
    // Main-story people at Red still play their lines: Haska's waiting line, no menu, no refusal.
    sd.debugStanding("Haska=-70");
    r = sd.dialogue(StoryDirector::kNpcBase + haska, -1);
    dump(r);
    CHECK(!has(r, "Why don't you like me?") && !has(r, "Give a gift"));

    // Save round trip through the flags string.
    std::string flags = qm.serializeFlags();
    QuestManager q2;
    q2.deserializeFlags(flags);
    CHECK(q2.standing.serialize() == qm.standing.serialize() && q2.hasFlag("stay_resistance") && !q2.hasFlag(qm.standing.serialize()));

    std::printf(failures ? "FAILED %d\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
