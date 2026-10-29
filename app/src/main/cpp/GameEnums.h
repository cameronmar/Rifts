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

// Derived from skill-point investment (see Character::calculateClass), not
// chosen directly - ADEPT/WARRIOR/TANK are the three "pure" archetypes and
// CRUSADER/PALADIN/ASSASSIN are their hybrids. ADVENTURER is the default
// before enough skill points are invested to read an archetype at all.
enum class ClassType { ADEPT, WARRIOR, TANK, CRUSADER, PALADIN, ASSASSIN, ADVENTURER };

enum class Gender { MALE, FEMALE, NONE };

// Chosen in character creation: where the character came from before
// joining an order - a small starting lean (see Character::applyCreation).
// Neutral names until the novel's world supplies real ones.
enum class Origin { SOLDIER, HEDGE_MAGE, SMITH, HUNTER, WANDERER, ACOLYTE, COUNT };

// The weapon a new character starts with (one per moveset).
enum class StartingKit { ONE_HANDED, TWO_HANDED, BOW, UNARMED, COUNT };

// Which physical skill a weapon's attacks feed usage-XP into (see
// Renderer::handleAttack / Character::addCombatSkillExperience). NONE means
// unarmed/no weapon tag - falls back to Athleticism.
enum class WeaponType { NONE, ONE_HANDED, TWO_HANDED, RANGED };

// Primary character attributes, spent from a separate point pool than skills
// (see Character::kAttributePointsPerLevel) - these feed recalculateStats()
// directly, distinct from the Skill tree (Fire, Shield, etc.) which levels
// individual abilities.
enum class Attribute { ATTACK, DEFENSE, CONSTITUTION, DEXTERITY, INTELLIGENCE, LUCK };

#endif //RIFTS_GAMEENUMS_H
