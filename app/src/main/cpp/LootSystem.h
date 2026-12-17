#ifndef RIFTS_LOOTSYSTEM_H
#define RIFTS_LOOTSYSTEM_H

#include <string>
#include <vector>
#include <random>
#include "GameEnums.h"
#include "Monster.h"
#include "Item.h"
#include "UtilityPerks.h"
#include "ForgeCraft.h"
#include "LegendaryItems.h"

struct DropResult {
    int gold;
    ManaStoneRank stoneRank;
    int stoneCount;
    std::vector<std::shared_ptr<Item>> gear;
    int componentCount;
    MetalType metal;        // crafting metal, in bars
    int metalCount;
};

// One thing out of a pile at a time (the loot window). Kinds: 0 gold, 1 mana stones (key: their rank),
// 2 components, 3 a piece of gear (key: which), 4 bars of a metal (key: which metal).
namespace Loot {
    enum Kind { GOLD, STONES, COMPONENTS, GEAR, BARS };
    inline bool empty(const DropResult& d) { return d.gold <= 0 && d.stoneCount <= 0 && d.componentCount <= 0 && d.metalCount <= 0 && d.gear.empty(); }
    inline DropResult take(DropResult& from, Kind kind, int key) {
        DropResult got{};
        got.stoneRank = from.stoneRank;
        switch (kind) {
            case GOLD: got.gold = from.gold; from.gold = 0; break;
            case STONES: if ((int) from.stoneRank == key) { got.stoneCount = from.stoneCount; from.stoneCount = 0; } break;
            case COMPONENTS: got.componentCount = from.componentCount; from.componentCount = 0; break;
            case BARS: if ((int) from.metal == key) { got.metal = from.metal; got.metalCount = from.metalCount; from.metalCount = 0; } break;
            case GEAR:
                if (key >= 0 && key < (int) from.gear.size()) { got.gear.push_back(from.gear[key]); from.gear.erase(from.gear.begin() + key); }
                break;
        }
        return got;
    }
}

// The drop generator (Cameron, 17 Dec 2026; docs/LOOT.md). Every enemy drops gold. Its rank (Monster::rank: its class's, or
// better for a rare one) and the player's Luck decide the rest: mana stones, crafting materials (components and metal) and
// gear, each rolled for. From Epic up (a captain) there's a floor: one of each is certain, the gear never under a rank
// that goes with the enemy's. Nothing here is ever Mythical: those are the prizes of the online seasons.
class LootSystem {
public:
    struct Odds { float stones, materials, gear; EquipmentRank least, most; bool certain; };
    static Odds oddsFor(EquipmentRank enemy, int luck, const UtilityPerks::Set* perks = nullptr) {
        static const float kStones[6] = {0.35f, 0.50f, 0.70f, 1.0f, 1.0f, 1.0f}, kMaterials[6] = {0.50f, 0.65f, 0.80f, 1.0f, 1.0f, 1.0f},
                           kGear[6] = {0.05f, 0.12f, 0.30f, 1.0f, 1.0f, 1.0f};
        using R = EquipmentRank;
        static const R kLeast[6] = {R::STANDARD, R::STANDARD, R::GOOD, R::FINE, R::EPIC, R::UNIQUE};
        static const R kMost[6] = {R::FINE, R::EPIC, R::UNIQUE, R::LEGENDARY, R::LEGENDARY, R::LEGENDARY};
        int r = std::clamp((int) enemy, 0, 5);
        float k = luckMult(luck), g = kGear[r] * k;
        if (perks) g = (g + perks->gearChanceAdd()) * perks->gearChanceMult();
        return {std::min(1.0f, kStones[r] * k), std::min(1.0f, kMaterials[r] * k), std::min(1.0f, g), kLeast[r], kMost[r], r >= (int) R::EPIC};
    }
    // Luck on a chance: 4% more a point, to twice as much.
    static float luckMult(int luck) { return std::min(2.0f, 1.0f + 0.04f * (float) std::max(0, luck)); }
    // The chance a piece comes a rank better than its least, and again after that: 18%, +1% a point of Luck, 45% at most.
    static float betterChance(int luck) { return std::min(0.45f, 0.18f + 0.01f * (float) std::max(0, luck)); }
    // The chance an ordinary enemy turns up as a rare one: 5%, +0.5% a point of Luck, 25% at most.
    static float rareChance(int luck) { return std::min(0.25f, 0.05f + 0.005f * (float) std::max(0, luck)); }
    // How many ranks above its class a rare one is: one mostly, two or three now and then, more with Luck.
    static int rareSteps(int luck) { int n = 1; while (n < 3 && chance(0.15f + 0.01f * (float) std::min(luck, 25))) n++; return n; }

