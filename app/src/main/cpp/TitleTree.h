#ifndef RIFTS_TITLETREE_H
#define RIFTS_TITLETREE_H

// The title tree (the skill screen, 30 Nov 2026, Cameron): skills are chosen one at a
// time from placeholders, and they grow a tree of title circles.
//
// - A title circle is one skill family (Fire, One-Handed, Smithing...). Around it sit
//   three placeholders: the three skills that keep the title (an element's three
//   branches; a weapon's or utility's own chain and two companions).
// - A title ranks up (Apprentice .. Legendary) only when all three pass the threshold.
// - From any placeholder a different family grows a new title circle further out; its
//   title pairs the circle it grew from with the new family ("fire assassin").
// - A family is on the tree once: choosing it again goes to where it is.
// - Unlearning a title (one nothing else grew from) gives back the points spent through
//   it, less one.
// - The player wears one title (Cameron, 30 Nov): it shows over the character with their
//   name, and only its rank boosts its three skills, so titles never stack.
//
// Data and rules only (no GL, no JNI, no Character). The names live in
// assets/titles.json so they can be changed without code (loadNames); the defaults
// below match it. Layout (where a circle sits) is the screen's, kept here so it stays put.

#include <algorithm>
#include <array>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "SkillTreeData.h"
#include "ThirdParty/json.hpp"

