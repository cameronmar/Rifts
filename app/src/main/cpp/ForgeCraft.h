#ifndef RIFTS_FORGECRAFT_H
#define RIFTS_FORGECRAFT_H

// The forge: a smith chooses a technique (a metalworking breakthrough their
// Smithing has earned), what to make, which properties to work into it, the
// metal and the mana stones. Every stat then has a range: Smithing sets how
// high the range goes; the anvil (the strike minigame, Kotlin's
// ForgeAnvilView) sets where in it each stat lands; Luck gives a chance to
// push past the top. Skipping the anvil lands mid-range and gives Luck no
// chance at all.
//
// A forging can also go wrong: a "Flawed" piece, every stat under its range.
// Badly missed blows cause it (under 35% of perfect). Auto forging risks it
// by the metal: 5% in the metal of the smith's Blacksmith rank, less in the
// ones below, 15% in the one above (WeaponTempering.h has the ranks' metals).
// Each rank also opens a technique.
//
// Pure rules, no JNI and no drawing: Renderer::forge* turns these into rows.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>
#include "Item.h"
#include "Materials.h"
#include "GameEnums.h"
#include "WeaponTempering.h"
#include "Legendary.h"

namespace ForgeCraft {

struct Technique {
    const char* name;
    const char* adjective;   // in the item's name ("Folded Steel Sword")
    const char* about;
    int needRank;            // the Blacksmith rank that teaches it (0 Novice .. 5 Legendary)
    int needLevel;           // at this level of that rank (1: on reaching it)
    float power;             // on the item's base damage / block
    int strikes;             // blows on the anvil
    int extraProperties;     // more properties than Smithing alone allows
    float stonePower;        // how much the mana stones count for
    float durability;        // on the item's durability
    float spot;              // the hot spot's size on the anvil (1 = plain forging); smaller is harder
    float cool;              // seconds the hot spot stays hot
};

inline const std::vector<Technique>& techniques() {
    static const std::vector<Technique> k = {
        {"Plain Forging", "", "Heat it, hammer it, quench it. Honest work.",
         0, 1, 1.00f, 3, 0, 1.0f, 1.0f, 1.00f, 1.7f},
        {"Quench and Temper", "Tempered", "Hardened in the quench, then tempered so it bends before it breaks. Lasts far longer.",
         0, 3, 1.08f, 3, 0, 1.0f, 1.6f, 0.95f, 1.6f},
        {"Folded Steel", "Folded", "Drawn out and folded over and over until the grain runs true. A keener, stronger edge.",
         1, 1, 1.25f, 4, 0, 1.0f, 1.2f, 0.85f, 1.5f},
        {"Pattern Welding", "Pattern-Welded", "Rods of hard and soft metal twisted and forge-welded. Room for one more property.",
         2, 1, 1.35f, 4, 1, 1.15f, 1.3f, 0.80f, 1.4f},
        {"Rune Forging", "Rune-Forged", "The mana stones are hammered into the steel itself, not set in it. Stones count for half again as much.",
         3, 1, 1.50f, 5, 1, 1.5f, 1.4f, 0.72f, 1.3f},
        {"Heart Forging", "Heart-Forged", "Worked at a Heart's own heat. Few smiths live to learn it.",
         4, 1, 1.80f, 5, 2, 2.0f, 1.6f, 0.65f, 1.2f},
    };
    return k;
}

struct Blueprint {
    const char* name;
    Slot slot;
    WeaponType type;
    int metal;          // metal bars it takes (armour: at medium weight)
    float damage;       // base damage per point of the metal's damage
    float block;        // base block chance (shields)
    float defence = 0;  // armour: base Defence per point of the metal's defence
    WeaponKind kind = WeaponKind::NONE;   // the moveset it fights with (NONE: from the type)
    const char* group = "";               // the forge screen's row
    bool armour() const { return defence > 0; }
};

// Armour weight: Light / Medium / Heavy (ArmorClass, and ArmorSystem's
// profiles on top). Heavier takes more metal and gives more Defence.
inline const char* weightName(int w) { static const char* k[] = {"Light", "Medium", "Heavy"}; return k[std::clamp(w, 0, 2)]; }
inline float weightDefence(int w) { static const float k[] = {0.6f, 1.0f, 1.6f}; return k[std::clamp(w, 0, 2)]; }
inline int weightBars(int w) { static const int k[] = {-1, 0, 2}; return k[std::clamp(w, 0, 2)]; }

inline const std::vector<Blueprint>& blueprints() {
    // Appended, never reordered (the screen picks by index). Every weapon a
    // fighting style is built for can be forged: mine the ore, learn the style.
    // Names carry the word a style reads ("Pollaxe", "Buckler", "Focus"...).
    using K = WeaponKind;
    static const std::vector<Blueprint> k = {
        {"Sword", Slot::HAND_R, WeaponType::ONE_HANDED, 3, 1.00f, 0.0f, 0, K::SWORD, "Blades"},
        {"Greatsword", Slot::HAND_R, WeaponType::TWO_HANDED, 5, 1.50f, 0.0f, 0, K::GREATSWORD, "Blades"},
        {"Crossbow", Slot::HAND_R, WeaponType::RANGED, 4, 1.15f, 0.0f, 0, K::BOW, "Ranged and fist"},
        {"Shield", Slot::HAND_L, WeaponType::NONE, 4, 0.0f, 0.06f, 0, K::SHIELD, "Shields"},
        {"Helm", Slot::HEAD, WeaponType::NONE, 3, 0.0f, 0.0f, 0.8f, K::NONE, "Armour"},
        {"Cuirass", Slot::TORSO, WeaponType::NONE, 6, 0.0f, 0.0f, 1.6f, K::NONE, "Armour"},
        {"Bracers", Slot::FOREARM_R, WeaponType::NONE, 3, 0.0f, 0.0f, 0.6f, K::NONE, "Armour"},
        {"Greaves", Slot::LEG_L, WeaponType::NONE, 4, 0.0f, 0.0f, 1.0f, K::NONE, "Armour"},
        {"Boots", Slot::FOOT_R, WeaponType::NONE, 3, 0.0f, 0.0f, 0.6f, K::NONE, "Armour"},
        // The other movesets (docs/weapon_styles/).
        {"Longsword", Slot::HAND_R, WeaponType::TWO_HANDED, 4, 1.35f, 0.0f, 0, K::LONGSWORD, "Blades"},
        {"Katana", Slot::HAND_R, WeaponType::TWO_HANDED, 4, 1.35f, 0.0f, 0, K::KATANA, "Blades"},
        {"Twin Blades", Slot::HAND_R, WeaponType::ONE_HANDED, 4, 1.10f, 0.0f, 0, K::TWIN_BLADES, "Blades"},
        {"Fighting Knife", Slot::HAND_R, WeaponType::ONE_HANDED, 1, 0.75f, 0.0f, 0, K::DAGGERS, "Blades"},
        {"Spear", Slot::HAND_R, WeaponType::TWO_HANDED, 3, 1.25f, 0.0f, 0, K::SPEAR, "Hafted"},
        {"Shod Staff", Slot::HAND_R, WeaponType::TWO_HANDED, 2, 1.10f, 0.0f, 0, K::STAFF, "Hafted"},
        {"Dane Axe", Slot::HAND_R, WeaponType::TWO_HANDED, 5, 1.50f, 0.0f, 0, K::AXE, "Hafted"},
        {"Bearded Axe", Slot::HAND_R, WeaponType::ONE_HANDED, 3, 1.05f, 0.0f, 0, K::AXE, "Hafted"},
        {"Flanged Mace", Slot::HAND_R, WeaponType::ONE_HANDED, 3, 1.05f, 0.0f, 0, K::MACE, "Hafted"},
        {"Pollaxe", Slot::HAND_R, WeaponType::TWO_HANDED, 5, 1.40f, 0.0f, 0, K::MACE, "Hafted"},
        {"Great Hammer", Slot::HAND_R, WeaponType::TWO_HANDED, 6, 1.60f, 0.0f, 0, K::MACE, "Hafted"},
        {"Longbow", Slot::HAND_R, WeaponType::RANGED, 3, 1.15f, 0.0f, 0, K::BOW, "Ranged and fist"},
        {"Chakram", Slot::HAND_R, WeaponType::ONE_HANDED, 2, 0.90f, 0.0f, 0, K::CHAKRAM, "Ranged and fist"},
        {"Caestus", Slot::HAND_R, WeaponType::ONE_HANDED, 2, 0.80f, 0.0f, 0, K::FIST, "Ranged and fist"},
        {"Focus Gauntlets", Slot::HAND_R, WeaponType::ONE_HANDED, 3, 0.70f, 0.0f, 0, K::FIST, "Ranged and fist"},
        {"Buckler", Slot::HAND_L, WeaponType::NONE, 2, 0.0f, 0.04f, 0, K::SHIELD, "Shields"},
        {"Scutum", Slot::HAND_L, WeaponType::NONE, 6, 0.0f, 0.09f, 0, K::SHIELD, "Shields"},
    };
    return k;
}

// The properties a smith can work in (only ones the character sheet uses).
enum Property { ATTACK, INTELLIGENCE, CONSTITUTION, BLOCK, DURABILITY, CRITICAL, kPropertyCount };
inline const char* propertyName(int p) {
    static const char* k[] = {"Attack", "Intelligence", "Constitution", "Block", "Durability", "Critical"};
    return p >= 0 && p < kPropertyCount ? k[p] : "";
}

// Smithing as a single number: levels across the six Blacksmith ranks, less
// the free ones everyone starts with (so a new character is 1, a Legendary
// smith 100).
struct Smith {
    int level = 1;
    int rank = 0;                  // the Blacksmith rank held: 0 Novice .. 5 Legendary
    int luck = 0;
    std::vector<int> nodeLevels;   // per kSmithingTree node
    // From the Blacksmith tree's perks (SmithPerks.h):
    float spot = 1.0f, cool = 1.0f;   // on the anvil's hot spot and how long it stays hot
    float critMult = 1.0f;            // on the chance of a flawed piece
    bool salvage = false;             // a flawed piece gives half its bars back
    float forgeBonus = 0.0f;          // a better forge (Town::forgeChanceBonus): Luck's chance up, flawed pieces rarer
    float rangeMult = 1.0f;           // Fine Work: on the top of every range
    float luckBonus = 0.0f;           // Lucky Hammer: on Luck's chance by hand
    float durabilityMult = 1.0f;      // Deep Quench
    float goldMult = 1.0f;            // Thrift
    // The smith's body and forge, at the anvil by hand (anvil() below):
    int strength = 0;                 // Attribute::ATTACK (shown as Strength)
    int dexterity = 0;
    int forgeLevel = 0;               // the settlement's forge (BLACKSMITH level; 0 none built)
};

inline bool unlocked(const Technique& t, const Smith& s) {
    if (s.rank != t.needRank) return s.rank > t.needRank;
    return t.needRank < (int) s.nodeLevels.size() && s.nodeLevels[t.needRank] >= t.needLevel;
}
inline bool canWork(const Smith& s, int metal) { return Tempering::canWorkMetal((MetalType) metal, s.rank); }

// How many properties: 1, a second at Smithing 8, a third at 25, plus the technique's.
inline int maxProperties(const Smith& s, const Technique& t) {
    return std::min(4, 1 + (s.level >= 8) + (s.level >= 25) + t.extraProperties);
}
inline int maxStones(const Smith& s) { return std::min(5, 1 + s.level / 10); }

// The range a stat can land in, for these choices.
struct Range { std::string name; float lo, hi; int prop; };   // prop -1: the base stat

struct Plan {
    int technique = 0, blueprint = 0, metal = 0, stone = 0, stones = 1, weight = 1;
    int bars() const;
    std::vector<int> properties;
};

inline float smithLow(const Smith& s) { return 0.55f + std::min(s.level, 80) * 0.005f; }     // 0.55 .. 0.95
inline float smithHigh(const Smith& s) { return 1.00f + std::min(s.level, 80) * 0.0125f; }   // 1.0 .. 2.0

constexpr float kCritForged = 0.20f;   // the most critical chance a piece's range reaches (Luck may pass it, as any stat's)
inline std::vector<Range> ranges(const Smith& s, const Plan& p) {
    const auto& t = techniques()[p.technique];
    const auto& b = blueprints()[p.blueprint];
    MetalProperties m = Materials::getProperties((MetalType) p.metal);
    float stones = 1.0f + p.stones * (0.10f + 0.10f * p.stone) * t.stonePower;
    float metalMult = m.baseDamage / 10.0f;   // iron 1 .. adamantium 40
    float lo = smithLow(s), hi = smithHigh(s) * s.rangeMult;
    std::vector<Range> out;
    if (b.armour()) {
        float base = m.baseDefense * b.defence * weightDefence(p.weight) * t.power * stones;
        out.push_back({"Defence", base * lo, base * hi, -3});
    } else if (b.damage > 0) {
        float base = m.baseDamage * b.damage * t.power * stones;
        out.push_back({"Damage", base * lo, base * hi, -1});
    } else {
        float base = std::min(0.30f, b.block * t.power * (1.0f + 0.25f * p.metal)) * stones;
        out.push_back({"Block", base * lo, base * hi, -2});
    }
    for (int prop : p.properties) {
        float v = 0;
        switch (prop) {
            case ATTACK:       v = 4.0f * metalMult; break;
            case INTELLIGENCE: v = 4.0f * metalMult; break;
            case CONSTITUTION: v = 4.0f * metalMult; break;
            case BLOCK:        v = 0.03f * (1.0f + 0.5f * p.metal); break;
            case DURABILITY:   v = 40.0f * (1.0f + 0.5f * p.metal); break;
            case CRITICAL:     v = 0.012f * (1.0f + 0.3f * p.metal); break;
        }
        v *= stones * t.power;
        if (prop == CRITICAL) v = std::min(v, kCritForged / hi);   // (a piece never forges past it)
        out.push_back({propertyName(prop), v * lo, v * hi, prop});
    }
    return out;
}

// Chance (0..1) that Luck carries one stat past its range, given how well
// the anvil went (accuracy 0..1). Skipping the anvil: none.
inline float overChance(const Smith& s, float accuracy) {
    return std::min(0.7f, std::min(0.5f, s.luck * 0.025f + 0.02f) + s.forgeBonus + s.luckBonus) * accuracy * accuracy;
}

// Chance (0..1) the piece comes out flawed. accuracy < 0: auto forged, and
// it goes by the metal against the smith's rank. By hand it's the blows:
// under 35% of perfect, or under 50% in a metal the smith is reaching for.
constexpr float kFlawAccuracy = 0.35f;
inline float flawChance(const Smith& s, float accuracy, int metal) {
    int gap = Tempering::metalGap((MetalType) metal, s.rank);
    float poor = kFlawAccuracy + (gap >= 1 ? 0.15f : 0.0f);
    float c = accuracy < 0.0f ? Tempering::critBase(gap)
            : accuracy < poor ? 0.8f * (poor - accuracy) / poor : 0.0f;
    return c * s.critMult * std::max(0.2f, 1.0f - 4.0f * s.forgeBonus);   // the best forge: flawed pieces 4 in 10 rarer
}

// --- The anvil by hand ------------------------------------------------------
// What ForgeAnvilView plays by. The piece needs an amount of WORK: the
// technique's blows, more for harder metal (iron 1x .. mithril 2x). Each blow
// does work by Strength and by how good it was, so strong arms finish in
// fewer blows: never fewer than the technique's less two (and never under 2),
// never more than twice its blows and two. Smithing widens the hot spot (up
// to +35% at 100, on top of the Blacksmith perks); Dexterity forgives a blow
// off the heart: the score falls away more gently past the GREAT zone (its
// edge up to 60% further out) and a tapped miss still counts for something
// (up to 20%; letting the spot go cold is still nothing). The bar's HEAT carries from
// blow to blow: out of the fire at a yellow-orange, a little cooler with every
// blow; under the working band a blow is weaker (and risks a crack, through
// the flaw rule). Hold the bar in the fire to bring it back; left at white
// too long it burns, and the burn costs the whole piece. The settlement's
// forge level heats it faster and gives longer at white before the burn.
struct Anvil {
    int strikes = 3;          // the technique's blows (what an average smith takes on iron)
    float work = 2.4f;        // the work the piece needs
    float perBlow = 1.0f;     // Strength: the work of a perfect blow
    int minBlows = 2, maxBlows = 8;
    float spot = 1.0f;        // the hot spot's size (perks and Smithing in it)
    float soften = 1.0f;      // Dexterity: how much further out a blow still scores (past the GREAT zone)
    float floor = 0.0f;       // Dexterity: the least a tapped blow scores
    float cool = 1.7f;        // seconds the hot spot stays hot
    float heatRate = 0.30f;   // heat per second in the fire (heat 0 black .. 1 white)
    float burnGrace = 0.35f;  // seconds at white before it burns
    float coolPerBlow = 0.11f;
};
constexpr float kWorkPerStrike = 0.8f;       // work a technique's blow stands for
constexpr float kHeatOut = 0.85f;            // the bar's heat out of the fire
constexpr float kHeatLow = 0.55f;            // the working band: from here...
constexpr float kHeatHigh = 0.92f;           // ...to here; above, white (burning in the fire)
constexpr float kBurnCost = 0.88f;           // each burn: every blow's worth times this
inline float strengthWork(int str) { float s = (float) std::max(0, str); return 1.0f + 1.2f * s / (s + 60.0f); }   // 1 .. 2.2
inline float smithingReach(int level) { return 1.0f + 0.35f * std::clamp(level, 0, 100) / 100.0f; }                  // 1 .. 1.35
inline float dexteritySoften(int dex) { float d = (float) std::max(0, dex); return 1.0f + 0.6f * d / (d + 50.0f); }  // 1 .. 1.6
inline float dexterityFloor(int dex) { float d = (float) std::max(0, dex); return 0.2f * d / (d + 50.0f); }          // 0 .. 0.2
inline float metalWork(int metal) { return 1.0f + 0.2f * std::max(0, metal); }
// The work one blow does (accuracy 0..1; a miss does none).
inline float blowWork(float perBlow, float accuracy) { return accuracy > 0.0f ? perBlow * (0.35f + 0.65f * std::min(1.0f, accuracy)) : 0.0f; }
// How much a blow counts for at the bar's heat: full in the band, down to 45% at a dull red.
inline float heatWorth(float heat) { return heat >= kHeatLow ? 1.0f : 0.45f + 0.55f * std::clamp((heat - 0.3f) / (kHeatLow - 0.3f), 0.0f, 1.0f); }
inline int forgeHeatLevel(const Smith& s) { return std::clamp(s.forgeLevel, 1, 5); }   // no forge built: a level 1 hearth

inline Anvil anvil(const Smith& s, const Technique& t, int metal) {
    Anvil a;
    a.strikes = t.strikes;
    a.work = t.strikes * metalWork(metal) * kWorkPerStrike;
    a.perBlow = strengthWork(s.strength);
    a.minBlows = std::max(2, t.strikes - 2);
    a.maxBlows = t.strikes * 2 + 2;
    a.spot = t.spot * s.spot * smithingReach(s.level);
    a.soften = dexteritySoften(s.dexterity);
    a.floor = dexterityFloor(s.dexterity);
    a.cool = t.cool * s.cool;
    int f = forgeHeatLevel(s);
    a.heatRate = 0.30f + 0.10f * (f - 1);    // a cooled bar back to working heat in ~1.5 s at 1, ~0.6 s at 5
    a.burnGrace = 0.35f + 0.15f * (f - 1);   // 0.35 s at white at 1 .. 0.95 s at 5
    return a;
}
// About how many blows the piece takes, at 75% blows in the working heat.
inline int typicalBlows(const Anvil& a) {
    return std::clamp((int) std::ceil(a.work / blowWork(a.perBlow, 0.75f) - 0.001f), a.minBlows, a.maxBlows);
}
// The anvil's settings as a row for Kotlin (ForgeAnvilView.Spec.parse).
inline std::string anvilRow(const Anvil& a, const Smith& s) {
    char b[256];
    snprintf(b, sizeof b, "A|%d|%.3f|%.3f|%d|%d|%.3f|%.3f|%.3f|%.3f|%.3f|%d|%d|%d|%d|%.3f|%.3f|%.3f", a.strikes, a.work, a.perBlow, a.minBlows,
             a.maxBlows, a.spot, a.cool, a.heatRate, a.burnGrace, a.coolPerBlow, s.strength, s.dexterity, forgeHeatLevel(s),
             typicalBlows(a), smithingReach(s.level), a.soften, a.floor);
    return b;
}

inline int goldCost(const Plan& p) { return 40 * (p.metal + 1) * (1 + p.technique); }
inline int goldCost(const Smith& s, const Plan& p) { return std::max(1, (int) (goldCost(p) * s.goldMult)); }

inline float rnd() { return (float) rand() / (float) RAND_MAX; }

struct Rolled { std::string name; float lo, hi, value; bool over; };
struct Result {
    std::shared_ptr<Item> item;
    std::vector<Rolled> stats;
    float accuracy = 0;   // -1 skipped
    float xp = 0;
    bool flawed = false;  // a critical fail: every stat under its range
    int barsBack = 0;     // Salvage
};

// Makes the item. strikes: each blow's accuracy 0..1 from the anvil; empty = skipped.
inline Result forge(const Smith& s, const Plan& p, const std::vector<float>& strikes) {
    Result r;
    const auto& t = techniques()[p.technique];
    const auto& b = blueprints()[p.blueprint];
    bool played = !strikes.empty();
    float acc = 0;
    for (float a : strikes) acc += std::clamp(a, 0.0f, 1.0f);
    if (played) acc /= strikes.size();
    bool flawless = played && std::all_of(strikes.begin(), strikes.end(), [](float a) { return a >= 0.92f; });
    r.accuracy = played ? acc : -1.0f;
    r.flawed = rnd() < flawChance(s, r.accuracy, p.metal);
    if (r.flawed && s.salvage) r.barsBack = p.bars() / 2;

    auto land = [&](float lo, float hi, Rolled& out) {
        float q;
        if (r.flawed) { out.value = lo * (0.6f + 0.25f * rnd()); out.over = false; return; }
        if (!played) q = 0.35f + 0.30f * rnd() + std::min(s.level, 40) * 0.00125f;    // steady work: the middle
        else {
            q = acc + (rnd() - 0.5f) * 0.35f * (1.0f - acc);
            if (flawless && rnd() < 0.5f) q = 1.0f;
        }
        q = std::clamp(q, 0.0f, 1.0f);
        out.value = lo + (hi - lo) * q;
        out.over = false;
        if (played && rnd() < overChance(s, acc)) {   // Luck: past the smith's limit
            out.value = hi * (1.05f + std::min(0.45f, 0.012f * s.luck * (0.5f + rnd())));
            out.over = true;
        }
    };

    MetalProperties m = Materials::getProperties((MetalType) p.metal);
    int rank = p.metal >= (int) MetalType::MITHRIL ? 4 : p.metal >= (int) MetalType::ADAMANTIUM ? 3 : p.metal >= (int) MetalType::TITANIUM ? 2 : p.metal >= (int) MetalType::ORICHALCUM ? 1 : 0;
    // (Adamantium starts at Unique and mithril at Legendary: Epic is titanium struck well, or the middle techniques.)
    if (rank >= 3) rank++;
    rank = std::max(rank, p.technique / 2 + (p.technique / 2 >= 4));
    if (played && acc >= 0.85f) rank++;
    rank = std::min(rank, (int) EquipmentRank::LEGENDARY);
    if (r.flawed) rank = 0;

    std::string name;
    if (r.flawed) name += "Flawed ";
    else if (played && acc >= 0.9f) name += "Masterwork ";
    if (b.armour()) name += std::string(weightName(p.weight)) + " ";
    if (t.adjective[0]) name += std::string(t.adjective) + " ";
    name += m.name + " " + b.name;
    auto item = std::make_shared<Item>(name, b.slot, (EquipmentRank) rank);
    item->setWeaponType(b.type);
    if (b.kind != WeaponKind::NONE) item->setWeaponKind(b.kind);
    if (b.armour()) item->setArmorClass((ArmorClass) (1 + std::clamp(p.weight, 0, 2)));   // LIGHT, MEDIUM, HEAVY
    auto& st = item->getStats();
    st.uniqueness = std::min(1.0f, m.uniquenessBonus + 0.05f * p.technique + (played ? 0.1f * acc : 0.0f));
    st.maxDurability = 100.0f * t.durability * (r.flawed ? 0.6f : 1.0f) * s.durabilityMult;

    for (const auto& rg : ranges(s, p)) {
        Rolled out{rg.name, rg.lo, rg.hi, 0, false};
        land(rg.lo, rg.hi, out);
        switch (rg.prop) {
            case -1: st.rawDamage = out.value; break;
            case -2: st.blockChanceBonus = std::min(0.5f, out.value); break;
            case -3: st.defense = out.value; break;
            case ATTACK: st.attack += out.value; break;
            case INTELLIGENCE: st.intelligence += out.value; break;
            case CONSTITUTION: st.constitution += out.value; break;
            case BLOCK: st.blockChanceBonus = std::min(0.5f, st.blockChanceBonus + out.value); break;
            case DURABILITY: st.maxDurability += out.value; break;
            case CRITICAL: out.value = std::min(out.value, Item::critCap(false)); st.critChance += out.value; break;
        }
        r.stats.push_back(out);
    }
    st.durability = st.maxDurability;
    // The stones go into the sockets (what's left over is in the steel).
    std::string stoneName = p.stone == (int) ManaStoneRank::LEGENDARY ? "Legendary Stone" : "Common Stone";
    for (int i = 0; i < p.stones && i < (int) item->getSockets().size(); i++) item->getSockets()[i] = stoneName;
    for (int prop : p.properties) item->addMagicAttribute(std::string("Forged ") + propertyName(prop));
    // Legendary (docs/LEGENDARIES.md): the weapon carries its kind's move-changing effect, and its name.
    if (rank >= (int) EquipmentRank::LEGENDARY && !b.armour())
        if (Legend::Id lg = Legend::forKind(b.kind); lg != Legend::NONE) {
            item->setLegend(lg);
            item->setName(std::string(Legend::def(lg).name) + " (" + m.name + " " + b.name + ")");
        }

    r.item = item;
    // Mastering Smithing takes 57,000 XP (99 levels: 500 each to level 20 of a
    // rank, 1,000 after). Sized so crafting alone masters it in about 800
    // pieces forged by hand (40 days at 20 a day, blows around 75%, the
    // techniques learned along the way). Auto forging teaches a quarter as much.
    r.xp = played ? 18.0f + 56.0f * acc + 5.0f * p.technique : 15.0f + 2.0f * p.technique;
    return r;
}

inline int Plan::bars() const {
    const auto& b = blueprints()[blueprint];
    return std::max(1, b.metal + (b.armour() ? weightBars(weight) : 0));
}

} // namespace ForgeCraft

#endif //RIFTS_FORGECRAFT_H
