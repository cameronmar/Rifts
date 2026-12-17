// Plays the opening (docs/TUTORIAL.md) through the real script on the PC: a new game's first fight, the
// magic waking, the collar only in Eden, the collar's scene not asking twice, and saves from before any of it.
// Build and run with tools/tests/host.sh opening.

#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
#include "StoryDirector.h"
#include "Tutorial.h"

std::ostream aout(std::cout.rdbuf());   // the engine's log, to the console

static int failures = 0;
#define CHECK(cond) do { if (cond) std::printf("PASS %s\n", #cond); else { std::printf("FAIL %s (line %d)\n", #cond, __LINE__); failures++; } } while (0)

using Rows = std::vector<std::string>;
static bool has(const Rows& v, const std::string& needle) {
    for (const auto& s : v) if (s.find(needle) != std::string::npos) return true;
    return false;
}

// Reads whatever is waiting, picking the first answer each time (or `choose` where it's offered), and
// returns everything that was said.
static Rows read(StoryDirector& sd, const std::string& choose = "") {
    Rows said;
    Rows r = sd.dialogue(StoryDirector::kScene, -1);
    for (int guard = 0; guard < 300 && !r.empty() && r[0] != "@close"; guard++) {
        said.insert(said.end(), r.begin(), r.end());
        int pick = 0;
        // Rows after the title and the line are the answers.
        for (size_t i = 2; !choose.empty() && i < r.size(); i++) if (r[i].find(choose) != std::string::npos) { pick = (int) i - 2; break; }
        r = sd.dialogue(StoryDirector::kScene, pick);
    }
    sd.panelClosed();
    return said;
}