namespace TitleTree {

enum Cat { MAGIC, WEAPONS, UTILITY };

// A track: what one placeholder trains. An element's branch (its five nodes), or a
// whole weapon or utility chain.
struct Track {
    std::string id;                    // "Fire/0" (a branch) or "Smithing" (a chain)
    std::string label;                 // what the placeholder says
    std::vector<const SkillTreeData::SkillNode*> nodes;
};

struct Family {
    std::string id, name;              // id: the skill-web tree's id ("Fire", "One-Handed", "Smithing")
    Cat cat;
    std::string adj, noun, solo;       // "Fire" + "mage"; alone: "fire mage"
    std::array<std::string, 3> tracks; // Track ids
};

namespace detail {
    template<size_t N>
    std::vector<const SkillTreeData::SkillNode*> branch(const std::array<SkillTreeData::SkillNode, N>& t, SkillTreeData::Branch b) {
        std::vector<const SkillTreeData::SkillNode*> v;
        for (const auto& n : t) if (n.branch == b) v.push_back(&n);
        return v;
    }
    template<size_t N>
    std::vector<const SkillTreeData::SkillNode*> chain(const std::array<SkillTreeData::SkillNode, N>& t) {
        std::vector<const SkillTreeData::SkillNode*> v;
        for (const auto& n : t) v.push_back(&n);
        return v;
    }
}

inline const std::vector<Track>& tracks() {
    using namespace SkillTreeData;
    using detail::branch; using detail::chain;
    static const std::vector<Track> k = [] {
        std::vector<Track> v;
        auto element = [&](const char* id, auto& tree, const char* off, const char* def, const char* pas) {
            v.push_back({std::string(id) + "/0", off, branch(tree, Branch::OFFENSIVE)});
            v.push_back({std::string(id) + "/1", def, branch(tree, Branch::DEFENSIVE)});
            v.push_back({std::string(id) + "/2", pas, branch(tree, Branch::PASSIVE)});
        };
        element("Fire", kFireTree, "Fire offence", "Fire wards", "Fire within");
        element("Water", kWaterTree, "Water offence", "Water wards", "Water within");
        element("Wind", kWindTree, "Wind offence", "Wind wards", "Wind within");
        element("Earth", kEarthTree, "Earth offence", "Earth wards", "Earth within");
        // Hidden magic's trees (HiddenMagic.h): families only once woken (Renderer::getTitleTree).
        element("Blast", kBlastTree, "Blast offence", "Blast wards", "Blast within");
        element("Lightning", kLightningTree, "Lightning offence", "Lightning wards", "Lightning within");
        element("Ice", kIceTree, "Ice offence", "Ice wards", "Ice within");
        element("Plant", kPlantTree, "Plant offence", "Plant wards", "Plant within");
        element("Lava", kLavaTree, "Lava offence", "Lava wards", "Lava within");
        element("Sand", kSandTree, "Sand offence", "Sand wards", "Sand within");
        v.push_back({"One-Handed", "Sword", chain(kOneHandedTree)});
        v.push_back({"Two-Handed", "Greatsword", chain(kTwoHandedTree)});
        v.push_back({"Ranged", "Bow", chain(kRangedTree)});
        v.push_back({"Shield", "Shield", chain(kShieldTree)});
        v.push_back({"Smithing", "Smithing", chain(kSmithingTree)});
        v.push_back({"Mining", "Mining", chain(kMiningTree)});
        v.push_back({"Lock picking", "Lock picking", chain(kLockpickingTree)});
        v.push_back({"Sneak", "Sneak", chain(kSneakTree)});
        v.push_back({"Cartographer", "Cartography", chain(kCartographerTree)});
        v.push_back({"Appraisal", "Appraisal", chain(kAppraisalTree)});
        v.push_back({"Athleticism", "Athleticism", chain(kAthleticismTree)});
        v.push_back({"Transfiguration", "Transfiguration", chain(kTransfigurationTree)});
        v.push_back({"Support", "Support", chain(kSupportTree)});
        v.push_back({"Summoning", "Summoning", chain(kSummoningTree)});
        v.push_back({"Enchanting", "Enchanting", chain(kEnchantingTree)});
        v.push_back({"Alteration", "Alteration", chain(kAlterationTree)});
        return v;
    }();
    return k;
}

inline const Track* track(const std::string& id) {
    for (const auto& t : tracks()) if (t.id == id) return &t;
    return nullptr;
}

// The families and their names: defaults, replaced by assets/titles.json when it loads.
inline std::vector<Family>& familiesMut() {
    static std::vector<Family> k = {
        {"Fire", "Fire", MAGIC, "Fire", "mage", "fire mage", {"Fire/0", "Fire/1", "Fire/2"}},
        {"Water", "Water", MAGIC, "Tide", "mage", "water mage", {"Water/0", "Water/1", "Water/2"}},
        {"Wind", "Wind", MAGIC, "Storm", "mage", "wind mage", {"Wind/0", "Wind/1", "Wind/2"}},
        {"Earth", "Earth", MAGIC, "Stone", "mage", "earth mage", {"Earth/0", "Earth/1", "Earth/2"}},
        {"Support", "Support", MAGIC, "Mending", "healer", "healer", {"Support", "Alteration", "Enchanting"}},
        {"Summoning", "Summoning", MAGIC, "Bound", "summoner", "summoner", {"Summoning", "Support", "Enchanting"}},
        {"Enchanting", "Enchanting", MAGIC, "Rune", "enchanter", "enchanter", {"Enchanting", "Smithing", "Support"}},
        {"Alteration", "Alteration", MAGIC, "Shifting", "alterist", "alterist", {"Alteration", "Transfiguration", "Support"}},
        {"Transfiguration", "Transfiguration", MAGIC, "Beast", "shaper", "shaper", {"Transfiguration", "Alteration", "Athleticism"}},
        {"Blast", "Blast", MAGIC, "Blast", "caller", "blastcaller", {"Blast/0", "Blast/1", "Blast/2"}},
        {"Lightning", "Lightning", MAGIC, "Thunder", "caller", "stormcaller", {"Lightning/0", "Lightning/1", "Lightning/2"}},
        {"Ice", "Ice", MAGIC, "Frost", "mage", "cryomancer", {"Ice/0", "Ice/1", "Ice/2"}},
        {"Plant", "Plant", MAGIC, "Verdant", "druid", "druid", {"Plant/0", "Plant/1", "Plant/2"}},
        {"Lava", "Lava", MAGIC, "Molten", "mage", "volcanist", {"Lava/0", "Lava/1", "Lava/2"}},
        {"Sand", "Sand", MAGIC, "Dune", "shaper", "sandshaper", {"Sand/0", "Sand/1", "Sand/2"}},
        {"One-Handed", "Sword", WEAPONS, "Blade", "swordsman", "swordsman", {"One-Handed", "Shield", "Athleticism"}},
        {"Two-Handed", "Greatsword", WEAPONS, "Iron", "berserker", "berserker", {"Two-Handed", "Athleticism", "Alteration"}},
        {"Ranged", "Bow", WEAPONS, "Hunter", "archer", "archer", {"Ranged", "Sneak", "Cartographer"}},
        {"Shield", "Shield", WEAPONS, "Shield", "guardian", "guardian", {"Shield", "One-Handed", "Support"}},
        {"Smithing", "Blacksmith", UTILITY, "Forge", "smith", "blacksmith", {"Smithing", "Mining", "Enchanting"}},
        {"Mining", "Mining", UTILITY, "Deep", "delver", "miner", {"Mining", "Smithing", "Athleticism"}},
        {"Lock picking", "Lock picking", UTILITY, "Sly", "locksmith", "locksmith", {"Lock picking", "Sneak", "Appraisal"}},
        {"Sneak", "Sneak", UTILITY, "Shadow", "assassin", "shadow", {"Sneak", "Lock picking", "Athleticism"}},
        {"Cartographer", "Cartography", UTILITY, "Wayfaring", "pathfinder", "cartographer", {"Cartographer", "Athleticism", "Appraisal"}},
        {"Appraisal", "Appraisal", UTILITY, "Gilded", "appraiser", "appraiser", {"Appraisal", "Cartographer", "Lock picking"}},
        {"Athleticism", "Athleticism", UTILITY, "Swift", "runner", "athlete", {"Athleticism", "Sneak", "Alteration"}},
    };
    return k;
}
inline const std::vector<Family>& families() { return familiesMut(); }
inline const Family* family(const std::string& id) {
    for (const auto& f : families()) if (f.id == id) return &f;
    return nullptr;
}

// Hand-named pairs, either order: "One-Handed+Smithing" -> "battle engineer".
inline std::map<std::string, std::string>& pairsMut() {
    static std::map<std::string, std::string> k = {
        {"One-Handed+Smithing", "battle engineer"}, {"Fire+One-Handed", "flameblade"}, {"Ranged+Sneak", "ranger"},
        {"Earth+Smithing", "runesmith"}, {"Ranged+Wind", "stormcaller"}, {"Sneak+Water", "mistwalker"},
        {"One-Handed+Sneak", "duellist"}, {"Support+Water", "tide priest"}, {"Mining+Two-Handed", "mountain breaker"},
        {"Earth+Two-Handed", "earthshaker"}, {"Enchanting+One-Handed", "spellblade"}, {"Shield+Support", "paladin"},
        {"One-Handed+Shield", "knight"}, {"Athleticism+Transfiguration", "skinwalker"}, {"Fire+Smithing", "forgemaster"},
    };
    return k;
}
inline std::string pairKey(const std::string& a, const std::string& b) { return a < b ? a + "+" + b : b + "+" + a; }

// Ranks: a title holds a rank while every one of its three tracks has at least this
// share of its levels (0 .. 1). Each rank makes the title's three skills a little more
// effective (boost, Cameron 30 Nov): an element's offence hits harder and its wards hold
// more, a weapon's blows land harder (a shield blocks more often), and a utility skill
// or magic school learns faster. Placeholders for balance.
struct Rank { float share; std::string name; float boost = 0.0f; };
inline std::vector<Rank>& ranksMut() {
    static std::vector<Rank> k = {{0.0f, "Apprentice", 0.0f}, {0.10f, "Journeyman", 0.03f}, {0.30f, "Master", 0.06f},
                                  {0.60f, "Grand master", 0.10f}, {0.90f, "Legendary", 0.15f}};
    return k;
}
inline const std::vector<Rank>& ranks() { return ranksMut(); }

// assets/titles.json: families (adj, noun, solo, tracks), pairs and ranks. Anything
// missing keeps its default. False if it doesn't parse.
inline bool loadNames(const std::string& text) {
    nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return false;
    if (j.contains("families") && j["families"].is_object())
        for (auto& f : familiesMut()) {
            if (!j["families"].contains(f.id)) continue;
            const auto& e = j["families"][f.id];
            if (e.contains("name")) f.name = e["name"].get<std::string>();
            if (e.contains("adj")) f.adj = e["adj"].get<std::string>();
            if (e.contains("noun")) f.noun = e["noun"].get<std::string>();
            if (e.contains("solo")) f.solo = e["solo"].get<std::string>();
            if (e.contains("tracks") && e["tracks"].is_array() && e["tracks"].size() == 3)
                for (int i = 0; i < 3; ++i) { std::string t = e["tracks"][i].get<std::string>(); if (track(t)) f.tracks[i] = t; }
        }
    if (j.contains("pairs") && j["pairs"].is_object())
        for (auto it = j["pairs"].begin(); it != j["pairs"].end(); ++it) {
            std::string k = it.key();
            size_t p = k.find('+');
            if (p != std::string::npos && it.value().is_string()) pairsMut()[pairKey(k.substr(0, p), k.substr(p + 1))] = it.value().get<std::string>();
        }
    if (j.contains("ranks") && j["ranks"].is_array() && !j["ranks"].empty()) {
        std::vector<Rank> r;
        for (const auto& e : j["ranks"]) if (e.contains("share") && e.contains("name"))
            r.push_back({e["share"].get<float>(), e["name"].get<std::string>(), e.contains("boost") ? e["boost"].get<float>() : 0.0f});
        if (!r.empty()) { std::sort(r.begin(), r.end(), [](const Rank& a, const Rank& b) { return a.share < b.share; }); ranksMut() = r; }
    }
    return true;
}

// A track's progress from the character's node levels (levelOf: a node's level, every
// node starts at 1): the levels past the first, of all it can hold past the first.
struct Progress { int have = 0, max = 1; float share() const { return max > 0 ? (float) have / (float) max : 0.0f; } };
template<class LevelOf>
Progress progress(const Track& t, LevelOf levelOf) {
    Progress p; p.max = 0;
    for (const auto* n : t.nodes) {
        p.max += SkillTreeData::capOf(*n) - 1;
        p.have += std::max(0, std::min(levelOf(n->name), SkillTreeData::capOf(*n)) - 1);
    }
    if (p.max <= 0) p.max = 1;
    return p;
}
// The levels a track needs for a share (what the placeholder shows: "have/need").
inline int levelsFor(const Progress& p, float share) { return (int) (share * (float) p.max + 0.999f); }

// The node a point in the track goes to: the first not yet mastered whose prerequisite
// is met (levelOf as above). Null when the track is full or the next one is locked.
template<class LevelOf>
const SkillTreeData::SkillNode* nextNode(const Track& t, LevelOf levelOf) {
    for (const auto* n : t.nodes) {
        if (levelOf(n->name) >= SkillTreeData::capOf(*n)) continue;
        if (const auto* pre = SkillTreeData::findPrerequisiteNode(*n))
            if (levelOf(pre->name) < SkillTreeData::prerequisiteLevelOf(*pre)) return nullptr;
        return n;
    }
    return nullptr;
}

// One title circle on the tree.
struct Circle {
    std::string fam;
    int parent = -1;               // the circle it grew from (-1: the first)
    int pslot = 0;                 // which of the parent's placeholders it grew from
    float x = 0, y = 0, ang = -90; // where the screen put it (stays put), and the way it faces
    std::map<std::string, int> spent;   // points put in through it, by node
    int rankHeld = 0;              // the rank last shown (for the moment it rises)
};

struct Tree {
    std::vector<Circle> circles;
    std::vector<std::string> earned;   // every title reached, in order
    int worn = -1;                     // the circle whose title is worn (-1: none)

