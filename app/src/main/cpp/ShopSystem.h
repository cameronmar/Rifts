#ifndef RIFTS_SHOPSYSTEM_H
#define RIFTS_SHOPSYSTEM_H

#include <vector>
#include <string>
#include <memory>
#include "Item.h"
#include "Character.h"
#include "ManagementSystem.h"

struct ShopItem {
    std::string name;
    int basePrice;
    EquipmentRank minRankRequired;
};

class ShopSystem {
public:
    static std::vector<ShopItem> getMerchantInventory(MilitaryRank playerRank) {
        std::vector<ShopItem> stock = {
            {"Healing Potion", 50, EquipmentRank::STANDARD},
            {"Mana Stone (Common)", 200, EquipmentRank::STANDARD},
            {"Zone Map (Reveal)", 1000, EquipmentRank::STANDARD},
            {"Steel Ingot", 500, EquipmentRank::SPECIAL_LOW}
        };

        if (playerRank >= MilitaryRank::LIEUTENANT) {
            stock.push_back({"Orichalcum Ore", 2000, EquipmentRank::UNIQUE});
        }

        if (playerRank >= MilitaryRank::GENERAL) {
            stock.push_back({"Titanium Plate", 10000, EquipmentRank::LEGENDARY_1});
        }

        return stock;
    }

    static int calculatePrice(int basePrice, MilitaryRank rank) {
        float discount = ManagementSystem::getShopDiscount(rank);
        return (int)(basePrice * (1.0f - discount));
    }
};

#endif //RIFTS_SHOPSYSTEM_H
