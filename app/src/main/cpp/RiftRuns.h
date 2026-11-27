#ifndef RIFTS_RIFTRUNS_H
#define RIFTS_RIFTRUNS_H

// Rift runs (BUILD_ORDER step 11, docs/RIFT_RUNS.md): the repeatable endgame. A tear opens under the
// ground; you go through at a rift level of your choosing, fight its rooms against the clock, and kill
// the Tear-Lord at the end. Beat the clock and the next level opens (two levels if you beat half of it).
// Every run rolls its "currents" (modifiers) beforehand, so you see what you're walking into.
//
// Canon basis (Systems Design): rift runs sit beside contracts, bounties and dungeons; only mana kills
// what comes through a rift; rifts give the rare materials the best gear needs (rift salvage gems).
//
// Pure rules: no engine, no randomness of its own beyond the run's seed. Host-tested in
// tools/tests/live_rules_test.cpp. Numbers are placeholders for BUILD_ORDER step 13 (balance).

#include <algorithm>
#include <cstdint>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include "DungeonStages.h"

namespace Rifts {

    constexpr int kMaxLevel = 60;              // the ladder's top (enemy level 62)
    constexpr float kTimeLimit = 300.0f;       // seconds to close the rift and push
    constexpr int kRooms = 4;                  // the hall's rooms (DungeonHall::kPullRooms)
    constexpr int kOpenAtLevel = 10;           // character level that opens rifts without the Act 1 story

    // The currents: what this tear does to what comes through it. Most pile onto every enemy.
    enum Current : uint16_t {
        SWIFT_TIDE  = 1 << 0,   // every enemy Swift
        IRON_TIDE   = 1 << 1,   // every enemy Ironhide (bring a mace)
        RED_MOON    = 1 << 2,   // every enemy Frenzied
        BLOOD_TITHE = 1 << 3,   // every enemy Vampiric
        UNBENDING   = 1 << 4,   // every enemy Unstoppable
        THICK_HIDES = 1 << 5,   // +40% health
        SHARP_TEETH = 1 << 6,   // +25% damage
        ELITE_SURGE = 1 << 7,   // an elite more in every room, with two modifiers
        CROWDED     = 1 << 8,   // two more foot soldiers in every room
        kCurrentCount = 9
    };

    struct CurrentDef { const char* name; const char* text; };
    inline const CurrentDef& current(int bit) {
        static const CurrentDef d[kCurrentCount] = {
            {"Swift Tide", "Every enemy is Swift"},
            {"Iron Tide", "Every enemy is Ironhide: blunt weapons hit full"},
            {"Red Moon", "Every enemy goes berserk when hurt"},
            {"Blood Tithe", "Every enemy heals from the blows it lands"},
            {"Unbending", "No enemy flinches (a parry still staggers)"},
            {"Thick Hides", "Enemies have 40% more health"},
            {"Sharp Teeth", "Enemies hit 25% harder"},
            {"Elite Surge", "An elite more in every room"},
            {"Crowded", "Two more foot soldiers in every room"},
        };
        return d[std::clamp(bit, 0, kCurrentCount - 1)];
    }

    // The enemy modifier bits (Monster.h's MonsterAffix) a set of currents gives every enemy.
    inline uint8_t affixesFor(uint16_t currents) {
        uint8_t a = 0;
        if (currents & SWIFT_TIDE) a |= 1;
        if (currents & IRON_TIDE) a |= 2;
        if (currents & RED_MOON) a |= 4;
        if (currents & BLOOD_TITHE) a |= 8;
        if (currents & UNBENDING) a |= 16;
        return a;
    }
    inline float healthMul(uint16_t c) { return (c & THICK_HIDES) ? 1.4f : 1.0f; }
    inline float damageMul(uint16_t c) { return (c & SHARP_TEETH) ? 1.25f : 1.0f; }

