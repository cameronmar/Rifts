#ifndef RIFTS_TOWNSYSTEM_H
#define RIFTS_TOWNSYSTEM_H

// The player's own settlement, Free Ground (docs/SETTLEMENT.md, Phase 1: solo).
// Not Settlement.h: that file is the story zones' camps and dens as data,
// and it places this town's buildings from the plots below.
//
// How a town works:
//  - The Hall is the main building. Its level sets how many houses and
//    farms can stand, and how high every other building can go.
//  - People: the population climbs toward a limit set by housing and by
//    what the farms can feed, whichever is lower.
//  - Labour: at the Hall the player puts people to work as farmers, miners
//    and builders. Farmers grow the food, miners dig, and builders are what
//    make a build go: no builders, no progress.
//
// Data and rules only: no GL, no JNI, no Character. The owner (Character)
// pays costs and banks what advance() produces, so this can move onto a
// server unchanged. All numbers are placeholders.

#include <algorithm>
#include <array>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>
#include "GameEnums.h"
#include "ManagementSystem.h"

enum class BuildingType {
    HALL, HOUSES, FARM, MINE_WORKS, BLACKSMITH, TRADER_HUT, STOREHOUSE,
    HEALER_TENT, WAR_ROOM, TRAINING_YARD, COLLAR_WALL,
    RESEARCH_HALL,   // timed research (ResearchSystem.h); appended: saves store levels by index
    COUNT
};

struct BuildCost {
    int gold = 0;
    MetalType metal = MetalType::IRON;
    int metalCount = 0;
    int components = 0;
    int people = 0;          // the crew it's sized for: this many builders finish it in `seconds`
    long long seconds = 0;   // real time with that crew
};

struct TownPlot { float x, z; }; // a building's fixed plot, in the steppe's world metres

class Town {
public:
    static constexpr int kBuildingCount = (int)BuildingType::COUNT;
    static constexpr int kMaxLevel = 5;
    static constexpr int kMetalTiers = (int)MetalType::NONE; // every stored MetalType, coal included

    // Houses and farms are counted, not levelled: each one built is another
    // house or another farm, and the Hall's level sets how many may stand.
    static constexpr int kHousesPerHallLevel = 2;
    static constexpr int kFarmsPerHallLevel = 2;
    static constexpr int kMaxCounted = 2 * kMaxLevel;            // 10 houses, 10 farms at Hall 5

    // People.
    static constexpr int kBasePopulation = 5;                    // the people who founded it; they get by with no house or farm
    static constexpr int kPopulationPerHouseLevel = 5;           // each house
    static constexpr float kFoodPerPersonHour = 1.0f;
    static constexpr long long kSecondsPerPerson = 300;          // the population moves one person toward its limit this often

    // Labour.
    enum Job { FARMERS, MINERS, BUILDERS, JOB_COUNT };
    static constexpr int kFarmersPerFarm = 2;
    static constexpr float kFoodPerFarmerHour = 3.0f;            // a full farm makes 6 an hour: its 2 farmers and 4 more people
    static constexpr int kMinersPerMineLevel = 4;
    static constexpr float kMetalPerMinerHour = 5.0f;            // of coal and of iron; rarer finds are a share of this
    static constexpr float kMaxCrewSpeed = 2.0f;                 // a build goes at most this much faster than its sized time

    static constexpr float kStartingFood = 40.0f;
    static constexpr float kBaseFoodCap = 100.0f;
    static constexpr float kFoodCapPerStoreLevel = 200.0f;
    static constexpr float kFoodPrice = 2.0f;                    // gold each, +10% per Trader's Hut level
    static constexpr long long kMaxCatchUpSeconds = 30LL * 24 * 3600;
    // Test runs only (the title screen's TEST MODES): the town's clock runs
    // this many times faster, so a day's build takes minutes. 1 in real play.
    inline static float gTimeScale = 1.0f;
    // Test runs only: building costs nothing (no gold, bars or components).
    inline static bool gFreeBuilds = false;

    static const char* name(BuildingType t) {
        static const char* kNames[] = {"Hall", "Houses", "Farm", "Mine Works", "Blacksmith", "Trader's Hut",
                                       "Storehouse", "Healer's House", "War Room", "Training Yard", "Collar Room",
                                       "Research Hall"};
        return kNames[(int)t];
    }
    static const char* jobName(int job) {
        static const char* kNames[] = {"Farmers", "Miners", "Builders"};
        return job >= 0 && job < JOB_COUNT ? kNames[job] : "";
    }