    int find(const std::string& fam) const {
        for (int i = 0; i < (int) circles.size(); ++i) if (circles[i].fam == fam) return i;
        return -1;
    }
    bool hasChild(int i) const {
        for (const auto& c : circles) if (c.parent == i) return true;
        return false;
    }
    bool slotTaken(int parent, int slot) const {
        for (const auto& c : circles) if (c.parent == parent && c.pslot == slot) return true;
        return false;
    }

    // "fire mage", or the pair with the circle it grew from.
    std::string name(int i) const {
        const Circle& c = circles[i];
        const Family* f = family(c.fam);
        if (!f) return c.fam;
        if (c.parent < 0 || c.parent >= (int) circles.size()) return f->solo;
        const Family* p = family(circles[c.parent].fam);
        if (!p) return f->solo;
        auto it = pairsMut().find(pairKey(p->id, f->id));
        if (it != pairsMut().end()) return it->second;
        std::string a = p->adj;
        for (auto& ch : a) ch = (char) tolower(ch);
        return a + " " + f->noun;
    }
    template<class LevelOf>
    int rank(int i, LevelOf levelOf) const {
        const Family* f = family(circles[i].fam);
        if (!f) return 0;
        float least = 1.0f;
        for (const auto& id : f->tracks) if (const Track* t = track(id)) least = std::min(least, progress(*t, levelOf).share());
        int r = 0;
        for (int k = 0; k < (int) ranks().size(); ++k) if (least + 1e-4f >= ranks()[k].share) r = k;
        return r;
    }
    template<class LevelOf>
    std::string title(int i, LevelOf levelOf) const { return ranks()[rank(i, levelOf)].name + " " + name(i); }

