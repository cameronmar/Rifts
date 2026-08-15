#ifndef RIFTS_ITEM_H
#define RIFTS_ITEM_H

#include <string>
#include <vector>
#include <map>
#include "MagicSystem.h"

enum class Slot {
    HEAD, NECKLACE, EARRING_L, EARRING_R, SHOULDER_L, SHOULDER_R,
    TORSO, FOREARM_L, FOREARM_R, HAND_L, HAND_R,
    FINGER_L1, FINGER_L2, FINGER_L3, FINGER_R1, FINGER_R2, FINGER_R3,
    WAIST, LEG_L, LEG_R, SHIN_L, SHIN_R, FOOT_L, FOOT_R
};

struct ItemStats {
    float attack = 0;
    float defense = 0;
    float intelligence = 0;
    float constitution = 0;
    float dexterity = 0;
    float luck = 0;
    float rawDamage = 0;
    float weight = 0;
    float blockChanceBonus = 0;
    float resistBonus = 0;
    float pierce = 0;
    float hitChanceBonus = 0;
    float recoveryMultiplier = 1.0f;
    float uniqueness = 0.1f;
    float lookScore = 0.1f;
};

class Item {
public:
    Item(std::string name, Slot slot, EquipmentRank rank = EquipmentRank::STANDARD)
        : name_(std::move(name)), slot_(slot), rank_(rank) {
        updateSockets();
    }

    void updateSockets() {
        // rank is an enum, we'll cast to int for socket counts
        // Standard = 0, Special_Low = 1, ... Legendary_2 = 5
        maxSockets_ = (int)rank_ + 1;
        while (sockets_.size() < maxSockets_) sockets_.push_back("Empty");
    }

    void setRank(EquipmentRank newRank) {
        rank_ = newRank;
        updateSockets();
    }

    const std::string& getName() const { return name_; }
    Slot getSlot() const { return slot_; }
    EquipmentRank getRank() const { return rank_; }
    ItemStats& getStats() { return stats_; }

    std::vector<std::string>& getSockets() { return sockets_; }
    std::vector<std::string>& getMagicAttributes() { return magicAttributes_; }

    bool addMagicAttribute(const std::string& attr) {
        if (magicAttributes_.size() < 3) {
            magicAttributes_.push_back(attr);
            return true;
        }
        return false;
    }

private:
    std::string name_;
    Slot slot_;
    EquipmentRank rank_;
    ItemStats stats_;
    int maxSockets_;
    std::vector<std::string> sockets_;
    std::vector<std::string> magicAttributes_;
};

#endif //RIFTS_ITEM_H
