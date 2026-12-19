#ifndef RIFTS_SKILLTREEDATA_H
#define RIFTS_SKILLTREEDATA_H

#include <string>
#include <array>

// Static topology for every tiered skill tree - 4 elements (3 branches of 5
// tiers each = 15 nodes) plus the weapon and utility "singular" trees (one
// 5-node chain each, Skyrim-style: each skill is its own category with its
// own mastery track, no cross-skill title requirement). A Skill object (see
// Skill.h) has no idea about siblings, so branch/tier/prerequisite info
// lives here instead, and gating is enforced by Character::investPoint()
// consulting this table.
//
// Respect/fear is wired up (see kTierRespect/kTierFear and
// Character::checkTierTitles()) - shop-discount/gear-unlock integration for
// the same tier titles, combination elements (Ice/Plant/Metal/Gravity/
// Lightning/Explosion), and the stone-carve/camera-pan reveal animations are
// still a later phase.
namespace SkillTreeData {

    // OFFENSIVE/DEFENSIVE/PASSIVE only mean something for the 4 element
    // trees. Weapon/utility singular chains have no branch split - every
    // node in one of those trees is tagged OFFENSIVE as a harmless dummy so
    // the same branch-filtered helpers (Character::addTreeExperience() etc.)
    // work unmodified for both shapes.
    enum class Branch { OFFENSIVE, DEFENSIVE, PASSIVE };

    // Tier cap progression shared by every tree: tier 0 caps at 20, tier 1
    // at 40, tier 2 at 60, tier 3 at 80, tier 4 (Grandmaster-equivalent) at
    // 100 - so a fully maxed 5-node chain represents 300 total invested
    // levels. Tier *names* differ by tree kind (see kElementTierNames /
    // kWeaponTierNames / kUtilityTierNames) but the caps are the same
    // everywhere.
    constexpr int kTierCaps[5] = {20, 40, 60, 80, 100};
    constexpr const char* kElementTierNames[5] = {"Novice", "Apprentice", "Adept", "Master", "Grandmaster"};
    constexpr const char* kWeaponTierNames[5]  = {"Recruit", "Fighter", "Warrior", "Master", "Grandmaster"};
    // Utility skills (Smithing, Mining, Sneak...) are short: six ranks capped
    // at 5, 10, 15, 20, 25 and 30, so one can be mastered with about 100
    // points and a character has room to master several. A rank opens when
    // the one before it is mastered (prerequisiteLevelOf).
    constexpr int kUtilityTierCount = 6;
    constexpr int kUtilityTierCaps[kUtilityTierCount] = {5, 10, 15, 20, 25, 30};
    constexpr const char* kUtilityTierNames[kUtilityTierCount] = {"Novice", "Apprentice", "Journeyman", "Master", "Grand Master", "Legendary"};

    enum class TreeKind { ELEMENT, WEAPON, UTILITY };

    // Respect/fear granted (into Character::personality_ - the same
    // PersonalityStats/Paragon-Renegade pair already shown in the HUD) the
    // first time a tier title is earned: for an element, that's all 3
    // branches mastered at that tier at once; for a weapon/utility singular
    // chain, it's that one node itself being mastered (its name already is
    // the title - e.g. "Master Swordsman"). Linear from your 5/50 respect
    // and 0/40 fear endpoints - see Character::checkTierTitles().
    constexpr int kTierRespect[6] = {5, 16, 28, 39, 50, 60};   // the sixth: a utility skill's Legendary rank
    constexpr int kTierFear[6]    = {0, 10, 20, 30, 40, 50};

    // Element tier titles are "{tier} {word}" (e.g. "Novice Pyromancer") -
    // placeholder like the node names, easy to reskin later.
    constexpr const char* kFireTitleWord  = "Pyromancer";
    constexpr const char* kWaterTitleWord = "Hydromancer";
    constexpr const char* kWindTitleWord  = "Aeromancer";
    constexpr const char* kEarthTitleWord = "Geomancer";

    inline const char* const* tierNamesFor(TreeKind kind) {
        switch (kind) {
            case TreeKind::WEAPON:  return kWeaponTierNames;
            case TreeKind::UTILITY: return kUtilityTierNames;
            default:                return kElementTierNames;
        }
    }

    struct SkillNode {
        const char* name;
        Branch branch;
        int tier; // 0-4 (utility: 0-5), indexes the caps/the tree's tier-name array
        const char* prerequisite; // "" if first node in its branch/chain
        bool utility = false;     // a utility skill's rank: kUtilityTierCaps, and it opens when the one before is mastered
    };

    // The level a node tops out at.
    constexpr int capOf(const SkillNode& node) {
        return node.utility ? kUtilityTierCaps[node.tier < kUtilityTierCount ? node.tier : kUtilityTierCount - 1]
                            : kTierCaps[node.tier < 5 ? node.tier : 4];
    }