    // The boost the worn title's rank gives its three tracks (none worn: nothing).
    template<class LevelOf>
    std::map<std::string, float> boosts(LevelOf levelOf) const {
        std::map<std::string, float> out;
        if (worn < 0 || worn >= (int) circles.size()) return out;
        const Family* f = family(circles[worn].fam);
        float b = f ? ranks()[rank(worn, levelOf)].boost : 0.0f;
        if (b > 0.0f) for (const auto& id : f->tracks) out[id] = b;
        return out;
    }
    // Wear a title (-1 takes it off).
    bool wear(int i) { if (i < -1 || i >= (int) circles.size()) return false; worn = i; return true; }

    // A new circle; -1 if the family is already on the tree, the parent's placeholder
    // already grew one, or the family is unknown.
    int add(const std::string& fam, int parent, int slot, float x, float y, float ang) {
        if (!family(fam) || find(fam) >= 0) return -1;
        if (parent >= (int) circles.size() || (parent >= 0 && (slot < 0 || slot > 2 || slotTaken(parent, slot)))) return -1;
        Circle c; c.fam = fam; c.parent = parent; c.pslot = parent >= 0 ? slot : 0; c.x = x; c.y = y; c.ang = ang;
        circles.push_back(c);
        return (int) circles.size() - 1;
    }
    // Takes a circle off (it must have nothing grown from it). Returns what was spent
    // through it, by node, for the caller to take back.
    std::map<std::string, int> remove(int i) {
        std::map<std::string, int> out;
        if (i < 0 || i >= (int) circles.size() || hasChild(i)) return out;
        out = circles[i].spent;
        circles.erase(circles.begin() + i);
        for (auto& c : circles) if (c.parent > i) c.parent--;
        if (worn == i) worn = -1; else if (worn > i) worn--;
        return out;
    }

