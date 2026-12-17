#ifndef RIFTS_GAMEENUMS_H
#define RIFTS_GAMEENUMS_H

enum class ManaStoneRank { COMMON, UNCOMMON, RARE, LEGENDARY };

enum class Element {
    FIRE, WATER, WIND, EARTH,
    LIGHTNING, ICE, METAL, PLANT,
    LIGHT,
    BLAST, LAVA, SAND,   // hidden magic (HiddenMagic.h); appended, so saved numbers keep their meaning
    NONE
};

// Gear's ranks (Cameron, 17 Dec 2026), and their colours: grey, green, blue, purple, yellow, orange, red
// (ui/GearRanks.h). Items save the number: Item::deserialize converts the older ladder's.
enum class EquipmentRank {
    STANDARD,
    GOOD,
    FINE,
    EPIC,
    UNIQUE,
    LEGENDARY,
    MYTHICAL     // one of a kind (Character::addItemToInventory takes no second)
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
    MITHRIL,   // the final forging metal: a level 5 Mine Works finds it, a master smith works it
    COAL,      // mined with iron (TownSystem.h); a resource, not a forging metal - keep it after the metals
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
enum class StartingKit { ONE_HANDED, TWO_HANDED, BOW, UNARMED, MAGE_STAFF, COUNT };   // (CharacterCreator.kt's order)

// Which physical skill a weapon's attacks feed usage-XP into (see
// Renderer::handleAttack / Character::addCombatSkillExperience). NONE means
// unarmed/no weapon tag - falls back to Athleticism.
enum class WeaponType { NONE, ONE_HANDED, TWO_HANDED, RANGED };

// The weapons of docs/weapon_styles/ (one doc each, docs/WEAPON_BUILD_ORDER.md).
// Each falls under one of the WeaponType categories above, which the skill
// trees (One-Handed, Two-Handed, Ranged) and older saves use. SHIELD is the
// off-hand piece of sword and shield (and the other "and shield" styles).
// (The design docs call this WeaponType; the code already used that name for
// the categories, so the kinds are WeaponKind.)
enum class WeaponKind { NONE, SWORD, GREATSWORD, LONGSWORD, SPEAR, KATANA, TWIN_BLADES, DAGGERS, FIST, CHAKRAM,
                        AXE, MACE, STAFF, BOW, SHIELD,
                        MAGE_STAFF,   // for casting only, never swung (a STAFF is a melee weapon); new kinds go on the end: items save the number
                        COUNT };

inline WeaponType categoryOf(WeaponKind k) {
    switch (k) {
        case WeaponKind::GREATSWORD: case WeaponKind::LONGSWORD: case WeaponKind::SPEAR:
        case WeaponKind::KATANA: case WeaponKind::STAFF: case WeaponKind::MAGE_STAFF: return WeaponType::TWO_HANDED;
        case WeaponKind::BOW: case WeaponKind::CHAKRAM: return WeaponType::RANGED;
        case WeaponKind::NONE: case WeaponKind::SHIELD: case WeaponKind::COUNT: return WeaponType::NONE;
        default: return WeaponType::ONE_HANDED;
    }
}
// The kind an item of a category is when it doesn't say (older saves).
inline WeaponKind defaultKindOf(WeaponType t) {
    switch (t) {
        case WeaponType::ONE_HANDED: return WeaponKind::SWORD;
        case WeaponType::TWO_HANDED: return WeaponKind::GREATSWORD;
        case WeaponType::RANGED: return WeaponKind::BOW;
        default: return WeaponKind::NONE;
    }
}
// Clip prefix (docs/weapon_styles/00_README.md: <weapon>_<style>_<move>).
inline const char* weaponCode(WeaponKind k) {
    static const char* kCodes[] = {"", "ss", "gs", "ls", "spr", "kat", "tb", "dg", "fst", "chk", "ax", "mh", "stf", "bow", "sh"};
    int i = (int) k;
    return i >= 0 && i < (int) WeaponKind::COUNT ? kCodes[i] : "";
}

// Primary character attributes, spent from a separate point pool than skills
// (see Character::kAttributePointsPerLevel) - these feed recalculateStats()
// directly, distinct from the Skill tree (Fire, Shield, etc.) which levels
// individual abilities.
enum class Attribute { ATTACK, DEFENSE, CONSTITUTION, DEXTERITY, INTELLIGENCE, LUCK };

#endif //RIFTS_GAMEENUMS_H