    inline int currentsAt(int level) { return std::clamp(1 + (level - 1) / 4, 1, 4); }   // 1 at 1-4, 2 at 5-8, 3 at 9-12, 4 from 13
    inline int enemyLevel(int level) { return std::clamp(level, 1, kMaxLevel) + 2; }
    inline int countCurrents(uint16_t c) { int n = 0; for (int i = 0; i < kCurrentCount; ++i) n += (c >> i) & 1; return n; }

    // The seed's currents for a level: distinct, the same every time for the same seed.
    inline uint16_t rollCurrents(int level, uint32_t seed) {
        std::mt19937 g(seed * 2654435761u + (uint32_t) level * 40503u);
        uint16_t c = 0;
        int want = currentsAt(level);
        while (countCurrents(c) < want) c |= (uint16_t) (1u << (g() % kCurrentCount));
        return c;
    }

    inline std::string currentNames(uint16_t c) {
        std::string s;
        for (int i = 0; i < kCurrentCount; ++i)
            if (c & (1u << i)) s += (s.empty() ? "" : ", ") + std::string(current(i).name);
        return s;
    }

    // Which hall the tear opens in (0 Silo Seven's concrete, 1 the Arms Wagons' vault).
    inline int hallFor(uint32_t seed) { return (int) ((seed >> 3) & 1u); }

    // Everything that comes through: the dungeons' foot soldiers, elites and leaders, pooled.
    inline std::vector<EncounterWave> footPool() {
        std::vector<EncounterWave> p;
        for (const auto& d : Dungeons::all()) for (auto w : d.roster) { w.count = 1; p.push_back(w); }
        return p;
    }
    inline std::vector<EncounterWave> elitePool() {
        std::vector<EncounterWave> p;
        for (const auto& d : Dungeons::all()) { EncounterWave w = d.elite; w.count = 1; p.push_back(w); }
        return p;
    }
    inline const char* raceNoun(MonsterRace r) {
        switch (r) {
            case MonsterRace::KOBOLD: return "Kobold";
            case MonsterRace::LIZARD_MEN: return "Lizardman";
            case MonsterRace::ORC: return "Orc";
            case MonsterRace::WEREWOLF: return "Werewolf";
            case MonsterRace::BOUDA: return "Bouda";
            default: return "Rift";
        }
    }

    // One run as it will be fought: the hall's four rooms, then the Tear-Lord in the arena.
    struct Plan {
        Dungeons::Stage stage;
        uint16_t currents = 0;
        int hall = 0;
        EncounterWave adds{MonsterRace::KOBOLD, MonsterClass::FOOT_SOLDIER, "", 2};
        std::string lord;
    };

    inline Plan plan(int level, uint32_t seed) {
        level = std::clamp(level, 1, kMaxLevel);
        Plan p;
        p.currents = rollCurrents(level, seed);
        p.hall = hallFor(seed);
        Dungeons::Stage& s = p.stage;
        s.level = enemyLevel(level);
        s.bossPull = true;
        s.bossStage = level >= 5;              // from level 5 the lord calls twice (two-thirds, one-third)
        std::mt19937 g(seed ^ 0x9e3779b9u ^ (uint32_t) level);
        const auto foot = footPool();
        const auto elites = elitePool();
        int perRoom = 3 + level / 6;           // 3 at 1, 4 at 6, 5 at 12 ...
        if (p.currents & CROWDED) perRoom += 2;
        perRoom = std::min(perRoom, 6);        // Simulation::kMaxLivePull
        for (int r = 0; r < kRooms; ++r) {
            std::vector<EncounterWave> room;
            bool elite = level >= 3 && (r == kRooms - 1 || level >= 10);   // the last room from 3, every room from 10
            int elites_here = (elite ? 1 : 0) + ((p.currents & ELITE_SURGE) ? 1 : 0);
            int footHere = std::max(1, perRoom - elites_here);
            for (int i = 0; i < footHere; ++i) room.push_back(foot[g() % foot.size()]);
            for (int i = 0; i < elites_here; ++i) room.push_back(elites[g() % elites.size()]);
            s.pulls.push_back(std::move(room));
        }
        // The Tear-Lord: a captain's body below level 5, a commander's above (and the commander's
        // legendary chance, Simulation::dropLegendary).
        const auto& from = Dungeons::all()[g() % Dungeons::all().size()];
        EncounterWave lord = level >= 5 ? from.boss : from.captain;
        lord.count = 1;
        lord.cls = level >= 5 ? MonsterClass::COMMANDER : MonsterClass::CAPTAIN;
        p.lord = std::string(raceNoun(lord.race)) + " Tear-Lord";
        lord.name = p.lord;
        s.pulls.push_back({lord});
        p.adds = foot[g() % foot.size()];
        p.adds.count = level >= 5 ? 2 : 1;
        s.par = kTimeLimit * 0.5f;             // the score's par: half the limit
        return p;
    }

