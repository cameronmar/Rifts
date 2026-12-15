#ifndef RIFTS_SHOPSYSTEM_H
#define RIFTS_SHOPSYSTEM_H

#include <vector>
#include <string>
#include <memory>
#include <algorithm>
#include "Item.h"
#include "Character.h"
#include "ManagementSystem.h"
#include "SmithingSystem.h"
#include "Materials.h"

// Rank benefits (user design, 2026-10-28):
//  - Your order's QUARTERMASTER stocks better goods the higher you rank
//    (the metal and mana-stone tier of everything it sells climbs with
//    rank) and gives a growing discount.
//  - MARKET traders outside your order don't care about your rank in it:
//    their discount comes from ranks held in OTHER orders, and it stacks
//    across them - the payoff of becoming a true multi-order character.
// All numbers are placeholders until balance.
enum class ShopKind { QUARTERMASTER, MARKET };

struct ShopItem {
    enum class Grant { RESTORE, STONE, METAL, MAP, ARMOUR, WEAPON };
    std::string name;
    int basePrice;
    MilitaryRank minRank;          // locked (shown as a preview) below this
    Grant grant;
    std::string desc;
    // What it grants
    ManaStoneRank stone = ManaStoneRank::COMMON;
    MetalType metal = MetalType::IRON;
    Slot slot = Slot::TORSO;
    ArmorClass armorClass = ArmorClass::NONE;
    WeaponType weapon = WeaponType::NONE;
};

class ShopSystem {
public:
    // Quality tier your rank opens at the quartermaster.
    static MetalType metalForRank(MilitaryRank r) {
        static const MetalType k[] = {MetalType::IRON, MetalType::IRON, MetalType::STEEL, MetalType::STEEL,
                                      MetalType::ORICHALCUM, MetalType::TITANIUM, MetalType::ADAMANTIUM};
        return k[std::clamp((int)r, 0, 6)];
    }
    static ManaStoneRank stoneForRank(MilitaryRank r) {
        if (r >= MilitaryRank::GENERAL) return ManaStoneRank::LEGENDARY;
        if (r >= MilitaryRank::MAJOR) return ManaStoneRank::RARE;
        if (r >= MilitaryRank::LIEUTENANT) return ManaStoneRank::UNCOMMON;
        return ManaStoneRank::COMMON;
    }
    // Crafting options: the forge works a metal once your rank allows it.
    static MilitaryRank rankToForge(MetalType m) {
        switch (m) {
            case MetalType::ORICHALCUM: return MilitaryRank::LIEUTENANT;
            case MetalType::TITANIUM:   return MilitaryRank::MAJOR;
            case MetalType::ADAMANTIUM: return MilitaryRank::GENERAL;
            case MetalType::MITHRIL:    return MilitaryRank::GENERAL;
            default:                    return MilitaryRank::CORPORAL;
        }
    }

    static float quartermasterDiscount(const Character& c) {
        return ManagementSystem::getShopDiscount(c.getRank());   // 5% per rank
    }
    // 3% per rank step held in each other order, stacking, capped at 40%.
    static float marketDiscount(const Character& c) {
        int steps = 0;
        for (Order o : {Order::SENTINEL, Order::WARDEN, Order::TEMPLAR})
            if (o != c.getOrder() && c.getOtherOrderRank(o) >= 0) steps += c.getOtherOrderRank(o) + 1;
        return std::min(0.40f, steps * 0.03f);
    }

