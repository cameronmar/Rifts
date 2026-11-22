#ifndef RIFTS_DUNGEONSTAGES_H
#define RIFTS_DUNGEONSTAGES_H

// Dungeon stages (docs/DUNGEONS_AND_RAIDS.md): each act's dungeon is a ladder
// of ten stages. A stage is a few pulls, each a group that comes on together,
// and ends with its leader; stage 5 ends with the dungeon's captain and stage
// 10 with its boss, who calls adds at two-thirds and one-third health. Clear a
// stage to open the next. Clearing stage 10 opens Hard, the same ladder six
// levels up and paying more.
//
// Solo is you alone. Band runs (four strong) take bandmates: until players can
// join online, AI companions fill the seats (to come; the plan has room for it).
//
// Rank trials run here too: stage after stage without a break, scoring as the
// horde did, until the order's score is reached or you fall.

#include <algorithm>
#include <string>
#include <vector>
#include "StoryData.h"

namespace Dungeons {

    constexpr int kStages = 10;
    constexpr int kTiers = 2;                  // 0 Normal, 1 Hard
    constexpr int kHardLevels = 6;             // Hard's enemies, over Normal's
    constexpr float kParPerPull = 35.0f;       // seconds a pull, for the third star

    struct Dungeon {
        const char* id;
        const char* name;
        const char* where;                     // the act and the place
        const char* about;
        int lo, hi;                            // enemy level at stage 1 and stage 10 (Normal)
        int unlockLevel;                       // the character level that opens it
        std::vector<EncounterWave> roster;     // the foot soldiers, taken in turn
        EncounterWave elite, captain, boss;
        EncounterWave adds;                    // the boss's call at each phase
    };