int main() {
    StoryDirector::Host host;
    host.tag = [](const std::string& t) { return t == "Farmer"; };
    host.giftCount = [](Standing::Gift) { return 0; };
    host.takeGift = [](Standing::Gift, int) { return false; };
    host.day = [] { return 100LL; };

    {   // --- A new game ---
        QuestManager qm;
        StoryDirector sd;
        sd.setHost(host);
        sd.bind(qm, StoryData::kSiloLine, 0, "", "");
        CHECK(!sd.collared());
        CHECK(sd.magicHeld());
        CHECK(qm.getQuestStatus("p_back_block") == QuestStatus::IN_PROGRESS);
        CHECK(qm.getQuestStatus("p_wolves") == QuestStatus::NOT_STARTED);
        Rows said = read(sd);
        CHECK(has(said, "Eyes on the line, Corin."));
        CHECK(has(said, "Someone's chasing them."));
        for (const auto& s : said) CHECK(s.find("ollective Bloc") == std::string::npos && s.find("the bloc") == std::string::npos);

        // The fight starts as you reach them, with one loyalist to learn on and then two.
        CHECK(!sd.maybeStartEncounter(-25.0f, 10.0f));
        CHECK(sd.maybeStartEncounter(0.0f, 12.0f) && sd.encounterId() == "back_block");
        EncounterWave w;
        int wave = 0;
        CHECK(sd.nextWave(w, wave) && w.race == MonsterRace::HUMAN && w.count == 1 && sd.waveIndex() == 1);
        said = read(sd);
        CHECK(has(said, "They've come for our son.") && has(said, "Not on this side of the line."));
        CHECK(sd.magicHeld() && !sd.collared());

        // The first fork, the first answer: he stood for them, it's noticed, and how it works is said once.
        CHECK(qm.hasFlag("stood_for_family") && qm.standing.mercy() == 5 && qm.standing.iron() == 0);
        CHECK(has(said, "The Mother approves:G") && has(said, "Sgt. Rewi approves") && has(said, "Mercy +5:M"));
        CHECK(has(said, "How people see you"));
        {
            Rows rows = sd.standingRows();
            CHECK(has(rows, "Reputation|Mercy|5") && has(rows, "People|The Father|Friendly") && !has(rows, "Factions|"));
        }

        // The magic wakes: one question, and then it can be cast on Earth.
        sd.play(StoryData::magicWakes());
        said = read(sd, "Water");
        CHECK(has(said, "The warmth answers to one element."));
        CHECK(qm.hasFlag("affinity_water") && qm.hasFlag("earth_magic") && !qm.hasFlag("affinity_fire"));
        CHECK(!sd.magicHeld() && !sd.collared());

        CHECK(sd.nextWave(w, wave) && w.count == 2);
        CHECK(!sd.nextWave(w, wave));
        CHECK(qm.hasFlag("cleared_back_block") && qm.getQuestStatus("p_back_block") == QuestStatus::COMPLETED);
        said = read(sd);
        CHECK(has(said, "Your hands were glowing."));
        CHECK(sd.questDone("p_back_block"));
        // The wolves come next, from Rewi.
        int rewi = -1;
        for (int k = 0; k < 16; k++) if (sd.npcName(k) == "Sgt. Rewi") rewi = k;
        Rows r = sd.dialogue(StoryDirector::kNpcBase + rewi, -1);
        for (int guard = 0; guard < 60 && !r.empty() && r[0] != "@close" && qm.getQuestStatus("p_wolves") == QuestStatus::NOT_STARTED; guard++)
            r = sd.dialogue(StoryDirector::kNpcBase + rewi, 0);
        CHECK(qm.getQuestStatus("p_wolves") == QuestStatus::IN_PROGRESS);

        // The first boss after the wolves: the story goes on won (second time round) or lost.
        const std::string upTo = qm.serialize(), flags = qm.serializeFlags();
        for (bool won : {false, true}) {
            QuestManager q2;
            StoryDirector s2;
            s2.setHost(host);
            s2.bind(q2, StoryData::kSiloLine, 1, upTo, flags);
            read(s2);
            CHECK(s2.maybeStartEncounter(22.0f, 19.0f) && s2.encounterId() == "boundary");
            while (s2.nextWave(w, wave)) read(s2);
            said = read(s2);
            CHECK(q2.getQuestStatus("p_proctor") == QuestStatus::IN_PROGRESS && q2.getQuestStatus("p_harvest") == QuestStatus::NOT_STARTED);
            CHECK(has(said, "that truck's back"));
            CHECK(s2.maybeStartEncounter(4.0f, 17.0f) && s2.encounterId() == "proctor");
            CHECK(s2.nextWave(w, wave) && w.name == "Proctor Dunmore" && w.cls == MonsterClass::CAPTAIN);
            read(s2);
            q2.setFlag(won ? "beat_proctor" : "fell_proctor");
            CHECK(!s2.nextWave(w, wave));
            said = read(s2);
            CHECK(has(said, "You've earned it.") == won && has(said, "Two shots crack past his head.") == !won);
            CHECK(q2.getQuestStatus("p_proctor") == QuestStatus::COMPLETED);
        }
    }

    // --- The opening's forks: each answer to the loyalist, and the first boss won and lost after it ---
    for (const char* answer : {"It's not my business", "Call me levy again"})
        for (bool won : {true, false}) {
            const bool gave = answer[0] == 'I';
            QuestManager qm;
            StoryDirector sd;
            sd.setHost(host);
            sd.bind(qm, StoryData::kSiloLine, 0, "", "");
            read(sd);
            EncounterWave w;
            int wave = 0;
            CHECK(sd.maybeStartEncounter(0.0f, 12.0f) && sd.nextWave(w, wave));
            Rows said = read(sd, answer);
            CHECK(qm.hasFlag("gave_up_boy") == gave && qm.hasFlag("fought_for_pride") == !gave && !qm.hasFlag("stood_for_family"));
            CHECK(has(said, gave ? "The Mother disapproves:R" : "The Mother approves") && has(said, gave ? "Iron +5:I" : "Iron +3:I"));
            CHECK(has(said, gave ? "Sgt. Rewi disapproves:W" : "Sgt. Rewi approves"));
            CHECK(sd.nextWave(w, wave) && !sd.nextWave(w, wave));   // a fight either way
            said = read(sd);
            CHECK(has(said, "The Boy") == !gave && has(said, "Why didn't you do that before?") == gave);
            CHECK(has(said, "Good work, Farmer.") == !gave && has(said, "I saw what you let them do.") == gave);

            int rewi = -1;
            for (int k = 0; k < 16; k++) if (sd.npcName(k) == "Sgt. Rewi") rewi = k;
            Rows r = sd.dialogue(StoryDirector::kNpcBase + rewi, -1);
            for (int guard = 0; guard < 60 && !r.empty() && r[0] != "@close"; guard++) r = sd.dialogue(StoryDirector::kNpcBase + rewi, 0);
            sd.panelClosed();
            CHECK(sd.maybeStartEncounter(22.0f, 19.0f) && sd.encounterId() == "boundary");
            while (sd.nextWave(w, wave)) read(sd);
            int m = qm.standing.mercy(), ir = qm.standing.iron();
            said = read(sd, gave ? "Cut it loose" : "Finish it");
            CHECK(has(said, "hung up by the back leg"));
            CHECK(qm.standing.mercy() - m == (gave ? 3 : 0) && qm.standing.iron() == ir);

            CHECK(sd.maybeStartEncounter(4.0f, 17.0f) && sd.encounterId() == "proctor" && sd.nextWave(w, wave));
            said = read(sd, gave ? "Give him back" : "four");
            CHECK(has(said, "He's eleven.") == !gave && has(said, "I was wrong. Give him back.") == gave && has(said, "You gave us the boy.") == gave);
            qm.setFlag(won ? "beat_proctor" : "fell_proctor");
            CHECK(!sd.nextWave(w, wave));
            said = read(sd);
            CHECK(has(said, "Are you taking me back?") == (gave && won) && qm.hasFlag("boy_home") == (gave && won));
            CHECK(has(said, "Keep him, then.") == (!gave && !won) && has(said, "The boy stays where he is.") == (gave && !won));
            CHECK(qm.getQuestStatus("p_proctor") == QuestStatus::COMPLETED);
            if (gave) CHECK(qm.standing.npcScore("The Mother") == (won ? 0 : -60));

            // Saved and loaded, it's all still there.
            QuestManager q2;
            StoryDirector s2;
            s2.setHost(host);
            s2.bind(q2, StoryData::kSiloLine, 1, qm.serialize(), qm.serializeFlags());
            CHECK(s2.standingRows() == sd.standingRows() && q2.hasFlag("gave_up_boy") == gave);
        }

    for (bool woke : {true, false}) {   // --- Into Eden, and out of the collar: with the opening's magic, and without ---
        QuestManager qm;
        StoryDirector sd;
        sd.setHost(host);
        sd.bind(qm, StoryData::kSiloLine, 1, "", woke ? "earth_magic;affinity_water;awakened" : "");
        sd.debugSkipTo("a1_wake");
        if (woke) { qm.setFlag("earth_magic"); qm.setFlag("affinity_water"); }
        CHECK(sd.zone() == StoryData::kSteppe && sd.collared() && sd.magicHeld());
        Rows said = read(sd);
        CHECK(has(said, "I can't cast.") == !woke);
        CHECK(has(said, "I only started last night.") == woke);

        QuestManager q2;
        StoryDirector s2;
        s2.setHost(host);
        s2.bind(q2, StoryData::kSteppe, 3, "", "");
        s2.debugSkipTo("a1_break");
        if (woke) { q2.setFlag("earth_magic"); q2.setFlag("affinity_water"); }
        read(s2);
        auto talk = [&](const std::string& who) {
            for (int k = 0; k < 16; k++) {
                if (s2.npcName(k) != who) continue;
                Rows all, r = s2.dialogue(StoryDirector::kNpcBase + k, -1);
                for (int guard = 0; guard < 80 && !r.empty() && r[0] != "@close"; guard++) {
                    all.insert(all.end(), r.begin(), r.end());
                    r = s2.dialogue(StoryDirector::kNpcBase + k, 0);
                }
                s2.panelClosed();
                return all;
            }
            return Rows{};
        };
        Rows broke = talk("Ennis Marlow");
        for (const auto& x : talk("The Collar-Smith")) broke.push_back(x);
        for (const auto& x : read(s2)) broke.push_back(x);
        CHECK(q2.hasFlag("collar_broken") && !s2.collared() && !s2.magicHeld());
        CHECK(has(broke, "It answers to one element.") == !woke);
        CHECK(has(broke, "Everything the collar has taken") == woke);
    }

    {   // --- Saves from before the opening was added ---
        const int DONE = (int) QuestStatus::COMPLETED, ON = (int) QuestStatus::IN_PROGRESS;
        const std::string done = std::to_string(DONE), on = std::to_string(ON);
        struct { const char* what; std::string quests; int zone; bool skipped; } saves[] = {
            {"a new save, nothing started", "", 0, false},
            {"the wolves given", "p_wolves=" + on + ";", 0, true},
            {"the wolves done", "p_wolves=" + done + ";", 0, true},
            {"past the wolves, from before they were added", "p_harvest=" + done + ";p_six_rounds=" + on + ";", 0, true},
            {"in Eden", "p_wolves=" + done + ";p_harvest=" + done + ";p_six_rounds=" + done + ";p_silo_seven=" + done + ";p_left=" + done + ";a1_wake=" + done + ";", 1, true},
        };
        for (const auto& s : saves) {
            QuestManager qm;
            StoryDirector sd;
            sd.setHost(host);
            sd.bind(qm, s.zone, 3, s.quests, "");
            std::printf("-- %s\n", s.what);
            CHECK((qm.getQuestStatus("p_back_block") == QuestStatus::COMPLETED) == s.skipped);
            CHECK(sd.collared() == (s.zone == 1));
            read(sd);
            CHECK((sd.maybeStartEncounter(0.0f, 14.0f) && sd.encounterId() == "back_block") == !s.skipped || s.zone == 1);
        }
    }

    std::printf(failures ? "FAILED %d\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