    static const char* metalName(MetalType m) {
        static const char* kNames[] = {"iron", "steel", "orichalcum", "titanium", "adamantium", "mithril", "coal"};
        int i = (int)m;
        return (i >= 0 && i < kMetalTiers) ? kNames[i] : "metal";
    }

    // Where it stands: the steppe's west downs, past the den's ravine (StoryData::kSteppe;
    // the zone's play area runs west to take it, ZoneWorld::westExtra), laid out on a
    // grid of kCell-metre steps with the Hall in the middle: each plot is 12 m with a
    // 12 m lane between (Cameron, 21 Nov 2026: plots spaced out, double the old 12 m
    // grid). The ground is levelled to about 80 m. The north-east corner is left open,
    // toward the den. Grid (x east, z north):
    //
    //            -3   -2   -1    0    1    2    3
    //      +2         Ho   Ho
    //      +1         Ho   Re   WR
    //       0    Mi   Ho   St   HALL Sm   Fa   Fd
    //      -1         Ho   He   Tr   Ty   Fd
    //      -2                   Fd   Fd   Fd
    //
    //   Ho cottages (two a plot), Re Research Hall, WR War Room, St Storehouse,
    //   He Healer, Tr Trader, Sm Smithy, Ty Training Yard, Mi Mine Works (by the
    //   downs), Fa the farm's barn, Fd wheat fields (two strips a plot, one per farm).
    //   The Collar Room is a room of the Hall (Cameron, 1 Dec 2026), not a building of
    //   its own: it opens with the Hall and grows with it (collarPegs). Its plot is unused.
    static constexpr float kCentreX = -140.0f, kCentreZ = -10.0f, kCell = 24.0f;
    // The exclusion zone (Renderer::safeZones): nothing hostile comes nearer
    // the Hall than this. The grid's far plots reach 78 m (clear of the Salt Pan's
    // fight and the Arms Wagons).
    static constexpr float kSanctuaryRadius = 82.0f;
    struct Cell { int x, z; };
    static TownPlot cellAt(Cell c) { return {kCentreX + c.x * kCell, kCentreZ + c.z * kCell}; }
    static TownPlot plot(BuildingType t) {
        switch (t) {
            case BuildingType::HALL:          return cellAt({0, 0});
            case BuildingType::HOUSES:        return cellAt(kHouseCells[0]);
            case BuildingType::FARM:          return cellAt({2, 0});
            case BuildingType::MINE_WORKS:    return cellAt({-3, 0});
            case BuildingType::BLACKSMITH:    return cellAt({1, 0});
            case BuildingType::TRADER_HUT:    return cellAt({0, -1});
            case BuildingType::STOREHOUSE:    return cellAt({-1, 0});
            case BuildingType::HEALER_TENT:   return cellAt({-1, -1});
            case BuildingType::WAR_ROOM:      return cellAt({0, 1});
            case BuildingType::TRAINING_YARD: return cellAt({1, -1});
            case BuildingType::COLLAR_WALL:   return {kCentreX + 5.5f, kCentreZ};   // the Hall's east wing
            case BuildingType::RESEARCH_HALL: return cellAt({-1, 1});
            default:                          return cellAt({0, 0});
        }
    }
    // Plots the cottages and the fields take, two to a plot.
    static constexpr Cell kHouseCells[5] = {{-2, 1}, {-1, 2}, {-2, 2}, {-2, 0}, {-2, -1}};
    static constexpr Cell kFieldCells[5] = {{3, 0}, {2, -1}, {2, -2}, {1, -2}, {0, -2}};
    // Where the n-th (0-based) cottage or field is: cottages side by side in
    // their plot, fields as two strips (north and south halves).
    static TownPlot plotOf(BuildingType t, int n) {
        n = std::clamp(n, 0, kMaxCounted - 1);
        if (t == BuildingType::HOUSES) { TownPlot c = cellAt(kHouseCells[n / 2]); return {c.x + (n % 2 ? 3.0f : -3.0f), c.z}; }
        if (t == BuildingType::FARM)   { TownPlot c = cellAt(kFieldCells[n / 2]); return {c.x, c.z + (n % 2 ? -3.0f : 3.0f)}; }
        return plot(t);
    }
    // Every plot of the grid (for the markers that show where to build).
    static std::vector<Cell> plots() {
        std::vector<Cell> v = {{0, 0}, {-3, 0}, {1, 0}, {0, -1}, {-1, 0}, {-1, -1}, {0, 1}, {1, -1}, {-1, 1}, {2, 0}};
        for (auto c : kHouseCells) v.push_back(c);
        for (auto c : kFieldCells) v.push_back(c);
        return v;
    }