    static std::vector<ShopItem> stock(ShopKind kind, const Character& c) {
        std::vector<ShopItem> s;
        if (kind == ShopKind::QUARTERMASTER) {
            MilitaryRank rank = c.getRank();
            s.push_back(healing());
            addTier(s, c.getOrder(), rank);
            // A locked preview of the next rank that improves the stock.
            for (int r = (int)rank + 1; r <= (int)MilitaryRank::GENERAL; ++r) {
                auto next = (MilitaryRank)r;
                bool stone = stoneForRank(next) != stoneForRank(rank), metal = metalForRank(next) != metalForRank(rank);
                if (!stone && !metal) continue;
                if (stone) s.push_back(stoneItem(stoneForRank(next), next));
                if (metal) {
                    MetalType m = metalForRank(next);
                    s.push_back(metalItem(m, next));
                    s.push_back(weaponItem(c.getOrder(), m, next));
                    s.push_back(armourPiece(c.getOrder(), 1, m, next));   // the chest as a taste
                }
                break;
            }
        } else {
            s.push_back(healing());
            s.push_back(stoneItem(ManaStoneRank::COMMON, MilitaryRank::CORPORAL));
            s.push_back(metalItem(MetalType::IRON, MilitaryRank::CORPORAL));
            s.push_back(metalItem(MetalType::STEEL, MilitaryRank::CORPORAL));
            s.push_back({"Zone Map (Reveal)", 1000, MilitaryRank::CORPORAL, ShopItem::Grant::MAP,
                         "Reveals the whole zone on your map."});
            // Other ways to fight: each weapon type has its own moveset.
            ShopItem gs{"Steel Greatsword", 900, MilitaryRank::CORPORAL, ShopItem::Grant::WEAPON,
                        "Two-handed: slow, heavy blows."};
            gs.metal = MetalType::STEEL; gs.weapon = WeaponType::TWO_HANDED; s.push_back(gs);
            ShopItem bow{"Hunter's Longbow", 900, MilitaryRank::CORPORAL, ShopItem::Grant::WEAPON,
                         "Ranged: loose arrows from afar."};
            bow.metal = MetalType::STEEL; bow.weapon = WeaponType::RANGED; s.push_back(bow);
            // Traders carry every order's style in plain iron - anyone may
            // wear any armour, the order's quartermaster just does it better.
            for (Order o : {Order::SENTINEL, Order::WARDEN, Order::TEMPLAR})
                if (o != c.getOrder())
                    for (int p = 0; p < 6; ++p) s.push_back(armourPiece(o, p, MetalType::IRON, MilitaryRank::CORPORAL));
        }
        return s;
    }

    static int price(ShopKind kind, const ShopItem& item, const Character& c) {
        float d = kind == ShopKind::QUARTERMASTER ? quartermasterDiscount(c) : marketDiscount(c);
        // The market answers to whoever holds the zone (DIALOGUE_AND_STANDING §4); the
        // quartermaster is the resistance's own.
        Standing::Band band = c.zoneFactionBand();
        float f = kind == ShopKind::MARKET && band != Standing::Band::Hated ? Standing::priceFactor(band) : 1.0f;   // Red: barred (buy)
        return std::max(1, (int)(item.basePrice * (1.0f - d) * f * c.perks().buyMult()));   // Appraisal's Haggle
    }

    // The piece a row sells, as it goes in the pack (null: not gear). Also what the shop's comparison reads.
    static std::shared_ptr<Item> makeGear(const ShopItem& item) {
        if (item.grant == ShopItem::Grant::WEAPON)
            return SmithingSystem::createGear(item.name, Slot::HAND_R, item.metal, 1, stoneForMetal(item.metal), item.weapon);
        if (item.grant != ShopItem::Grant::ARMOUR) return nullptr;
        auto it = SmithingSystem::createGear(item.name, item.slot, item.metal, 1, stoneForMetal(item.metal));
        it->setArmorClass(item.armorClass);
        return it;
    }

