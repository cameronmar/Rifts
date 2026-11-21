#ifndef RIFTS_COUNTER_H
#define RIFTS_COUNTER_H

// The smithy's shop counter (CounterScreen.kt): what things are worth across
// it. Buying is the market's stock (ShopSystem.h). Selling pays half a
// thing's worth in gold. Trading uses no gold: the player offers materials
// (bars, coal, mana stones) for other materials or for a piece off the
// shelves. Both sides are turned into their worth in gold, an exchange fee
// goes on what's asked for, and the offer is called fair or not.
//
// Rules and numbers only (placeholders), no Character/JNI.

#include <algorithm>
#include <cmath>
#include "GameEnums.h"
#include "Item.h"

namespace Counter {

constexpr float kSellShare = 0.5f;    // of a thing's worth, paid in gold
constexpr float kGearShare = 0.4f;    // gear sells for a little less: it's used
constexpr float kTradeFee = 0.10f;    // the exchange fee, on the worth of what's asked for
constexpr float kGenerous = 1.25f;    // an offer this far over the asking is pointed out

// --- Goods: what can be traded. Bars are their MetalType (coal too); mana stones follow. ---
constexpr int kStoneBase = 10;        // goods id of a Common stone
constexpr int kStoneGrades = 4;
inline bool isBar(int good) { return good >= 0 && good <= (int) MetalType::COAL; }
inline bool isStone(int good) { return good >= kStoneBase && good < kStoneBase + kStoneGrades; }
inline bool isGood(int good) { return isBar(good) || isStone(good); }

// Worths are the shop's own prices (ShopSystem::metalItem / stoneItem), so
// buying, selling and trading all agree.
inline int barWorth(MetalType m) {
    static const int k[] = {150, 450, 1200, 3000, 9000, 22500, 15};   // iron .. mithril, coal
    int i = (int) m;
    return i >= 0 && i <= (int) MetalType::COAL ? k[i] : 0;
}
inline int stoneWorth(int grade) {
    static const int k[kStoneGrades] = {200, 800, 3000, 12000};
    return k[std::clamp(grade, 0, kStoneGrades - 1)];
}
inline int worth(int good) { return isBar(good) ? barWorth((MetalType) good) : isStone(good) ? stoneWorth(good - kStoneBase) : 0; }

inline const char* goodName(int good) {
    static const char* kBars[] = {"Iron bars", "Steel bars", "Orichalcum bars", "Titanium bars", "Adamantium bars", "Mithril bars", "Coal"};
    static const char* kStones[] = {"Common stones", "Uncommon stones", "Rare stones", "Legendary stones"};
    return isBar(good) ? kBars[good] : isStone(good) ? kStones[good - kStoneBase] : "";
}
// The picture (assets/ui/icons, tools/ui/item_icons.py).
inline const char* goodIcon(int good) {
    static const char* kBars[] = {"bar_iron", "bar_steel", "bar_orichalcum", "bar_titanium", "bar_adamantium", "bar_mithril", "coal"};
    static const char* kStones[] = {"stone_common", "stone_uncommon", "stone_rare", "stone_legendary"};
    return isBar(good) ? kBars[good] : isStone(good) ? kStones[good - kStoneBase] : "";
}

inline int sellPrice(int good) { return std::max(1, (int) (worth(good) * kSellShare)); }

// What a piece of gear is worth: its stats and its grade, on the shop's
// scale (a steel greatsword comes to about its 900).
inline int gearWorth(const Item& item) {
    ItemStats s = const_cast<Item&>(item).getStats();
    float v = 30.0f + s.rawDamage * 30.0f + s.defense * 60.0f + (s.attack + s.intelligence + s.constitution) * 25.0f
            + s.blockChanceBonus * 3000.0f + (int) item.getRank() * 150.0f;
    return std::max(1, (int) v);
}
inline int gearSellPrice(const Item& item) { return std::max(1, (int) (gearWorth(item) * kGearShare)); }

// A trade weighed up. `offered` and `asked` are worths in gold.
struct Quote {
    int offered = 0, asked = 0, fee = 0;
    int needed() const { return asked + fee; }
    bool fair() const { return asked > 0 && offered >= needed(); }
    bool generous() const { return fair() && offered > (int) (needed() * kGenerous); }
    int shortBy() const { return std::max(0, needed() - offered); }
    int over() const { return std::max(0, offered - needed()); }
};
inline Quote quote(int offeredWorth, int askedWorth) {
    Quote q;
    q.offered = std::max(0, offeredWorth);
    q.asked = std::max(0, askedWorth);
    q.fee = q.asked > 0 ? std::max(1, (int) std::ceil(q.asked * kTradeFee)) : 0;
    return q;
}

} // namespace Counter

#endif //RIFTS_COUNTER_H
