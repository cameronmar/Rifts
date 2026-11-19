#ifndef RIFTS_ITEM_H
#define RIFTS_ITEM_H

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <sstream>
#include "MagicSystem.h"

enum class Slot {
    HEAD, NECKLACE, EARRING_L, EARRING_R, SHOULDER_L, SHOULDER_R,
    TORSO, FOREARM_L, FOREARM_R, HAND_L, HAND_R,
    FINGER_L1, FINGER_L2, FINGER_L3, FINGER_R1, FINGER_R2, FINGER_R3,
    WAIST, LEG_L, LEG_R, SHIN_L, SHIN_R, FOOT_L, FOOT_R,
    // Appended, not inserted: saves store slots by number.
    CLOAK
};

// Armour weight class (see ArmorSystem.h); NONE for weapons and jewellery.
enum class ArmorClass { NONE, LIGHT, MEDIUM, HEAVY };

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
    float durability = 100.0f;
    float maxDurability = 100.0f;
};

class Item {
public:
    Item(std::string name, Slot slot, EquipmentRank rank = EquipmentRank::STANDARD)
        : name_(std::move(name)), slot_(slot), rank_(rank), weaponType_(WeaponType::NONE) {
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

    WeaponType getWeaponType() const { return weaponType_; }
    void setWeaponType(WeaponType t) { weaponType_ = t; }
    // Which weapon it is (WeaponKind); one without its own says what its category's usual one is.
    WeaponKind getWeaponKind() const { return weaponKind_ != WeaponKind::NONE ? weaponKind_ : defaultKindOf(weaponType_); }
    void setWeaponKind(WeaponKind k) { weaponKind_ = k; }
    ArmorClass getArmorClass() const { return armorClass_; }
    void setArmorClass(ArmorClass c) { armorClass_ = c; }
    void setName(const std::string& name) { name_ = name; }

    // Forge rank-ups (WeaponTempering.h): which metal the weapon is being
    // ranked up in (0 = steel .. 4 = mithril), its rank there (1..10) and
    // how many attempts at the next rank have failed so far.
    int getTemperTier() const { return temperTier_; }
    int getTemperRank() const { return temperRank_; }
    int getTemperFails() const { return temperFails_; }
    void setTemper(int tier, int rank, int fails) { temperTier_ = tier; temperRank_ = rank; temperFails_ = fails; }

    std::vector<std::string>& getSockets() { return sockets_; }
    std::vector<std::string>& getMagicAttributes() { return magicAttributes_; }

    bool addMagicAttribute(const std::string& attr) {
        if (magicAttributes_.size() < 3) {
            magicAttributes_.push_back(attr);
            return true;
        }
        return false;
    }

    // Flat single-item text form used by Character::saveData()/loadData() to
    // persist equipment_/inventory_ across app restarts (see equipItem/
    // getInventoryItemNames callers). Field separator is '#' and list-of-item
    // separator is ',' - both distinct from the '|' Character::saveData()
    // itself splits on, so an item list can be embedded directly as one of
    // its pipe-delimited fields without collision.
    std::string serialize() const {
        std::stringstream ss;
        ss << name_ << "#" << (int)slot_ << "#" << (int)rank_ << "#" << (int)weaponType_ << "#"
           << stats_.attack << "," << stats_.defense << "," << stats_.intelligence << ","
           << stats_.constitution << "," << stats_.dexterity << "," << stats_.luck << ","
           << stats_.rawDamage << "," << stats_.weight << "," << stats_.blockChanceBonus << ","
           << stats_.resistBonus << "," << stats_.pierce << "," << stats_.hitChanceBonus << ","
           << stats_.recoveryMultiplier << "," << stats_.uniqueness << "," << stats_.lookScore << ","
           << stats_.durability << "," << stats_.maxDurability << "#";
        for (size_t i = 0; i < sockets_.size(); ++i) {
            if (i > 0) ss << ",";
            ss << sockets_[i];
        }
        ss << "#";
        for (size_t i = 0; i < magicAttributes_.size(); ++i) {
            if (i > 0) ss << ",";
            ss << magicAttributes_[i];
        }
        ss << "#" << (int)armorClass_ << "#" << (int)weaponKind_;
        ss << "#" << temperTier_ << "," << temperRank_ << "," << temperFails_;
        return ss.str();
    }

    static std::shared_ptr<Item> deserialize(const std::string& data) {
        std::stringstream ss(data);
        std::string field;
        std::vector<std::string> fields;
        while (std::getline(ss, field, '#')) fields.push_back(field);
        if (fields.size() < 4) return nullptr;

        auto item = std::make_shared<Item>(fields[0], (Slot)std::stoi(fields[1]), (EquipmentRank)std::stoi(fields[2]));
        item->weaponType_ = (WeaponType)std::stoi(fields[3]);

        if (fields.size() > 4) {
            std::stringstream statsStream(fields[4]);
            std::string val;
            float* targets[] = {
                &item->stats_.attack, &item->stats_.defense, &item->stats_.intelligence,
                &item->stats_.constitution, &item->stats_.dexterity, &item->stats_.luck,
                &item->stats_.rawDamage, &item->stats_.weight, &item->stats_.blockChanceBonus,
                &item->stats_.resistBonus, &item->stats_.pierce, &item->stats_.hitChanceBonus,
                &item->stats_.recoveryMultiplier, &item->stats_.uniqueness, &item->stats_.lookScore,
                &item->stats_.durability, &item->stats_.maxDurability
            };
            int i = 0;
            while (std::getline(statsStream, val, ',') && i < 17) *targets[i++] = std::stof(val);
        }

        if (fields.size() > 5 && !fields[5].empty()) {
            std::stringstream socketStream(fields[5]);
            std::string val;
            item->sockets_.clear();
            while (std::getline(socketStream, val, ',')) item->sockets_.push_back(val);
        }

        if (fields.size() > 6 && !fields[6].empty()) {
            std::stringstream attrStream(fields[6]);
            std::string val;
            while (std::getline(attrStream, val, ',')) item->magicAttributes_.push_back(val);
        }
        // Older saves have no armour class; Character infers it after loading.
        if (fields.size() > 7 && !fields[7].empty()) item->armorClass_ = (ArmorClass)std::stoi(fields[7]);
        // Older saves have no weapon kind: its category's usual one stands in.
        if (fields.size() > 8 && !fields[8].empty()) {
            int k = std::stoi(fields[8]);
            if (k >= 0 && k < (int) WeaponKind::COUNT) item->weaponKind_ = (WeaponKind) k;
        }
        // Older saves have no rank-up state: steel, rank 1, no failed attempts.
        if (fields.size() > 9 && !fields[9].empty()) {
            std::stringstream temperStream(fields[9]);
            std::string val;
            int values[3] = {0, 1, 0};
            for (int i = 0; i < 3 && std::getline(temperStream, val, ','); ++i) values[i] = std::stoi(val);
            item->setTemper(values[0], values[1], values[2]);
        }

        return item;
    }

private:
    std::string name_;
    Slot slot_;
    EquipmentRank rank_;
    WeaponType weaponType_;
    WeaponKind weaponKind_ = WeaponKind::NONE;
    int temperTier_ = 0;
    int temperRank_ = 1;
    int temperFails_ = 0;
    ArmorClass armorClass_ = ArmorClass::NONE;
    ItemStats stats_;
    int maxSockets_;
    std::vector<std::string> sockets_;
    std::vector<std::string> magicAttributes_;
};

#endif //RIFTS_ITEM_H
