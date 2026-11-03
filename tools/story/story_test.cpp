// Headless playthrough of the prologue and Act 1 (QuestTracker.h + StoryData.h),
// with no renderer: proves the quest rules run on their own (build order task 2)
// and that the v2 chain can be finished. Built with the NDK and run on the phone
// by run_story_test.sh.
#include <iostream>
#include <cassert>
#include <functional>
#include "../../app/src/main/cpp/StoryData.h"

std::ostream aout(std::cout.rdbuf());

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::cout << "FAIL line " << __LINE__ << ": " #c << std::endl; ++failures; } } while (0)

// Plays beats like the dialogue panel: a beat with choices takes the choice
// whose label starts with one of `picks`, then its reply plays.
struct Player {
    QuestManager qm;
    std::vector<std::string> picks;
    int zone = 0;
    int lines = 0;

    void play(const std::vector<StoryBeat>& beats) {
        for (const auto& b : qm.resolve(beats)) {
            ++lines;
            if (b.choices.empty()) continue;
            const StoryChoice* chosen = &b.choices[0];
            for (const auto& c : b.choices)
                for (const auto& p : picks)
                    if (c.label.rfind(p, 0) == 0) chosen = &c;
            std::cout << "  choice: " << chosen->label << std::endl;
            play(qm.choose(*chosen));
        }
    }
    // The renderer's loop after every event: finish auto quests, start the next ones.
    void settle() {
        for (bool moved = true; moved;) {
            moved = false;
            for (const Quest* q : qm.takeAutoCompleted()) {
                play(q->complete);
                if (q->travelToZone >= 0) zone = q->travelToZone;
                moved = true;
            }
            for (const Quest* q : qm.takeAutoStarted(zone)) { play(q->offer); moved = true; }
        }
    }
    void talk(const std::string& npc) { auto r = qm.talk(npc); play(r.beats); settle(); }
    void clear(const std::string& id) { qm.onClearEncounter(id); settle(); }
    QuestStatus st(const std::string& id) const { return qm.getQuestStatus(id); }
};

static Player newGame(std::vector<std::string> picks) {
    Player p;
    p.picks = std::move(picks);
    for (const auto& q : StoryData::quests()) p.qm.addQuest(q);
    p.play(StoryData::zone(0)->arrival);
    p.settle();
    return p;
}

