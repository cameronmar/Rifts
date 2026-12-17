#ifndef RIFTS_ITEM_H
#define RIFTS_ITEM_H

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <sstream>
#include <algorithm>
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
    float critChance = 0;     // forged in (ForgeCraft's Critical); the rest of a piece's crit is Item::getCrit
};

class Item {
public:
    Item(std::string name, Slot slot, EquipmentRank rank = EquipmentRank::STANDARD)
        : name_(std::move(name)), slot_(slot), rank_(rank), weaponType_(WeaponType::NONE) {
        updateSockets();
    }

    void updateSockets() {
        // rank is an enum, we'll cast to int for socket counts
        // Standard = 0, Good = 1, ... Mythical = 6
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
    // A legendary's move-changing effect (Legendary.h; 0 none), and how many more times it can be
    // given to another character (-1 any number; a dropped legendary is given once, then bound).
    int getLegend() const { return legend_; }
    void setLegend(int id) { legend_ = id; }
    // Just come by, and not looked at yet (the pack's NEW). Not saved: what was there when a save loads isn't new.
    bool isFresh() const { return fresh_; }
    void setFresh(bool f) { fresh_ = f; }
    int giftsLeft() const { return gifts_; }
    void setGiftsLeft(int n) { gifts_ = n; }

    // Carried to an alt (Alts.h; docs/TERRITORY_BRIEF.md section 9): the
    // item keeps its full stats aside and shows them scaled to the wearer's
    // level, growing back with it until full at scaledToLevel (the level of
    // the character it came from). 0: not scaled.
    int getScaledToLevel() const { return scaledToLevel_; }
    void carryTo(int fromLevel, int level) {
        if (scaledToLevel_ == 0) full_ = stats_;
        scaledToLevel_ = std::max(scaledToLevel_, fromLevel);
        scaleFor(level);
    }
    void scaleFor(int level) {
        if (scaledToLevel_ <= 0) return;
        float durability = stats_.durability;   // wear is the item's own, not scaled
        stats_ = full_;
        if (level >= scaledToLevel_) scaledToLevel_ = 0;
        else {
            float f = std::max(1, level) / (float) scaledToLevel_;
            for (float* v : {&stats_.attack, &stats_.defense, &stats_.intelligence, &stats_.constitution, &stats_.dexterity,
                             &stats_.luck, &stats_.rawDamage, &stats_.blockChanceBonus, &stats_.resistBonus, &stats_.pierce,
                             &stats_.hitChanceBonus, &stats_.critChance})
                *v *= f;
        }
        stats_.durability = std::min(durability, stats_.maxDurability);
    }

    // What the piece adds to the chance of a critical hit (Cameron, 17 Dec 2026): two ways only. The weapon's own nature
    // (kindCrit), and what a blacksmith has added (forged in, ranked up, or worked on at the smithy: Renderer::critEdgeAdd):
    // 20% at most, 35% on a mythical.
    static float kindCrit(WeaponKind k) {
        switch (k) {
            case WeaponKind::DAGGERS: return 0.05f;
            case WeaponKind::KATANA: return 0.04f;
            case WeaponKind::TWIN_BLADES: case WeaponKind::BOW: return 0.03f;
            default: return 0.0f;
        }
    }
    float baseCrit() const { return slot_ == Slot::HAND_R && weaponType_ != WeaponType::NONE ? kindCrit(getWeaponKind()) : 0.0f; }
    // The most a blacksmith's work can come to on one piece, whatever the skill, the stone and the luck.
    static float critCap(bool mythical) { return mythical ? 0.35f : 0.20f; }
    // (A finished rank-up's edge is in it too: "hit chance" in older saves, and nothing here misses.)
    float addedCrit() const { return std::clamp(stats_.critChance + std::min(stats_.hitChanceBonus, 0.15f), 0.0f, critCap(isMythical())); }
    // The grade of work that is, by the ranks' own names: over 16% is legendary, over 20% mythical.
    static EquipmentRank critGrade(float added) {
        static const float most[6] = {0.04f, 0.06f, 0.08f, 0.12f, 0.16f, 0.20f};
        int g = 0;
        while (g < 6 && added > most[g] + 0.0005f) g++;
        return (EquipmentRank) g;
    }
    bool isMythical() const { return rank_ == EquipmentRank::MYTHICAL; }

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
           << statsText(stats_) << "#";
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
        ss << "#" << scaledToLevel_;
        if (scaledToLevel_ > 0) ss << "," << statsText(full_);
        ss << "#" << legend_ << "," << gifts_;
        ss << "#" << kRankLadder;
        return ss.str();
    }

