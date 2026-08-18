#ifndef RIFTS_GAMEENUMS_H
#define RIFTS_GAMEENUMS_H

enum class ManaStoneRank { COMMON, UNCOMMON, RARE, LEGENDARY };

enum class Element {
    FIRE, WATER, WIND, EARTH,
    LIGHTNING, ICE, METAL, PLANT,
    LIGHT,
    NONE
};

enum class EquipmentRank {
    STANDARD,
    SPECIAL_LOW,
    SPECIAL_HIGH,
    UNIQUE,
    LEGENDARY_1,
    LEGENDARY_2,
    GODLY
};

enum class MonsterClass {
    FOOT_SOLDIER,
    ELITE,
    CAPTAIN,
    COMMANDER,
    GENERAL
};

enum class MetalType {
    IRON,
    STEEL,
    ORICHALCUM,
    TITANIUM,
    ADAMANTIUM,
    NONE
};

enum class Order { SENTINEL, WARDEN, TEMPLAR, NONE };
enum class ClassType { ADEPT, WARRIOR, TANK, HYBRID, NONE };

enum class Gender { MALE, FEMALE, NONE };

#endif //RIFTS_GAMEENUMS_H
