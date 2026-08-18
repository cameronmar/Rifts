#ifndef RIFTS_CHARACTER_H
#define RIFTS_CHARACTER_H

#include <vector>
#include <map>
#include <memory>
#include <string>
#include <set>
#include <sstream>
#include "GameEnums.h"
#include "Skill.h"
#include "MagicSystem.h"
#include "Item.h"
#include "SpellSystem.h"
#include "Materials.h"
#include "PersonalitySystem.h"
#include "QuestTracker.h"
#include "StatusEffects.h"
#include "ManagementSystem.h"
#include "GuildSystem.h"
#include "MapSystem.h"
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

class Character {
public:
    Character(Order order = Order::NONE, Gender gender = Gender::NONE);

    void initSkillTrees();
    void initManagement();
    void recalculateStats();
    void addLoot(const DropResult& loot);
    void addMetal(MetalType type, int count) { metals_[type] += count; }

    // --- Titles ---
    void addTitle(Title t) { unlockedTitles_.push_back(t); }
    void equipTitle(int index) { if (index >= 0 && index < unlockedTitles_.size()) currentTitleIndex_ = index; recalculateStats(); }
    std::string getCurrentTitleName() const {
        if (currentTitleIndex_ >= 0) return unlockedTitles_[currentTitleIndex_].name;
        return "";
    }

    // --- Management & Ranking ---
    void incrementKills() { monsterKills_++; checkRankUp(); }
    float getEquipmentScore() const;
    void checkRankUp();
    MilitaryRank getRank() const { return currentRank_; }
    void hireMiner(MetalType type);
    void calculateOfflineEarnings();

    // --- NPC Squad & Missions ---
    void addSquadMember(NPCUnit npc) { squad_.push_back(npc); }
    void dispatchMission(int missionIndex);
    void updateMissions(float deltaTime);

    // --- Spells & Skills ---
    bool equipSpell(const std::string& skillName);
    void unequipSpell(const std::string& skillName);
    bool isSpellEquipped(const std::string& skillName) const;
    std::vector<std::string> getEquippedSpells() const { return equippedSpellNames_; }
    bool areSpellSlotsFull() const { return equippedSpellNames_.size() >= 4; }

    // --- Map ---
    MapSystem& getMap() { return map_; }
    bool hasCartographerSkill() const { return getSkillLevel("Cartographer") > 0; }

    // --- Guild ---
    void setGuild(std::shared_ptr<Guild> guild, GuildTitle title) { guild_ = guild; guildTitle_ = title; recalculateStats(); }
    std::shared_ptr<Guild> getGuild() const { return guild_; }
    GuildTitle getGuildTitle() const { return guildTitle_; }

    void investPoint(const std::string& name);
    void checkLightUnlock();

    bool canCastSpell(const Spell& spell) {
        if (spell.tier == SpellTier::ULTIMATE && ultimateCastThisBattle_) return false;
        return currentMana_ >= spell.getManaCost();
    }
    void castSpell(const Spell& spell);
    void resetBattle() { ultimateCastThisBattle_ = false; }

    void addSpell(Element e, SpellTier t, int level = 1) {
        Spell s; s.element = e; s.tier = t; s.level = level;
        s.name = MagicSystem::getElementName(e) + " " + getTierName(t);
        spells_[e].push_back(s);
    }
    std::string getTierName(SpellTier t) {
        switch(t) {
            case SpellTier::BULLET: return "Bullet"; case SpellTier::BOLT: return "Bolt";
            case SpellTier::SPIKES: return "Spikes"; case SpellTier::SPEARS: return "Spears";
            case SpellTier::WAVE: return "Wave"; case SpellTier::NOVA: return "Nova";
            case SpellTier::ULTIMATE: return "Ultimate"; default: return "Spell";
        }
    }