    enum class BuyResult { OK, NO_GOLD, LOCKED, BAD_INDEX };
    static BuyResult buy(ShopKind kind, int index, Character& c) {
        auto s = stock(kind, c);
        if (index < 0 || index >= (int)s.size()) return BuyResult::BAD_INDEX;
        const auto& item = s[index];
        if (c.getRank() < item.minRank && kind == ShopKind::QUARTERMASTER) return BuyResult::LOCKED;
        if (kind == ShopKind::MARKET && c.zoneFactionBand() == Standing::Band::Hated) return BuyResult::LOCKED;   // barred (§4 Red)
        if (!c.spendGold(price(kind, item, c), "shop")) return BuyResult::NO_GOLD;
        switch (item.grant) {
            case ShopItem::Grant::RESTORE: c.restoreAll(); break;
            case ShopItem::Grant::STONE:   c.grantManaStone(item.stone, 1); break;
            case ShopItem::Grant::METAL:   c.addMetal(item.metal, 1); break;
            case ShopItem::Grant::MAP:     c.getMap().revealAll(); break;
            case ShopItem::Grant::ARMOUR:
            case ShopItem::Grant::WEAPON:  c.addItemToInventory(makeGear(item)); break;
        }
        return BuyResult::OK;
    }

private:
    static ShopItem healing() {
        return {"Healing Draught", 50, MilitaryRank::CORPORAL, ShopItem::Grant::RESTORE, "Restores health, mana and stamina."};
    }
    static int metalMult(MetalType m) {
        static const int k[] = {1, 3, 8, 20, 60, 150};   // iron .. mithril
        return k[std::clamp((int)m, 0, 5)];
    }
    static ManaStoneRank stoneForMetal(MetalType m) {
        static const ManaStoneRank k[] = {ManaStoneRank::COMMON, ManaStoneRank::COMMON, ManaStoneRank::UNCOMMON,
                                          ManaStoneRank::RARE, ManaStoneRank::LEGENDARY};
        return k[std::clamp((int)m, 0, 4)];
    }
    static ShopItem stoneItem(ManaStoneRank r, MilitaryRank minRank) {
        static const char* kNames[] = {"Common", "Uncommon", "Rare", "Legendary"};
        static const int kPrice[] = {200, 800, 3000, 12000};
        ShopItem it{std::string("Mana Stone (") + kNames[(int)r] + ")", kPrice[(int)r], minRank,
                    ShopItem::Grant::STONE, "Socket, forge and reroll material."};
        it.stone = r;
        return it;
    }
    static ShopItem metalItem(MetalType m, MilitaryRank minRank) {
        ShopItem it{Materials::getProperties(m).name + " Ingot", 150 * metalMult(m), minRank, ShopItem::Grant::METAL,
                    "Forging metal."};
        it.metal = m;
        return it;
    }
public:
    // Six pieces per order, in its favoured armour class (also a new
    // character's starting armour, see Character::grantOrderSet).
    static ShopItem armourPiece(Order o, int piece, MetalType m, MilitaryRank minRank) {
        static const Slot kSlots[] = {Slot::CLOAK, Slot::TORSO, Slot::FOREARM_L, Slot::FOREARM_R, Slot::LEG_L, Slot::FOOT_R};
        static const char* kNames[3][6] = {
            {"Sentinel Mantle", "Sentinel Coat", "Sentinel Vambrace (Left)", "Sentinel Vambrace (Right)", "Sentinel Leggings", "Sentinel Boots"},
            {"Warden Hooded Cloak", "Warden Cuirass", "Warden Bracer (Left)", "Warden Bracer (Right)", "Warden Leggings", "Warden Boots"},
            {"Templar Tabard", "Templar Breastplate", "Templar Gauntlet (Left)", "Templar Gauntlet (Right)", "Templar Greaves", "Templar Sabatons"},
        };
        static const ArmorClass kClass[] = {ArmorClass::LIGHT, ArmorClass::MEDIUM, ArmorClass::HEAVY};
        static const char* kClassName[] = {"Light", "Medium", "Heavy"};
        int oi = std::clamp((int)o, 0, 2);
        ShopItem it{Materials::getProperties(m).name + " " + kNames[oi][piece], 120 * metalMult(m), minRank,
                    ShopItem::Grant::ARMOUR, std::string(kClassName[oi]) + " armour, " + Materials::getProperties(m).name + " grade."};
        it.metal = m; it.slot = kSlots[piece]; it.armorClass = kClass[oi];
        return it;
    }
private:
    static ShopItem weaponItem(Order o, MetalType m, MilitaryRank minRank) {
        static const char* kNames[] = {"Sentinel Spellblade", "Warden Blade", "Templar Longsword"};
        int oi = std::clamp((int)o, 0, 2);
        ShopItem it{Materials::getProperties(m).name + " " + kNames[oi], 200 * metalMult(m), minRank, ShopItem::Grant::WEAPON,
                    "One-handed, " + Materials::getProperties(m).name + " grade."};
        it.metal = m; it.weapon = WeaponType::ONE_HANDED;
        return it;
    }
    // Everything the quartermaster sells at your rank's quality tier.
    static void addTier(std::vector<ShopItem>& s, Order o, MilitaryRank rank) {
        MetalType m = metalForRank(rank);
        s.push_back(stoneItem(stoneForRank(rank), rank));
        s.push_back(metalItem(m, rank));
        s.push_back(weaponItem(o, m, rank));
        for (int p = 0; p < 6; ++p) s.push_back(armourPiece(o, p, m, rank));
    }
};

#endif //RIFTS_SHOPSYSTEM_H
