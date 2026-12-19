#ifndef RIFTS_CHARACTER_H
#define RIFTS_CHARACTER_H

#include <vector>
#include <map>
#include <memory>
#include <string>
#include <set>
#include <sstream>
#include <cmath>
#include "GameEnums.h"
#include "Skill.h"
#include "SkillTreeData.h"
#include "UtilityPerks.h"
#include "CinematicSkills.h"
#include "MagicSystem.h"
#include "Item.h"
#include "SpellSystem.h"
#include "Materials.h"
#include "PersonalitySystem.h"
#include "QuestTracker.h"
#include "StatusEffects.h"
#include "ManagementSystem.h"
#include "TownSystem.h"
#include "GuildSystem.h"
#include "MapSystem.h"
#include "OrderSystem.h"
#include "ArmorSystem.h"
#include "QuestBoard.h"
#include "DungeonStages.h"
#include "Authority.h"
#include "Account.h"
#include "TerritorySystem.h"
#include "SlaverCamps.h"
#include "RiftRuns.h"
#include "VillainDirector.h"
#include "FateSystem.h"
#include "ResearchSystem.h"
#include "TitleTree.h"
#include "HiddenMagic.h"
#include <chrono>

struct DropResult;

struct Title {
    std::string name;
    float atkBoost = 0;
    float defBoost = 0;
    float intBoost = 0;
};

struct ActiveMission {
    Mission mission;
    long long endTime;
};

// How the player's character looks, chosen in character creation. Colours
// are 0xRRGGBB; 0 keeps the body texture's own colour. Height and build
// scale the drawn body (and its gear) about the feet.
struct Appearance {
    Gender gender = Gender::MALE;
    uint32_t skin = 0, hair = 0, eyes = 0;
    int face = 0, hairStyle = 0;
    float height = 1.0f, build = 1.0f;
    // Muscle (Cameron, 22 Nov): -0.5 lean .. 0 as modelled .. 1 heavily muscled. Swells the flesh round
    // the arms, chest, shoulders and legs without lengthening a bone (Renderer::muscleMatrices).
    float muscle = 0.0f;
    // Body types (Cameron, 18 Dec 2026, claude/body-types.md): four whole people per gender, made like the Proctor,
    // instead of the face presets and sliders. 0 lean, 1 athletic, 2 broad (men) / strong (women), 3 heavy / sturdy;
    // (women, 19 Dec: 0 agile, 1 toned, 2 warrior, 3 amazon); -1 the Warden body with a face preset (saves from before; and any type not built yet falls back to it).
    int bodyType = -1;
    int tattoo = 0;   // 0 none, else a design (Renderer's tattoo layer)
};

// Everything chosen in character creation besides looks.
struct CreationChoices {
    std::string name;
    Origin origin = Origin::SOLDIER;
    StartingKit kit = StartingKit::ONE_HANDED;
    int attributes[6] = {};   // creation points spent, by Attribute
    std::vector<std::pair<std::string, int>> skills;   // creation skill points, by skill
    bool skipLessons = false;   // the creator's "Lessons: skip" - the first fight teaches nothing (Tutorial.h)
};

class Character {
public:
    Character(Order order = Order::NONE, Gender gender = Gender::NONE);

    void initSkillTrees();
    void initManagement();
    void recalculateStats();
    void addLoot(const DropResult& loot, bool credit = true);   // credit: its renown (once a pile)
    void addMetal(MetalType type, int count) { metals_[type] += count; }
    // --- Herbs and brewing (claude/gathering-brewing.md; Simulation::gatherHerb, Brewing.h) ---
    static constexpr int kHerbKinds = 10;   // StoryData::HerbKind (five steppe, five Earth)
    int herbCount(int k) const { return k >= 0 && k < kHerbKinds ? herbs_[k] : 0; }
    void addHerb(int k, int n) { if (k >= 0 && k < kHerbKinds) herbs_[k] = std::max(0, herbs_[k] + n); }
    int herbalismLevel() const {
        int sum = 0;
        for (const auto& node : SkillTreeData::kHerbalismTree) sum += getSkillLevel(node.name);
        return std::max(1, sum - ((int) SkillTreeData::kHerbalismTree.size() - 1));
    }
    // What's been brewed for good: the draught's strength (0-3) and the Den's extra flask; tonics held, and the
    // ones drunk for the next fight (bit 0 Bark, bit 1 Quickfoot).
    int draughtTier() const { return draughtTier_; }
    void setDraughtTier(int t) { draughtTier_ = std::clamp(t, 0, 3); }
    bool denFlask() const { return denFlask_; }
    void setDenFlask(bool b) { denFlask_ = b; }
    int tonics(int k) const { return k >= 0 && k < 2 ? tonics_[k] : 0; }
    void addTonic(int k, int n) { if (k >= 0 && k < 2) tonics_[k] = std::max(0, tonics_[k] + n); }
    int tonicsActive() const { return tonicsActive_; }
    bool drinkTonic(int k) {
        if (k < 0 || k > 1 || tonics_[k] <= 0 || (tonicsActive_ & (1 << k))) return false;
        tonics_[k]--; tonicsActive_ |= 1 << k; return true;
    }
    void endTonics() { tonicsActive_ = 0; }
    float tonicDamageTaken() const { return (tonicsActive_ & 1) ? 0.85f : 1.0f; }   // Bark [placeholder]
    float tonicDodgeCost() const { return (tonicsActive_ & 2) ? 0.67f : 1.0f; }     // Quickfoot [placeholder]
    // Gifts and amends (docs/story/DIALOGUE_AND_STANDING.md §10): what can be handed over, by
    // Standing::Gift order - 0 iron, 1 steel, 2 mana stones (the lowest rank first), 3 parts.
    int giftableCount(int kind) const {
        switch (kind) {
            case 0: return getMetalCount(MetalType::IRON);
            case 1: return getMetalCount(MetalType::STEEL);
            case 2: { int n = 0; for (int r = 0; r <= (int) ManaStoneRank::LEGENDARY; ++r) n += getManaStoneCount((ManaStoneRank) r); return n; }
            case 3: return componentCount_;
        }
        return 0;
    }
    bool giveAway(int kind, int n) {
        if (n <= 0 || giftableCount(kind) < n) return false;
        switch (kind) {
            case 0: metals_[MetalType::IRON] -= n; break;
            case 1: metals_[MetalType::STEEL] -= n; break;
            case 2: for (int r = 0; r <= (int) ManaStoneRank::LEGENDARY && n > 0; ++r) {
                        int take = std::min(n, getManaStoneCount((ManaStoneRank) r));
                        manaStones_[(ManaStoneRank) r] -= take; n -= take;
                    }
                    break;
            case 3: componentCount_ -= n; break;
            default: return false;
        }
        return true;
    }

    // --- Titles ---
    // Titles you earn and wear (claude/gathering-brewing.md) [placeholder names and boosts]: one worn at a time,
    // shown over your head in place of the old one; a worn title's XP boost lifts every XP gain.
    struct WearTitle { const char* id; const char* name; float xpBoost; const char* about; };
    static const std::vector<WearTitle>& wearTitles() {
        static const std::vector<WearTitle> t = {
            {"first_brew", "Hedge Brewer", 0.05f, "Brewed the old recipe in the prologue's hidden cauldron. +5% XP."},
        };
        return t;
    }
    static const WearTitle* wearTitle(const std::string& id) { for (const auto& t : wearTitles()) if (id == t.id) return &t; return nullptr; }
    bool earnTitle(const std::string& id) { if (!wearTitle(id)) return false; return earnedTitles_.insert(id).second; }
    bool hasTitle(const std::string& id) const { return earnedTitles_.count(id) > 0; }
    void wearTitleId(const std::string& id) { wornTitle_ = id.empty() || earnedTitles_.count(id) ? id : wornTitle_; }
    const std::string& wornTitle() const { return wornTitle_; }
    // The next earned title, then none: what the character sheet's TITLE button does. Returns the one now worn.
    std::string cycleTitle() {
        std::vector<std::string> ids;
        for (const auto& t : wearTitles()) if (earnedTitles_.count(t.id)) ids.push_back(t.id);
        if (ids.empty()) { wornTitle_.clear(); return ""; }
        auto it = std::find(ids.begin(), ids.end(), wornTitle_);
        wornTitle_ = it == ids.end() ? ids[0] : (it + 1 == ids.end() ? std::string() : *(it + 1));
        return wornTitle_;
    }
    float titleXpMult() const { const WearTitle* t = wearTitle(wornTitle_); return 1.0f + (t ? t->xpBoost : 0.0f); }
    void addTitle(Title t) { unlockedTitles_.push_back(t); }
    void equipTitle(int index) { if (index >= 0 && index < unlockedTitles_.size()) currentTitleIndex_ = index; recalculateStats(); }
    std::string getCurrentTitleName() const {
        if (const WearTitle* t = wearTitle(wornTitle_)) return t->name;
        if (currentTitleIndex_ >= 0) return unlockedTitles_[currentTitleIndex_].name;
        return "";
    }

    // --- Identity (character creation) ---
    const std::string& getName() const { return name_; }
    Origin getOrigin() const { return origin_; }
    const Appearance& getAppearance() const { return appearance_; }
    void setAppearance(const Appearance& a) { appearance_ = a; gender_ = a.gender; }
    // Points a new character spends in the creator (on top of level 1's).
    static constexpr int kCreationAttributePoints = 30;
    static constexpr int kCreationSkillPoints = 10;
    // Each order's own creation skill points: Wardens spend theirs anywhere,
    // Templars only on the elements' wards, Sentinels only on attack skills.
    static constexpr int kOrderSkillPoints = 5;
    static bool orderSkillAllowed(Order order, const std::string& skill);
    // Equips the chosen starting weapon (the others leave the pack).
    void applyStartingKit(StartingKit kit);
    // Name, origin lean, kit and the creator's attribute points - once, on a
    // fresh character.
    void applyCreation(const CreationChoices& c);
    static std::string getOriginName(Origin o);
    // Keeps letters, digits, spaces, apostrophes and hyphens (the save
    // format splits on '|' and ','), at most 20 characters.
    static std::string sanitizeName(const std::string& raw);

    // --- Management & Ranking ---
    void incrementKills() { monsterKills_++; onOrderEvent(OrderSystem::ContractKind::SLAY); }
    float getEquipmentScore() const;
    MilitaryRank getRank() const { return currentRank_; }

    // --- Order promotion (see OrderSystem.h) ---
    Order getOrder() const { return order_; }
    // Share (0-100) of the skill levels available in a mastery's trees that
    // the player has reached.
    float masteryPercent(OrderSystem::Mastery m) const;
    // The requirements for the next rank, or null at the top rank.
    const OrderSystem::RankStep* nextRankStep() const;
    // Valued masteries, contracts and kills all met: the rank trial is open.
    bool rankTrialUnlocked() const;
    void promote();
    // Contract progress: something the active contract may count happened.
    void onOrderEvent(OrderSystem::ContractKind kind, int amount = 1);
    int getContractsCompleted() const { return contractsCompleted_; }

    // --- The daily and weekly board (QuestBoard.h) ---
    // Something a board task may count happened; pays for what it finishes.
    void boardEvent(Board::Task t, int amount = 1);
    // Turns the board's day and week over when the calendar has moved on
    // (`offsetDays`: debug builds' --ez boardday, a day ahead each time).
    void boardRoll() { board_.roll(Board::localDay(boardDayOffset_)); }
    void debugNextBoardDay() { boardDayOffset_++; boardRoll(); }
    const Board::State& board() const { return board_; }
    std::vector<Board::Celebration> takeBoardCelebrations() {
        std::lock_guard<std::mutex> l(Board::celebrationMutex());
        std::vector<Board::Celebration> c; c.swap(board_.celebrations); return c;
    }