    // --- Elements (3 branches x 5 tiers = 15 nodes each) ---
    // Placeholder names throughout - easy to reskin once real spell/ability
    // design exists, the tree mechanic doesn't depend on the names.
    constexpr std::array<SkillNode, 15> kFireTree = {{
        {"Ember Spark",        Branch::OFFENSIVE, 0, ""},
        {"Flame Lash",         Branch::OFFENSIVE, 1, "Ember Spark"},
        {"Cinderstorm",        Branch::OFFENSIVE, 2, "Flame Lash"},
        {"Pyroclasm",          Branch::OFFENSIVE, 3, "Cinderstorm"},
        {"Inferno Cataclysm",  Branch::OFFENSIVE, 4, "Pyroclasm"},

        {"Warmth Ward",        Branch::DEFENSIVE, 0, ""},
        {"Ashen Shell",        Branch::DEFENSIVE, 1, "Warmth Ward"},
        {"Bulwark of Embers",  Branch::DEFENSIVE, 2, "Ashen Shell"},
        {"Phoenix Aegis",      Branch::DEFENSIVE, 3, "Bulwark of Embers"},
        {"Undying Blaze",      Branch::DEFENSIVE, 4, "Phoenix Aegis"},

        {"Kindled Heart",      Branch::PASSIVE, 0, ""},
        {"Sunbaked Skin",      Branch::PASSIVE, 1, "Kindled Heart"},
        {"Molten Blood",       Branch::PASSIVE, 2, "Sunbaked Skin"},
        {"Solar Vein",         Branch::PASSIVE, 3, "Molten Blood"},
        {"Heart of the Forge Star", Branch::PASSIVE, 4, "Solar Vein"},
    }};

    constexpr std::array<SkillNode, 15> kWaterTree = {{
        {"Water Jet",          Branch::OFFENSIVE, 0, ""},
        {"Tidal Slash",        Branch::OFFENSIVE, 1, "Water Jet"},
        {"Maelstrom",          Branch::OFFENSIVE, 2, "Tidal Slash"},
        {"Tsunami Surge",      Branch::OFFENSIVE, 3, "Maelstrom"},
        {"Abyssal Deluge",     Branch::OFFENSIVE, 4, "Tsunami Surge"},

        {"Aqueous Veil",       Branch::DEFENSIVE, 0, ""},
        {"Tidal Ward",         Branch::DEFENSIVE, 1, "Aqueous Veil"},
        {"Depths Barrier",     Branch::DEFENSIVE, 2, "Tidal Ward"},
        {"Leviathan Shell",    Branch::DEFENSIVE, 3, "Depths Barrier"},
        {"Eternal Tide",       Branch::DEFENSIVE, 4, "Leviathan Shell"},

        {"Flowing Vigor",      Branch::PASSIVE, 0, ""},
        {"Sea's Blessing",     Branch::PASSIVE, 1, "Flowing Vigor"},
        {"Deep Current",       Branch::PASSIVE, 2, "Sea's Blessing"},
        {"Oceanic Soul",       Branch::PASSIVE, 3, "Deep Current"},
        {"Heart of the Abyss", Branch::PASSIVE, 4, "Oceanic Soul"},
    }};

    constexpr std::array<SkillNode, 15> kWindTree = {{
        {"Gust Slash",             Branch::OFFENSIVE, 0, ""},
        {"Wind Blade",             Branch::OFFENSIVE, 1, "Gust Slash"},
        {"Cyclone Burst",          Branch::OFFENSIVE, 2, "Wind Blade"},
        {"Tempest Fury",           Branch::OFFENSIVE, 3, "Cyclone Burst"},
        {"Sky-Rending Vortex",     Branch::OFFENSIVE, 4, "Tempest Fury"},

        {"Zephyr Guard",           Branch::DEFENSIVE, 0, ""},
        {"Air Cushion",            Branch::DEFENSIVE, 1, "Zephyr Guard"},
        {"Gale Barrier",           Branch::DEFENSIVE, 2, "Air Cushion"},
        {"Storm Aegis",            Branch::DEFENSIVE, 3, "Gale Barrier"},
        {"Eye of the Storm",       Branch::DEFENSIVE, 4, "Storm Aegis"},

        {"Light Step",             Branch::PASSIVE, 0, ""},
        {"Windborne Grace",        Branch::PASSIVE, 1, "Light Step"},
        {"Swift Current",          Branch::PASSIVE, 2, "Windborne Grace"},
        {"Tempest Soul",           Branch::PASSIVE, 3, "Swift Current"},
        {"Heart of the Gale",      Branch::PASSIVE, 4, "Tempest Soul"},
    }};