    void setWard(Element e, bool active) { currentWard_ = e; isWardActive_ = active; }
    bool isWardActive() const { return isWardActive_; }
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
    float getTotalInt() const { return totalInt_; }
    float getDefense() const { return defense_; }
    float getResist() const { return resistBonus_; }
    float getGearDamage() const {
        float gearDmg = 0;
        for (auto const& [slot, item] : equipment_) if (item) gearDmg += item->getStats().rawDamage;
        return gearDmg;
    }
    float getGearRatingMultiplier() const;
    float getArmorNegation() const;
    float getBlockChance() const;
    float getTotalPierce() const;

    bool equipItem(std::shared_ptr<Item> item) { if (!item) return false; equipment_[item->getSlot()] = item; recalculateStats(); return true; }
    void addOverallExperience(float amount) { experience_ += amount; }
    void takeDamage(float amount);
    void restoreAll() { currentHealth_ = maxHealth_; currentMana_ = maxMana_; }
    void update(float deltaTime);

    StatusEffectManager& getEffects() { return effects_; }
    int getLevel() const { return level_; }
    float getMaxHealth() const { return maxHealth_; }
    int getHealthPercent() const { return (int)((currentHealth_ / maxHealth_) * 100.0f); }
    int getManaPercent() const { return (int)((currentMana_ / maxMana_) * 100.0f); }
    int getStaminaPercent() const { return 100; }
    std::string getOrderName() const { return "Warden"; }
    std::string getClassName() const { return "Hybrid"; }
    int getLuckLevel() const { return getSkillLevel("Luck"); }
    int getAppraisalLevel() const { return getSkillLevel("Appraisal"); }
    int getSkillLevel(const std::string& name) const {
        if (skills_.count(name)) return skills_.at(name)->getPoints();
        return 0;
    }

    ReputationManager& getReputation() { return reputation_; }
    PersonalityStats& getPersonality() { return personality_; }
    QuestManager& getQuestManager() { return questManager_; }

    std::string saveData() const {
        std::stringstream ss;
        ss << level_ << "|" << experience_ << "|" << gold_ << "|" << reputation_.getReputation() << "|" << monsterKills_ << "|" << lastUpdateTimestamp_;
        return ss.str();
    }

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

        recalculateStats();
        calculateOfflineEarnings(); // Apply earnings after loading last known time
    }

    std::vector<std::string> getInventoryItemNames() const;

    void recordRerollMiss() { legendaryRerollMisses_++; }
    int getRerollMisses() const { return legendaryRerollMisses_; }
    void resetRerollMisses() { legendaryRerollMisses_ = 0; }

    void addSkill(std::string name, int limit) { skills_[name] = std::make_shared<Skill>(name, limit); }

private:
    Order order_;
    Gender gender_;
    int level_;
    float experience_;
    int skillPoints_;
    int gold_;
    int componentCount_;
    int legendaryRerollMisses_;
    std::map<ManaStoneRank, int> manaStones_;
    std::map<MetalType, int> metals_;
    std::vector<std::shared_ptr<Item>> inventory_;
    ReputationManager reputation_;
    PersonalityStats personality_;
    QuestManager questManager_;
    StatusEffectManager effects_;
    bool isWardActive_;
    Element currentWard_;
    float bladeCharge_;
    float accumulatedChargeDamage_;
    bool ultimateCastThisBattle_;
    float currentHealth_, maxHealth_, currentMana_, maxMana_;
    float totalAttack_, totalInt_, defense_, resistBonus_;

    int monsterKills_;
    MilitaryRank currentRank_;
    std::map<MetalType, ManagementSystem::Mine> mines_;
    long long lastUpdateTimestamp_;

    int currentTitleIndex_;
    std::vector<Title> unlockedTitles_;
    std::vector<NPCUnit> squad_;
    std::vector<ActiveMission> activeMissions_;

    MapSystem map_;
    std::vector<std::string> equippedSpellNames_;

    std::shared_ptr<Guild> guild_;
    GuildTitle guildTitle_;

    std::map<std::string, std::shared_ptr<Skill>> skills_;
    std::map<Slot, std::shared_ptr<Item>> equipment_;
    std::map<Element, std::vector<Spell>> spells_;
};

#endif //RIFTS_CHARACTER_H
