#ifndef RIFTS_UTILITYPERKS_H
#define RIFTS_UTILITYPERKS_H

// The utility skills' perks (docs/UTILITY_SKILLS.md), beside the Blacksmith's
// (SmithPerks.h) and Mining's first six (Character::miningPerks). The same
// rule: reaching a rank opens something, and something lands every 5 levels
// inside it. Each perk is an Effect; a perk taken more than once (Long
// Stride I, II, III) counts up, and the numbers below say what each one is
// worth.
//
// Rules and numbers only (placeholders for balance), no Character/GL/JNI.
// Character::perks(skill) gives the Set for a character.

#include <algorithm>
#include <vector>

namespace UtilityPerks {

enum Skill {
    MINING, APPRAISAL, ATHLETICISM, CARTOGRAPHER, SNEAK, LOCKPICKING,
    SUPPORT, SUMMONING, ENCHANTING, ALTERATION, TRANSFIGURATION, HERBALISM,
    kSkillCount
};

inline const char* skillName(Skill s) {
    static const char* k[kSkillCount] = {"Mining", "Appraisal", "Athleticism", "Cartographer", "Sneak", "Lock picking",
                                         "Support", "Summoning", "Enchanting", "Alteration", "Transfiguration", "Herbalism"};
    return k[s];
}

// What a perk does. Appended, never reordered.
enum Effect {
    // Mining (after Character::miningPerks' six)
    MINE_PROSPECTOR, MINE_FOREMAN, MINE_SURE_FOOTING, MINE_SECOND_SEAM, MINE_GEM_EYE, MINE_RICH_SEAM,
    MINE_VEIN_SENSE, MINE_TIRELESS, MINE_MOTHER_LODE, MINE_HEARTSTONE, MINE_PURE_ORE, MINE_ENDLESS, MINE_LEGEND,
    // Appraisal
    APP_KEEN_EYE, APP_GOLD, APP_FAIR_PRICE, APP_SELL, APP_STONE_EYE, APP_HAGGLE, APP_BUY, APP_RARE_FINDS, APP_LEGEND_EYE,
    // Athleticism
    ATH_SPRINT, ATH_STAMINA, ATH_CATCH_BREATH, ATH_LIGHT_STEP, ATH_IRON_LUNGS, ATH_STRIDE, ATH_SECOND_WIND,
    ATH_KNUCKLES, ATH_FEATHERFOOT, ATH_LONG_ROLL, ATH_TIRELESS, ATH_FELLING,
    // Cartographer
    MAP_SURVEYOR, MAP_SIGHT, MAP_PATHFINDER, MAP_VEINS, MAP_CAMPS, MAP_ROADS, MAP_SECRETS, MAP_EXPLORER,
    // Sneak
    SNK_SOFT_STEP, SNK_QUIET, SNK_AMBUSH, SNK_SHADOW, SNK_UNNOTICED, SNK_PICKPOCKET, SNK_ASSASSIN, SNK_VANISH, SNK_UNSEEN,
    // Lock picking
    LCK_TIER, LCK_HAUL, LCK_LIGHT_FINGERS, LCK_CRACKSMAN, LCK_HEART_SEAL,
    // Support
    SUP_MEND, SUP_MEND_MORE, SUP_CLEANSE, SUP_AEGIS, SUP_AEGIS_MORE, SUP_RALLY, SUP_REVIVE, SUP_SANCTUARY,
    // Summoning
    SUM_SHADE, SUM_SHADE_HP, SUM_SHADE_DMG, SUM_SECOND, SUM_CASTER, SUM_THIRD, SUM_LEGION,
    // Enchanting
    ENC_FLAME, ENC_EDGE, ENC_FROST, ENC_WARDING, ENC_DRINKER, ENC_LUCK, ENC_TWIN,
    // Alteration
    ALT_STONESKIN, ALT_SKIN_MORE, ALT_FEATHERWEIGHT, ALT_HASTE, ALT_HASTE_MORE, ALT_IRONBLOOD, ALT_TIMESLIP,
    // Transfiguration
    TRF_BEAST_SENSE, TRF_CLAWS, TRF_HIDE, TRF_WOLF_RUN, TRF_FERAL, TRF_REGEN, TRF_ASPECT,
    // Herbalism (claude/gathering-brewing.md) [placeholder]
    HRB_GREEN_THUMB, HRB_QUICK_ROOTS, HRB_HERB_SENSE, HRB_RARE_FIND, HRB_THRIFTY_BREW, HRB_EVERGREEN,
    MAP_HERBS, MAP_LORE, MAP_PRIZES,
    kEffectCount
};

struct Def {
    Skill skill;
    int rank;            // 0 Novice .. 5 Legendary
    int level;           // that rank's level (1: on reaching it)
    Effect effect;
    const char* name;
    const char* about;
};

inline const std::vector<Def>& all() {
    static const std::vector<Def> k = {
        // --- Mining: the rest of the table (the first six are Character::miningPerks) ---
        {MINING, 2, 5,  MINE_PROSPECTOR,   "Prospector",      "Ore veins show on the map"},
        {MINING, 3, 10, MINE_FOREMAN,      "Foreman",         "The town's mine digs a fifth more"},
        {MINING, 3, 15, MINE_SURE_FOOTING, "Sure Footing",    "Each swing of the pick trains Mining a fifth more"},
        {MINING, 3, 20, MINE_SECOND_SEAM,  "Second Seam",     "1 in 5 veins can be worked twice"},
        {MINING, 4, 5,  MINE_GEM_EYE,      "Gem Eye",         "Stones from veins are a grade better"},
        {MINING, 4, 10, MINE_RICH_SEAM,    "Rich Seam",       "+3 more ore a vein"},
        {MINING, 4, 15, MINE_VEIN_SENSE,   "Vein Sense",      "The nearest unworked vein is marked on the map"},
        {MINING, 4, 20, MINE_TIRELESS,     "Tireless",        "Veins come back in half the time"},
        {MINING, 4, 25, MINE_MOTHER_LODE,  "Mother Lode",     "1 in 20 veins gives double"},
        {MINING, 5, 5,  MINE_HEARTSTONE,   "Heartstone",      "1 in 50 veins gives a Legendary stone"},
        {MINING, 5, 10, MINE_FOREMAN,      "Master Foreman",  "The town's mine digs another 30% more"},
        {MINING, 5, 15, MINE_PURE_ORE,     "Pure Ore",        "+1 more ore a vein"},
        {MINING, 5, 20, MINE_ENDLESS,      "Endless Seam",    "Veins come back in a quarter of the time"},
        {MINING, 5, 30, MINE_LEGEND,       "Legend of the Deep", "Every vein gives a mana stone"},

        // --- Appraisal ---
        {APPRAISAL, 0, 1,  APP_KEEN_EYE,   "Keen Eye",        "Gear drops 3% likelier"},
        {APPRAISAL, 0, 5,  APP_GOLD,       "Coin Sense",      "Enemies drop 5% more gold"},
        {APPRAISAL, 1, 1,  APP_FAIR_PRICE, "Fair Price",      "The counter pays 5% more for what you sell"},
        {APPRAISAL, 1, 5,  APP_GOLD,       "Coin Sense II",   "Another 5% more gold"},
        {APPRAISAL, 1, 10, APP_SELL,       "Bargainer",       "The counter pays another 2% more"},
        {APPRAISAL, 2, 1,  APP_STONE_EYE,  "Stone Eye",       "Elites and better drop an extra mana stone"},
        {APPRAISAL, 2, 5,  APP_SELL,       "Bargainer II",    "The counter pays another 2% more"},
        {APPRAISAL, 2, 10, APP_GOLD,       "Coin Sense III",  "Another 5% more gold"},
        {APPRAISAL, 2, 15, APP_SELL,       "Bargainer III",   "The counter pays another 2% more"},
        {APPRAISAL, 3, 1,  APP_HAGGLE,     "Haggle",          "Shops sell to you 5% cheaper"},
        {APPRAISAL, 3, 5,  APP_GOLD,       "Coin Sense IV",   "Another 5% more gold"},
        {APPRAISAL, 3, 10, APP_BUY,        "Hard Bargain",    "Another 1% off in shops"},
        {APPRAISAL, 3, 15, APP_SELL,       "Bargainer IV",    "The counter pays another 2% more"},
        {APPRAISAL, 3, 20, APP_BUY,        "Hard Bargain II", "Another 1% off in shops"},
        {APPRAISAL, 4, 1,  APP_RARE_FINDS, "Rare Finds",      "Gear drops a quarter more often"},
        {APPRAISAL, 4, 5,  APP_GOLD,       "Coin Sense V",    "Another 5% more gold"},
        {APPRAISAL, 4, 10, APP_SELL,       "Bargainer V",     "The counter pays another 2% more"},
        {APPRAISAL, 4, 15, APP_BUY,        "Hard Bargain III","Another 1% off in shops"},
        {APPRAISAL, 4, 20, APP_GOLD,       "Coin Sense VI",   "Another 5% more gold"},
        {APPRAISAL, 4, 25, APP_SELL,       "Bargainer VI",    "The counter pays another 2% more"},
        {APPRAISAL, 5, 1,  APP_LEGEND_EYE, "Legend's Eye",    "1 in 10 stone drops comes a grade better"},
        {APPRAISAL, 5, 10, APP_BUY,        "Hard Bargain IV", "Another 1% off in shops"},
        {APPRAISAL, 5, 20, APP_GOLD,       "Coin Sense VII",  "Another 5% more gold"},
        {APPRAISAL, 5, 30, APP_SELL,       "Merchant Prince", "The counter pays another 2% more"},

        // --- Athleticism ---
        {ATHLETICISM, 0, 1,  ATH_SPRINT,       "Sprint",          "Run 6% faster"},
        {ATHLETICISM, 0, 5,  ATH_STAMINA,      "Deep Breath",     "Stamina +5%"},
        {ATHLETICISM, 1, 1,  ATH_CATCH_BREATH, "Catch Breath",    "Stamina comes back 25% faster"},
        {ATHLETICISM, 1, 5,  ATH_LIGHT_STEP,   "Light Step",      "Dodges and rolls cost 8% less stamina"},
        {ATHLETICISM, 1, 10, ATH_LIGHT_STEP,   "Light Step II",   "Another 8% less"},
        {ATHLETICISM, 2, 1,  ATH_IRON_LUNGS,   "Iron Lungs",      "+15 stamina"},
        {ATHLETICISM, 2, 5,  ATH_STRIDE,       "Long Stride",     "Run 2% faster"},
        {ATHLETICISM, 2, 10, ATH_STRIDE,       "Long Stride II",  "Run another 2% faster"},
        {ATHLETICISM, 2, 15, ATH_STRIDE,       "Long Stride III", "Run another 2% faster"},
        {ATHLETICISM, 3, 1,  ATH_SECOND_WIND,  "Second Wind",     "Once a minute, stamina refills when it runs dry"},
        {ATHLETICISM, 3, 5,  ATH_KNUCKLES,     "Hard Knuckles",   "Unarmed and fist blows 6% harder"},
        {ATHLETICISM, 3, 10, ATH_KNUCKLES,     "Hard Knuckles II",  "Another 6%"},
        {ATHLETICISM, 3, 15, ATH_KNUCKLES,     "Hard Knuckles III", "Another 6%"},
        {ATHLETICISM, 3, 20, ATH_KNUCKLES,     "Hard Knuckles IV",  "Another 6%"},
        {ATHLETICISM, 4, 1,  ATH_FEATHERFOOT,  "Featherfoot",     "1 in 3 rolls costs no stamina"},
        {ATHLETICISM, 4, 5,  ATH_LONG_ROLL,    "Long Roll",       "Dodges and rolls carry 4% further"},
        {ATHLETICISM, 4, 10, ATH_LONG_ROLL,    "Long Roll II",    "Another 4%"},
        {ATHLETICISM, 4, 15, ATH_LONG_ROLL,    "Long Roll III",   "Another 4%"},
        {ATHLETICISM, 4, 20, ATH_LONG_ROLL,    "Long Roll IV",    "Another 4%"},
        {ATHLETICISM, 4, 25, ATH_LONG_ROLL,    "Long Roll V",     "Another 4%"},
        {ATHLETICISM, 5, 1,  ATH_TIRELESS,     "Tireless",        "With no fight on, stamina comes back three times as fast"},
        {ATHLETICISM, 5, 5,  ATH_FELLING,      "Felling Blow",    "Unarmed and fist blows 5% harder"},
        {ATHLETICISM, 5, 15, ATH_FELLING,      "Felling Blow II", "Another 5%"},
        {ATHLETICISM, 5, 30, ATH_FELLING,      "Felling Blow III","Another 5%"},

        // --- Cartographer ---
        {CARTOGRAPHER, 0, 1,  MAP_SURVEYOR,  "Surveyor",        "The map clears 15% further round you"},
        {CARTOGRAPHER, 0, 5,  MAP_SIGHT,     "Long Sight",      "Another 5% further"},
        {CARTOGRAPHER, 1, 1,  MAP_PATHFINDER,"Pathfinder",      "Walk and run 3% faster"},
        {CARTOGRAPHER, 1, 5,  MAP_SIGHT,     "Long Sight II",   "Another 5% further"},
        {CARTOGRAPHER, 1, 10, MAP_SIGHT,     "Long Sight III",  "Another 5% further"},
        {CARTOGRAPHER, 2, 1,  MAP_VEINS,     "Seam Charts",     "Ore veins show on the map"},
        {CARTOGRAPHER, 2, 10, MAP_HERBS,     "Herb Charts",     "Herb patches show on the map"},
        {CARTOGRAPHER, 3, 1,  MAP_CAMPS,     "War Charts",      "Enemies show on the map before you see them"},
        {CARTOGRAPHER, 3, 10, MAP_LORE,      "Storied Charts",  "Unread notes and places of interest are marked [placeholder]"},
        {CARTOGRAPHER, 4, 1,  MAP_ROADS,     "Old Roads",       "Walk and run another 4% faster"},
        {CARTOGRAPHER, 4, 15, MAP_SIGHT,     "Long Sight VI",   "Another 5% further"},
        {CARTOGRAPHER, 5, 1,  MAP_EXPLORER,  "Born Explorer",   "Each place you go is fully drawn when you arrive"},
        {CARTOGRAPHER, 5, 5,  MAP_SECRETS,   "Secret Ways",     "Chests and caches with something in them are marked"},
        {CARTOGRAPHER, 5, 10, MAP_PRIZES,    "Treasure Hunter", "Hidden caches and the Wanderer's gear are marked, clues or not [placeholder]"},

        // --- Sneak ---
        {SNEAK, 0, 1,  SNK_SOFT_STEP,  "Soft Step",        "Enemies notice you 15% closer"},
        {SNEAK, 0, 5,  SNK_QUIET,      "Quiet Feet",       "Another 5% closer"},
        {SNEAK, 1, 1,  SNK_AMBUSH,     "Ambush",           "Your first blow on enemies that haven't seen you does double"},
        {SNEAK, 1, 5,  SNK_QUIET,      "Quiet Feet II",    "Another 5% closer"},
        {SNEAK, 1, 10, SNK_SHADOW,     "Shadow Craft",     "Ambush blows another 25% harder"},
        {SNEAK, 2, 1,  SNK_PICKPOCKET, "Pickpocket",       "An ambush lifts the enemy's purse: gold on the first blow"},
        {SNEAK, 2, 5,  SNK_QUIET,      "Quiet Feet III",   "Another 5% closer"},
        {SNEAK, 2, 10, SNK_UNNOTICED,  "Unnoticed",        "The rest of a pack joins the fight a second later"},
        {SNEAK, 2, 15, SNK_SHADOW,     "Shadow Craft II",  "Ambush blows another 25% harder"},
        {SNEAK, 3, 1,  SNK_ASSASSIN,   "Assassin",         "Ambush blows do triple"},
        {SNEAK, 3, 10, SNK_QUIET,      "Quiet Feet IV",    "Another 5% closer"},
        {SNEAK, 3, 20, SNK_SHADOW,     "Shadow Craft III", "Ambush blows another 25% harder"},
        {SNEAK, 4, 1,  SNK_VANISH,     "Vanish",           "Once a fight, a blow that would drop you below a fifth misses"},
        {SNEAK, 4, 15, SNK_QUIET,      "Quiet Feet V",     "Another 5% closer"},
        {SNEAK, 5, 1,  SNK_UNSEEN,     "Unseen",           "Enemies notice you only within half their range"},
        {SNEAK, 5, 20, SNK_SHADOW,     "Shadow Craft IV",  "Ambush blows another 25% harder"},

        // --- Lock picking: ranks open locks (Interactables' lock tiers) ---
        {LOCKPICKING, 0, 1,  LCK_TIER,          "Simple locks",    "Open simple locks"},
        {LOCKPICKING, 0, 5,  LCK_HAUL,          "Deep Pockets",    "Locked chests give 10% more"},
        {LOCKPICKING, 1, 1,  LCK_TIER,          "Sturdy locks",    "Open sturdy locks"},
        {LOCKPICKING, 1, 10, LCK_HAUL,          "Deep Pockets II", "Another 10%"},
        {LOCKPICKING, 2, 1,  LCK_TIER,          "Iron locks",      "Open iron locks"},
        {LOCKPICKING, 2, 10, LCK_LIGHT_FINGERS, "Light Fingers",   "Locked chests give a mana stone"},
        {LOCKPICKING, 3, 1,  LCK_TIER,          "Guarded locks",   "Open guarded locks"},
        {LOCKPICKING, 3, 10, LCK_HAUL,          "Deep Pockets III","Another 10%"},
        {LOCKPICKING, 4, 1,  LCK_TIER,          "Warded locks",    "Open warded locks"},
        {LOCKPICKING, 4, 15, LCK_CRACKSMAN,     "Cracksman",       "Locked chests give twice the components"},
        {LOCKPICKING, 5, 1,  LCK_HEART_SEAL,    "Heart-sealed locks", "Open Heart-sealed locks"},
        {LOCKPICKING, 5, 20, LCK_HAUL,          "Deep Pockets IV", "Another 10%"},

        // --- Support (passive until it has cast buttons) ---
        {SUPPORT, 0, 1,  SUP_MEND,       "Mend",            "With no fight on, you heal 2% of your health a second"},
        {SUPPORT, 0, 5,  SUP_MEND_MORE,  "Mend II",         "Mend heals another 1% a second"},
        {SUPPORT, 1, 1,  SUP_CLEANSE,    "Cleanse",         "Raising a ward clears burns, bleeds and poisons"},
        {SUPPORT, 1, 10, SUP_MEND_MORE,  "Mend III",        "Another 1% a second"},
        {SUPPORT, 2, 1,  SUP_AEGIS,      "Aegis",           "Once a fight, dropping below a third raises a shield of 20% of your health"},
        {SUPPORT, 2, 10, SUP_AEGIS_MORE, "Aegis II",        "The shield holds another 10%"},
        {SUPPORT, 3, 1,  SUP_RALLY,      "Rally",           "Allies and summons heal 2% a second in a fight"},
        {SUPPORT, 3, 15, SUP_AEGIS_MORE, "Aegis III",       "Another 10%"},
        {SUPPORT, 4, 1,  SUP_REVIVE,     "Second Life",     "Once a fight, a killing blow leaves you at a quarter"},
        {SUPPORT, 5, 1,  SUP_SANCTUARY,  "Sanctuary",       "Mend works in a fight too, at half"},

        // --- Summoning: a bound shade fights beside you ---
        {SUMMONING, 0, 1,  SUM_SHADE,     "Bound Shade",     "When a fight starts, a shade-bound warrior stands with you"},
        {SUMMONING, 0, 5,  SUM_SHADE_HP,  "Sturdy Bond",     "Your shades have 15% more health"},
        {SUMMONING, 1, 5,  SUM_SHADE_DMG, "Sharp Bond",      "Your shades hit 15% harder"},
        {SUMMONING, 1, 10, SUM_SHADE_HP,  "Sturdy Bond II",  "Another 15%"},
        {SUMMONING, 2, 1,  SUM_SECOND,    "Twin Bond",       "A second shade"},
        {SUMMONING, 2, 10, SUM_SHADE_DMG, "Sharp Bond II",   "Another 15%"},
        {SUMMONING, 3, 1,  SUM_CASTER,    "Shade Caster",    "One shade casts from range"},
        {SUMMONING, 3, 15, SUM_SHADE_HP,  "Sturdy Bond III", "Another 15%"},
        {SUMMONING, 4, 1,  SUM_THIRD,     "Third Bond",      "A third shade"},
        {SUMMONING, 4, 15, SUM_SHADE_DMG, "Sharp Bond III",  "Another 15%"},
        {SUMMONING, 5, 1,  SUM_LEGION,    "Legion",          "A fourth shade, and all of them 25% stronger"},

        // --- Enchanting: the runes you know are on what you wear, and on what you forge ---
        {ENCHANTING, 0, 1,  ENC_FLAME,   "Flame Rune",      "Runes on your weapon: blows 4% harder"},
        {ENCHANTING, 1, 1,  ENC_WARDING, "Warding Rune",    "Runes on your armour: its Defence counts 6% more"},
        {ENCHANTING, 1, 10, ENC_FLAME,   "Flame Rune II",   "Another 4%"},
        {ENCHANTING, 2, 1,  ENC_EDGE,    "Keen Rune",       "Pieces you forge last a fifth longer"},
        {ENCHANTING, 2, 10, ENC_WARDING, "Warding Rune II", "Another 6%"},
        {ENCHANTING, 3, 1,  ENC_DRINKER, "Drinker Rune",    "Your blows heal you for 2% of their damage"},
        {ENCHANTING, 3, 15, ENC_FLAME,   "Flame Rune III",  "Another 4%"},
        {ENCHANTING, 4, 1,  ENC_LUCK,    "Fortune Rune",    "Stats on pieces you forge can go 4% higher"},
        {ENCHANTING, 4, 15, ENC_WARDING, "Warding Rune III","Another 6%"},
        {ENCHANTING, 5, 1,  ENC_TWIN,    "Twin Runes",      "Every rune above counts half again"},

        // --- Alteration: your own body changed ---
        {ALTERATION, 0, 1,  ALT_STONESKIN,     "Stoneskin",       "Blows on you 4% lighter"},
        {ALTERATION, 0, 5,  ALT_SKIN_MORE,     "Stoneskin II",    "Another 2%"},
        {ALTERATION, 1, 1,  ALT_FEATHERWEIGHT, "Featherweight",   "Heavy armour's stamina cost halved"},
        {ALTERATION, 1, 10, ALT_SKIN_MORE,     "Stoneskin III",   "Another 2%"},
        {ALTERATION, 2, 1,  ALT_HASTE,         "Haste",           "Swing 5% faster"},
        {ALTERATION, 2, 10, ALT_HASTE_MORE,    "Haste II",        "Another 3%"},
        {ALTERATION, 3, 1,  ALT_IRONBLOOD,     "Ironblood",       "Burns, bleeds and poisons do half"},
        {ALTERATION, 3, 15, ALT_SKIN_MORE,     "Stoneskin IV",    "Another 2%"},
        {ALTERATION, 4, 1,  ALT_HASTE_MORE,    "Haste III",       "Another 3%"},
        {ALTERATION, 4, 20, ALT_SKIN_MORE,     "Stoneskin V",     "Another 2%"},
        {ALTERATION, 5, 1,  ALT_TIMESLIP,      "Timeslip",        "Dodges and rolls are a fifth quicker"},

        // --- Transfiguration: the beast in you ---
        {TRANSFIGURATION, 0, 1,  TRF_BEAST_SENSE, "Beast Sense",   "Enemies out of sight are marked a third further away"},
        {TRANSFIGURATION, 0, 5,  TRF_CLAWS,       "Claws",         "Unarmed and fist blows 8% harder"},
        {TRANSFIGURATION, 1, 1,  TRF_HIDE,        "Thick Hide",    "+8% health"},
        {TRANSFIGURATION, 1, 10, TRF_CLAWS,       "Claws II",      "Another 8%"},
        {TRANSFIGURATION, 2, 1,  TRF_WOLF_RUN,    "Wolf's Run",    "Run 5% faster"},
        {TRANSFIGURATION, 2, 10, TRF_HIDE,        "Thick Hide II", "Another 8%"},
        {TRANSFIGURATION, 3, 1,  TRF_FERAL,       "Feral",         "Below half health, your blows are 15% harder"},
        {TRANSFIGURATION, 3, 15, TRF_CLAWS,       "Claws III",     "Another 8%"},
        {TRANSFIGURATION, 4, 1,  TRF_REGEN,       "Regrowth",      "Heal 1% of your health a second, in a fight or not"},
        {TRANSFIGURATION, 4, 15, TRF_HIDE,        "Thick Hide III","Another 8%"},
        {TRANSFIGURATION, 5, 1,  TRF_ASPECT,      "Beast Aspect",  "Below half health: 15% lighter blows on you and 10% faster swings"},
        // Herbalism [placeholder]: a rank opens its herbs (StoryData::herbNeeded), something every 5 levels.
        {HERBALISM, 0, 5,  HRB_GREEN_THUMB,  "Green Thumb",    "+1 herb from every patch"},
        {HERBALISM, 1, 5,  HRB_QUICK_ROOTS,  "Quick Roots",    "Patches grow back a third sooner"},
        {HERBALISM, 1, 10, HRB_GREEN_THUMB,  "Green Thumb II", "+1 more herb from every patch"},
        {HERBALISM, 2, 5,  HRB_HERB_SENSE,   "Herb Sense",     "Herb patches show on the map"},
        {HERBALISM, 2, 10, HRB_RARE_FIND,    "Rare Find",      "1 in 8 patches gives a herb of the next kind up"},
        {HERBALISM, 3, 5,  HRB_THRIFTY_BREW, "Thrifty Brewer", "Brews cost a quarter fewer herbs"},
        {HERBALISM, 3, 15, HRB_GREEN_THUMB,  "Green Thumb III","+1 more herb from every patch"},
        {HERBALISM, 4, 10, HRB_QUICK_ROOTS,  "Quick Roots II", "Patches grow back faster still"},
        {HERBALISM, 5, 1,  HRB_EVERGREEN,    "Evergreen",      "Patches never run out for you"},
    };
    return k;
}

// The perks a character holds, per Effect: how many times.
struct Set {
    int n[kEffectCount] = {};
    int count(Effect e) const { return n[e]; }
    bool has(Effect e) const { return n[e] > 0; }