    constexpr std::array<SkillNode, 15> kEarthTree = {{
        {"Stone Fling",        Branch::OFFENSIVE, 0, ""},
        {"Rockslide",          Branch::OFFENSIVE, 1, "Stone Fling"},
        {"Quake Fist",         Branch::OFFENSIVE, 2, "Rockslide"},
        {"Tectonic Slam",      Branch::OFFENSIVE, 3, "Quake Fist"},
        {"Mountain's Wrath",   Branch::OFFENSIVE, 4, "Tectonic Slam"},

        {"Rocky Hide",         Branch::DEFENSIVE, 0, ""},
        {"Stoneskin",          Branch::DEFENSIVE, 1, "Rocky Hide"},
        {"Bulwark of Stone",   Branch::DEFENSIVE, 2, "Stoneskin"},
        {"Mountain's Bulwark", Branch::DEFENSIVE, 3, "Bulwark of Stone"},
        {"Unbreakable Earth",  Branch::DEFENSIVE, 4, "Mountain's Bulwark"},

        {"Sturdy Stance",      Branch::PASSIVE, 0, ""},
        {"Iron Bones",         Branch::PASSIVE, 1, "Sturdy Stance"},
        {"Ancient Vigor",      Branch::PASSIVE, 2, "Iron Bones"},
        {"Titan's Blood",      Branch::PASSIVE, 3, "Ancient Vigor"},
        {"Heart of the Mountain", Branch::PASSIVE, 4, "Titan's Blood"},
    }};