    // The War Room: one squad mission out at a time, one more for each level.
    // The Training Yard: each level lets one more fighter into a battle's roster
    // (GameConfig::rosterCap + level; the horde scales with the roster).
    static int missionSlots(int warRoomLevel) { return 1 + std::clamp(warRoomLevel, 0, kMaxLevel); }
    static int rosterBonus(int yardLevel) { return std::clamp(yardLevel, 0, kMaxLevel); }

    static bool counted(BuildingType t) { return t == BuildingType::HOUSES || t == BuildingType::FARM; }
    static int maxLevelOf(BuildingType t) { return counted(t) ? kMaxCounted : kMaxLevel; }

    // A better forge: each level of the Blacksmith above the first adds to
    // the chance in every craft worked at it (a rank-up taking, a forged stat
    // beating its range; flawed pieces rarer) and to the Smithing XP it gives.
    static constexpr float kForgeChancePerLevel = 0.025f;   // +10% at level 5
    static constexpr float kForgeXpPerLevel = 0.15f;        // +60% at level 5
    static float forgeChanceBonus(int blacksmithLevel) { return kForgeChancePerLevel * std::clamp(blacksmithLevel - 1, 0, kMaxLevel - 1); }
    static float forgeXpMult(int blacksmithLevel) { return 1.0f + kForgeXpPerLevel * std::clamp(blacksmithLevel - 1, 0, kMaxLevel - 1); }
    float forgeChanceBonus() const { return founded_ ? forgeChanceBonus(level(BuildingType::BLACKSMITH)) : 0.0f; }
    float forgeXpMult() const { return founded_ ? forgeXpMult(level(BuildingType::BLACKSMITH)) : 1.0f; }

    // The Collar Room, a room of the Hall: every name on the collar wall (Fate::Book's
    // collarWall, the enemies who took your collar) is +1% XP. The wall has 5 pegs for
    // each Hall level; names past the pegs still hang there but add nothing.
    static constexpr float kCollarXpPerName = 0.01f;
    static constexpr int kCollarPegsPerHallLevel = 5;
    int collarPegs() const { return founded_ ? level(BuildingType::HALL) * kCollarPegsPerHallLevel : 0; }
    float collarXpMult(int names) const { return 1.0f + kCollarXpPerName * (float) std::min(std::max(names, 0), collarPegs()); }

    // Cost of taking `t` from its current level (or count) to `target`.
    static BuildCost costFor(BuildingType t, int target) {
        if (counted(t)) {
            // Another house or farm: dearer each time, and iron from the second on.
            target = std::clamp(target, 1, kMaxCounted);
            return {400 * target, MetalType::IRON, 5 * (target - 1), 0, 2, 120LL * target};
        }
        static const BuildCost kTable[kMaxLevel] = {
            // Each level is paid in the metal the mine's previous milestone
            // found. Steel isn't mined, so nothing here asks for it.
            {500,    MetalType::IRON,       0,  0,   2,  60},   // level 1 is gold only: no metal before the first mine
            {2000,   MetalType::IRON,       50, 5,   3,  15 * 60},
            {8000,   MetalType::ORICHALCUM, 50, 20,  5,  2 * 3600},
            {30000,  MetalType::TITANIUM,   50, 60,  8,  8 * 3600},
            {100000, MetalType::ADAMANTIUM, 50, 150, 12, 24 * 3600},
        };
        BuildCost c = kTable[std::clamp(target, 1, kMaxLevel) - 1];
        if (t == BuildingType::HALL) { c.gold *= 2; c.metalCount *= 2; c.components *= 2; }
        return c;
    }