    // --- Dungeon stages (DungeonStages.h) ---
    Dungeons::Progress& dungeonProgress(int d) {
        if ((int) dungeons_.size() < Dungeons::count()) dungeons_.resize(Dungeons::count());
        return dungeons_[std::clamp(d, 0, Dungeons::count() - 1)];
    }
    // The slaver camps out on the steppe (SlaverCamps.h, BUILD_ORDER step 9).
    Slavers::Camps& camps() { return camps_; }
    const Slavers::Camps& camps() const { return camps_; }
    // Rift runs (RiftRuns.h, BUILD_ORDER step 11): the ladder, the next tear's seed, the salvage.
    Rifts::Progress& rifts() { return rifts_; }
    const Rifts::Progress& rifts() const { return rifts_; }
    // A camp's last slaver down: the cages open. Pays the gold and XP, sends the settlers to the
    // town (or, with none founded, to wait at the den) and puts the camp's banner up. (Its
    // fighters join the territory campaign: the Renderer does that, it guards the territory.)
    // Returns what it gave.
    Slavers::Freed freeCamp(int i, long long now) {
        Slavers::Freed f = camps_.free(i, now, town_.founded());
        if (f.captives <= 0) return f;
        addGold(f.gold, "camp");
        if (f.waiting == 0) town_.welcome(f.settlers);
        float xp = f.xpShare * getXPToNextLevel();
        std::string pay = "+" + std::to_string(f.gold) + " gold;+" + std::to_string((int) xp) + " XP;" +
                          std::to_string(f.captives) + " freed";
        if (f.settlers > 0) pay += ";" + std::to_string(f.settlers) + (f.waiting > 0 ? " wait at the den" : " settlers");
        pay += ";" + std::to_string(f.fighters) + (f.fighters == 1 ? " fighter" : " fighters");
        { std::lock_guard<std::mutex> l(Board::celebrationMutex()); board_.celebrations.push_back({4, Slavers::sites()[i].name, pay}); }
        addOverallExperience(xp, "camp");   // last: a level-up mid-pay mustn't change what was shown
        return f;
    }
    // A banner (QuestRewards.kt): kind 4 a freed camp, 5 a legendary found; `pay` its chips, ';'-separated.
    void celebrate(int kind, const std::string& title, const std::string& pay) {
        std::lock_guard<std::mutex> l(Board::celebrationMutex());
        board_.celebrations.push_back({kind, title, pay});
    }
    // The settlement's been founded: the freed waiting at the den go up to it. Returns how many.
    int settleCampWaiting() {
        if (!town_.founded() || camps_.waiting() <= 0) return 0;
        int n = camps_.settleWaiting();
        town_.welcome(n);
        return n;
    }
    // The territory campaign. The Renderer guards it (UI and render threads).
    Territory::System& territory() { return territory_; }
    Villain::Director& villain() { return villain_; }
    Fate::Book& fates() { return fates_; }
    Research::Lab& lab() { return lab_; }
    TitleTree::Tree& titleTree() { return titleTree_; }   // the skill screen's title circles (TitleTree.h)
    // Hidden magic woken since it was last told (HiddenMagic.h): "Blast|about", one at a time; "" none.
    std::string takeHiddenNotice() {
        if (hiddenNotices_.empty()) return "";
        std::string n = hiddenNotices_.front(); hiddenNotices_.erase(hiddenNotices_.begin()); return n;
    }
    // The boost a title's rank gives one of its skills (TitleTree.h; "Fire/0", "One-Handed",
    // "Sneak"...): 0 none, 0.03 = 3%. Refreshed with the perks.
    float titleBoost(const std::string& track) const { auto it = titleBoost_.find(track); return it == titleBoost_.end() ? 0.0f : it->second; }
    // Gives up one skill point (the cost of unlearning a title); false with none to give.
    bool paySkillPoint() { if (skillPoints_ <= 0) return false; skillPoints_--; return true; }
    // Ranks held in orders other than your own (multi-order characters):
    // -1 = none. Granted by the hidden multi-order mission / recognition.
    // Orders the character fights in: their own, plus any Mary teaches at
    // her lesson (MaryTest.h). Skill lines and order variants check this,
    // never order_ alone.
    bool knowsOrder(Order o) const { return o != Order::NONE && (o == order_ || learnedOrders_[(int)o]); }
    void learnOrder(Order o) { if (o != Order::NONE) learnedOrders_[(int)o] = true; }
    int orderCount() const { int n = 0; for (int o = 0; o < 3; ++o) n += knowsOrder((Order)o) ? 1 : 0; return n; }
    int getOtherOrderRank(Order o) const { return o == Order::NONE ? -1 : otherOrderRank_[(int)o]; }
    void setOtherOrderRank(Order o, int rank) { if (o != Order::NONE && o != order_) otherOrderRank_[(int)o] = rank; }
    std::string getContractText() const;

    // --- Renown and recognition (the camp's people react to them; Camp.h) ---
    // Renown: how widely the character is known - rank in their own order,
    // reputation, and standing with the other orders.
    int getRenown() const;
    // Recognition: errands done for another order (index = Order).
    int getRecognition(Order o) const { return o == Order::NONE ? 0 : recognition_[(int)o]; }
    // One errand at a time, for an order other than your own: a task from
    // that order's contract pool, counted by onOrderEvent like a contract.
    Order getErrandOrder() const { return errandOrder_; }
    bool errandDone() const { return errandOrder_ != Order::NONE && errandProgress_ >= errandTarget_; }
    void startErrand(Order o);
    // Hands in a finished errand: recognition with that order, gold and
    // reputation. Returns the gold paid (0 if there was nothing to hand in).
    int turnInErrand();
    std::string getErrandText() const;   // "Spellwork: Land spells on enemies (3/12)"

    // --- Armour (see ArmorSystem.h) ---
    float getMagicDamageMult() const { return magicDamageMult_; }
    float getDamageReduction() const { return damageReduction_; }
    // e.g. "Armour: 6 heavy - needs 24 Constitution (have 0): stamina penalty"
    std::string getArmorSummary() const;
    int getMonsterKills() const { return monsterKills_; }
    void hireMiner(MetalType type);
    void calculateOfflineEarnings();
    const std::map<MetalType, ManagementSystem::Mine>& getMines() const { return mines_; }

    // --- The player's settlement (docs/SETTLEMENT.md). Rules live in
    // TownSystem.h; these pay for things out of the character's own gold,
    // bars and components.
    const Town& getTown() const { return town_; }
    int missionSlots() const { return Town::missionSlots(town_.founded() ? town_.level(BuildingType::WAR_ROOM) : 0); }
    int rosterBonus() const { return Town::rosterBonus(town_.founded() ? town_.level(BuildingType::TRAINING_YARD) : 0); }
    int getComponentCount() const { return componentCount_; }
    bool foundSettlement();
    std::string whyCannotBuild(BuildingType type) const; // "" = can build now
    bool startTownBuild(BuildingType type);
    bool cancelTownBuild(BuildingType type);
    int sellFood(int amount);                             // returns gold earned
    void updateTown();                                    // run the town up to now
    bool assignTownLabour(int job, int delta);            // Town::Job: a person onto or off a job, at the Hall
    void debugStartTown();                                // test runs: a town already standing (TEST MODES)
    // Ore is what the settlement's mine digs; getMetalCount() is bars (and coal).
    int getOreCount(MetalType type) const {
        auto it = ores_.find(type);
        return it != ores_.end() ? it->second : 0;
    }
    int smeltBars(MetalType bar, int count);              // ore + coal -> bars; returns how many were made
    const std::vector<ActiveMission>& getActiveMissions() const { return activeMissions_; }
    const std::vector<NPCUnit>& getSquad() const { return squad_; }

    // --- NPC Squad & Missions ---
    void addSquadMember(NPCUnit npc) { squad_.push_back(npc); }
    bool dispatchMission(int missionIndex);   // false: no free War Room slot, rank too low, or already out
    void updateMissions(float deltaTime);

    // --- Spells & Skills ---
    bool equipSpell(const std::string& skillName);
    // The collar breaks and your magic wakes to one element: its first
    // spell goes in the first slot, two levels up (once - the story flags it).
    void awakenElement(Element e);
    void unequipSpell(const std::string& skillName);
    bool isSpellEquipped(const std::string& skillName) const;
    // The HUD slots by position: 0-3 the skill buttons, 4-5 the two ultimate buttons by the stick
    // (Cameron, 29 Nov). Ultimates go only on theirs, everything else only on the first four. An
    // empty name is an empty slot (trailing empties trimmed).
    static constexpr int kSkillSlots = 4, kSlots = 6;
    std::vector<std::string> getEquippedSpells() const { return equippedSpellNames_; }
    // An element's top attack spell, or a weapon tree's last cinematic skill.
    bool isUltimate(const std::string& name) const {
        if (const Cinematic::Def* c = Cinematic::byName(name)) return c->rank == 4;
        const Spell* s = findSpellByName(name);
        return s && s->tier == SpellTier::ULTIMATE;
    }
    bool slotTakes(int slot, const std::string& name) const {
        return slot >= 0 && slot < kSlots && isUltimate(name) == (slot >= kSkillSlots);
    }
    bool slotsFullFor(const std::string& name) const {
        for (int i = isUltimate(name) ? kSkillSlots : 0, end = isUltimate(name) ? kSlots : kSkillSlots; i < end; ++i)
            if (i >= (int) equippedSpellNames_.size() || equippedSpellNames_[i].empty()) return false;
        return true;
    }
    // A mage's staff with no quick attack set still casts: the first first-level attack spell on a
    // button, else the one known best. "" if there's none.
    std::string bulletSpell() const;
    // The quick attack (a tap of the attack button): "" is the weapon, else a first-level attack
    // spell (SpellTier::BULLET) the player put there. False if the spell can't go on it. Setting one
    // puts whatever it bars (a sword, a shield...) back in the pack.
    bool setQuickSpell(const std::string& name);
    const std::string& getQuickSpell() const { return quickSpell_; }
    // The first slotted spell (a casting weapon's), "" if none.
    std::string firstSpell() const {
        for (int i = 0; i < kSkillSlots && i < (int) equippedSpellNames_.size(); ++i)   // (never an ultimate)
            if (!equippedSpellNames_[i].empty()) return equippedSpellNames_[i];
        return "";
    }
    // Puts a known spell into HUD slot 0-3 (replacing what was there, moving
    // it out of any other slot first). False if the spell isn't known.
    bool setSpellSlot(int slot, const std::string& spellName);
    // The element trees' castable nodes are the spells: every unlocked
    // offensive node (tier 0 a bullet, rising to the ultimate) and each
    // element's first defensive node (its ward). Spell level follows the
    // node's level. Called whenever skill levels change.
    void syncTreeSpells();

    std::vector<std::string> getKnownSpellNames() const {
        std::vector<std::string> names;
        for (auto const& [element, spellList] : spells_)
            for (auto const& spell : spellList) names.push_back(spell.name);
        // The cinematic skills learned for the skill buttons sit beside the spells.
        for (const auto& d : Cinematic::kSkills)
            if (!d.onAttack && knowsCinematic(d.id)) names.push_back(d.name);
        return names;
    }
    // Cinematic skills (CinematicSkills.h): each opens at level 5 of its tree's rank.
    bool knowsCinematic(Cinematic::Id id) const {
        const auto& d = Cinematic::kSkills[id];
        if (!d.built) return false;
        const char* node = rankNode(d.tree, d.rank);
        return node && getSkillLevel(node) >= Cinematic::kUnlockLevel;
    }
    static const char* rankNode(const std::string& tree, int rank) {
        using namespace SkillTreeData;
        if (rank < 0 || rank > 4) return nullptr;
        if (tree == "One-Handed") return kOneHandedTree[rank].name;
        if (tree == "Two-Handed") return kTwoHandedTree[rank].name;
        if (tree == "Ranged") return kRangedTree[rank].name;
        if (tree == "Shield") return kShieldTree[rank].name;
        return nullptr;
    }
    // Test kit (--ez cineskills true): every weapon tree's ranks raised to 5, every built skill open.
    void debugCinematicRanks() {
        for (const char* tree : {"One-Handed", "Two-Handed", "Ranged", "Shield"})
            for (int r = 0; r < 5; r++) {
                auto it = skills_.find(rankNode(tree, r));
                if (it != skills_.end() && it->second->getLevel() < Cinematic::kUnlockLevel) it->second->setLevel(Cinematic::kUnlockLevel);
            }
    }
    // The first ward spell known of an element (NONE: any), for tests.
    const Spell* firstWard(Element e = Element::NONE) const {
        for (auto const& [element, spellList] : spells_)
            for (auto const& spell : spellList)
                if (spell.isWard && (e == Element::NONE || spell.element == e)) return &spell;
        return nullptr;
    }
    const Spell* findSpellByName(const std::string& name) const {
        for (auto const& [element, spellList] : spells_)
            for (auto const& spell : spellList)
                if (spell.name == name) return &spell;
        return nullptr;
    }