    static DropResult generateLoot(const Monster& monster, int playerLevel, int luck, const UtilityPerks::Set* perks = nullptr) {
        DropResult out{};
        const int rank = std::clamp((int) monster.rank(), 0, (int) EquipmentRank::LEGENDARY);
        const Odds odds = oddsFor((EquipmentRank) rank, luck, perks);
        // Gold, always: its class's, half as much again for each rank a rare one is above it; up to 60% more for Luck.
        float gold = (10.0f + 50.0f * (float) (int) monster.getMonsterClass()) * (1.0f + 0.5f * (float) monster.rareBy());
        gold *= (0.8f + 0.4f * rnd()) * std::min(1.6f, 1.0f + 0.03f * (float) luck) * (perks ? perks->goldMult() : 1.0f);
        out.gold = std::max(1, (int) (gold + 0.5f));
        // Mana stones: a grade for the rank, now and then one better.
        static const ManaStoneRank kStone[6] = {ManaStoneRank::COMMON, ManaStoneRank::COMMON, ManaStoneRank::UNCOMMON, ManaStoneRank::RARE,
                                                ManaStoneRank::LEGENDARY, ManaStoneRank::LEGENDARY};
        out.stoneRank = kStone[rank];
        if (chance(odds.stones)) {
            out.stoneCount = 1 + (chance(0.15f * luckMult(luck)) ? 1 : 0) + (perks && perks->has(UtilityPerks::APP_STONE_EYE) && rank >= (int) EquipmentRank::FINE ? 1 : 0);
            float up = 0.04f * luckMult(luck) + (perks && perks->has(UtilityPerks::APP_LEGEND_EYE) ? 0.10f : 0.0f);
            if (out.stoneRank < ManaStoneRank::LEGENDARY && chance(up)) out.stoneRank = (ManaStoneRank) ((int) out.stoneRank + 1);
        }
        // Crafting materials: components, and bars of a metal that goes with the rank.
        if (chance(odds.materials)) {
            static const MetalType kMetal[6] = {MetalType::IRON, MetalType::STEEL, MetalType::STEEL, MetalType::ORICHALCUM, MetalType::TITANIUM, MetalType::ADAMANTIUM};
            out.componentCount = 1 + rank + rand() % 3;
            if (odds.certain || chance(0.5f)) { out.metal = kMetal[rank]; out.metalCount = 1 + rand() % 2 + (odds.certain ? 1 : 0); }
        }
        if (chance(odds.gear)) out.gear.push_back(gear(rollRank(odds, luck), std::clamp(monster.getLevel(), 1, std::max(1, playerLevel) + 2)));
        return out;
    }

    static EquipmentRank rollRank(const Odds& odds, int luck) {
        int r = (int) odds.least;
        while (r < (int) odds.most && chance(betterChance(luck))) r++;
        return (EquipmentRank) r;
    }

    // A weapon of a kind you use, for a prize (the first boss).
    static std::shared_ptr<Item> prize(WeaponKind kind, EquipmentRank rank, int level, const std::string& whose) {
        const auto& all = ForgeCraft::blueprints();
        const ForgeCraft::Blueprint* b = nullptr;
        for (const auto& k : all) if (k.damage > 0.0f && (k.kind == kind || (!b && k.slot == Slot::HAND_R))) { b = &k; if (k.kind == kind) break; }
        if (!b) return nullptr;
        auto item = std::make_shared<Item>(whose + " " + b->name, b->slot, rank);
        item->setWeaponType(b->type);
        if (b->kind != WeaponKind::NONE) item->setWeaponKind(b->kind);
        const float power = 1.0f + 0.2f * (float) (int) rank, worth = std::round((1.0f + 0.35f * (float) level) * power) + 2.0f;
        auto& s = item->getStats();
        s.rawDamage = std::round((8.0f + 2.2f * (float) level) * b->damage * power);
        s.attack = worth; s.constitution = worth;
        s.uniqueness = 0.8f;
        s.durability = s.maxDurability = 200.0f;
        return item;
    }