    // Resistance rank needed for each Hall level (DEV_BRIEF 4.4): Unchained,
    // Runner, Fang, Packleader, Banner.
    static MilitaryRank rankForHall(int hallLevel) {
        static const MilitaryRank kRanks[kMaxLevel] = {MilitaryRank::CORPORAL, MilitaryRank::SERGEANT,
                                                       MilitaryRank::CAPTAIN, MilitaryRank::MAJOR, MilitaryRank::COLONEL};
        return kRanks[std::clamp(hallLevel, 1, kMaxLevel) - 1];
    }

    // --- State ---
    bool founded() const { return founded_; }
    int level(BuildingType t) const { return levels_[(int)t]; }   // for houses and farms: how many stand
    void debugSetLevel(BuildingType t, int lv) { levels_[(int) t] = std::clamp(lv, 0, maxLevelOf(t)); }   // test runs only
    // How high (or how many) the Hall lets `t` go right now.
    int allowed(BuildingType t) const {
        int hall = level(BuildingType::HALL);
        if (t == BuildingType::HALL) return kMaxLevel;
        if (t == BuildingType::HOUSES) return kHousesPerHallLevel * hall;
        if (t == BuildingType::FARM) return kFarmsPerHallLevel * hall;
        return hall;
    }

    float food() const { return food_; }
    float foodCap() const { return kBaseFoodCap + kFoodCapPerStoreLevel * level(BuildingType::STOREHOUSE); }
    float foodPerHour() const { return labour_[FARMERS] * kFoodPerFarmerHour; }
    float foodEatenPerHour() const { return population_ * kFoodPerPersonHour; }
    float foodSellPrice() const { return kFoodPrice * (1.0f + 0.1f * level(BuildingType::TRADER_HUT)); }

    // People: the population climbs (or falls) one person at a time toward
    // its limit, which is the lower of what the houses hold and what the
    // farms feed. The founders stay whatever happens.
    int population() const { return population_; }
    int housing() const { return kBasePopulation + kPopulationPerHouseLevel * level(BuildingType::HOUSES); }
    int fedByFarms() const { return (int)(foodPerHour() / kFoodPerPersonHour); }
    int populationLimit() const { return std::max(kBasePopulation, std::min(housing(), fedByFarms())); }
    // Freed captives come to live here (SlaverCamps.h). Over the limit, they move on one at a
    // time as anyone does, so it pays to have houses and farms ready for them.
    void welcome(int people) { if (founded_ && people > 0) population_ += people; }

    // Labour: who does what. Whoever isn't given a job is idle.
    int labour(int job) const { return job >= 0 && job < JOB_COUNT ? labour_[job] : 0; }
    int working() const { return labour_[FARMERS] + labour_[MINERS] + labour_[BUILDERS]; }
    int idle() const { return std::max(0, population_ - working()); }
    // The most people a job can take: 2 a farm, 4 a Mine Works level, any number of builders.
    int jobCap(int job) const {
        if (job == FARMERS) return kFarmersPerFarm * level(BuildingType::FARM);
        if (job == MINERS) return kMinersPerMineLevel * level(BuildingType::MINE_WORKS);
        return population_;
    }
    bool canAssign(int job, int delta) const {
        if (!founded_ || job < 0 || job >= JOB_COUNT) return false;
        int next = labour_[job] + delta;
        return next >= 0 && next <= jobCap(job) && (delta <= 0 || idle() >= delta);
    }
    bool assign(int job, int delta) {
        if (!canAssign(job, delta)) return false;
        labour_[job] += delta;
        return true;
    }

    int buildSlots() const { return level(BuildingType::HALL) >= 3 ? 2 : 1; }
    int minerCap() const { return jobCap(MINERS); }

    // One mine, one pool of miners. Every Mine Works level raises output, and
    // each level is a milestone where the mine starts finding something
    // rarer, at half the rate of the find before it. Coal and iron come
    // first, at the full rate; mithril comes last. Steel is not mined.
    struct MineFind { MetalType metal; int mineLevel; float share; };
    static constexpr int kMineFindCount = 6;
    static const MineFind& mineFind(int i) {
        static const MineFind kFinds[kMineFindCount] = {
            {MetalType::COAL,       1, 1.0f},
            {MetalType::IRON,       1, 1.0f},
            {MetalType::ORICHALCUM, 2, 0.5f},
            {MetalType::TITANIUM,   3, 0.25f},
            {MetalType::ADAMANTIUM, 4, 0.125f},
            {MetalType::MITHRIL,    5, 0.0625f},
        };
        return kFinds[i];
    }
    // The rarest thing a Mine Works of this level finds (level >= 1).
    static MetalType rarestFoundAt(int mineLevel) {
        MetalType rarest = MetalType::IRON;
        for (int i = 0; i < kMineFindCount; ++i) if (mineFind(i).mineLevel <= mineLevel) rarest = mineFind(i).metal;
        return rarest;
    }