    // --- Map ---
    MapSystem& getMap() { return map_; }
    // Mining as one number, like Smithing's: 1 for a new character.
    int miningLevel() const {
        int sum = 0;
        for (const auto& node : SkillTreeData::kMiningTree) sum += getSkillLevel(node.name);
        return std::max(1, sum - ((int) SkillTreeData::kMiningTree.size() - 1));
    }
    // Mining's rank (0 Novice .. 5 Legendary) and the level within it.
    SkillTreeData::RankAt miningRank() const {
        return SkillTreeData::rankAt(SkillTreeData::kMiningTree, [this](const char* n) { return getSkillLevel(n); });
    }
    // A Mining perk (docs/UTILITY_SKILLS.md): held once `rank` is passed, or reached at `level` within it.
    bool miningPerk(int rank, int level) const {
        auto r = miningRank();
        return r.rank > rank || (r.rank == rank && r.level >= level);
    }
    // The ones built (Simulation::mineStrike), for the skill card: rank, level, name, what it does.
    struct MiningPerkDef { int rank, level; const char* name; const char* about; };
    static const std::vector<MiningPerkDef>& miningPerks() {
        static const std::vector<MiningPerkDef> k = {
            {0, 3, "Steel ore", "Steel ore veins can be worked (Mining 3)"},
            {0, 5, "Strong Back", "A vein takes one swing fewer"},
            {1, 2, "Mana crystal", "Mana crystal veins can be worked (Mining 6)"},
            {1, 5, "Eye for Coal", "Iron veins give coal too"},
            {1, 10, "Clean Cut", "+1 ore a vein"},
            {2, 10, "Quick Hands", "Veins come back a third sooner"},
            {2, 15, "Lucky Strike", "1 in 10 more veins give a mana stone"},
            {3, 5, "Deep Seam", "+2 more ore a vein"},
        };
        return k;
    }
    // --- Utility perks (UtilityPerks.h, docs/UTILITY_SKILLS.md) ---
    // A utility skill's rank (0 Novice .. 5 Legendary) and the level within it.
    SkillTreeData::RankAt utilityRank(UtilityPerks::Skill s) const;
    // Every utility perk held, refreshed twice a second and on recalculateStats.
    const UtilityPerks::Set& perks() const { return perks_; }
    void refreshPerks();
    // Practice for a utility skill. The magic schools (Support, Summoning, Enchanting) only
    // train once started with a point in their first rank; the rest are learnt by doing.
    void practise(UtilityPerks::Skill s, float xp) {
        bool school = s == UtilityPerks::SUPPORT || s == UtilityPerks::SUMMONING || s == UtilityPerks::ENCHANTING;
        if (!school || utilityRank(s).level > 0) addSkillExperience(UtilityPerks::skillName(s), xp);
    }
    bool perkHeld(const UtilityPerks::Def& d) const { auto r = utilityRank(d.skill); return UtilityPerks::held(d, r.rank, r.level); }
    // Simulation says whether a fight is on (perks that work out of a fight, or once a fight).
    void setInFight(bool f);
    bool inFight() const { return inFight_; }
    bool lowHealth() const { return currentHealth_ < 0.5f * maxHealth_; }
    float getShield() const { return shield_; }
    void debugShield(float v) { shield_ = v; }   // (Support's Aegis raises it in play)
    // Support's Cleanse: called when a ward goes up.
    void cleanse() { if (perks_.has(UtilityPerks::SUP_CLEANSE)) effects_.clear(); }
    bool hasCartographerSkill() const { return getTreeEffectiveLevel(SkillTreeData::kCartographerTree) > 0; }

    // --- Guild ---
    void setGuild(std::shared_ptr<Guild> guild, GuildTitle title) { guild_ = guild; guildTitle_ = title; recalculateStats(); }
    std::shared_ptr<Guild> getGuild() const { return guild_; }
    GuildTitle getGuildTitle() const { return guildTitle_; }

    void investPoint(const std::string& name);
    void checkLightUnlock();

    // Usage-driven skill XP - distinct from the manual Skill Points spent via
    // investPoint() above. Everyone starts every skill at Level 1; actually
    // using a skill (casting it, landing a hit, killing with it, blocking
    // with it, smithing with it - see the call sites in Renderer.cpp/
    // CombatSystem.h) feeds this instead. Each time the resulting level-up(s)
    // land, the character gets +3 Attribute Points per level gained, on top
    // of the flat per-character-level Attribute Point grant.
    static constexpr int kAttributePointsPerSkillLevel = 3;
    // Test phase: faster progress so skills and builds can be tried. Set both
    // to 1 for release.
    static constexpr float kTestXpMult = 1.0f;   // was 10 for combat tests; 1 for the Act 1 demo
    static constexpr int kTestPointMult = 1;     // was 3 for combat tests
    void addSkillExperience(const std::string& name, float amount) {
        // Every combat/usage XP call site still passes the old flat skill
        // name it always has ("Fire", "One-Handed", "Athleticism", ...) -
        // those no longer have a literal same-named Skill (see
        // initSkillTrees()), so route them into whichever node of the
        // matching tiered tree the player is actually working toward next.
        // Direct calls using a real node name (e.g. from the Fire tree UI's
        // own invest button) fall through to the plain lookup below as
        // before.
        // A title's rank: its utility skills and magic schools learn faster (TitleTree.h).
        if (const TitleTree::Family* f = TitleTree::family(name); f && f->cat != TitleTree::WEAPONS) amount *= 1.0f + titleBoost(name);
        if (routeMigratedSkillExperience(name, amount)) return;

        if (!skills_.count(name)) return;
        freeXp_ += feedSkill(name, amount * kTestXpMult);
    }

    // Free XP: usage XP that a mastered skill can't hold any more. It can be
    // poured into any skill you're allowed to raise, a level at a time.
    float getFreeXp() const { return freeXp_; }
    void grantFreeXp(float xp) { freeXp_ += xp; }   // debug test kit
    struct FreeXpSpend { float used = 0; int prevLevel = 0; float prevExp = 0; };
    FreeXpSpend spendFreeXp(const std::string& name) {
        FreeXpSpend r;
        auto it = skills_.find(name);
        if (freeXp_ < 1.0f || it == skills_.end() || it->second->isMastered()) return r;
        if (const auto* node = SkillTreeData::findNode(name))
            if (!isSkillOpen(*node)) return r;
        auto& sk = it->second;
        r.prevLevel = sk->getLevel(); r.prevExp = sk->getExperience();
        float need = sk->getXPToNextLevel() - sk->getExperience();
        r.used = std::min(freeXp_, need);
        freeXp_ -= r.used;
        // Recycled XP raises the skill but grants no attribute points.
        if (r.used >= need - 0.01f) {
            sk->setExperience(0.0f);
            sk->levelUp();
            syncTreeSpells(); checkLightUnlock(); checkTierTitles();
        } else sk->setExperience(r.prevExp + r.used);
        recalculateStats();
        return r;
    }
    bool refundFreeXp(const std::string& name, const FreeXpSpend& s) {
        auto it = skills_.find(name);
        if (it == skills_.end()) return false;
        if (it->second->getLevel() > s.prevLevel && !canLowerTo(name, s.prevLevel)) return false;
        it->second->setLevel(s.prevLevel);
        it->second->setExperience(s.prevExp);
        freeXp_ += s.used;
        syncTreeSpells();
        recalculateStats();
        return true;
    }
    bool isSkillOpen(const SkillTreeData::SkillNode& node) const {
        return SkillTreeData::isOpen(node, [this](const std::string& n) { return getSkillLevel(n); });
    }
    // A skill can't drop below what a later skill in its tree stands on: the level, or the tree's mastery.
    bool canLowerTo(const std::string& name, int level) const {
        const auto* self = SkillTreeData::findNode(name);
        if (auto tree = SkillTreeData::treeOf(name); tree.count) {
            auto now = [this](const std::string& n) { return getSkillLevel(n); };
            auto then = [&](const std::string& n) { return n == name ? level : getSkillLevel(n); };
            float have = SkillTreeData::masteryOf(tree, now), left = SkillTreeData::masteryOf(tree, then);
            for (int i = 0; i < tree.count; i++) {
                const auto& n = tree.nodes[i];
                float need = SkillTreeData::masteryNeeded(n);
                if (need > 0.0f && then(n.name) > 1 && have >= need - 0.0005f && left < need - 0.0005f) return false;
            }
        }
        if (level >= (self ? SkillTreeData::prerequisiteLevelOf(*self) : SkillTreeData::kPrerequisiteLevel)) return true;
        for (const auto& [other, sk] : skills_) {
            const auto* node = SkillTreeData::findNode(other);
            const auto* pre = node ? SkillTreeData::findPrerequisiteNode(*node) : nullptr;
            if (pre && name == pre->name && sk->getLevel() > 1) return false;
        }
        return true;
    }

private:
    float freeXp_ = 0.0f;
    // How this character fights with each weapon (its style index in that
    // weapon's doc, docs/weapon_styles/; the greatsword: 0 the montante, 1 the
    // zweihander, 2 the spadone) - their own choice for now; which order
    // teaches which style is still open (WEAPON_BUILD_ORDER.md).
    int fightingStyle_[(int) WeaponKind::COUNT] = {};
    // Feeds one skill; levels it as its bar fills (+ attribute points per
    // level). Returns what a mastered skill couldn't take.
    float feedSkill(const std::string& name, float xp) {
        auto& skill = skills_[name];
        int levelBefore = skill->getLevel();
        float rest = skill->addExperience(xp);
        int levelsGained = skill->getLevel() - levelBefore;
        if (levelsGained > 0) {
            attributePoints_ += kAttributePointsPerSkillLevel * levelsGained;
            syncTreeSpells(); checkLightUnlock(); checkTierTitles();
            recalculateStats();
            aout << "SKILL UP: " << name << " " << skill->getLevel() << std::endl;
        }
        return rest;
    }
public:

    // Feeds `amount` XP to the first not-yet-mastered node in `branch` of
    // `tree` - the node the player is actually working toward next - rather
    // than a single flat per-skill bucket. For weapon/utility singular
    // chains (which have no real branch split) every node shares the same
    // dummy Branch tag, so passing that tag here still walks the whole
    // chain correctly.
    template<size_t N>
    void addTreeExperience(const std::array<SkillTreeData::SkillNode, N>& tree, SkillTreeData::Branch branch, float amount) {
        // A mastered node's overflow runs on into the next one; once the
        // whole branch is mastered the XP becomes free XP.
        float xp = amount * kTestXpMult;
        for (const auto& node : tree) {
            if (xp <= 0.0f) return;
            if (node.branch != branch) continue;
            if (!isSkillOpen(node)) break;   // (not yet: what's left is free XP, for the tree's other lines)
            if (skills_.count(node.name) && !skills_.at(node.name)->isMastered()) xp = feedSkill(node.name, xp);
        }
        freeXp_ += xp;
    }

    // Sum of levels across every node in a singular 5-node chain, divided
    // back down to the old ~0-10 scale (5 nodes x max 100 = 500... but only
    // 300 is reachable since prerequisites gate progress - see
    // SkillTreeData::kPrerequisiteLevel) so existing game-math formulas
    // tuned for the old flat skills' 0-10 range (Shield block chance,
    // Appraisal, Cartographer) don't need their constants retuned.
    template<size_t N>
    int getTreeEffectiveLevel(const std::array<SkillTreeData::SkillNode, N>& tree) const {
        int sum = 0;
        for (const auto& node : tree) {
            if (skills_.count(node.name)) sum += skills_.at(node.name)->getLevel();
        }
        // A utility skill's six ranks hold 105 levels, a weapon's five 300: both come out 0..10.
        return N > 0 && tree[0].utility ? sum / 10 : sum / 30;
    }

    // True once at least one of the 3 branches in an element tree is fully
    // maxed out (all 5 of its nodes at their tier cap) - used by
    // checkLightUnlock() ("light appears once you master one of the skill
    // trees on each element").
    template<size_t N>
    bool hasAnyBranchFullyMastered(const std::array<SkillTreeData::SkillNode, N>& tree) const {
        for (int b = 0; b < 3; ++b) {
            auto branch = static_cast<SkillTreeData::Branch>(b);
            bool allMastered = true;
            for (const auto& node : tree) {
                if (node.branch != branch) continue;
                if (!skills_.count(node.name) || !skills_.at(node.name)->isMastered()) { allMastered = false; break; }
            }
            if (allMastered) return true;
        }
        return false;
    }

    // True only if every node at `tier` across all 3 branches of an element
    // tree is mastered - the "master all skills at that level" gate on
    // element tier titles (see checkTierTitles()), distinct from
    // hasAnyBranchFullyMastered() above which only needs *one* branch (for
    // Light's unlock condition).
    template<size_t N>
    bool allBranchesMasteredAtTier(const std::array<SkillTreeData::SkillNode, N>& tree, int tier) const {
        for (const auto& node : tree) {
            if (node.tier != tier) continue;
            if (!skills_.count(node.name) || !skills_.at(node.name)->isMastered()) return false;
        }
        return true;
    }

    // Grants a tier title's respect/fear exactly once (achievedTierTitles_
    // tracks which title keys have already paid out this session - not
    // saved/loaded, same as personality_ itself isn't persisted yet, so a
    // reload just re-earns already-mastered titles on the next investPoint()
    // rather than losing them).
    void grantTierTitle(const std::string& key, const std::string& titleName, int tier) {
        if (achievedTierTitles_.count(key)) return;
        achievedTierTitles_.insert(key);
        personality_.respect += SkillTreeData::kTierRespect[tier];
        personality_.fear += SkillTreeData::kTierFear[tier];
        aout << "!!! TITLE EARNED: " << titleName << " (+" << SkillTreeData::kTierRespect[tier]
             << " respect, +" << SkillTreeData::kTierFear[tier] << " fear) !!!" << std::endl;
    }