    // A random piece of a rank, for a level: six in ten a weapon, three armour or a shield, one a ring or an amulet. (No
    // critical chance on it: that's the weapon's nature, or a blacksmith's work.)
    static std::shared_ptr<Item> gear(EquipmentRank rank, int level) {
        rank = std::min(rank, EquipmentRank::LEGENDARY);
        static const float kPower[6] = {1.0f, 1.15f, 1.3f, 1.5f, 1.75f, 2.0f};
        const float power = kPower[(int) rank], lv = (float) level;
        static const char* kNames[6][4] = {{"Worn", "Plain", "Notched", "Old"}, {"Sturdy", "Honed", "Trusty", "Soldier's"}, {"Tempered", "Balanced", "Veteran's", "Guard's"},
                                           {"Warlord's", "Bloodforged", "Stormbound", "Champion's"}, {"Oathkeeper's", "Nightfall", "Kingsguard", "Lionheart"},
                                           {"Ancient", "Dawnlit", "Deathless", "Sovereign"}};
        const std::string adj = kNames[(int) rank][rand() % 4];
        std::shared_ptr<Item> item;
        float kind = rnd();
        if (kind < 0.9f) {
            const auto& all = ForgeCraft::blueprints();
            std::vector<const ForgeCraft::Blueprint*> fits;
            for (const auto& b : all) if ((b.damage > 0.0f) == (kind < 0.6f)) fits.push_back(&b);
            const auto& b = *fits[rand() % fits.size()];
            if (rank == EquipmentRank::LEGENDARY && b.damage > 0.0f)   // a legendary weapon is one of the named ones, if its kind has one
                if (auto named = LegendaryItems::named(b.kind, level, 0.0f)) return named;
            item = std::make_shared<Item>(adj + " " + b.name, b.slot, rank);
            item->setWeaponType(b.type);
            if (b.kind != WeaponKind::NONE) item->setWeaponKind(b.kind);
            auto& s = item->getStats();
            if (b.damage > 0.0f) s.rawDamage = std::round((8.0f + 2.2f * lv) * b.damage * power * (0.9f + 0.2f * rnd()));
            else if (b.armour()) {
                int w = rand() % 3;
                item->setName(adj + " " + ForgeCraft::weightName(w) + " " + b.name);
                item->setArmorClass((ArmorClass) (1 + w));
                s.defense = std::round((4.0f + 0.9f * lv) * b.defence * ForgeCraft::weightDefence(w) * power * (0.9f + 0.2f * rnd()));
            } else s.blockChanceBonus = std::min(0.30f, b.block * power);
        } else {
            bool ring = rand() % 2 == 0;
            item = std::make_shared<Item>(adj + (ring ? " Ring" : " Amulet"), ring ? (Slot) ((int) Slot::FINGER_L1 + rand() % 6) : Slot::NECKLACE, rank);
        }
        // Extra stats by rank: none, one, one, two, two, three.
        static const int kExtras[6] = {0, 1, 1, 2, 2, 3};
        auto& s = item->getStats();
        int extras = kExtras[(int) rank] + (kind >= 0.9f ? 1 : 0), first = rand() % 4;
        const float worth = std::round((1.0f + 0.35f * lv) * power);
        for (int k = 0; k < extras; k++) switch ((first + k) % 4) {
            case 0: s.attack += worth; break;
            case 1: s.constitution += worth; break;
            case 2: s.intelligence += worth; break;
            case 3: s.maxDurability += 40.0f * power; break;
        }
        s.uniqueness = 0.1f + 0.15f * (float) (int) rank;
        s.maxDurability = std::round(s.maxDurability * power);
        s.durability = std::round(s.maxDurability * (0.6f + 0.4f * rnd()));
        return item;
    }

private:
    static float rnd() { return (float) rand() / (float) RAND_MAX; }
    static bool chance(float p) { return p >= 1.0f || rnd() < p; }
};

#endif //RIFTS_LOOTSYSTEM_H