    // --- Hidden magic (HiddenMagic.h): the same shape as the elements' trees (Cameron,
    // 30 Nov: "just match it"), 3 branches of 5 with an ultimate at the top of the offence.
    // They open when both parent elements reach Journeyman. The offence's second and fourth
    // nodes keep the names of the bolt and the wave the combination gave before the trees.
    constexpr std::array<SkillNode, 15> kBlastTree = {{
        {"Flash Pop", Branch::OFFENSIVE, 0, ""},
        {"Concussive Burst", Branch::OFFENSIVE, 1, "Flash Pop"},
        {"Cluster Charge", Branch::OFFENSIVE, 2, "Concussive Burst"},
        {"Shockwave", Branch::OFFENSIVE, 3, "Cluster Charge"},
        {"Skybreaker Detonation", Branch::OFFENSIVE, 4, "Shockwave"},

        {"Recoil Screen", Branch::DEFENSIVE, 0, ""},
        {"Blastproof Mantle", Branch::DEFENSIVE, 1, "Recoil Screen"},
        {"Shrapnel Ward", Branch::DEFENSIVE, 2, "Blastproof Mantle"},
        {"Cannonade Shell", Branch::DEFENSIVE, 3, "Shrapnel Ward"},
        {"Unshaken Thunder", Branch::DEFENSIVE, 4, "Cannonade Shell"},

        {"Powder Nerves", Branch::PASSIVE, 0, ""},
        {"Ringing Ears", Branch::PASSIVE, 1, "Powder Nerves"},
        {"Kindled Gale", Branch::PASSIVE, 2, "Ringing Ears"},
        {"Thunderous Pulse", Branch::PASSIVE, 3, "Kindled Gale"},
        {"Heart of the Powder Keg", Branch::PASSIVE, 4, "Thunderous Pulse"},
    }};
    constexpr std::array<SkillNode, 15> kLightningTree = {{
        {"Static Prick", Branch::OFFENSIVE, 0, ""},
        {"Spark Lance", Branch::OFFENSIVE, 1, "Static Prick"},
        {"Forked Bolt", Branch::OFFENSIVE, 2, "Spark Lance"},
        {"Chain Storm", Branch::OFFENSIVE, 3, "Forked Bolt"},
        {"Wrath of the Thunder King", Branch::OFFENSIVE, 4, "Chain Storm"},

        {"Static Veil", Branch::DEFENSIVE, 0, ""},
        {"Grounding Ward", Branch::DEFENSIVE, 1, "Static Veil"},
        {"Arc Barrier", Branch::DEFENSIVE, 2, "Grounding Ward"},
        {"Faraday Aegis", Branch::DEFENSIVE, 3, "Arc Barrier"},
        {"Living Storm", Branch::DEFENSIVE, 4, "Faraday Aegis"},

        {"Charged Nerves", Branch::PASSIVE, 0, ""},
        {"Quickened Reflex", Branch::PASSIVE, 1, "Charged Nerves"},
        {"Ion Blood", Branch::PASSIVE, 2, "Quickened Reflex"},
        {"Stormborn Soul", Branch::PASSIVE, 3, "Ion Blood"},
        {"Heart of the Tempest Spark", Branch::PASSIVE, 4, "Stormborn Soul"},
    }};
    constexpr std::array<SkillNode, 15> kIceTree = {{
        {"Frost Needle", Branch::OFFENSIVE, 0, ""},
        {"Frost Shard", Branch::OFFENSIVE, 1, "Frost Needle"},
        {"Hailfall", Branch::OFFENSIVE, 2, "Frost Shard"},
        {"Glacial Nova", Branch::OFFENSIVE, 3, "Hailfall"},
        {"Absolute Zero", Branch::OFFENSIVE, 4, "Glacial Nova"},

        {"Rime Veil", Branch::DEFENSIVE, 0, ""},
        {"Frost Armour", Branch::DEFENSIVE, 1, "Rime Veil"},
        {"Glacier Wall", Branch::DEFENSIVE, 2, "Frost Armour"},
        {"Permafrost Aegis", Branch::DEFENSIVE, 3, "Glacier Wall"},
        {"Eternal Winter", Branch::DEFENSIVE, 4, "Permafrost Aegis"},

        {"Cold Blood", Branch::PASSIVE, 0, ""},
        {"Winter's Breath", Branch::PASSIVE, 1, "Cold Blood"},
        {"Frozen Patience", Branch::PASSIVE, 2, "Winter's Breath"},
        {"Glacial Soul", Branch::PASSIVE, 3, "Frozen Patience"},
        {"Heart of the Glacier", Branch::PASSIVE, 4, "Glacial Soul"},
    }};
    constexpr std::array<SkillNode, 15> kPlantTree = {{
        {"Seed Shot", Branch::OFFENSIVE, 0, ""},
        {"Thorn Volley", Branch::OFFENSIVE, 1, "Seed Shot"},
        {"Bramble Lash", Branch::OFFENSIVE, 2, "Thorn Volley"},
        {"Strangling Roots", Branch::OFFENSIVE, 3, "Bramble Lash"},
        {"World Tree's Wrath", Branch::OFFENSIVE, 4, "Strangling Roots"},

        {"Bark Skin", Branch::DEFENSIVE, 0, ""},
        {"Thornward", Branch::DEFENSIVE, 1, "Bark Skin"},
        {"Living Hedge", Branch::DEFENSIVE, 2, "Thornward"},
        {"Ironwood Aegis", Branch::DEFENSIVE, 3, "Living Hedge"},
        {"Evergreen", Branch::DEFENSIVE, 4, "Ironwood Aegis"},

        {"Green Pulse", Branch::PASSIVE, 0, ""},
        {"Sap Blood", Branch::PASSIVE, 1, "Green Pulse"},
        {"Deep Roots", Branch::PASSIVE, 2, "Sap Blood"},
        {"Sylvan Soul", Branch::PASSIVE, 3, "Deep Roots"},
        {"Heart of the Old Wood", Branch::PASSIVE, 4, "Sylvan Soul"},
    }};
    constexpr std::array<SkillNode, 15> kLavaTree = {{
        {"Cinder Spit", Branch::OFFENSIVE, 0, ""},
        {"Magma Bolt", Branch::OFFENSIVE, 1, "Cinder Spit"},
        {"Obsidian Hail", Branch::OFFENSIVE, 2, "Magma Bolt"},
        {"Molten Tide", Branch::OFFENSIVE, 3, "Obsidian Hail"},
        {"Caldera Eruption", Branch::OFFENSIVE, 4, "Molten Tide"},

        {"Basalt Skin", Branch::DEFENSIVE, 0, ""},
        {"Slag Shell", Branch::DEFENSIVE, 1, "Basalt Skin"},
        {"Magma Wall", Branch::DEFENSIVE, 2, "Slag Shell"},
        {"Obsidian Aegis", Branch::DEFENSIVE, 3, "Magma Wall"},
        {"Undying Caldera", Branch::DEFENSIVE, 4, "Obsidian Aegis"},

        {"Warm Stone", Branch::PASSIVE, 0, ""},
        {"Molten Core", Branch::PASSIVE, 1, "Warm Stone"},
        {"Lava Veins", Branch::PASSIVE, 2, "Molten Core"},
        {"Volcanic Soul", Branch::PASSIVE, 3, "Lava Veins"},
        {"Heart of the Caldera", Branch::PASSIVE, 4, "Volcanic Soul"},
    }};
    constexpr std::array<SkillNode, 15> kSandTree = {{
        {"Grit Spray", Branch::OFFENSIVE, 0, ""},
        {"Scouring Blast", Branch::OFFENSIVE, 1, "Grit Spray"},
        {"Sand Spikes", Branch::OFFENSIVE, 2, "Scouring Blast"},
        {"Sandstorm", Branch::OFFENSIVE, 3, "Sand Spikes"},
        {"Desert's Maw", Branch::OFFENSIVE, 4, "Sandstorm"},

        {"Dust Veil", Branch::DEFENSIVE, 0, ""},
        {"Sandskin", Branch::DEFENSIVE, 1, "Dust Veil"},
        {"Dune Wall", Branch::DEFENSIVE, 2, "Sandskin"},
        {"Shifting Sands Aegis", Branch::DEFENSIVE, 3, "Dune Wall"},
        {"Endless Desert", Branch::DEFENSIVE, 4, "Shifting Sands Aegis"},

        {"Dry Wind", Branch::PASSIVE, 0, ""},
        {"Desert Patience", Branch::PASSIVE, 1, "Dry Wind"},
        {"Shifting Step", Branch::PASSIVE, 2, "Desert Patience"},
        {"Dune Soul", Branch::PASSIVE, 3, "Shifting Step"},
        {"Heart of the Desert", Branch::PASSIVE, 4, "Dune Soul"},
    }};
    constexpr const char* kBlastTitleWord = "Blastcaller";
    constexpr const char* kLightningTitleWord = "Stormcaller";
    constexpr const char* kIceTitleWord = "Cryomancer";
    constexpr const char* kPlantTitleWord = "Druid";
    constexpr const char* kLavaTitleWord = "Volcanist";
    constexpr const char* kSandTitleWord = "Sandshaper";