    // Elements: the title covers all 3 branches at once, so the key is
    // "{element}:{tier}" and the title text is "{tier name} {mage word}"
    // (e.g. "Novice Pyromancer").
    template<size_t N>
    void checkElementTierTitles(const std::array<SkillTreeData::SkillNode, N>& tree, const std::string& elementName, const std::string& titleWord) {
        for (int tier = 0; tier < 5; ++tier) {
            if (allBranchesMasteredAtTier(tree, tier)) {
                grantTierTitle(elementName + ":" + std::to_string(tier),
                                std::string(SkillTreeData::kElementTierNames[tier]) + " " + titleWord, tier);
            }
        }
    }

    // Weapons/utility: mastery is per-skill (no cross-skill requirement -
    // "master blacksmith" only needs Smithing maxed), and the node's own
    // name already reads as a title (e.g. "Master Swordsman"), so it's used
    // directly as both the dedup key and the title text.
    template<size_t N>
    void checkSingularChainTitles(const std::array<SkillTreeData::SkillNode, N>& tree) {
        for (const auto& node : tree) {
            if (skills_.count(node.name) && skills_.at(node.name)->isMastered()) {
                grantTierTitle(node.name, node.name, node.tier);
            }
        }
    }

    // Utility skills were five long ranks (caps 20 to 100) before 19 Nov 2026 and
    // are now six short ones (5 to 30). A save's levels in a utility skill are
    // poured into its ranks in order, so the progress is kept exactly; anything
    // past Legendary comes back as skill points. A save made since holds its
    // levels in that order already and comes out the same.
    template<size_t N>
    void respreadChain(const std::array<SkillTreeData::SkillNode, N>& tree, const std::map<std::string, int>& saved) {
        if (N == 0 || !tree[0].utility) return;
        int invested = 0;
        for (const auto& node : tree) {
            auto it = saved.find(node.name);
            invested += std::max(0, (it != saved.end() ? it->second : getSkillLevel(node.name)) - 1);
        }
        for (const auto& node : tree) {
            if (!skills_.count(node.name)) continue;
            int put = std::min(SkillTreeData::capOf(node) - 1, invested);
            skills_[node.name]->setLevel(1 + put);
            invested -= put;
        }
        if (invested > 0) {
            skillPoints_ += invested;
            aout << "LOAD: " << tree[0].name << "'s chain was over its new caps: " << invested << " skill points back" << std::endl;
        }
    }
    void respreadUtilitySkills(const std::map<std::string, int>& saved) {
        using namespace SkillTreeData;
        respreadChain(kSmithingTree, saved); respreadChain(kMiningTree, saved); respreadChain(kLockpickingTree, saved); respreadChain(kHerbalismTree, saved);
        respreadChain(kSneakTree, saved); respreadChain(kCartographerTree, saved); respreadChain(kAppraisalTree, saved);
        respreadChain(kAthleticismTree, saved); respreadChain(kTransfigurationTree, saved); respreadChain(kSupportTree, saved);
        respreadChain(kSummoningTree, saved); respreadChain(kEnchantingTree, saved); respreadChain(kAlterationTree, saved);
    }

    // Scans every tree for a newly-mastered tier and grants its title once -
    // called after every successful investPoint(), the only way a skill's
    // level (and so tier mastery) can change.
    void checkTierTitles() {
        using namespace SkillTreeData;
        checkElementTierTitles(kFireTree, "Fire", kFireTitleWord);
        checkElementTierTitles(kWaterTree, "Water", kWaterTitleWord);
        checkElementTierTitles(kWindTree, "Wind", kWindTitleWord);
        checkElementTierTitles(kEarthTree, "Earth", kEarthTitleWord);
        checkElementTierTitles(kBlastTree, "Blast", kBlastTitleWord);
        checkElementTierTitles(kLightningTree, "Lightning", kLightningTitleWord);
        checkElementTierTitles(kIceTree, "Ice", kIceTitleWord);
        checkElementTierTitles(kPlantTree, "Plant", kPlantTitleWord);
        checkElementTierTitles(kLavaTree, "Lava", kLavaTitleWord);
        checkElementTierTitles(kSandTree, "Sand", kSandTitleWord);
        checkSingularChainTitles(kOneHandedTree);
        checkSingularChainTitles(kTwoHandedTree);
        checkSingularChainTitles(kRangedTree);
        checkSingularChainTitles(kShieldTree);
        checkSingularChainTitles(kSmithingTree);
        checkSingularChainTitles(kMiningTree);
        checkSingularChainTitles(kHerbalismTree);
        checkSingularChainTitles(kLockpickingTree);
        checkSingularChainTitles(kSneakTree);
        checkSingularChainTitles(kCartographerTree);
        checkSingularChainTitles(kAppraisalTree);
        checkSingularChainTitles(kAthleticismTree);
        checkSingularChainTitles(kTransfigurationTree);
        checkSingularChainTitles(kSupportTree);
        checkSingularChainTitles(kSummoningTree);
        checkSingularChainTitles(kEnchantingTree);
        checkSingularChainTitles(kAlterationTree);
    }