    // --- The Blacksmith's smelter: ore + coal -> bars ---
    // The mine digs ore (and coal). Bars are what buildings and the forge
    // use. Steel has no ore of its own: it is iron ore smelted with more
    // coal. A Blacksmith of level N can smelt what a level N mine finds.
    struct SmeltRecipe { MetalType ingot; MetalType ore; int coalPerIngot; int blacksmithLevel; };
    static constexpr int kSmeltRecipeCount = 6;
    static constexpr int kSmeltBatch = 10;       // bars per press of SMELT
    static const SmeltRecipe& smeltRecipe(int i) {
        static const SmeltRecipe kRecipes[kSmeltRecipeCount] = {
            {MetalType::IRON,       MetalType::IRON,       1, 1},
            {MetalType::STEEL,      MetalType::IRON,       2, 1},
            {MetalType::ORICHALCUM, MetalType::ORICHALCUM, 2, 2},
            {MetalType::TITANIUM,   MetalType::TITANIUM,   3, 3},
            {MetalType::ADAMANTIUM, MetalType::ADAMANTIUM, 4, 4},
            {MetalType::MITHRIL,    MetalType::MITHRIL,    5, 5},
        };
        return kRecipes[i];
    }
    static const SmeltRecipe* smeltRecipeFor(MetalType ingot) {
        for (int i = 0; i < kSmeltRecipeCount; ++i) if (smeltRecipe(i).ingot == ingot) return &smeltRecipe(i);
        return nullptr;
    }
    // How many `ingot` can be smelted right now, up to `want`: one ore and
    // the recipe's coal each, and the Blacksmith has to be good enough.
    int smeltable(MetalType ingot, int oreHeld, int coalHeld, int want) const {
        const SmeltRecipe* r = smeltRecipeFor(ingot);
        if (!founded_ || !r || level(BuildingType::BLACKSMITH) < r->blacksmithLevel) return 0;
        return std::max(0, std::min({want, oreHeld, coalHeld / r->coalPerIngot}));
    }

    bool mineOpen(MetalType m) const { return mineShare(m) > 0.0f; }
    // Units an hour of `m` the miners at work dig; 0 if the mine doesn't find it yet.
    float metalPerHour(MetalType m) const {
        return labour_[MINERS] * kMetalPerMinerHour * (1.0f + 0.1f * level(BuildingType::MINE_WORKS)) * mineShare(m);
    }

    // --- Building ---
    bool isBuilding(BuildingType t) const {
        for (const auto& b : builds_) if (b.type == t) return true;
        return false;
    }
    // Builders are shared evenly between the builds under way. A build is
    // sized for a crew (BuildCost::people): that crew takes BuildCost::seconds,
    // a bigger one is faster (up to twice), a smaller one slower, none at all stops it.
    float crewSpeed(BuildingType t) const {
        if (builds_.empty()) return 0.0f;
        float crew = (float) labour_[BUILDERS] / (float) builds_.size();
        float sized = (float) std::max(1, costFor(t, level(t) + 1).people);
        return std::min(kMaxCrewSpeed, crew / sized);
    }
    // How far along the level under way at `t` is, 0..1 (0 if nothing is being built there).
    float buildFraction(BuildingType t) const {
        for (const auto& b : builds_) {
            if (b.type != t) continue;
            float total = (float) std::max(1LL, costFor(t, level(t) + 1).seconds);
            return std::clamp(1.0f - b.left / total, 0.0f, 1.0f);
        }
        return 0.0f;
    }
    // Seconds until `t` is finished with the builders now at work; -1 if nobody is building it.
    long long secondsLeft(BuildingType t) const {
        for (const auto& b : builds_) {
            if (b.type != t) continue;
            float speed = crewSpeed(t);
            return speed <= 0.0f ? -1 : (long long) ceilf(b.left / speed / gTimeScale);
        }
        return 0;
    }

