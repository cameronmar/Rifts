#ifndef RIFTS_HIDDENMAGIC_H
#define RIFTS_HIDDENMAGIC_H

// Hidden magic (Cameron, 30 Nov 2026): two elements both at Journeyman wake a third.
//   fire + wind   -> blast        fire + water  -> lightning     water + wind -> ice
//   earth + water -> plant        fire + earth  -> lava          earth + wind -> sand
// Light (all four mastered) stays Character::checkLightUnlock.
//
// "Journeyman" is the title tree's word (TitleTree.h): every one of an element's three
// branches holds the Journeyman share of its levels (titles.json; 10% to start). Each
// woken magic gives two spells, a bolt and a wave, levelled from the weaker of its two
// elements, a little stronger than either parent's (kComboPower). Since 30 Nov each
// has a full tree of its own (nodes(); 15 skills, an ultimate at the top), shut until it
// wakes. Nothing here is saved but which ones have been announced (Character's "|hid").
//
// Rules only: no GL, no JNI, no Character.

#include <array>
#include <string>
#include "GameEnums.h"
#include "TitleTree.h"

namespace HiddenMagic {

struct Combo {
    Element element, a, b;
    const char* name;      // "Blast"
    const char* bolt;      // its bolt-tier spell
    const char* wave;      // its wave-tier spell
    const char* about;     // the line when it wakes
};

inline const std::array<Combo, 6>& combos() {
    static const std::array<Combo, 6> k = {{
        {Element::BLAST, Element::FIRE, Element::WIND, "Blast", "Concussive Burst", "Shockwave",
         "Fire fed by wind: blasts that hit like a cannon"},
        {Element::LIGHTNING, Element::FIRE, Element::WATER, "Lightning", "Spark Lance", "Chain Storm",
         "Fire and water at war: lightning"},
        {Element::ICE, Element::WATER, Element::WIND, "Ice", "Frost Shard", "Glacial Nova",
         "Water stilled by wind: ice"},
        {Element::PLANT, Element::EARTH, Element::WATER, "Plant", "Thorn Volley", "Strangling Roots",
         "Earth and water quicken: plant magic"},
        {Element::LAVA, Element::FIRE, Element::EARTH, "Lava", "Magma Bolt", "Molten Tide",
         "Fire in the earth: lava"},
        {Element::SAND, Element::EARTH, Element::WIND, "Sand", "Scouring Blast", "Sandstorm",
         "Earth carried on the wind: sand"},
    }};
    return k;
}

inline const Combo* comboOf(Element e) {
    for (const auto& c : combos()) if (c.element == e) return &c;
    return nullptr;
}
inline bool isHidden(Element e) { return comboOf(e) != nullptr; }

// Each woken magic's own tree (SkillTreeData.h): 3 branches of 5, like an element's.
inline const std::array<SkillTreeData::SkillNode, 15>& nodes(Element e) {
    using namespace SkillTreeData;
    switch (e) {
        case Element::BLAST: return kBlastTree;
        case Element::LIGHTNING: return kLightningTree;
        case Element::ICE: return kIceTree;
        case Element::PLANT: return kPlantTree;
        case Element::LAVA: return kLavaTree;
        default: return kSandTree;
    }
}
// The combination a tree skill belongs to (nullptr: not hidden magic's).
inline const Combo* comboOfSkill(const std::string& skill) {
    for (const auto& c : combos())
        for (const auto& n : nodes(c.element)) if (skill == n.name) return &c;
    return nullptr;
}
inline const Combo* comboNamed(const std::string& name) {
    for (const auto& c : combos()) if (name == c.name) return &c;
    return nullptr;
}

// Spells of woken magic hit this much harder than the parents' of the same tier.
constexpr float kComboPower = 1.15f;

// Their signature effects on an enemy they hit (Simulation::hiddenEffect). Placeholders for balance.
constexpr float kIceSlow = 3.0f;        // seconds at half pace
constexpr float kPlantRoot = 2.0f;      // seconds rooted to the spot
constexpr float kPlantHeal = 0.25f;     // of the damage done, back to you as health
constexpr float kSandBlind = 4.0f;      // seconds swinging wide (two in five miss)
constexpr float kLavaLife = 4.0f;       // seconds the ground burns
constexpr float kLavaDps = 0.15f;       // of the hit's damage, a second, to whoever stands in it
constexpr float kLavaRadius = 2.2f;
constexpr float kChainShare = 0.5f;     // lightning: the leap's damage, of the hit's
constexpr float kChainRange = 7.0f;

inline const char* treeOf(Element e) {
    switch (e) {
        case Element::FIRE: return "Fire";
        case Element::WATER: return "Water";
        case Element::WIND: return "Wind";
        case Element::EARTH: return "Earth";
        default: return "";
    }
}

// The weakest of an element's three branches, as a share of its levels (0..1).
template<class LevelOf>
float elementShare(Element e, LevelOf levelOf) {
    std::string id = treeOf(e);
    if (id.empty()) return 0.0f;
    float least = 1.0f;
    for (int b = 0; b < 3; ++b)
        if (const auto* t = TitleTree::track(id + "/" + std::to_string(b))) least = std::min(least, TitleTree::progress(*t, levelOf).share());
    return least;
}

// The Journeyman share (the title tree's second rank).
inline float journeyman() { return TitleTree::ranks().size() > 1 ? TitleTree::ranks()[1].share : 0.1f; }

template<class LevelOf>
bool awake(const Combo& c, LevelOf levelOf) {
    float need = journeyman() - 1e-4f;
    return elementShare(c.a, levelOf) >= need && elementShare(c.b, levelOf) >= need;
}

// Its first offence skill wakes at the level that opens the second (the bolt it gave
// before the trees), so waking it gives two spells to cast at once.
constexpr int kWakeLevel = SkillTreeData::kPrerequisiteLevel;

// Spell level 1..10 from the weaker parent: Journeyman is level 1, a mastered element 10.
template<class LevelOf>
int spellLevel(const Combo& c, LevelOf levelOf) {
    float s = std::min(elementShare(c.a, levelOf), elementShare(c.b, levelOf));
    float j = journeyman();
    float t = j < 1.0f ? (s - j) / (1.0f - j) : 1.0f;
    return 1 + (int) (9.0f * std::max(0.0f, std::min(1.0f, t)));
}

} // namespace HiddenMagic

#endif //RIFTS_HIDDENMAGIC_H