    // Which ladder of ranks the saved number is on. 1 (no number saved): Standard, Special, Special+, Unique, Legendary,
    // Legendary II, Godly. 2: EquipmentRank as it is now.
    static constexpr int kRankLadder = 2;
    static EquipmentRank rankFrom(int saved, int ladder) {
        static const EquipmentRank old[7] = {EquipmentRank::STANDARD, EquipmentRank::GOOD, EquipmentRank::FINE, EquipmentRank::UNIQUE,
                                             EquipmentRank::LEGENDARY, EquipmentRank::LEGENDARY, EquipmentRank::MYTHICAL};
        saved = std::clamp(saved, 0, 6);
        return ladder < 2 ? old[saved] : (EquipmentRank) saved;
    }

    static std::shared_ptr<Item> deserialize(const std::string& data) {
        std::stringstream ss(data);
        std::string field;
        std::vector<std::string> fields;
        while (std::getline(ss, field, '#')) fields.push_back(field);
        if (fields.size() < 4) return nullptr;

        auto item = std::make_shared<Item>(fields[0], (Slot)std::stoi(fields[1]), rankFrom(std::stoi(fields[2]), fields.size() > 12 && !fields[12].empty() ? std::stoi(fields[12]) : 1));
        item->weaponType_ = (WeaponType)std::stoi(fields[3]);

        if (fields.size() > 4) readStats(fields[4], item->stats_);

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
        // Older saves carry nothing scaled.
        if (fields.size() > 10 && !fields[10].empty()) {
            size_t comma = fields[10].find(',');
            item->scaledToLevel_ = std::stoi(fields[10].substr(0, comma));
            if (item->scaledToLevel_ > 0 && comma != std::string::npos) readStats(fields[10].substr(comma + 1), item->full_);
            else item->scaledToLevel_ = 0;
        }
        // Older saves have no legendary effect and no gift limit.
        if (fields.size() > 11 && !fields[11].empty()) {
            size_t comma = fields[11].find(',');
            item->legend_ = std::stoi(fields[11].substr(0, comma));
            if (comma != std::string::npos) item->gifts_ = std::stoi(fields[11].substr(comma + 1));
        }

        return item;
    }

private:
    static std::string statsText(const ItemStats& t) {
        std::stringstream ss;
        ss << t.attack << "," << t.defense << "," << t.intelligence << ","
           << t.constitution << "," << t.dexterity << "," << t.luck << ","
           << t.rawDamage << "," << t.weight << "," << t.blockChanceBonus << ","
           << t.resistBonus << "," << t.pierce << "," << t.hitChanceBonus << ","
           << t.recoveryMultiplier << "," << t.uniqueness << "," << t.lookScore << ","
           << t.durability << "," << t.maxDurability << "," << t.critChance;   // (older builds stop at the 17th)
        return ss.str();
    }
    static void readStats(const std::string& text, ItemStats& t) {
        std::stringstream statsStream(text);
        std::string val;
        float* targets[] = {
            &t.attack, &t.defense, &t.intelligence, &t.constitution, &t.dexterity, &t.luck,
            &t.rawDamage, &t.weight, &t.blockChanceBonus, &t.resistBonus, &t.pierce, &t.hitChanceBonus,
            &t.recoveryMultiplier, &t.uniqueness, &t.lookScore, &t.durability, &t.maxDurability, &t.critChance
        };
        int i = 0;
        while (std::getline(statsStream, val, ',') && i < 18) *targets[i++] = std::stof(val);
    }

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
    int scaledToLevel_ = 0;
    int legend_ = 0;
    bool fresh_ = false;
    int gifts_ = -1;
    ItemStats full_;   // the stats at full strength while scaled
    int maxSockets_;
    std::vector<std::string> sockets_;
    std::vector<std::string> magicAttributes_;
};

#endif //RIFTS_ITEM_H