    // Mining
    float mineForeman() const { return 1.0f + (n[MINE_FOREMAN] >= 1 ? 0.2f : 0.0f) + (n[MINE_FOREMAN] >= 2 ? 0.3f : 0.0f); }
    int mineExtraOre() const { return 3 * n[MINE_RICH_SEAM] + n[MINE_PURE_ORE]; }
    float mineRegrow() const { return has(MINE_ENDLESS) ? 0.25f : has(MINE_TIRELESS) ? 0.5f : 1.0f; }
    int herbExtra() const { return n[HRB_GREEN_THUMB]; }
    float herbRegrow() const { return has(HRB_EVERGREEN) ? 0.05f : n[HRB_QUICK_ROOTS] >= 2 ? 0.45f : has(HRB_QUICK_ROOTS) ? 0.67f : 1.0f; }
    // Appraisal
    float goldMult() const { return 1.0f + 0.05f * n[APP_GOLD]; }
    float gearChanceAdd() const { return has(APP_KEEN_EYE) ? 0.03f : 0.0f; }
    float gearChanceMult() const { return has(APP_RARE_FINDS) ? 1.25f : 1.0f; }
    float sellMult() const {
        return 1.0f + (has(APP_FAIR_PRICE) ? 0.05f : 0.0f) + 0.02f * n[APP_SELL];
    }
    float buyMult() const { return (has(APP_HAGGLE) ? 0.95f : 1.0f) - 0.01f * n[APP_BUY]; }
    // Athleticism (and the others that move the body)
    float runMult() const {
        return 1.0f + (has(ATH_SPRINT) ? 0.06f : 0.0f) + 0.02f * n[ATH_STRIDE]
                    + (has(MAP_PATHFINDER) ? 0.03f : 0.0f) + (has(MAP_ROADS) ? 0.04f : 0.0f) + (has(TRF_WOLF_RUN) ? 0.05f : 0.0f);
    }
    float staminaMult() const { return has(ATH_STAMINA) ? 1.05f : 1.0f; }
    float staminaFlat() const { return has(ATH_IRON_LUNGS) ? 15.0f : 0.0f; }
    float staminaRegenMult(bool fighting) const {
        float f = has(ATH_CATCH_BREATH) ? 1.25f : 1.0f;
        return !fighting && has(ATH_TIRELESS) ? f * 3.0f : f;
    }
    float dodgeCostMult() const { return 1.0f - 0.08f * n[ATH_LIGHT_STEP]; }
    float dodgeReachMult() const { return 1.0f + 0.04f * n[ATH_LONG_ROLL]; }
    float dodgeSpeedMult() const { return has(ALT_TIMESLIP) ? 1.2f : 1.0f; }
    float unarmedMult() const { return 1.0f + 0.06f * n[ATH_KNUCKLES] + 0.05f * n[ATH_FELLING] + 0.08f * n[TRF_CLAWS]; }
    // Cartographer
    float revealMult() const { return 1.0f + (has(MAP_SURVEYOR) ? 0.15f : 0.0f) + 0.05f * n[MAP_SIGHT]; }
    // Sneak
    float noticeMult() const {
        float f = 1.0f - (has(SNK_SOFT_STEP) ? 0.15f : 0.0f) - 0.05f * n[SNK_QUIET];
        return has(SNK_UNSEEN) ? std::min(f, 0.5f) : f;
    }
    float ambushMult() const {
        if (!has(SNK_AMBUSH)) return 1.0f;
        return (has(SNK_ASSASSIN) ? 3.0f : 2.0f) * (1.0f + 0.25f * n[SNK_SHADOW]);
    }
    // Lock picking: the highest lock tier opened (1 simple .. 6 Heart-sealed), 0 none.
    int lockTier() const { return n[LCK_TIER] + (has(LCK_HEART_SEAL) ? 1 : 0); }
    float chestMult() const { return 1.0f + 0.1f * n[LCK_HAUL]; }
    // Support
    float mendPerSec(bool fighting) const {
        if (!has(SUP_MEND)) return 0.0f;
        float f = 0.02f + 0.01f * n[SUP_MEND_MORE];
        if (!fighting) return f;
        return has(SUP_SANCTUARY) ? f * 0.5f : 0.0f;
    }
    float aegisShare() const { return has(SUP_AEGIS) ? 0.2f + 0.1f * n[SUP_AEGIS_MORE] : 0.0f; }
    // Summoning
    int shades() const {
        if (!has(SUM_SHADE)) return 0;
        return 1 + has(SUM_SECOND) + has(SUM_THIRD) + has(SUM_LEGION);
    }
    float shadeHpMult() const { return (1.0f + 0.15f * n[SUM_SHADE_HP]) * (has(SUM_LEGION) ? 1.25f : 1.0f); }
    float shadeDmgMult() const { return (1.0f + 0.15f * n[SUM_SHADE_DMG]) * (has(SUM_LEGION) ? 1.25f : 1.0f); }
    // Enchanting (on pieces forged from now on, or on the wearer)
    float twin() const { return has(ENC_TWIN) ? 1.5f : 1.0f; }
    float enchantDamage() const { return 1.0f + 0.04f * n[ENC_FLAME] * twin(); }
    float enchantDefence() const { return 1.0f + 0.06f * n[ENC_WARDING] * twin(); }
    float enchantDurability() const { return 1.0f + (has(ENC_EDGE) ? 0.2f * twin() : 0.0f); }
    float enchantRange() const { return 1.0f + (has(ENC_LUCK) ? 0.04f * twin() : 0.0f); }
    float lifeDrink() const { return has(ENC_DRINKER) ? 0.02f * twin() : 0.0f; }
    // Alteration and Transfiguration
    float hurtMult(bool low) const {
        float f = 1.0f - (has(ALT_STONESKIN) ? 0.04f : 0.0f) - 0.02f * n[ALT_SKIN_MORE];
        if (low && has(TRF_ASPECT)) f *= 0.85f;
        return f;
    }
    float swingMult(bool low) const {
        float f = 1.0f + (has(ALT_HASTE) ? 0.05f : 0.0f) + 0.03f * n[ALT_HASTE_MORE];
        if (low && has(TRF_ASPECT)) f += 0.10f;
        return f;
    }
    float blowMult(bool low) const { return low && has(TRF_FERAL) ? 1.15f : 1.0f; }
    float healthMult() const { return 1.0f + 0.08f * n[TRF_HIDE]; }
    float regenPerSec() const { return has(TRF_REGEN) ? 0.01f : 0.0f; }
    float dotMult() const { return has(ALT_IRONBLOOD) ? 0.5f : 1.0f; }
};

// A perk is held once its rank is passed, or `level` is reached within it.
// rank/level: the skill's (SkillTreeData::rankAt); level 0 means untrained.
inline bool held(const Def& d, int rank, int level) {
    if (level <= 0 && rank == 0) return false;
    return rank > d.rank || (rank == d.rank && level >= d.level);
}

} // namespace UtilityPerks

#endif //RIFTS_UTILITYPERKS_H