    // --- Weapons (1 chain of 5 tiers each, Recruit/Fighter/Warrior/Master/
    // Grandmaster) - Skyrim-style, mastery is per-weapon, no cross-skill
    // requirement ("Master Swordsman" only needs One-Handed maxed). ---
    constexpr std::array<SkillNode, 5> kOneHandedTree = {{
        {"Recruit Swordsman",     Branch::OFFENSIVE, 0, ""},
        {"Fighter Swordsman",     Branch::OFFENSIVE, 1, "Recruit Swordsman"},
        {"Warrior Swordsman",     Branch::OFFENSIVE, 2, "Fighter Swordsman"},
        {"Master Swordsman",      Branch::OFFENSIVE, 3, "Warrior Swordsman"},
        {"Grandmaster Swordsman", Branch::OFFENSIVE, 4, "Master Swordsman"},
    }};
    constexpr std::array<SkillNode, 5> kTwoHandedTree = {{
        {"Recruit Berserker",     Branch::OFFENSIVE, 0, ""},
        {"Fighter Berserker",     Branch::OFFENSIVE, 1, "Recruit Berserker"},
        {"Warrior Berserker",     Branch::OFFENSIVE, 2, "Fighter Berserker"},
        {"Master Berserker",      Branch::OFFENSIVE, 3, "Warrior Berserker"},
        {"Grandmaster Berserker", Branch::OFFENSIVE, 4, "Master Berserker"},
    }};
    constexpr std::array<SkillNode, 5> kRangedTree = {{
        {"Recruit Marksman",      Branch::OFFENSIVE, 0, ""},
        {"Fighter Marksman",      Branch::OFFENSIVE, 1, "Recruit Marksman"},
        {"Warrior Marksman",      Branch::OFFENSIVE, 2, "Fighter Marksman"},
        {"Master Marksman",       Branch::OFFENSIVE, 3, "Warrior Marksman"},
        {"Grandmaster Marksman",  Branch::OFFENSIVE, 4, "Master Marksman"},
    }};
    constexpr std::array<SkillNode, 5> kShieldTree = {{
        {"Recruit Defender",      Branch::OFFENSIVE, 0, ""},
        {"Fighter Defender",      Branch::OFFENSIVE, 1, "Recruit Defender"},
        {"Warrior Defender",      Branch::OFFENSIVE, 2, "Fighter Defender"},
        {"Master Defender",       Branch::OFFENSIVE, 3, "Warrior Defender"},
        {"Grandmaster Defender",  Branch::OFFENSIVE, 4, "Master Defender"},
    }};

