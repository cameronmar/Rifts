#ifndef RIFTS_ALTS_H
#define RIFTS_ALTS_H

// Alts and New Game Plus (docs/TERRITORY_BRIEF.md section 9), the data rules;
// the flow (picking from a character, making the new one) comes later.
// A new character may carry up to carrySlots picks from an existing one:
//   - one item, or
//   - a full armour set (armour pieces of one class, each slot once), or
//   - gold, up to goldPerSlot (one gold pick only).
// Giving is permanent: the giver loses what it gives. Carried gear is scaled to the new character's level and grows back with it
// (Item::carryTo / scaleFor, Character::growCarriedGear). Story, quests,
// territories and research always start fresh: they aren't carried at all.
//
// Data and rules only: no GL, no JNI, no Character.

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "GameConfig.h"
#include "Item.h"

struct CarryPick {
    std::vector<std::shared_ptr<Item>> items;   // one item, or an armour set
    int gold = 0;                               // or gold (and no items)
};

namespace Alts {
    // Why the picks don't fit, or "" if they do.
    inline std::string check(const std::vector<CarryPick>& picks, const GameConfig& cfg) {
        if ((int) picks.size() > cfg.carrySlots) return "Only " + std::to_string(cfg.carrySlots) + " slots can be carried.";
        int goldPicks = 0;
        std::set<const Item*> seen;
        for (const auto& p : picks) {
            if (p.gold != 0) {
                if (!p.items.empty()) return "Gold takes a slot of its own.";
                if (p.gold < 0) return "No negative gold.";
                if (p.gold > cfg.goldPerSlot) return "A slot holds at most " + std::to_string(cfg.goldPerSlot) + " gold.";
                if (++goldPicks > 1) return "Gold can fill only one slot.";
                continue;
            }
            if (p.items.empty()) return "An empty slot.";
            for (const auto& it : p.items) {
                if (!it) return "An empty slot.";
                if (!seen.insert(it.get()).second) return "The same item twice.";
            }
            if (p.items.size() == 1) continue;
            // More than one item: it has to be an armour set.
            ArmorClass cls = p.items[0]->getArmorClass();
            std::set<int> slots;
            for (const auto& it : p.items) {
                if (it->getArmorClass() == ArmorClass::NONE) return "Only armour goes together as a set.";
                if (it->getArmorClass() != cls) return "A set is all one class of armour.";
                if (!slots.insert((int) it->getSlot()).second) return "A set has one piece for each place.";
            }
        }
        return "";
    }

    // What the new character starts with. A permanent transfer (Cameron,
    // 21 Nov 2026): the picked items leave the giver's pack and the gold leaves
    // the giver's purse; nothing is copied. Only pack items can be given (the
    // flow unequips first). Each moved item is scaled from fromLevel (the
    // giver's level) to level. If the picks don't fit, or an item isn't in the
    // pack, or the gold isn't there, nothing moves and `error` says why.
    struct Carried {
        std::vector<std::shared_ptr<Item>> items;
        int gold = 0;
        std::string error;
    };
    inline Carried transfer(const std::vector<CarryPick>& picks, std::vector<std::shared_ptr<Item>>& giverPack, int& giverGold,
                            int fromLevel, int level, const GameConfig& cfg) {
        Carried out;
        out.error = check(picks, cfg);
        if (!out.error.empty()) return out;
        int gold = 0;
        for (const auto& p : picks) {
            gold += p.gold;
            for (const auto& it : p.items) {
                if (std::find(giverPack.begin(), giverPack.end(), it) == giverPack.end()) { out.error = "Only items in the pack can be given."; return out; }
                if (it->giftsLeft() == 0) { out.error = it->getName() + " has been given once already: it's bound."; return out; }
            }
        }
        if (gold > giverGold) { out.error = "Not that much gold."; return out; }
        giverGold -= gold;
        out.gold = gold;
        for (const auto& p : picks)
            for (const auto& it : p.items) {
                giverPack.erase(std::find(giverPack.begin(), giverPack.end(), it));
                if (it->giftsLeft() > 0) it->setGiftsLeft(it->giftsLeft() - 1);   // a dropped legendary: bound from now on
                it->carryTo(fromLevel, level);
                out.items.push_back(it);
            }
        return out;
    }
}

#endif //RIFTS_ALTS_H