    void found(long long now) {
        if (founded_) return;
        founded_ = true;
        levels_[(int)BuildingType::HALL] = 1; // founding raises the Hall
        population_ = kBasePopulation;
        labour_ = {0, 0, 2};                  // two of the founders start as builders
        food_ = kStartingFood;
        lastTick_ = now;
    }

    // Town-side checks only (the Hall's limits, slots, rank). Empty string = OK.
    // The owner still has to check and take the gold/bars/components.
    std::string whyCannotBuild(BuildingType t, MilitaryRank rank) const {
        if (!founded_) return "Found the settlement first";
        if (t == BuildingType::COLLAR_WALL) return "The Collar Room is part of the Hall: it grows with the Hall";
        int target = level(t) + 1;
        if (target > maxLevelOf(t)) return counted(t) ? "No room for more" : "Fully built";
        if (isBuilding(t)) return "Already building";
        if (t == BuildingType::HALL) {
            if ((int)rank < (int)rankForHall(target))
                return "Needs rank: " + ManagementSystem::getRankName(rankForHall(target));
        } else if (target > allowed(t)) {
            return counted(t) ? "The Hall allows " + std::to_string(allowed(t)) + ". Upgrade the Hall for more"
                              : std::string("Upgrade the Hall first");
        }
        if ((int)builds_.size() >= buildSlots()) return "Another build is under way";
        return "";
    }

    void startBuild(BuildingType t, long long /*now*/) {
        builds_.push_back({t, (float) costFor(t, level(t) + 1).seconds});
    }

    // Removes the build; the owner refunds costFor(t, level(t) + 1).
    bool cancelBuild(BuildingType t) {
        for (auto it = builds_.begin(); it != builds_.end(); ++it) {
            if (it->type == t) { builds_.erase(it); return true; }
        }
        return false;
    }

    // Takes up to `amount` food out of the stores; returns how much was taken.
    int takeFood(int amount) {
        int taken = std::clamp(amount, 0, (int)food_);
        food_ -= taken;
        return taken;
    }

    // Runs the town forward to `now`: the builders build, the farmers grow
    // food and everyone eats it, the miners dig, and the population moves
    // toward its limit. Returns whole units of coal and ore dug (fractions
    // carry over). Works the same for one frame or a month away: it steps
    // in slices of five minutes or less, and stops a slice where a build
    // finishes, so everything that changes mid-absence counts from then.
    std::array<int, kMetalTiers> advance(long long now) {
        std::array<int, kMetalTiers> produced{};
        if (!founded_) return produced;
        if (lastTick_ <= 0 || now < lastTick_) lastTick_ = now;
        long long t = std::max(lastTick_, now - kMaxCatchUpSeconds);

        // `left` is town time still to run: real seconds times the test clock.
        float left = (float) (now - t) * gTimeScale;
        while (left > 0.0f) {
            float step = std::min(300.0f, left);
            for (const auto& b : builds_) {
                float speed = crewSpeed(b.type);
                if (speed > 0.0f) step = std::min(step, std::max(1.0f, ceilf(b.left / speed)));
            }
            float hours = step / 3600.0f;

            for (int i = 0; i < kMetalTiers; ++i) metalCarry_[i] += metalPerHour((MetalType) i) * hours;
            food_ += (foodPerHour() - foodEatenPerHour()) * hours;
            food_ = std::clamp(food_, 0.0f, foodCap());

            // Builders: every build under way moves at its crew's speed.
            for (auto it = builds_.begin(); it != builds_.end(); ) {
                it->left -= step * crewSpeed(it->type);
                if (it->left <= 0.001f) {
                    levels_[(int) it->type] = std::min(maxLevelOf(it->type), levels_[(int) it->type] + 1);
                    it = builds_.erase(it);
                } else ++it;
            }

            // People: one more (or one fewer) every kSecondsPerPerson, toward the limit.
            int limit = populationLimit();
            if (population_ == limit) popCarry_ = 0.0f;
            else {
                popCarry_ += step;
                while (popCarry_ >= (float) kSecondsPerPerson && population_ != limit) {
                    popCarry_ -= (float) kSecondsPerPerson;
                    population_ += population_ < limit ? 1 : -1;
                    limit = populationLimit();
                }
                trimLabour();
            }
            left -= step;
        }
        lastTick_ = now;

        for (int i = 0; i < kMetalTiers; ++i) {
            produced[i] = (int)metalCarry_[i];
            metalCarry_[i] -= (float)produced[i];
        }
        return produced;
    }