    // --- Utility (1 chain of 5 tiers each, Novice/Apprentice/Journeyman/
    // Master/Grand Master) - Support/Summoning/Enchanting/Alteration live
    // here too, per the same "singular tree, no cross-skill title" rule as
    // weapons/Smithing. ---
    constexpr std::array<SkillNode, 6> kSmithingTree = {{
        {"Novice Blacksmith",         Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Blacksmith",     Branch::OFFENSIVE, 1, "Novice Blacksmith", true},
        {"Journeyman Blacksmith",     Branch::OFFENSIVE, 2, "Apprentice Blacksmith", true},
        {"Master Blacksmith",         Branch::OFFENSIVE, 3, "Journeyman Blacksmith", true},
        {"Grand Master Blacksmith",   Branch::OFFENSIVE, 4, "Master Blacksmith", true},
        {"Legendary Blacksmith",      Branch::OFFENSIVE, 5, "Grand Master Blacksmith", true},
    }};
    // Mining (ore veins, Simulation::updateMining): working a vein trains it;
    // the level (levels across the chain, less the four free ones) opens the
    // richer seams and brings more out of each.
    constexpr std::array<SkillNode, 6> kMiningTree = {{
        {"Novice Miner",              Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Miner",          Branch::OFFENSIVE, 1, "Novice Miner", true},
        {"Journeyman Miner",          Branch::OFFENSIVE, 2, "Apprentice Miner", true},
        {"Master Miner",              Branch::OFFENSIVE, 3, "Journeyman Miner", true},
        {"Grand Master Miner",        Branch::OFFENSIVE, 4, "Master Miner", true},
        {"Legendary Miner",           Branch::OFFENSIVE, 5, "Grand Master Miner", true},
    }};
    // Herbalism (herb patches, Simulation::gatherHerb; claude/gathering-brewing.md): gathering trains it; counted as
    // Mining is, it opens the rarer herbs and brings more from each patch.
    constexpr std::array<SkillNode, 6> kHerbalismTree = {{
        {"Novice Herbalist",          Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Herbalist",      Branch::OFFENSIVE, 1, "Novice Herbalist", true},
        {"Journeyman Herbalist",      Branch::OFFENSIVE, 2, "Apprentice Herbalist", true},
        {"Master Herbalist",          Branch::OFFENSIVE, 3, "Journeyman Herbalist", true},
        {"Grand Master Herbalist",    Branch::OFFENSIVE, 4, "Master Herbalist", true},
        {"Legendary Herbalist",       Branch::OFFENSIVE, 5, "Grand Master Herbalist", true},
    }};
    constexpr std::array<SkillNode, 6> kLockpickingTree = {{
        {"Novice Locksmith",          Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Locksmith",      Branch::OFFENSIVE, 1, "Novice Locksmith", true},
        {"Journeyman Locksmith",      Branch::OFFENSIVE, 2, "Apprentice Locksmith", true},
        {"Master Locksmith",          Branch::OFFENSIVE, 3, "Journeyman Locksmith", true},
        {"Grand Master Locksmith",    Branch::OFFENSIVE, 4, "Master Locksmith", true},
        {"Legendary Locksmith",       Branch::OFFENSIVE, 5, "Grand Master Locksmith", true},
    }};
    constexpr std::array<SkillNode, 6> kSneakTree = {{
        {"Novice Shadow",             Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Shadow",         Branch::OFFENSIVE, 1, "Novice Shadow", true},
        {"Journeyman Shadow",         Branch::OFFENSIVE, 2, "Apprentice Shadow", true},
        {"Master Shadow",             Branch::OFFENSIVE, 3, "Journeyman Shadow", true},
        {"Grand Master Shadow",       Branch::OFFENSIVE, 4, "Master Shadow", true},
        {"Legendary Shadow",          Branch::OFFENSIVE, 5, "Grand Master Shadow", true},
    }};
    constexpr std::array<SkillNode, 6> kCartographerTree = {{
        {"Novice Cartographer",       Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Cartographer",   Branch::OFFENSIVE, 1, "Novice Cartographer", true},
        {"Journeyman Cartographer",   Branch::OFFENSIVE, 2, "Apprentice Cartographer", true},
        {"Master Cartographer",       Branch::OFFENSIVE, 3, "Journeyman Cartographer", true},
        {"Grand Master Cartographer", Branch::OFFENSIVE, 4, "Master Cartographer", true},
        {"Legendary Cartographer",    Branch::OFFENSIVE, 5, "Grand Master Cartographer", true},
    }};
    constexpr std::array<SkillNode, 6> kAppraisalTree = {{
        {"Novice Appraiser",          Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Appraiser",      Branch::OFFENSIVE, 1, "Novice Appraiser", true},
        {"Journeyman Appraiser",      Branch::OFFENSIVE, 2, "Apprentice Appraiser", true},
        {"Master Appraiser",          Branch::OFFENSIVE, 3, "Journeyman Appraiser", true},
        {"Grand Master Appraiser",    Branch::OFFENSIVE, 4, "Master Appraiser", true},
        {"Legendary Appraiser",       Branch::OFFENSIVE, 5, "Grand Master Appraiser", true},
    }};
    constexpr std::array<SkillNode, 6> kAthleticismTree = {{
        {"Novice Athlete",            Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Athlete",        Branch::OFFENSIVE, 1, "Novice Athlete", true},
        {"Journeyman Athlete",        Branch::OFFENSIVE, 2, "Apprentice Athlete", true},
        {"Master Athlete",            Branch::OFFENSIVE, 3, "Journeyman Athlete", true},
        {"Grand Master Athlete",      Branch::OFFENSIVE, 4, "Master Athlete", true},
        {"Legendary Athlete",         Branch::OFFENSIVE, 5, "Grand Master Athlete", true},
    }};
    constexpr std::array<SkillNode, 6> kTransfigurationTree = {{
        {"Novice Shaper",             Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Shaper",         Branch::OFFENSIVE, 1, "Novice Shaper", true},
        {"Journeyman Shaper",         Branch::OFFENSIVE, 2, "Apprentice Shaper", true},
        {"Master Shaper",             Branch::OFFENSIVE, 3, "Journeyman Shaper", true},
        {"Grand Master Shaper",       Branch::OFFENSIVE, 4, "Master Shaper", true},
        {"Legendary Shaper",          Branch::OFFENSIVE, 5, "Grand Master Shaper", true},
    }};
    constexpr std::array<SkillNode, 6> kSupportTree = {{
        {"Novice Warden",             Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Warden",         Branch::OFFENSIVE, 1, "Novice Warden", true},
        {"Journeyman Warden",         Branch::OFFENSIVE, 2, "Apprentice Warden", true},
        {"Master Warden",             Branch::OFFENSIVE, 3, "Journeyman Warden", true},
        {"Grand Master Warden",       Branch::OFFENSIVE, 4, "Master Warden", true},
        {"Legendary Warden",          Branch::OFFENSIVE, 5, "Grand Master Warden", true},
    }};
    constexpr std::array<SkillNode, 6> kSummoningTree = {{
        {"Novice Conjurer",           Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Conjurer",       Branch::OFFENSIVE, 1, "Novice Conjurer", true},
        {"Journeyman Conjurer",       Branch::OFFENSIVE, 2, "Apprentice Conjurer", true},
        {"Master Conjurer",           Branch::OFFENSIVE, 3, "Journeyman Conjurer", true},
        {"Grand Master Conjurer",     Branch::OFFENSIVE, 4, "Master Conjurer", true},
        {"Legendary Conjurer",        Branch::OFFENSIVE, 5, "Grand Master Conjurer", true},
    }};
    constexpr std::array<SkillNode, 6> kEnchantingTree = {{
        {"Novice Enchanter",          Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Enchanter",      Branch::OFFENSIVE, 1, "Novice Enchanter", true},
        {"Journeyman Enchanter",      Branch::OFFENSIVE, 2, "Apprentice Enchanter", true},
        {"Master Enchanter",          Branch::OFFENSIVE, 3, "Journeyman Enchanter", true},
        {"Grand Master Enchanter",    Branch::OFFENSIVE, 4, "Master Enchanter", true},
        {"Legendary Enchanter",       Branch::OFFENSIVE, 5, "Grand Master Enchanter", true},
    }};
    constexpr std::array<SkillNode, 6> kAlterationTree = {{
        {"Novice Alterist",           Branch::OFFENSIVE, 0, "", true},
        {"Apprentice Alterist",       Branch::OFFENSIVE, 1, "Novice Alterist", true},
        {"Journeyman Alterist",       Branch::OFFENSIVE, 2, "Apprentice Alterist", true},
        {"Master Alterist",           Branch::OFFENSIVE, 3, "Journeyman Alterist", true},
        {"Grand Master Alterist",     Branch::OFFENSIVE, 4, "Master Alterist", true},
        {"Legendary Alterist",        Branch::OFFENSIVE, 5, "Grand Master Alterist", true},
    }};

    // The level a prerequisite skill must reach before its dependent
    // unlocks - the same "level 5" threshold used everywhere else in this
    // system (branch/chain gating and, later, combination-element
    // triggering).
    constexpr int kPrerequisiteLevel = 5;
    // The level `prerequisite` has to reach before the node after it opens:
    // 5 in the element and weapon trees, mastered in a utility skill.
    constexpr int prerequisiteLevelOf(const SkillNode& prerequisite) {
        return prerequisite.utility ? capOf(prerequisite) : kPrerequisiteLevel;
    }

    // A utility skill's rank and the level within it, from a level lookup:
    // the rank is the last one whose earlier ranks are all mastered.
    struct RankAt { int rank = 0, level = 1; };
    template<size_t N, class LevelOf>
    RankAt rankAt(const std::array<SkillNode, N>& tree, LevelOf levelOf) {
        RankAt r;
        for (size_t i = 0; i < N; ++i) {
            r.rank = (int) i; r.level = levelOf(tree[i].name);
            if (i + 1 < N && r.level >= capOf(tree[i])) continue;
            break;
        }
        return r;
    }

    inline const SkillNode* findNode(const std::string& skillName) {
        for (const auto& node : kFireTree) if (skillName == node.name) return &node;
        for (const auto& node : kWaterTree) if (skillName == node.name) return &node;
        for (const auto& node : kWindTree) if (skillName == node.name) return &node;
        for (const auto& node : kEarthTree) if (skillName == node.name) return &node;
        for (const auto* t : {&kBlastTree, &kLightningTree, &kIceTree, &kPlantTree, &kLavaTree, &kSandTree})
            for (const auto& node : *t) if (skillName == node.name) return &node;
        for (const auto& node : kOneHandedTree) if (skillName == node.name) return &node;
        for (const auto& node : kTwoHandedTree) if (skillName == node.name) return &node;
        for (const auto& node : kRangedTree) if (skillName == node.name) return &node;
        for (const auto& node : kShieldTree) if (skillName == node.name) return &node;
        for (const auto& node : kSmithingTree) if (skillName == node.name) return &node;
        for (const auto& node : kMiningTree) if (skillName == node.name) return &node;
        for (const auto& node : kLockpickingTree) if (skillName == node.name) return &node;
        for (const auto& node : kHerbalismTree) if (skillName == node.name) return &node;
        for (const auto& node : kSneakTree) if (skillName == node.name) return &node;
        for (const auto& node : kCartographerTree) if (skillName == node.name) return &node;
        for (const auto& node : kAppraisalTree) if (skillName == node.name) return &node;
        for (const auto& node : kAthleticismTree) if (skillName == node.name) return &node;
        for (const auto& node : kTransfigurationTree) if (skillName == node.name) return &node;
        for (const auto& node : kSupportTree) if (skillName == node.name) return &node;
        for (const auto& node : kSummoningTree) if (skillName == node.name) return &node;
        for (const auto& node : kEnchantingTree) if (skillName == node.name) return &node;
        for (const auto& node : kAlterationTree) if (skillName == node.name) return &node;
        return nullptr;
    }

    inline const SkillNode* findPrerequisiteNode(const SkillNode& node) {
        if (std::string(node.prerequisite).empty()) return nullptr;
        return findNode(node.prerequisite);
    }

    // --- Mastery of a whole tree (Cameron, 17 Dec 2026: "I unlocked the final skill way too quickly ... you need like
    // 50% mastery in the entire skill tree under that heading, like Fire"). An element's or a weapon's first two skills
    // open as they did, 5 levels into the one before. The third, the fourth and the last also need this much of the tree:
    constexpr float kTierMastery[5] = {0.0f, 0.0f, 0.10f, 0.25f, 0.50f};
    // In an element's tree (fifteen skills) each counts up to level 20 (kMasteryCount), so half of Fire means learning it
    // broadly; a weapon's five skills count whole. Both come to about 290 levels in all.
    constexpr int kMasteryCount = 20;

    struct TreeRef { const SkillNode* nodes = nullptr; int count = 0; };
    inline TreeRef treeOf(const std::string& skill) {   // an element's, a hidden magic's or a weapon's; none for a utility skill
        static const TreeRef kAll[] = {
            {kFireTree.data(), 15}, {kWaterTree.data(), 15}, {kWindTree.data(), 15}, {kEarthTree.data(), 15}, {kBlastTree.data(), 15},
            {kLightningTree.data(), 15}, {kIceTree.data(), 15}, {kPlantTree.data(), 15}, {kLavaTree.data(), 15}, {kSandTree.data(), 15},
            {kOneHandedTree.data(), 5}, {kTwoHandedTree.data(), 5}, {kRangedTree.data(), 5}, {kShieldTree.data(), 5}};
        for (const auto& t : kAll) for (int i = 0; i < t.count; i++) if (skill == t.nodes[i].name) return t;
        return {};
    }
    // How much of the tree is learned, 0..1 (a new character's level 1s are none of it).
    template<class LevelOf>
    float masteryOf(const TreeRef& t, LevelOf levelOf) {
        int have = 0, most = 0;
        for (int i = 0; i < t.count; i++) {
            int cap = capOf(t.nodes[i]), counts = t.count > 5 && cap > kMasteryCount ? kMasteryCount : cap, lv = levelOf(t.nodes[i].name);
            most += counts - 1;
            have += (lv < counts ? lv : counts) - 1 > 0 ? (lv < counts ? lv : counts) - 1 : 0;
        }
        return most > 0 ? (float) have / (float) most : 0.0f;
    }
    inline float masteryNeeded(const SkillNode& n) { return n.utility ? 0.0f : kTierMastery[n.tier < 5 ? n.tier : 4]; }
    // Can points and practice go into this skill yet? One already begun stays open (characters from before the rule).
    template<class LevelOf>
    bool isOpen(const SkillNode& n, LevelOf levelOf) {
        const SkillNode* pre = findPrerequisiteNode(n);
        if (!pre || (!n.utility && levelOf(n.name) > 1)) return true;
        if (levelOf(pre->name) < prerequisiteLevelOf(*pre)) return false;
        float need = masteryNeeded(n);
        return need <= 0.0f || masteryOf(treeOf(n.name), levelOf) >= need - 0.0005f;
    }
}

#endif //RIFTS_SKILLTREEDATA_H