int main() {
    // Every encounter a quest asks for exists in its zone.
    for (const auto& q : StoryData::quests())
        for (const auto& o : q.objectives)
            if (o.type == ObjectiveType::CLEAR_ENCOUNTER) CHECK(StoryData::encounter(q.zone, o.target) != nullptr);

    // --- The full run: go back for Ennis, "I don't know", water, kind to Mary ---
    Player p = newGame({ "Go back", "A soldier", "I don't know", "I'll find", "Water" });
    CHECK(p.qm.markerFor("Sgt. Rewi") == 1);
    p.talk("Sgt. Rewi");                       CHECK(p.st("p_harvest") == QuestStatus::IN_PROGRESS);
    p.talk("Sister Mary");                     CHECK(p.qm.markerFor("Sgt. Rewi") == 2);
    p.talk("Sgt. Rewi");                       CHECK(p.st("p_harvest") == QuestStatus::COMPLETED);
    CHECK(p.st("p_six_rounds") == QuestStatus::IN_PROGRESS);
    CHECK(p.qm.encounterWanted("gantry"));
    p.clear("gantry");                         CHECK(p.st("p_six_rounds") == QuestStatus::COMPLETED);
    CHECK(p.qm.markerFor("Sgt. Rewi") == 1);
    p.talk("Sgt. Rewi");                       CHECK(p.qm.encounterWanted("silo_seven"));
    p.clear("silo_seven");                     CHECK(p.st("p_left") == QuestStatus::IN_PROGRESS);
    p.talk("Sister Mary");                     CHECK(p.st("p_left") == QuestStatus::COMPLETED);
    CHECK(p.zone == 1);
    p.settle();                                // arriving in the steppe starts the cages scene
    CHECK(p.st("a1_wake") == QuestStatus::COMPLETED);
    CHECK(p.st("a1_raid") == QuestStatus::IN_PROGRESS);
    p.clear("camp_raid");
    CHECK(p.qm.hasFlag("went_back") && p.qm.hasFlag("templar_t1"));
    CHECK(p.st("a1_deliberation") == QuestStatus::COMPLETED);
    CHECK(p.qm.hasFlag("sentinel_t1"));

    CHECK(p.qm.markerFor("Sister Mary") == 0); // Mary's test hides its marker
    p.talk("Sister Mary");                     CHECK(p.st("mary_thread") == QuestStatus::IN_PROGRESS);
    p.talk("Haska");                           CHECK(p.st("mary_thread") == QuestStatus::READY_TO_TURN_IN);
    p.talk("Sister Mary");                     CHECK(p.qm.hasFlag("mary_1"));

    p.talk("Haska");                           CHECK(p.st("a1_tribute") == QuestStatus::IN_PROGRESS);
    for (int i = 0; i < 6; ++i) p.qm.onKill((int)MonsterRace::BEAST_MEN, "Werewolf Raider");
    p.talk("Haska");                           CHECK(p.st("a1_tribute") == QuestStatus::COMPLETED);
    p.talk("Haska");                           CHECK(p.qm.encounterWanted("arms_wagons"));
    p.clear("arms_wagons");
    p.talk("The Collar-Smith");                CHECK(p.qm.markerFor("Ennis Marlow") == 2);
    p.talk("Ennis Marlow");                    CHECK(p.st("a1_smith") == QuestStatus::COMPLETED);
    p.talk("Ennis Marlow");                    CHECK(p.st("a1_break") == QuestStatus::IN_PROGRESS);
    p.talk("The Collar-Smith");                CHECK(p.qm.hasFlag("collar_broken") && p.qm.hasFlag("affinity_water"));
    p.talk("Mother Vell");                     CHECK(p.qm.encounterWanted("the_pens"));
    p.clear("the_pens");
    p.talk("Mother Vell");                     CHECK(p.st("a1_pens") == QuestStatus::COMPLETED);
    std::cout << "full run: " << p.lines << " lines, flags " << p.qm.serializeFlags() << std::endl;

    // Save and load give the same state.
    QuestManager loaded;
    for (const auto& q : StoryData::quests()) loaded.addQuest(q);
    loaded.deserialize(p.qm.serialize());
    loaded.deserializeFlags(p.qm.serializeFlags());
    CHECK(loaded.serialize() == p.qm.serialize());
    CHECK(loaded.serializeFlags() == p.qm.serializeFlags());

    // --- Run for the gap: Ardan's version of the deliberation, no Templar flag ---
    Player r = newGame({ "Run", "Tired", "Nothing" });
    r.talk("Sgt. Rewi"); r.talk("Sister Mary"); r.talk("Sgt. Rewi");
    r.clear("gantry"); r.talk("Sgt. Rewi"); r.clear("silo_seven"); r.talk("Sister Mary"); r.settle();
    r.clear("camp_raid");
    CHECK(r.qm.hasFlag("ran") && !r.qm.hasFlag("templar_t1") && !r.qm.hasFlag("sentinel_t1"));
    bool ardanLine = false;
    for (const auto& b : r.qm.resolve(r.qm.find("a1_deliberation")->offer))
        if (b.line.find("This one ran") != std::string::npos) ardanLine = true;
    CHECK(ardanLine);

    // --- Cruelty to Mary ends her test for good ---
    r.picks = { "Mend them" };
    r.talk("Sister Mary");
    CHECK(r.qm.hasFlag("mary_closed"));
    CHECK(r.st("mary_thread") == QuestStatus::FAILED);
    r.talk("Sister Mary");
    CHECK(r.st("mary_thread") == QuestStatus::FAILED);

    std::cout << (failures ? "STORY TEST FAILED: " : "STORY TEST PASSED") << (failures ? std::to_string(failures) : "") << std::endl;
    return failures ? 1 : 0;
}