    // What a closed rift pays. In time pays in full and opens the next level (two at half the time);
    // over time pays half and opens nothing. Each current adds 15%.
    struct Pay { int gold = 0; float xpShare = 0.0f; int salvage = 0; int stoneRank = -1; int stones = 0; int opens = 0; };
    inline Pay pay(int level, uint16_t currents, float seconds, bool firstTimed) {
        Pay p;
        bool timed = seconds <= kTimeLimit;
        float k = (1.0f + 0.15f * (float) countCurrents(currents)) * (timed ? 1.0f : 0.5f);
        p.gold = (int) ((60 + 25 * level) * k);
        p.xpShare = std::min(0.35f, 0.08f + 0.01f * (float) level) * (timed ? 1.0f : 0.5f);
        p.salvage = timed ? 1 + level / 2 + countCurrents(currents) / 2 : level / 4;
        p.opens = !timed ? 0 : seconds <= kTimeLimit * 0.5f ? 2 : 1;
        // Every fifth level's first timed close adds a mana stone, better as the levels climb.
        if (timed && firstTimed && level % 5 == 0) { p.stoneRank = std::min(3, level / 15 + 1); p.stones = 1; }
        return p;
    }

    // Salvage fused into mana stones (the forge's tempering stones): placeholder rates.
    inline int fuseCost(int stoneRank) { return stoneRank <= 1 ? 10 : stoneRank == 2 ? 25 : 60; }

    // Kept by the character: the highest level open, the best closed in time, the next tear's seed,
    // the salvage carried and the runs made.
    struct Progress {
        int open = 1;
        int best = 0;
        uint32_t seed = 1;
        int salvage = 0;
        int runs = 0;

        bool canRun(int level) const { return level >= 1 && level <= open; }
        // A run ended: the seed moves on (a new tear), and a timed close raises the ladder.
        void closed(int level, int opens) {
            runs++;
            reseed();
            if (opens > 0) {
                best = std::max(best, level);
                open = std::clamp(std::max(open, level + opens), 1, kMaxLevel);
            }
        }
        void failed() { runs++; reseed(); }
        void reseed() { seed = seed * 1664525u + 1013904223u; if (seed == 0) seed = 1; }

        std::string serialize() const {
            std::stringstream ss;
            ss << open << ":" << best << ":" << seed << ":" << salvage << ":" << runs;
            return ss.str();
        }
        void deserialize(const std::string& s) {
            std::vector<std::string> f;
            size_t a = 0;
            while (true) { size_t b = s.find(':', a); f.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 1; }
            try {
                if (f.size() > 0 && !f[0].empty()) open = std::clamp(std::stoi(f[0]), 1, kMaxLevel);
                if (f.size() > 1 && !f[1].empty()) best = std::clamp(std::stoi(f[1]), 0, kMaxLevel);
                if (f.size() > 2 && !f[2].empty()) seed = (uint32_t) std::stoul(f[2]);
                if (f.size() > 3 && !f[3].empty()) salvage = std::max(0, std::stoi(f[3]));
                if (f.size() > 4 && !f[4].empty()) runs = std::max(0, std::stoi(f[4]));
            } catch (...) {}
            if (seed == 0) seed = 1;
        }
    };
}

#endif