    // Save: circles split by ';', fields by ',', points by '~' as node=count; earned titles after '^', then '^' the worn one.
    std::string serialize() const {
        std::ostringstream s;
        for (size_t i = 0; i < circles.size(); ++i) {
            const Circle& c = circles[i];
            if (i) s << ';';
            s << c.fam << ',' << c.parent << ',' << c.pslot << ',' << (int) c.x << ',' << (int) c.y << ',' << (int) c.ang << ',' << c.rankHeld << ',';
            bool first = true;
            for (const auto& [n, k] : c.spent) { if (!first) s << '~'; first = false; s << n << '=' << k; }
        }
        s << '^';
        for (size_t i = 0; i < earned.size(); ++i) s << (i ? "~" : "") << earned[i];
        s << '^' << worn;
        return s.str();
    }
    void deserialize(const std::string& text) {
        circles.clear(); earned.clear(); worn = -1;
        try {
            size_t hat = text.find('^');
            std::string cs = text.substr(0, hat), es = hat == std::string::npos ? "" : text.substr(hat + 1);
            size_t hat2 = es.find('^');
            std::string ws = hat2 == std::string::npos ? "" : es.substr(hat2 + 1);
            if (hat2 != std::string::npos) es = es.substr(0, hat2);
            auto split = [](const std::string& s, char sep) {
                std::vector<std::string> v; std::string p; std::stringstream ss(s);
                while (std::getline(ss, p, sep)) v.push_back(p);
                return v;
            };
            for (const auto& row : split(cs, ';')) {
                auto f = split(row, ',');
                if (f.size() < 7 || !family(f[0])) continue;
                Circle c; c.fam = f[0]; c.parent = std::stoi(f[1]); c.pslot = std::stoi(f[2]);
                c.x = (float) std::stoi(f[3]); c.y = (float) std::stoi(f[4]); c.ang = (float) std::stoi(f[5]); c.rankHeld = std::stoi(f[6]);
                if (f.size() > 7) for (const auto& kv : split(f[7], '~')) {
                    size_t e = kv.find('=');
                    if (e != std::string::npos) c.spent[kv.substr(0, e)] = std::stoi(kv.substr(e + 1));
                }
                circles.push_back(c);
            }
            for (auto& c : circles) if (c.parent >= (int) circles.size()) c.parent = -1;
            for (const auto& e : split(es, '~')) if (!e.empty()) earned.push_back(e);
            if (!ws.empty()) { worn = std::stoi(ws); if (worn >= (int) circles.size()) worn = -1; }
        } catch (...) {
            circles.clear(); earned.clear(); worn = -1;   // a damaged field: start the tree over, never crash
        }
    }
};

} // namespace TitleTree

#endif //RIFTS_TITLETREE_H