    inline const std::vector<Dungeon>& all() {
        using R = MonsterRace;
        using C = MonsterClass;
        static const std::vector<Dungeon> d = {
            { "silo_seven", "Silo Seven", "Prologue · Canterbury Silo Line",
              "The grain silo the tear opened over. Kobolds strip it from the ladders down, and the Red-Crest lizardmen hold the chute.",
              1, 5, 1,
              { {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Grain-Thief", 1}, {R::LIZARD_MEN, C::FOOT_SOLDIER, "Lizardman Raider", 1},
                {R::ORC, C::FOOT_SOLDIER, "Tusked Raider", 1} },
              {R::LIZARD_MEN, C::ELITE, "Red-Crest Scale-Guard", 1},
              {R::LIZARD_MEN, C::CAPTAIN, "The Second Lieutenant", 1},
              {R::LIZARD_MEN, C::COMMANDER, "Red-Crest Lieutenant", 1},
              {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Grain-Thief", 2} },
            { "arms_wagons", "The Arms Wagons", "Act 1 · The Horizon Steppe",
              "The tribute wagons in their ring for the night, and the Collar-Master who keeps the chains.",
              4, 11, 3,
              { {R::KOBOLD, C::FOOT_SOLDIER, "Wagon Hand", 1}, {R::WEREWOLF, C::FOOT_SOLDIER, "Wagon Guard", 1},
                {R::BOUDA, C::FOOT_SOLDIER, "Bouda Chain-Guard", 1} },
              {R::WEREWOLF, C::ELITE, "Wagon Guard Veteran", 1},
              {R::BOUDA, C::CAPTAIN, "Bouda Whip-Master", 1},
              {R::ORC, C::COMMANDER, "The Collar-Master", 1},
              {R::WEREWOLF, C::FOOT_SOLDIER, "Wagon Guard", 2} },
        };
        return d;
    }
    inline int count() { return (int) all().size(); }

    // One stage as it will be fought: the pulls in order, the last ending with
    // the stage's leader, and the enemies' level.
    struct Stage {
        std::vector<std::vector<EncounterWave>> pulls;
        int level = 1;
        bool bossStage = false;                // stage 10: the dungeon's own boss
        bool bossPull = false;                 // the last pull is a boss alone in the arena (every dungeon stage)
        float par = 0.0f;
    };

    inline int pullsAt(int stage) { return 2 + (std::clamp(stage, 1, kStages) - 1) / 3; }   // 2,2,2,3,3,3,4,4,4,5

    // `extra`: stages past 10 in a rank trial's chain (stage 10's ladder, a level up for each).
    // `hallBoss`: the hall's shape (DungeonHall.h, docs/DUNGEON_HALLS.md): up to four pulls, a room each,
    // then a boss alone in the arena - an elite on stages 1-4, the captain on 5-9, the dungeon's boss on 10.
    // A territory battle (out on the land) keeps the old shape.
    inline Stage stage(int dungeon, int n, int tier, bool band, int extra = 0, bool hallBoss = true) {
        const Dungeon& d = all()[std::clamp(dungeon, 0, count() - 1)];
        n = std::clamp(n, 1, kStages);
        Stage s;
        s.level = d.lo + (d.hi - d.lo) * (n - 1) / (kStages - 1) + (tier > 0 ? kHardLevels : 0) + extra;
        s.bossStage = n == kStages;
        int pulls = pullsAt(n);
        int foot = 2 + n / 3;                  // 2 at stage 1, 5 at stage 10
        if (band) foot = foot * 2 + 1;         // a band of four meets a bigger warband
        if (hallBoss) {
            s.bossPull = true;
            int rooms = std::min(4, pulls);
            for (int p = 0; p < rooms; ++p) {
                std::vector<EncounterWave> g;
                for (int i = 0; i < foot; ++i) {
                    EncounterWave w = d.roster[(p + i + n) % d.roster.size()];
                    w.count = 1;
                    g.push_back(w);
                }
                s.pulls.push_back(std::move(g));
            }
            EncounterWave boss = n == kStages ? d.boss : n >= 5 ? d.captain : d.elite;
            boss.count = 1;
            s.pulls.push_back({boss});
            s.par = kParPerPull * (float) rooms + 45.0f;
            return s;
        }
        for (int p = 0; p < pulls; ++p) {
            bool last = p == pulls - 1;
            std::vector<EncounterWave> g;
            if (last && s.bossStage) {
                g.push_back(d.boss);           // alone; its adds come at the phases
            } else {
                int here = last ? std::max(1, foot - 1) : foot;
                for (int i = 0; i < here; ++i) {
                    EncounterWave w = d.roster[(p + i + n) % d.roster.size()];
                    w.count = 1;
                    g.push_back(w);
                }
                if (last && n % 5 == 0) g.push_back(d.captain);
                else if (last && n >= 3) g.push_back(d.elite);
            }
            s.pulls.push_back(std::move(g));
        }
        s.par = kParPerPull * (float) pulls;
        return s;
    }

    // What a cleared stage pays: gold, and XP as a share of the character's
    // next level. First clears of stage 5 and 10 add a mana stone.
    struct Pay { int gold = 0; float xpShare = 0.0f; int stoneRank = -1; int stones = 0; };
    inline Pay pay(int n, int tier, bool firstClear, int stars) {
        Pay p;
        float t = tier > 0 ? 1.6f : 1.0f;
        p.gold = (int) ((40 + 30 * n) * t * (0.8f + 0.1f * (float) stars));
        p.xpShare = (0.04f + 0.012f * (float) n) * t;
        if (firstClear && n == 5) { p.stoneRank = tier > 0 ? 2 : 1; p.stones = 1; }
        else if (firstClear && n == kStages) { p.stoneRank = tier > 0 ? 3 : 2; p.stones = 1; }
        else if (n == kStages) { p.stoneRank = tier > 0 ? 1 : 0; p.stones = 1; }
        return p;
    }

    // Progress, kept by the character: the best stage cleared per tier, and the
    // stars won on each stage.
    struct Progress {
        int best[kTiers] = {0, 0};
        int stars[kTiers][kStages] = {};

        bool open(int n, int tier) const {
            if (tier > 0 && best[0] < kStages) return false;
            return n <= best[tier] + 1;
        }
        int totalStars() const { int t = 0; for (auto& row : stars) for (int s : row) t += s; return t; }
    };

    inline std::string serialize(const std::vector<Progress>& all) {
        std::string out;
        for (size_t i = 0; i < all.size(); ++i) {
            if (i) out += ",";
            const Progress& p = all[i];
            out += std::to_string(p.best[0]) + ":" + std::to_string(p.best[1]) + ":";
            for (int t = 0; t < kTiers; ++t) {
                if (t) out += ":";
                for (int s = 0; s < kStages; ++s) out += (char) ('0' + std::clamp(p.stars[t][s], 0, 3));
            }
        }
        return out;
    }

    inline std::vector<Progress> deserialize(const std::string& s) {
        std::vector<Progress> out(count());
        size_t at = 0;
        for (int i = 0; i < count() && at <= s.size(); ++i) {
            size_t end = s.find(',', at);
            std::string one = s.substr(at, end == std::string::npos ? std::string::npos : end - at);
            std::vector<std::string> f;
            size_t a = 0;
            while (true) { size_t b = one.find(':', a); f.push_back(one.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 1; }
            Progress& p = out[i];
            try {
                if (f.size() > 0 && !f[0].empty()) p.best[0] = std::clamp(std::stoi(f[0]), 0, kStages);
                if (f.size() > 1 && !f[1].empty()) p.best[1] = std::clamp(std::stoi(f[1]), 0, kStages);
            } catch (...) {}
            for (int t = 0; t < kTiers; ++t)
                if (f.size() > (size_t) (2 + t))
                    for (int k = 0; k < kStages && k < (int) f[2 + t].size(); ++k) p.stars[t][k] = std::clamp(f[2 + t][k] - '0', 0, 3);
            if (end == std::string::npos) break;
            at = end + 1;
        }
        return out;
    }
}

#endif