    // "2;lastTick;food;l0,l1,...;type:secondsOfWorkLeft,...;carry0,...;population;popCarry;farmers,miners,builders"
    // ('|' is the Character save's separator, so it isn't used here). Empty = not founded.
    std::string serialize() const {
        if (!founded_) return "";
        std::stringstream ss;
        ss << "2;" << lastTick_ << ";" << food_ << ";";
        for (int i = 0; i < kBuildingCount; ++i) ss << (i ? "," : "") << levels_[i];
        ss << ";";
        for (size_t i = 0; i < builds_.size(); ++i) ss << (i ? "," : "") << (int)builds_[i].type << ":" << builds_[i].left;
        ss << ";";
        for (int i = 0; i < kMetalTiers; ++i) ss << (i ? "," : "") << metalCarry_[i];
        ss << ";" << population_ << ";" << popCarry_ << ";" << labour_[FARMERS] << "," << labour_[MINERS] << "," << labour_[BUILDERS];
        return ss.str();
    }

    void deserialize(const std::string& data) {
        *this = Town();
        if (data.empty()) return;
        std::vector<std::string> parts = split(data, ';');
        if (parts.size() < 9 || parts[0] != "2") return;
        try {
            founded_ = true;
            lastTick_ = std::stoll(parts[1]);
            food_ = std::stof(parts[2]);
            std::vector<std::string> lv = split(parts[3], ',');
            for (int i = 0; i < kBuildingCount && i < (int)lv.size(); ++i)
                levels_[i] = std::clamp(std::stoi(lv[i]), 0, maxLevelOf((BuildingType) i));
            for (const auto& b : split(parts[4], ',')) {
                auto colon = b.find(':');
                if (colon == std::string::npos) continue;
                int type = std::stoi(b.substr(0, colon));
                if (type < 0 || type >= kBuildingCount) continue;
                builds_.push_back({(BuildingType)type, std::stof(b.substr(colon + 1))});
            }
            std::vector<std::string> carry = split(parts[5], ',');
            for (int i = 0; i < kMetalTiers && i < (int)carry.size(); ++i) metalCarry_[i] = std::stof(carry[i]);
            population_ = std::max(kBasePopulation, std::stoi(parts[6]));
            popCarry_ = std::stof(parts[7]);
            std::vector<std::string> jobs = split(parts[8], ',');
            for (int j = 0; j < JOB_COUNT && j < (int)jobs.size(); ++j) labour_[j] = std::max(0, std::stoi(jobs[j]));
            trimLabour();
        } catch (...) {
            *this = Town(); // a damaged save means no settlement, not a crash
        }
    }

private:
    struct ActiveBuild { BuildingType type; float left; };   // left: seconds of work for the crew it's sized for

    float mineShare(MetalType m) const {
        for (int i = 0; i < kMineFindCount; ++i) {
            if (mineFind(i).metal == m) return level(BuildingType::MINE_WORKS) >= mineFind(i).mineLevel ? mineFind(i).share : 0.0f;
        }
        return 0.0f;
    }

    // Fewer people, or fewer places, than there are workers: builders are
    // stood down first, then miners, then farmers.
    void trimLabour() {
        for (int job = 0; job < JOB_COUNT; ++job) labour_[job] = std::min(labour_[job], jobCap(job));
        static const int kOrder[JOB_COUNT] = {BUILDERS, MINERS, FARMERS};
        for (int job : kOrder) {
            int over = working() - population_;
            if (over <= 0) break;
            labour_[job] -= std::min(over, labour_[job]);
        }
    }

    static std::vector<std::string> split(const std::string& s, char sep) {
        std::vector<std::string> out;
        std::stringstream ss(s);
        std::string part;
        while (std::getline(ss, part, sep)) out.push_back(part);
        if (!s.empty() && s.back() == sep) out.push_back("");
        return out;
    }

    bool founded_ = false;
    long long lastTick_ = 0;
    float food_ = 0.0f;
    int population_ = 0;
    float popCarry_ = 0.0f;
    std::array<int, JOB_COUNT> labour_{};
    std::array<int, kBuildingCount> levels_{};
    std::vector<ActiveBuild> builds_;
    std::array<float, kMetalTiers> metalCarry_{};
};

#endif //RIFTS_TOWNSYSTEM_H