    // Old flat skill name -> which tiered tree/branch it now routes usage
    // XP into. "Fire"/"Water"/"Wind"/"Earth" route to that element's
    // Offensive branch (spell casts - see Renderer::handleSpell()); wards
    // route to the Defensive branch directly from setWard() instead, since
    // that call site already knows the spell's Element. Everything else
    // here is a singular weapon/utility chain.
    bool routeMigratedSkillExperience(const std::string& name, float amount) {
        using namespace SkillTreeData;
        if (name == "Fire")  { addTreeExperience(kFireTree,  Branch::OFFENSIVE, amount); return true; }
        if (name == "Water") { addTreeExperience(kWaterTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Wind")  { addTreeExperience(kWindTree,  Branch::OFFENSIVE, amount); return true; }
        if (name == "Earth") { addTreeExperience(kEarthTree, Branch::OFFENSIVE, amount); return true; }
        if (const auto* c = HiddenMagic::comboNamed(name)) { addTreeExperience(HiddenMagic::nodes(c->element), Branch::OFFENSIVE, amount); return true; }
        if (name == "One-Handed")     { addTreeExperience(kOneHandedTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Two-Handed")     { addTreeExperience(kTwoHandedTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Ranged")         { addTreeExperience(kRangedTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Shield")         { addTreeExperience(kShieldTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Smithing")       { addTreeExperience(kSmithingTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Mining")         { addTreeExperience(kMiningTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Herbalism")      { addTreeExperience(kHerbalismTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Lock picking")   { addTreeExperience(kLockpickingTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Sneak")          { addTreeExperience(kSneakTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Cartographer")   { addTreeExperience(kCartographerTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Appraisal")      { addTreeExperience(kAppraisalTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Athleticism")    { addTreeExperience(kAthleticismTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Transfiguration"){ addTreeExperience(kTransfigurationTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Support")        { addTreeExperience(kSupportTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Summoning")      { addTreeExperience(kSummoningTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Enchanting")     { addTreeExperience(kEnchantingTree, Branch::OFFENSIVE, amount); return true; }
        if (name == "Alteration")     { addTreeExperience(kAlterationTree, Branch::OFFENSIVE, amount); return true; }
        return false;
    }

    // Melee/ranged weapon-skill XP: a heavy/strong attack multiplies the
    // weapon skill's own XP by 1.5x AND separately grants Athleticism the
    // same base amount, on top of whatever weapon skill it was for. Regular
    // attacks just award the base amount to the weapon skill, same as
    // addSkillExperience() alone.
    void addCombatSkillExperience(const std::string& skillName, float baseAmount, bool isHeavy) {
        addSkillExperience(skillName, isHeavy ? baseAmount * 1.5f : baseAmount);
        if (isHeavy) addSkillExperience("Athleticism", baseAmount);
    }

    // --- Primary Attributes (Attack/Defense/Constitution/Dexterity/Intelligence/Luck) ---
    // Separate point pool from skills - see kAttributePointsPerLevel.
    static constexpr int kAttributePointsPerLevel = 5 * kTestPointMult;
    int getAttributePoints() const { return attributePoints_; }
    int getAttributeValue(Attribute a) const {
        auto it = attributes_.find(a);
        return it != attributes_.end() ? it->second : 0;
    }
    bool investAttributePoint(Attribute a) {
        if (attributePoints_ <= 0) return false;
        attributePoints_--;
        attributes_[a]++;
        recalculateStats();
        return true;
    }
    static std::string getAttributeName(Attribute a) {
        switch (a) {
            case Attribute::ATTACK: return "Strength";
            case Attribute::DEFENSE: return "Defense";
            case Attribute::CONSTITUTION: return "Constitution";
            case Attribute::DEXTERITY: return "Dexterity";
            case Attribute::INTELLIGENCE: return "Intelligence";
            case Attribute::LUCK: return "Luck";
            default: return "";
        }
    }

    bool canCastSpell(const Spell& spell) {
        if (spell.tier == SpellTier::ULTIMATE) return ultimateReady_;   // kills pay for it, not mana (UltCharge.h)
        return currentMana_ >= spell.getManaCost();
    }
    void castSpell(const Spell& spell);
    bool spendMana(float m) { if (currentMana_ < m) return false; currentMana_ -= m; return true; }
    void setUltimateReady(bool on) { ultimateReady_ = on; }
    // The element's ultimate, given as the collar breaks: known whatever its tree says, and put on an
    // ultimate button if both are empty.
    void giveUltimate(Element e);
    void debugEmptyMana() { currentMana_ = 0.0f; }

    void addSpell(Element e, SpellTier t, int level = 1) {
        Spell s; s.element = e; s.tier = t; s.level = level;
        s.name = MagicSystem::getElementName(e) + " " + getTierName(t);
        spells_[e].push_back(s);
    }
    // Ward is a non-elemental defensive spell (see Renderer::handleSpell) -
    // it competes for one of the 4 equip slots just like any attack spell,
    // it just isn't tied to Fire/Water/Wind/Earth, so it's stored under the
    // Element::NONE bucket rather than an element's own list.
    void addWardSpell(int level = 1) {
        Spell s; s.element = Element::NONE; s.tier = SpellTier::WARD; s.level = level; s.isWard = true;
        s.name = "Ward";
        spells_[Element::NONE].push_back(s);
    }
    std::string getTierName(SpellTier t) {
        switch(t) {
            case SpellTier::BULLET: return "Bullet"; case SpellTier::BOLT: return "Bolt";
            case SpellTier::SPIKES: return "Spikes"; case SpellTier::SPEARS: return "Spears";
            case SpellTier::WAVE: return "Wave"; case SpellTier::NOVA: return "Nova";
            case SpellTier::ULTIMATE: return "Ultimate"; case SpellTier::WARD: return "Ward";
            default: return "Spell";
        }
    }

    // inCombat is passed in rather than read from GameState since Character
    // doesn't know about Renderer's game-state enum - callers pass
    // state_ == GameState::COMBAT. XP only fires on the false->true
    // activation edge, not every frame the ward happens to already be up.
    void setWard(Element e, bool active, bool inCombat = false, int level = 1) {
        // "Defensive Magic" as a flat skill is gone - Offensive/Defensive
        // Magic were absorbed into each element's own Offensive/Defensive
        // branches (see SkillTreeData.h), so a ward's XP goes straight to
        // the matching element's Defensive branch instead. Passive has no
        // equivalent call site (passives aren't "activated" the way a cast
        // or a ward is, so there's nothing to hook this to - by design, see
        // Character::investPoint()/the 3 skill points per player level).
        if (active && !isWardActive_) {
            cleanse();
            if (inCombat) practise(UtilityPerks::SUPPORT, 2.0f);
            float amount = inCombat ? 8.0f : 1.0f;
            using namespace SkillTreeData;
            if (e == Element::FIRE)       addTreeExperience(kFireTree,  Branch::DEFENSIVE, amount);
            else if (e == Element::WATER) addTreeExperience(kWaterTree, Branch::DEFENSIVE, amount);
            else if (e == Element::WIND)  addTreeExperience(kWindTree,  Branch::DEFENSIVE, amount);
            else if (e == Element::EARTH) addTreeExperience(kEarthTree, Branch::DEFENSIVE, amount);
            else if (HiddenMagic::isHidden(e)) addTreeExperience(HiddenMagic::nodes(e), Branch::DEFENSIVE, amount);
        }
        currentWard_ = e;
        if (active) { wardMax_ = wardStrength(level); wardHP_ = wardMax_; }
        isWardActive_ = active;
    }
    // The ward as a shield over your health (claude/wards.md): blows wear it by their element (MagicSystem::wardTakes),
    // what's left when it breaks goes through, and it can't be raised again for a few seconds. Up, it drains mana and
    // mana doesn't come back; at none it fades.
    static constexpr float kWardDrain = 0.02f;       // of full mana, a second
    static constexpr float kWardBrokenFor = 4.0f;    // seconds
    // The five ward skills of an element (claude/wards.md, 19 Dec): the first is the ward itself; the others, by
    // their level (0..1 of their cap): 2nd stronger (up to +50%), 3rd cheaper (up to half the drain), 4th quicker
    // back after it breaks (up to 60% sooner), 5th bursts when it breaks (its element, on everyone close).
    // [placeholder] The big version that covers allies waits for fights with allies (guild calls).
    float wardSkill(Element e, int tier) const;
    // Per element (claude/wards.md "a small extra"): fire burns whoever hits it, water heals a little while up,
    // wind quickens your step, earth is the strongest (+25%) but slows your step.
    static constexpr float kWardFireBurns = 0.15f;   // of what the ward takes, back on the attacker
    static constexpr float kWardWaterHeals = 0.01f;  // of full health, a second
    float wardStrength(int level) const {
        float k = 1.0f + 0.5f * wardSkill(currentWard_, 1);
        if (currentWard_ == Element::EARTH) k *= 1.25f;
        return maxHealth_ * std::clamp(0.3f + 0.05f * (float) (level - 1), 0.3f, 0.8f) * k;
    }
    // A shattered ward's burst (5th skill): its strength, taken once (Simulation::wardEvents).
    float takeWardBurst() { float b = wardBurst_; wardBurst_ = 0.0f; return b; }
    float wardAbsorb(float amount, Element attack);  // returns what gets through
    float wardShield() const { return isWardActive_ ? wardHP_ : 0.0f; }
    float wardShieldMax() const { return wardMax_; }
    float wardBrokenFor() const { return wardBroken_; }
    // What happened to it since last asked: 1 shattered, 2 faded (out of mana).
    int takeWardEnded() { int n = wardEnded_; wardEnded_ = 0; return n; }
    // A ward put on the block (Cameron: "your ward can be saved to the blocking skill... every time you press block, a
    // fire ward comes up"): up with the guard, down on letting go, draining only while held. It keeps its wear between
    // blocks and mends slowly while down, so tapping doesn't give a fresh one.
    static constexpr float kBlockWardMends = 0.05f;  // of its full strength, a second, while down
    const std::string& blockWard() const { return blockWard_; }
    void setBlockWard(const std::string& spell) { blockWard_ = spell; blockWardHP_ = -1.0f; }
    void raiseBlockWard(Element e, int level) {
        currentWard_ = e;
        wardMax_ = wardStrength(level);
        wardHP_ = blockWardHP_ < 0.0f ? wardMax_ : std::min(wardMax_, blockWardHP_);
        isWardActive_ = wardHP_ > 0.5f;
    }
    void lowerBlockWard() { blockWardHP_ = isWardActive_ ? wardHP_ : std::max(0.0f, blockWardHP_ < 0.0f ? 0.0f : std::min(blockWardHP_, wardHP_)); isWardActive_ = false; }
    bool isWardActive() const { return isWardActive_; }
    // Blows the ward has taken some of since the shield last looked (Renderer: it flares).
    void noteWardHit() { wardHits_++; }
    int takeWardHits() { int n = wardHits_; wardHits_ = 0; return n; }
    Element getCurrentWard() const { return currentWard_; }

    void addBladeCharge(float damage) {
        bladeCharge_ += 0.1f; accumulatedChargeDamage_ += damage;
        if (bladeCharge_ >= 1.0f) triggerLightWave();
    }
    void triggerLightWave() {
        aout << "!!! LIGHT WAVE EXPLOSION !!! Dealing " << accumulatedChargeDamage_ << " Light Damage!" << std::endl;
        bladeCharge_ = 0.0f; accumulatedChargeDamage_ = 0.0f;
    }

    float getTotalAttack() const { return totalAttack_; }
    // What a weapon blow starts from: attack plus the weapon in hand, a
    // two-handed one being that much more steel behind the swing.
    static constexpr float kTwoHandedWeaponMult = 1.6f;
    bool unarmed() const { auto w = getEquippedItem(Slot::HAND_R); return !w || w->getWeaponKind() == WeaponKind::FIST; }
    float getStrikePower() const {
        auto weapon = getEquippedItem(Slot::HAND_R);
        // Utility perks: fists (Hard Knuckles, Felling Blow, Claws), Feral below half health, the Flame Rune.
        float perk = perks_.blowMult(lowHealth()) * perks_.enchantDamage();
        if (!weapon || weapon->getWeaponKind() == WeaponKind::FIST) perk *= perks_.unarmedMult();
        // A title's rank: blows with that weapon (bare hands: Athleticism's) land harder (TitleTree.h).
        WeaponType wt = weapon ? weapon->getWeaponType() : WeaponType::NONE;
        perk *= 1.0f + titleBoost(wt == WeaponType::ONE_HANDED ? "One-Handed" : wt == WeaponType::TWO_HANDED ? "Two-Handed"
                                  : wt == WeaponType::RANGED ? "Ranged" : "Athleticism");
        if (!weapon) return totalAttack_ * perk;
        return (totalAttack_ + weapon->getStats().rawDamage * (weapon->getWeaponType() == WeaponType::TWO_HANDED ? kTwoHandedWeaponMult : 1.0f)) * perk;
    }
    float getTotalInt() const { return totalInt_; }
    float getDefense() const { return defense_; }
    // Armour's Defence: the Defence stat on each worn armour piece (forged or
    // bought; a new character's starting set has none, its protection is its
    // class profile). Incoming blows are cut to 100 / (100 + this).
    static constexpr float kArmourDefenceScale = 0.4f;
    float getArmourDefence() const {
        float d = 0;
        for (auto const& [slot, item] : equipment_)
            if (item && item->getArmorClass() != ArmorClass::NONE) d += item->getStats().defense;
        return d * kArmourDefenceScale;
    }
    float armourDamageMult() const { return 100.0f / (100.0f + getArmourDefence() * perks_.enchantDefence()); }   // Warding Rune
    float getResist() const { return resistBonus_; }
    float getGearDamage() const {
        float gearDmg = 0;
        for (auto const& [slot, item] : equipment_) if (item) gearDmg += item->getStats().rawDamage;
        return gearDmg;
    }
    float getGearRatingMultiplier() const;
    float getArmorNegation() const;
    float getBlockChance() const;
    int guardRating() const;   // what an enemy's skill must not beat to be kept off a raised guard (EnemySkills.h)
    float getTotalPierce() const;

    // A spell on the quick attack needs empty hands or a mage's staff (Cameron, 29 Nov): nothing
    // else goes in either hand while it's set.
    static bool mageHeld(const Item& it) {
        if (it.getSlot() == Slot::HAND_L) return false;
        return it.getSlot() != Slot::HAND_R || it.getWeaponKind() == WeaponKind::MAGE_STAFF;
    }
    bool mageHands() const {
        for (Slot s : {Slot::HAND_R, Slot::HAND_L})
            if (auto it = getEquippedItem(s); it && !mageHeld(*it)) return false;
        return true;
    }
    bool quickSpellBars(const Item& it) const { return !quickSpell_.empty() && !mageHeld(it); }
    bool equipItem(std::shared_ptr<Item> item) { if (!item || quickSpellBars(*item)) return false; equipment_[item->getSlot()] = item; recalculateStats(); return true; }
    // Takes off what's worn in `slot` and puts it in the pack.
    bool unequipToInventory(Slot slot) {
        auto it = equipment_.find(slot);
        if (it == equipment_.end() || !it->second) return false;
        inventory_.push_back(it->second);
        equipment_.erase(it);
        recalculateStats();
        return true;
    }
    const std::map<Slot, std::shared_ptr<Item>>& getEquipment() const { return equipment_; }
    const std::vector<std::shared_ptr<Item>>& getInventory() const { return inventory_; }
    float getMaxMana() const { return maxMana_; }
    float getMaxStamina() const { return maxStamina_; }
    std::shared_ptr<Item> getEquippedItem(Slot slot) const {
        auto it = equipment_.find(slot);
        return it != equipment_.end() ? it->second : nullptr;
    }

    // Crafted/upgraded gear lands here rather than being auto-equipped - the
    // player equips it explicitly via equipItemFromInventory() (inventory
    // screen), same as any looted item.
    // New gear (forged, bought, won) asks the authority first (Authority.h);
    // moving a piece between pack and body doesn't.
    void addItemToInventory(std::shared_ptr<Item> item, const char* reason = "item") {
        if (!item) return;
        if (item->isMythical()) {   // the online seasons' prizes only (reason "season"), and one of a kind: never a second
            if (std::string(reason) != "season" && std::string(reason) != "debug") return;
            for (const auto& it : inventory_) if (it && it->isMythical() && it->getName() == item->getName()) return;
            for (auto const& [slot, it] : equipment_) if (it && it->isMythical() && it->getName() == item->getName()) return;
        }
        RewardRequest r; r.items = 1; r.reason = reason;
        if (authority().grantReward(r)) { item->setFresh(true); inventory_.push_back(item); }
    }

    // Takes inventory_[index] out of the pack (sold over a counter). Null if there's none.
    std::shared_ptr<Item> takeFromInventory(int index) {
        if (index < 0 || index >= (int)inventory_.size()) return nullptr;
        auto item = inventory_[index];
        inventory_.erase(inventory_.begin() + index);
        return item;
    }
    // Gold only changes here and in spendGold, and only once the authority
    // (Authority.h) has said yes. `reason` goes in its audit log.
    void addGold(int amount, const char* reason = "gold") {
        if (amount <= 0) return;
        RewardRequest r; r.gold = amount; r.reason = reason;
        if (authority().grantReward(r)) gold_ += amount;
    }

    // Equips inventory_[index] and swaps whatever was previously in that
    // slot back into inventory_ (rather than discarding it).
    bool equipItemFromInventory(int index) {
        if (index < 0 || index >= (int)inventory_.size()) return false;
        auto item = inventory_[index];
        auto previous = getEquippedItem(item->getSlot());
        if (!equipItem(item)) return false;
        item->setFresh(false);
        inventory_.erase(inventory_.begin() + index);
        if (previous) inventory_.push_back(previous);
        return true;
    }

    int getMetalCount(MetalType type) const {
        auto it = metals_.find(type);
        return it != metals_.end() ? it->second : 0;
    }
    int getManaStoneCount(ManaStoneRank rank) const {
        auto it = manaStones_.find(rank);
        return it != manaStones_.end() ? it->second : 0;
    }

    // Diablo/Mass-Effect style curve: each level costs more XP than the last,
    // and levelling grants a small, steady trickle of skill points to spend.
    static constexpr int kSkillPointsPerLevel = 3 * kTestPointMult;
    static float getXPRequiredForLevel(int level) {
        // Accelerated Kill-based curve for Stage 1 Test
        if (level == 1) return 20.0f;  // 1 kill (Foot soldier = 20 XP)
        if (level == 2) return 40.0f;  // 2 kills
        if (level == 3) return 60.0f;  // 3 kills
        if (level == 4) return 100.0f; // 5 kills
        if (level == 5) return 140.0f; // 7 kills
        return 100.0f * std::pow((float)level, 1.5f);
    }
    void addOverallExperience(float amount, const char* reason = "xp") {
        if (amount <= 0) return;
        amount *= town_.collarXpMult((int) fates_.collarWall.size());   // the Hall's Collar Room (TownSystem.h)
        amount *= titleXpMult();                                         // a worn title's XP boost (Hedge Brewer)
        RewardRequest r; r.xp = amount * kTestXpMult; r.reason = reason;
        if (!authority().grantReward(r)) return;
        experience_ += amount * kTestXpMult;
        int before = level_;
        while (experience_ >= getXPRequiredForLevel(level_)) {
            experience_ -= getXPRequiredForLevel(level_);
            level_++;
            skillPoints_ += kSkillPointsPerLevel;
            attributePoints_ += kAttributePointsPerLevel;
        }
        if (level_ != before) growCarriedGear();
    }
    // Gear an alt was given (Alts.h) grows back towards full with its level.
    void growCarriedGear() {
        bool any = false;
        for (auto& [slot, item] : equipment_) if (item && item->getScaledToLevel() > 0) { item->scaleFor(level_); any = true; }
        for (auto& item : inventory_) if (item && item->getScaledToLevel() > 0) { item->scaleFor(level_); any = true; }
        if (any) recalculateStats();
    }
    float getExperience() const { return experience_; }
    float getXPToNextLevel() const { return getXPRequiredForLevel(level_); }
    int getSkillPoints() const { return skillPoints_; }
    void grantSkillPoints(int n) { skillPoints_ += n; }   // debug test kit
    // Test runs ("Forge: master smith"): every Smithing node at its cap, Strength and
    // Dexterity up by `body`, and the town's forge at its top level.
    // Debug: an element's attack spells all open, the first on the quick attack, the others on the
    // buttons; the mana full and the ultimate ready again.
    void debugFireSpells() { debugSpells(Element::FIRE); }
    void debugSpells(Element el) {
        const auto& tree = el == Element::WATER ? SkillTreeData::kWaterTree : el == Element::WIND ? SkillTreeData::kWindTree
                         : el == Element::EARTH ? SkillTreeData::kEarthTree : SkillTreeData::kFireTree;
        for (int t = 0; t < 5; ++t) {
            const auto& node = tree[t];
            auto it = skills_.find(node.name);
            if (it != skills_.end() && it->second->getLevel() < SkillTreeData::kPrerequisiteLevel) it->second->setLevel(SkillTreeData::kPrerequisiteLevel);
        }
        syncTreeSpells();
        setQuickSpell(tree[0].name);
        for (int t = 1; t < 4; ++t) setSpellSlot(t - 1, tree[t].name);
        setSpellSlot(kSkillSlots, tree[4].name);
        currentMana_ = maxMana_;
    }
    void debugSkillPoints(int n) { skillPoints_ += n; }
    void debugMasterSmith(int body) {
        for (const auto& node : SkillTreeData::kSmithingTree)
            if (skills_.count(node.name)) skills_[node.name]->setLevel(SkillTreeData::capOf(node));
        attributes_[Attribute::ATTACK] += body;
        attributes_[Attribute::DEXTERITY] += body;
        if (town_.founded()) town_.debugSetLevel(BuildingType::BLACKSMITH, 99);
        recalculateStats();
    }
    // Taking back one point (the Renderer's draft decides which ones may be).
    bool refundAttributePoint(Attribute a) {
        if (getAttributeValue(a) <= 0) return false;
        attributes_[a]--; attributePoints_++;
        recalculateStats();
        return true;
    }
    bool refundSkillPoint(const std::string& name) {
        auto it = skills_.find(name);
        if (it == skills_.end() || it->second->getLevel() <= 1) return false;
        int after = it->second->getLevel() - 1;
        if (!canLowerTo(name, after)) return false;
        it->second->setLevel(after);
        skillPoints_++;
        syncTreeSpells();
        recalculateStats();
        return true;
    }
    const std::map<std::string, std::shared_ptr<Skill>>& getSkills() const { return skills_; }

    void takeDamage(float amount);
    // Guarding (the PC's F, held): every blow taken is cut to at most 1 point.
    static constexpr float kGuardRegenShare = 0.25f;   // stamina comes back this much as fast behind the PC's guard
    void setGuarding(bool g) { guarding_ = g; }
    bool guarding() const { return guarding_; }
    bool guarding_ = false;
    // A fight that ends before you fall (the First Beating, STORYBOARD.md A1.4b): health
    // never drops below this share while it's set. Not saved; the story sets and clears it.
    void setHealthFloor(float share) { healthFloor_ = share; }
    void restoreAll() { currentHealth_ = maxHealth_; currentMana_ = maxMana_; currentStamina_ = maxStamina_; }
    // Health back by an amount (never past the maximum, never for the fallen).
    void healHealth(float amount) { if (currentHealth_ > 0.0f) currentHealth_ = std::min(maxHealth_, currentHealth_ + amount); }
    // Back up by a share of the maximum (never past it).
    void heal(float fraction) {
        currentHealth_ = std::min(maxHealth_, currentHealth_ + maxHealth_ * fraction);
        currentMana_ = std::min(maxMana_, currentMana_ + maxMana_ * fraction);
    }
    void update(float deltaTime);

    // --- Stamina (dodge/roll gate) ---
    void refundStamina(float amount) { currentStamina_ = std::min(maxStamina_, currentStamina_ + amount); }
    bool consumeStamina(float amount) {
        amount *= staminaCostMult_;   // heavy armour without the Constitution for it
        if (currentStamina_ < amount) return false;
        float before = currentStamina_;
        currentStamina_ -= amount;
        // Edge-triggered on crossing each threshold going down, so draining
        // stamina across several consumeStamina() calls only fires once per
        // crossing rather than once per call once it's already below it.
        float half = maxStamina_ * 0.5f;
        if (before > half && currentStamina_ <= half) addSkillExperience("Athleticism", 1.0f);
        if (before > 0.0f && currentStamina_ <= 0.0f) addSkillExperience("Athleticism", 5.0f);
        return true;
    }
    bool isDead() const { return currentHealth_ <= 0.0f; }
    float getHealth() const { return currentHealth_; }

    StatusEffectManager& getEffects() { return effects_; }
    bool slowed() const { return effects_.hasEffect(EffectType::SLOW); }
    int getLevel() const { return level_; }
    float getMaxHealth() const { return maxHealth_; }
    int getFightingStyle(WeaponKind k) const { int i = (int) k; return i > 0 && i < (int) WeaponKind::COUNT ? fightingStyle_[i] : 0; }
    void setFightingStyle(WeaponKind k, int s) { int i = (int) k; if (i > 0 && i < (int) WeaponKind::COUNT) fightingStyle_[i] = std::clamp(s, 0, 3); }
    int getGreatswordStyle() const { return getFightingStyle(WeaponKind::GREATSWORD); }
    void setGreatswordStyle(int s) { setFightingStyle(WeaponKind::GREATSWORD, std::clamp(s, 0, 2)); }
    int getHealthPercent() const { return (int)((currentHealth_ / maxHealth_) * 100.0f); }
    int getManaPercent() const { return (int)((currentMana_ / maxMana_) * 100.0f); }
    int getStaminaPercent() const { return (int)((currentStamina_ / maxStamina_) * 100.0f); }
    std::string getOrderName() const { return getOrderName(order_); }
    static std::string getOrderName(Order o) {
        switch (o) {
            case Order::SENTINEL: return "Sentinel";
            case Order::WARDEN: return "Warden";
            case Order::TEMPLAR: return "Templar";
            default: return "None";
        }
    }
    // Class is derived from how skill points are actually spent, not chosen
    // directly - see the .cpp for the archetype math.
    ClassType calculateClass() const;
    std::string getClassName() const;
    int getGold() const { return gold_; }
    bool spendGold(int amount, const char* reason = "spend") {
        if (amount < 0 || gold_ < amount) return false;
        if (!authority().spendCurrency(Currency::GOLD, amount, reason)) return false;
        gold_ -= amount;
        return true;
    }
    // Creation Shards: the second currency, held by the account (Account.h),
    // so every character on the install shares them. No source yet but debug
    // grants (the real-money store waits for the server).
    int getShards() const { std::lock_guard<std::mutex> g(accountMutex()); return account().shards; }
    void addShards(int n, const char* reason = "shards") {
        if (n <= 0) return;
        RewardRequest r; r.shards = n; r.reason = reason;
        if (!authority().grantReward(r)) return;
        std::lock_guard<std::mutex> g(accountMutex()); account().shards += n;
    }
    bool spendShards(int n, const char* reason = "spend") {
        if (n < 0 || getShards() < n || !authority().spendCurrency(Currency::CREATION_SHARDS, n, reason)) return false;
        std::lock_guard<std::mutex> g(accountMutex()); account().shards -= n;
        return true;
    }
    void grantManaStone(ManaStoneRank rank, int count) { manaStones_[rank] += count; }
    int getLuckLevel() const { return getAttributeValue(Attribute::LUCK); }
    // A critical hit (Cameron, 17 Dec 2026): half as much damage again, and the only ordinary blow that staggers an
    // enemy and stops its swing. Luck makes them likelier, Dexterity half as much, the weapon's nature,
    // and what blacksmiths have added to what's worn (together 20% at most, 35% with a mythical piece on).
    static constexpr float kCritBase = 0.08f, kCritMost = 0.50f, kCritDamage = 1.5f;
    static constexpr float kCritPerLuck = 0.01f, kCritPerDex = 0.005f;
    float critFromLuck() const { return kCritPerLuck * (float) getLuckLevel(); }
    float critFromDex() const { return kCritPerDex * (float) getAttributeValue(Attribute::DEXTERITY); }
    float critFromWeapon() const { auto w = getEquippedItem(Slot::HAND_R); return w ? w->baseCrit() : 0.0f; }
    float critFromSmith() const {
        float c = 0.0f, most = Item::critCap(false);
        for (auto const& [slot, item] : equipment_) if (item) {
            c += item->addedCrit();
            if (item->isMythical()) most = Item::critCap(true);
        }
        return std::min(c, most);
    }
    float getCritChance() const { return std::clamp(kCritBase + critFromLuck() + critFromDex() + critFromWeapon() + critFromSmith(), 0.0f, kCritMost); }
    // A stronger, quicker body swings faster and reaches further: extra
    // swing speed and blade reach as fractions, on top of weapon mastery.
    static constexpr float kAttackPerStrength = 4.0f;
    static constexpr float kAttackPerDexterity = 2.0f;
    static constexpr float kSwingPerStrength = 0.004f;
    static constexpr float kSwingPerDexterity = 0.008f;
    static constexpr float kArcPerStrength = 0.008f;
    static constexpr float kArcPerDexterity = 0.004f;
    static constexpr float kPhysiqueBonusCap = 0.6f;
    float swingSpeedBonus() const {
        return std::min(kPhysiqueBonusCap, getAttributeValue(Attribute::ATTACK) * kSwingPerStrength
                                         + getAttributeValue(Attribute::DEXTERITY) * kSwingPerDexterity);
    }
    float arcBonus() const {
        return std::min(kPhysiqueBonusCap, getAttributeValue(Attribute::ATTACK) * kArcPerStrength
                                         + getAttributeValue(Attribute::DEXTERITY) * kArcPerDexterity);
    }
    int getAppraisalLevel() const { return getTreeEffectiveLevel(SkillTreeData::kAppraisalTree); }
    // How well the character knows a weapon type, 0..1: the levels in its
    // tree (SkillTreeData) out of every level the tree holds. Unarmed is
    // Athleticism.
    float weaponMastery(WeaponType type) const {
        using namespace SkillTreeData;
        auto share = [this](const auto& tree) {
            int sum = 0, cap = 0;
            for (const auto& node : tree) {
                cap += capOf(node);
                if (skills_.count(node.name)) sum += skills_.at(node.name)->getLevel();
            }
            return cap ? std::min(1.0f, (float) sum / cap) : 0.0f;
        };
        switch (type) {
            case WeaponType::ONE_HANDED: return share(kOneHandedTree);
            case WeaponType::TWO_HANDED: return share(kTwoHandedTree);
            case WeaponType::RANGED:     return share(kRangedTree);
            default:                     return share(kAthleticismTree);
        }
    }

    int getSkillLevel(const std::string& name) const {
        if (skills_.count(name)) return skills_.at(name)->getLevel();
        return 0;
    }

    ReputationManager& getReputation() { return reputation_; }
    PersonalityStats& getPersonality() { return personality_; }
    QuestManager& getQuestManager() { return questManager_; }
    const QuestManager& getQuestManager() const { return questManager_; }
    // The band of whoever holds the zone you're in (Standing::zoneFaction); White where nobody does.
    Standing::Band zoneFactionBand() const {
        const char* f = Standing::zoneFaction(storyZone_);
        return f[0] ? questManager_.standing.factionBand(f) : Standing::Band::Neutral;
    }

    // The Warden's starting gear (placeholder stats): each piece is drawn by
    // its slot from the character's gear manifest (models/<name>_gear.json).
    // Fills empty slots; anything already worn there goes to the inventory.
    static constexpr int kGearVersion = 8;
    void grantWardenSet();
    // The new character's own order's armour set, worn (Warden set for Wardens).
    void grantOrderSet();
    // A second full set (steel plate, crimson cloak) in the pack - gear version 3.
    void grantVanguardSet();
    // Placeholder gear in the pack (alternate weapon, ring, amulet) so equipping
    // and the inventory can be exercised; granted once (gear version 2).
    void grantPlaceholderItems();
    void grantWeaponSamples();
    void grantMissingWeaponSamples();   // samples added since a save's gear version

    std::string saveData() const {
        std::stringstream ss;
        ss << level_ << "|" << experience_ << "|" << gold_ << "|" << reputation_.getReputation() << "|" << monsterKills_ << "|" << lastUpdateTimestamp_
           << "|" << skillPoints_ << "|";
        bool first = true;
        for (const auto& [name, skill] : skills_) {
            if (skill->getLevel() <= 1) continue;
            if (!first) ss << ",";
            ss << name << ":" << skill->getLevel();
            first = false;
        }
        ss << "|" << attributePoints_ << "|";
        first = true;
        for (const auto& [attr, points] : attributes_) {
            if (points <= 0) continue;
            if (!first) ss << ",";
            ss << (int)attr << ":" << points;
            first = false;
        }

        // Equipped/inventory gear - each Item::serialize() already uses '#'
        // and ',' internally, so ';' joins multiple items without collision.
        ss << "|";
        first = true;
        for (const auto& [slot, equippedItem] : equipment_) {
            if (!equippedItem) continue;
            if (!first) ss << ";";
            ss << equippedItem->serialize();
            first = false;
        }
        ss << "|";
        first = true;
        for (const auto& invItem : inventory_) {
            if (!invItem) continue;
            if (!first) ss << ";";
            ss << invItem->serialize();
            first = false;
        }
        ss << "|gear" << kGearVersion;
        ss << "|order" << (int)order_ << "|rank" << (int)currentRank_ << "|contracts" << contractsCompleted_
           << "|contract" << contractIndex_ << "," << contractProgress_ << "," << contractTarget_;
        for (int o = 0; o < 3; ++o)
            if (otherOrderRank_[o] >= 0) ss << "|xrank" << o << "," << otherOrderRank_[o];
        for (int o = 0; o < 3; ++o)
            if (learnedOrders_[o]) ss << "|learned" << o;
        ss << "|recog" << recognition_[0] << "," << recognition_[1] << "," << recognition_[2];
        if (errandOrder_ != Order::NONE)
            ss << "|errand" << (int)errandOrder_ << "," << errandIndex_ << "," << errandProgress_ << "," << errandTarget_;
        const Appearance& a = appearance_;
        ss << "|origin" << (int)origin_ << "|look" << (int)a.gender << "," << a.skin << "," << a.hair << ","
           << a.eyes << "," << a.face << "," << a.hairStyle << "," << a.height << "," << a.build << "," << a.muscle
           << "," << a.bodyType << "," << a.tattoo;
        if (!name_.empty()) ss << "|name" << name_;
        // The story (StoryDirector): zone and visited zones, quest progress, story flags.
        ss << "|story" << storyZone_ << "," << storyVisited_
           << "|quests" << questManager_.serialize() << "|flags" << questManager_.serializeFlags();
        // The quest the journal tracks, and what the map has seen.
        if (!questManager_.trackedId().empty()) ss << "|track" << questManager_.trackedId();
        if (std::string fog = const_cast<MapSystem&>(map_).serialize(); !fog.empty()) ss << "|fog" << fog;
        // Skill bars part-filled by use, and free XP.
        {
            std::string sxp;
            for (const auto& [n, sk] : skills_)
                if (sk->getExperience() >= 1.0f) sxp += (sxp.empty() ? "" : ",") + n + ":" + std::to_string((int) sk->getExperience());
            if (!sxp.empty()) ss << "|sxp" << sxp;
        }
        if (freeXp_ >= 1.0f) ss << "|freexp" << (int) freeXp_;
        {
            std::string ws;
            for (int k = 1; k < (int) WeaponKind::COUNT; ++k)
                if (fightingStyle_[k]) ws += (ws.empty() ? "" : ",") + std::to_string(k) + ":" + std::to_string(fightingStyle_[k]);
            if (!ws.empty()) ss << "|wstyle" << ws;
        }
        // The skill buttons by place (an empty name is an empty slot) and the quick attack's spell.
        // (Not saved before 29 Nov: every load put the four starting spells back.)
        ss << "|spells";
        for (size_t i = 0; i < equippedSpellNames_.size(); ++i) ss << (i ? "," : "") << equippedSpellNames_[i];
        if (!quickSpell_.empty()) ss << "|quick" << quickSpell_;
        if (!blockWard_.empty()) ss << "|bward" << blockWard_;   // the ward on the block
        // The settlement, then what the character holds in materials: bars
        // and coal, ore, mana stones, components and miners. (Materials
        // weren't saved before the settlement: a reload lost them.)
        if (std::string stead = town_.serialize(); !stead.empty()) ss << "|stead" << stead;
        // The daily and weekly board, and the dungeon stages cleared.
        if (board_.day >= 0) ss << "|board" << board_.serialize();
        ss << "|dng" << Dungeons::serialize(dungeons_);
        ss << "|terr" << territory_.serialize();   // the territory campaign (TerritorySystem.h)
        ss << "|slv" << camps_.serialize();        // the slaver camps (SlaverCamps.h)
        ss << "|rft" << rifts_.serialize();        // rift runs (RiftRuns.h)
        ss << "|vill" << villain_.serialize();     // the Broker's moves (VillainDirector.h)
        ss << "|fate" << fates_.serialize();       // kill / trial / collar (FateSystem.h)
        ss << "|lab" << lab_.serialize();          // research (ResearchSystem.h)
        ss << "|ttree" << titleTree_.serialize();  // the title tree (TitleTree.h)
        { ss << "|hid"; bool first = true; for (int e : hiddenKnown_) { ss << (first ? "" : ",") << e; first = false; } }   // hidden magic told
        { ss << "|etl"; bool first = true; for (const auto& t : earnedTitles_) { ss << (first ? "" : ",") << t; first = false; } ss << ";" << wornTitle_; }
        ss << "|herbs";
        for (int i = 0; i < kHerbKinds; ++i) ss << (i ? "," : "") << herbs_[i];
        ss << "|brew" << draughtTier_ << "," << (denFlask_ ? 1 : 0) << "," << tonics_[0] << "," << tonics_[1] << "," << tonicsActive_;
        ss << "|stock" << componentCount_ << ";";
        for (int i = 0; i < Town::kMetalTiers; ++i) ss << (i ? "," : "") << getMetalCount((MetalType)i);
        ss << ";";
        for (int i = 0; i < Town::kMetalTiers; ++i) {
            auto mine = mines_.find((MetalType)i);
            ss << (i ? "," : "") << (mine != mines_.end() ? mine->second.activeMiners : 0);
        }
        ss << ";";
        for (int i = 0; i < Town::kMetalTiers; ++i) ss << (i ? "," : "") << getOreCount((MetalType)i);
        ss << ";";
        for (int r = 0; r <= (int) ManaStoneRank::LEGENDARY; ++r) ss << (r ? "," : "") << getManaStoneCount((ManaStoneRank) r);
        return ss.str();
    }

    // Where the story stands, written by the Renderer before a save and read
    // by StoryDirector::bind after a load.
    void setStoryPlace(int zone, int visited) { storyZone_ = zone; storyVisited_ = visited; }
    int getStoryZone() const { return storyZone_; }
    int getStoryVisited() const { return storyVisited_; }
    const std::string& getSavedQuests() const { return savedQuests_; }
    const std::string& getSavedFlags() const { return savedFlags_; }
    const std::string& getSavedTracked() const { return savedTracked_; }

    void loadData(const std::string& data) {
        std::stringstream ss(data);
        std::string item;
        if (std::getline(ss, item, '|')) level_ = std::stoi(item);
        if (std::getline(ss, item, '|')) experience_ = std::stof(item);
        if (std::getline(ss, item, '|')) gold_ = std::stoi(item);
        if (std::getline(ss, item, '|')) {
            int rep = std::stoi(item);
            reputation_.addReputation(rep - reputation_.getReputation());
        }
        if (std::getline(ss, item, '|')) monsterKills_ = std::stoi(item);
        if (std::getline(ss, item, '|')) lastUpdateTimestamp_ = std::stoll(item);
        // Older saves (pre-skill-tree) simply won't have these fields; getline fails
        // gracefully and skillPoints_/skills_ stay at their fresh-character defaults.
        if (std::getline(ss, item, '|')) skillPoints_ = std::stoi(item);
        if (std::getline(ss, item, '|')) {
            std::stringstream skillsStream(item);
            std::string pair;
            std::map<std::string, int> saved;   // as written, before any cap
            while (std::getline(skillsStream, pair, ',')) {
                auto colonPos = pair.find(':');
                if (colonPos == std::string::npos) continue;
                std::string skillName = pair.substr(0, colonPos);
                int level = std::stoi(pair.substr(colonPos + 1));
                saved[skillName] = level;
                if (skills_.count(skillName)) {
                    skills_[skillName]->setLevel(level);
                }
            }
            respreadUtilitySkills(saved);
        }
        // Older saves (pre-attribute-system) won't have these fields either;
        // attributePoints_/attributes_ stay at fresh-character defaults.
        if (std::getline(ss, item, '|')) attributePoints_ = std::stoi(item);
        if (std::getline(ss, item, '|')) {
            std::stringstream attrStream(item);
            std::string pair;
            while (std::getline(attrStream, pair, ',')) {
                auto colonPos = pair.find(':');
                if (colonPos == std::string::npos) continue;
                int attrInt = std::stoi(pair.substr(0, colonPos));
                int points = std::stoi(pair.substr(colonPos + 1));
                attributes_[(Attribute)attrInt] = points;
            }
        }

        // Older saves (pre-gear-persistence) won't have these fields either;
        // equipment_/inventory_ stay empty (fresh-character defaults).
        equipment_.clear();
        if (std::getline(ss, item, '|') && !item.empty()) {
            std::stringstream equipStream(item);
            std::string itemData;
            while (std::getline(equipStream, itemData, ';')) {
                auto loadedItem = Item::deserialize(itemData);
                if (loadedItem) equipment_[loadedItem->getSlot()] = loadedItem;
            }
        }
        inventory_.clear();
        if (std::getline(ss, item, '|') && !item.empty()) {
            std::stringstream invStream(item);
            std::string itemData;
            while (std::getline(invStream, itemData, ';')) {
                auto loadedItem = Item::deserialize(itemData);
                if (loadedItem) inventory_.push_back(loadedItem);
            }
        }
        syncTreeSpells();
        // Saves from before the equippable Warden gear set get it once.
        int gearVersion = 0;
        if (std::getline(ss, item, '|') && item.rfind("gear", 0) == 0) gearVersion = std::stoi(item.substr(4));
        if (gearVersion < 1) grantWardenSet();
        if (gearVersion < 2) grantPlaceholderItems();
        if (gearVersion < 3) grantVanguardSet();
        if (gearVersion < 4) grantWeaponSamples();
        else if (gearVersion < 8) grantMissingWeaponSamples();
        // Order/rank/contracts follow (saves from before them start as a
        // Warden at the bottom rank).
        bool sawOrder = false;
        quickSpell_.clear();
        town_ = Town();   // saves from before the settlement have none
        board_ = Board::State();                                  // nor the daily board,
        dungeons_.assign(Dungeons::count(), Dungeons::Progress());  // nor dungeon stages,
        territory_.reset(authority().nowSeconds(), authority().config());   // nor territories,
        camps_ = Slavers::Camps();                                          // nor slaver camps,
        villain_.reset(authority().nowSeconds(), authority().config());     // nor the Broker's moves,
        fates_ = Fate::Book();                                              // nor verdicts,
        lab_ = Research::Lab();                                             // nor research,
        titleTree_ = TitleTree::Tree();                                     // nor the title tree
        hiddenKnown_.clear(); hiddenNotices_.clear();                       // nor hidden magic told
        ores_.clear();
        while (std::getline(ss, item, '|')) {
            auto num = [&](size_t at) { return std::stoi(item.substr(at)); };
            if (item.rfind("origin", 0) == 0) origin_ = (Origin) std::clamp(num(6), 0, (int)Origin::COUNT - 1);
            else if (item.rfind("order", 0) == 0) { order_ = (Order) num(5); sawOrder = true; }
            else if (item.rfind("name", 0) == 0) name_ = sanitizeName(item.substr(4));
            else if (item.rfind("look", 0) == 0) {
                // gender,skin,hair,eyes,face,hairStyle,height,build[,muscle[,bodyType,tattoo]]
                std::stringstream ls(item.substr(4));
                std::string v;
                Appearance a;
                if (std::getline(ls, v, ',')) a.gender = std::stoi(v) == 1 ? Gender::FEMALE : Gender::MALE;
                if (std::getline(ls, v, ',')) a.skin = (uint32_t) std::stoul(v);
                if (std::getline(ls, v, ',')) a.hair = (uint32_t) std::stoul(v);
                if (std::getline(ls, v, ',')) a.eyes = (uint32_t) std::stoul(v);
                if (std::getline(ls, v, ',')) a.face = std::stoi(v);
                if (std::getline(ls, v, ',')) a.hairStyle = std::stoi(v);
                if (std::getline(ls, v, ',')) a.height = std::clamp(std::stof(v), 0.85f, 1.15f);
                if (std::getline(ls, v, ',')) a.build = std::clamp(std::stof(v), 0.85f, 1.15f);
                if (std::getline(ls, v, ',')) a.muscle = std::clamp(std::stof(v), -0.5f, 1.0f);   // (older saves: 0)
                if (std::getline(ls, v, ',')) a.bodyType = std::clamp(std::stoi(v), -1, 3);           // (older saves: -1, the Warden)
                if (std::getline(ls, v, ',')) a.tattoo = std::max(0, std::stoi(v));
                setAppearance(a);
            }
            else if (item.rfind("story", 0) == 0) {
                std::stringstream st(item.substr(5));
                std::string v;
                if (std::getline(st, v, ',')) storyZone_ = std::max(0, std::stoi(v));
                if (std::getline(st, v, ',')) storyVisited_ = std::stoi(v);
            }
            else if (item.rfind("quests", 0) == 0) savedQuests_ = item.substr(6);
            else if (item.rfind("flags", 0) == 0) savedFlags_ = item.substr(5);
            else if (item.rfind("track", 0) == 0) savedTracked_ = item.substr(5);
            else if (item.rfind("fog", 0) == 0) map_.deserialize(item.substr(3));
            else if (item.rfind("freexp", 0) == 0) freeXp_ = std::max(0, num(6));
            else if (item.rfind("gsword", 0) == 0) setGreatswordStyle(num(6));   // (before every weapon had styles)
            else if (item.rfind("wstyle", 0) == 0) {
                std::stringstream ws(item.substr(6));
                std::string pair;
                while (std::getline(ws, pair, ',')) {
                    auto c = pair.find(':');
                    if (c != std::string::npos) setFightingStyle((WeaponKind) std::atoi(pair.c_str()), std::atoi(pair.c_str() + c + 1));
                }
            }
            else if (item.rfind("spells", 0) == 0) {
                // Older saves have no field and keep the starting four.
                equippedSpellNames_.clear();
                std::stringstream sp(item.substr(6));
                std::string n;
                std::vector<std::string> moved;   // an ultimate saved on a skill button, from before they had their own
                for (int slot = 0; slot < kSlots && std::getline(sp, n, ','); ++slot)
                    if (!n.empty() && !setSpellSlot(slot, n) && isUltimate(n)) moved.push_back(n);
                for (const auto& u : moved) if (auto* c = Cinematic::byName(u); !c || knowsCinematic(c->id)) equipSpell(u);
            }
            else if (item.rfind("bward", 0) == 0) blockWard_ = item.substr(5);
            else if (item.rfind("quick", 0) == 0) quickSpell_ = item.substr(5);   // checked below; a load never moves gear
            else if (item.rfind("sxp", 0) == 0) {
                std::stringstream xs(item.substr(3));
                std::string pair;
                while (std::getline(xs, pair, ',')) {
                    auto c = pair.rfind(':');
                    if (c == std::string::npos) continue;
                    auto it = skills_.find(pair.substr(0, c));
                    if (it != skills_.end()) it->second->setExperience((float) std::atoi(pair.c_str() + c + 1));
                }
            }
            else if (item.rfind("learned", 0) == 0) {
                int o = std::atoi(item.c_str() + 7);
                if (o >= 0 && o < 3) learnedOrders_[o] = true;
            }
            else if (item.rfind("recog", 0) == 0) {
                std::stringstream rs(item.substr(5));
                std::string v;
                for (int o = 0; o < 3 && std::getline(rs, v, ','); ++o) recognition_[o] = std::max(0, std::stoi(v));
            }
            else if (item.rfind("errand", 0) == 0) {
                std::stringstream es(item.substr(6));
                std::string v;
                int f[4] = {-1, 0, 0, 0};
                for (int k = 0; k < 4 && std::getline(es, v, ','); ++k) f[k] = std::stoi(v);
                if (f[0] >= 0 && f[0] < 3) {
                    errandOrder_ = (Order) f[0];
                    errandIndex_ = f[1]; errandProgress_ = f[2]; errandTarget_ = std::max(1, f[3]);
                }
            }
            else if (item.rfind("board", 0) == 0) board_.load(item.substr(5));
            else if (item.rfind("dng", 0) == 0) dungeons_ = Dungeons::deserialize(item.substr(3));
            else if (item.rfind("terr", 0) == 0) territory_.deserialize(item.substr(4), authority().nowSeconds(), authority().config());
            else if (item.rfind("slv", 0) == 0) camps_.deserialize(item.substr(3));
            else if (item.rfind("rft", 0) == 0) rifts_.deserialize(item.substr(3));
            else if (item.rfind("vill", 0) == 0) villain_.deserialize(item.substr(4), authority().nowSeconds(), authority().config());
            else if (item.rfind("fate", 0) == 0) fates_.deserialize(item.substr(4));
            else if (item.rfind("lab", 0) == 0) lab_.deserialize(item.substr(3));
            else if (item.rfind("ttree", 0) == 0) titleTree_.deserialize(item.substr(5));
            else if (item.rfind("hid", 0) == 0) {
                std::stringstream hs(item.substr(3)); std::string h;
                while (std::getline(hs, h, ',')) if (!h.empty()) hiddenKnown_.insert(std::stoi(h));
            }
            else if (item.rfind("stead", 0) == 0) town_.deserialize(item.substr(5));
            else if (item.rfind("etl", 0) == 0) {
                std::string v = item.substr(3), list = v.substr(0, v.find(';'));
                std::stringstream ts(list); std::string t;
                while (std::getline(ts, t, ',')) if (!t.empty()) earnedTitles_.insert(t);
                wornTitle_ = v.find(';') == std::string::npos ? "" : v.substr(v.find(';') + 1);
            }
            else if (item.rfind("herbs", 0) == 0) {
                std::stringstream hs(item.substr(5)); std::string h; int i = 0;
                while (std::getline(hs, h, ',') && i < kHerbKinds) herbs_[i++] = h.empty() ? 0 : std::stoi(h);
            }
            else if (item.rfind("brew", 0) == 0) {
                std::stringstream bs(item.substr(4)); std::string v; int vals[5] = {0, 0, 0, 0, 0}, i = 0;
                while (std::getline(bs, v, ',') && i < 5) vals[i++] = v.empty() ? 0 : std::stoi(v);
                draughtTier_ = std::clamp(vals[0], 0, 3); denFlask_ = vals[1] != 0; tonics_[0] = vals[2]; tonics_[1] = vals[3]; tonicsActive_ = vals[4];
            }
            else if (item.rfind("stock", 0) == 0) loadStock(item.substr(5));
            else if (item.rfind("rank", 0) == 0) currentRank_ = (MilitaryRank) num(4);
            else if (item.rfind("contracts", 0) == 0) contractsCompleted_ = num(9);
            else if (item.rfind("xrank", 0) == 0) {
                int o = item[5] - '0';
                if (o >= 0 && o < 3) otherOrderRank_[o] = std::stoi(item.substr(7));
            }
            else if (item.rfind("contract", 0) == 0) {
                std::stringstream cs(item.substr(8));
                std::string v;
                if (std::getline(cs, v, ',')) contractIndex_ = std::stoi(v);
                if (std::getline(cs, v, ',')) contractProgress_ = std::stoi(v);
                if (std::getline(cs, v, ',')) contractTarget_ = std::stoi(v);
            }
        }
        // A quick spell saved beside a weapon (before the rule), or one no longer known: the weapon stays.
        if (!quickSpell_.empty() && (!mageHands() || !setQuickSpell(quickSpell_))) quickSpell_.clear();
        if (!sawOrder || order_ == Order::NONE) order_ = Order::WARDEN;
        // Items saved before armour classes get theirs from their gear set.
        auto inferClass = [](const std::shared_ptr<Item>& it) {
            if (it && it->getArmorClass() == ArmorClass::NONE)
                it->setArmorClass(ArmorSystem::infer(it->getName(), it->getSlot()));
        };
        for (auto& [slot, it] : equipment_) inferClass(it);
        for (auto& it : inventory_) inferClass(it);
        if (contractTarget_ <= 0) startContract(contractIndex_);

        recalculateStats();
        calculateOfflineEarnings(); // Apply earnings after loading last known time
        updateTown();               // builds, food and the mine catch up on time away
    }

    std::vector<std::string> getInventoryItemNames() const;

    void recordRerollMiss() { legendaryRerollMisses_++; }
    int getRerollMisses() const { return legendaryRerollMisses_; }
    void resetRerollMisses() { legendaryRerollMisses_ = 0; }

    void addSkill(std::string name, int limit) { skills_[name] = std::make_shared<Skill>(name, limit); }

private:
    Order order_;
    Gender gender_;
    std::string name_;
    Origin origin_ = Origin::SOLDIER;
    Appearance appearance_;
    int level_;
    float experience_;
    int skillPoints_;
    int attributePoints_;
    std::map<Attribute, int> attributes_;
    int gold_;
    int componentCount_;
    int legendaryRerollMisses_;
    std::map<ManaStoneRank, int> manaStones_;
    std::map<MetalType, int> metals_;
    int herbs_[kHerbKinds] = {};
    std::set<std::string> earnedTitles_;
    bool wandererSet_ = false;   // all six of the Wanderer's pieces worn (recalculateStats)
    std::string wornTitle_;
    int draughtTier_ = 0, tonics_[2] = {0, 0}, tonicsActive_ = 0;
    bool denFlask_ = false;
    std::vector<std::shared_ptr<Item>> inventory_;
    ReputationManager reputation_;
    PersonalityStats personality_;
    QuestManager questManager_;
    int storyZone_ = 0, storyVisited_ = 0;
    std::string savedQuests_, savedFlags_;   // from the last load, until the story binds
    std::string savedTracked_;
    StatusEffectManager effects_;
    bool isWardActive_;
    float wardHP_ = 0.0f, wardMax_ = 0.0f, wardBroken_ = 0.0f, blockWardHP_ = -1.0f, wardBurst_ = 0.0f;
    std::string blockWard_;
    int wardEnded_ = 0;
    int wardHits_ = 0;
    Element currentWard_;
    float bladeCharge_;
    float accumulatedChargeDamage_;
    bool ultimateReady_ = false;
    Element givenUltimate_ = Element::NONE;
    float currentHealth_, maxHealth_, currentMana_, maxMana_;
    float healthFloor_ = 0.0f;
    // Utility perks: the cache, whether a fight is on, and the once-a-fight ones.
    UtilityPerks::Set perks_;
    float perkTimer_ = 0.0f;
    bool inFight_ = false, secondWindUsed_ = false, aegisUsed_ = false, reviveUsed_ = false, vanishUsed_ = false;
    float shield_ = 0.0f;
    float currentStamina_ = 100.0f, maxStamina_ = 100.0f;
    float magicDamageMult_ = 1.0f, damageReduction_ = 0.0f, staminaCostMult_ = 1.0f;
    int heavyPieces_ = 0, lightPieces_ = 0, mediumPieces_ = 0;
    float totalAttack_, totalInt_, defense_, resistBonus_;

    int monsterKills_;
    MilitaryRank currentRank_;
    int contractsCompleted_ = 0;
    Board::State board_;
    long long boardDayOffset_ = 0;
    std::vector<Dungeons::Progress> dungeons_ = std::vector<Dungeons::Progress>(Dungeons::count());
    Territory::System territory_;
    Slavers::Camps camps_;
    Rifts::Progress rifts_;
    Villain::Director villain_;
    Fate::Book fates_;
    Research::Lab lab_;
    TitleTree::Tree titleTree_;
    std::map<std::string, float> titleBoost_;
    std::set<int> hiddenKnown_;                  // hidden magic already announced (saved as "|hid")
    std::vector<std::string> hiddenNotices_;     // woken, not yet told
    std::string payBoard(int kind);   // grants a task's or a chest's reward; returns what it was
    int contractIndex_ = 0;      // into OrderSystem::contractPool(order_)
    int contractProgress_ = 0;
    int contractTarget_ = 0;
    int otherOrderRank_[3] = {-1, -1, -1};
    bool learnedOrders_[3] = {false, false, false};   // taught by Mary (beside order_)
    int recognition_[3] = {0, 0, 0};
    Order errandOrder_ = Order::NONE;
    int errandIndex_ = 0, errandProgress_ = 0, errandTarget_ = 0;
    void startContract(int index);
    std::map<MetalType, ManagementSystem::Mine> mines_;
    long long lastUpdateTimestamp_;
    Town town_;
    std::map<MetalType, int> ores_;   // unsmelted ore from the settlement's mine
    float townTickTimer_ = 0.0f;
    void loadStock(const std::string& data);

    int currentTitleIndex_;
    std::vector<Title> unlockedTitles_;
    std::vector<NPCUnit> squad_;
    std::vector<ActiveMission> activeMissions_;

    MapSystem map_;
    std::vector<std::string> equippedSpellNames_;
    std::string quickSpell_;

    std::shared_ptr<Guild> guild_;
    GuildTitle guildTitle_;

    std::map<std::string, std::shared_ptr<Skill>> skills_;
    // Which tier-title keys have already paid out respect/fear this session
    // - see Character::grantTierTitle()/checkTierTitles().
    std::set<std::string> achievedTierTitles_;
    std::map<Slot, std::shared_ptr<Item>> equipment_;
    std::map<Element, std::vector<Spell>> spells_;
};

#endif //RIFTS_CHARACTER_H
