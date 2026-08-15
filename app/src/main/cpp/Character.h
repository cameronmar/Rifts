#ifndef RIFTS_CHARACTER_H
#define RIFTS_CHARACTER_H

#include <vector>
#include <map>
#include <memory>
#include <string>
#include <algorithm>
#include <set>
#include "Skill.h"
#include "MagicSystem.h"
#include "Item.h"
#include "SpellSystem.h"
#include "LootSystem.h"
#include "Materials.h"

enum class Order { SENTINEL, WARDEN, TEMPLAR, NONE };
enum class ClassType { ADEPT, WARRIOR, TANK, HYBRID, NONE };

class Character {
public:
    Character(Order order = Order::NONE) : order_(order), level_(1), experience_(0.0f), skillPoints_(0),
        gold_(0), componentCount_(0), legendaryRerollMisses_(0),
        isWardActive_(false), currentWard_(Element::NONE), bladeCharge_(0.0f), accumulatedChargeDamage_(0.0f),
        ultimateCastThisBattle_(false), currentHealth_(100.0f), maxHealth_(100.0f), currentMana_(100.0f), maxMana_(100.0f) {
        initSkillTrees();

        // Starting materials
        addMetal(MetalType::IRON, 10);
        addMetal(MetalType::STEEL, 5);

        recalculateStats();
    }

    // --- Currency & Inventory ---
    void addLoot(const DropResult& loot) {
        gold_ += loot.gold;
        componentCount_ += loot.componentCount;
        manaStones_[loot.stoneRank] += loot.stoneCount;
    }

    // --- Core Stats Accessors ---
    float getTotalAttack() const { return totalAttack_; }
    float getTotalInt() const { return totalInt_; }
    float getDefense() const { return defense_; }
    float getResist() const { return resistBonus_; }

    float getGearDamage() const {
        float gearDmg = 0;
        for (auto const& [slot, item] : equipment_) if (item) gearDmg += item->getStats().rawDamage;
        return gearDmg;
    }

    float getGearRatingMultiplier() const {
        float totalRating = 0;
        int count = 0;
        for (auto const& [slot, item] : equipment_) {
            if (item) {
                totalRating += (item->getStats().uniqueness + item->getStats().lookScore) / 2.0f;
                count++;
            }
        }
        if (count == 0) return 1.0f;
        float avgRating = totalRating / (float)count;
        return 1.0f + (avgRating * 9.0f);
    }

    float getArmorNegation() const {
        float totalRating = 0;
        for (auto const& [slot, item] : equipment_) {
            if (item) totalRating += (item->getStats().uniqueness + item->getStats().lookScore) / 2.0f;
        }
        return std::min(0.9f, totalRating * 0.1f);
    }

    float getBlockChance() const {
        float baseBlock = (float)skills_.at("Shield")->getPoints() * 0.05f;
        float gearBonus = 0;
        for (auto const& [slot, item] : equipment_) if (item) gearBonus += item->getStats().blockChanceBonus;
        return std::min(0.95f, baseBlock + gearBonus);
    }

    float getTotalPierce() const {
        float p = 0;
        for (auto const& [slot, item] : equipment_) if (item) p += item->getStats().pierce;
        return p;
    }

    // --- Logic ---
    void initSkillTrees() {
        addSkill("Offensive Magic", 10); addSkill("Defensive Magic", 10);
        addSkill("Summoning", 10); addSkill("Support", 10);
        addSkill("Enchanting", 10); addSkill("Alteration", 10);
        addSkill("One-Handed", 10); addSkill("Two-Handed", 10);
        addSkill("Ranged", 10); addSkill("Shield", 10);
        addSkill("Athleticism", 10); addSkill("Transfiguration", 10);
        addSkill("Fire", 10); addSkill("Water", 10);
        addSkill("Wind", 10); addSkill("Earth", 10);
        addSkill("Smithing", 100); addSkill("Lock picking", 10);
        addSkill("Sneak", 10);
    }

    void addSkill(std::string name, int limit) {
        skills_[name] = std::make_shared<Skill>(name, limit);
    }

    void recalculateStats() {
        totalAttack_ = 10.0f; totalInt_ = 10.0f; float totalCon = 10.0f;
        float hpBonus = 0, manaBonus = 0;
        resistBonus_ = 0.0f;

        for (auto const& [slot, item] : equipment_) {
            if (item) {
                totalAttack_ += item->getStats().attack;
                totalInt_ += item->getStats().intelligence;
                totalCon += item->getStats().constitution;
                resistBonus_ += item->getStats().resistBonus;

                // --- Socket Bonuses ---
                for (const auto& socket : item->getSockets()) {
                    if (socket == "Legendary Stone") { hpBonus += 100.0f; manaBonus += 50.0f; }
                    else if (socket != "Empty") { hpBonus += 20.0f; manaBonus += 10.0f; }
                }
            }
        }

        float intMult = 1.0f, atkMult = 1.0f, healthMult = 1.0f;
        if (order_ == Order::SENTINEL) { intMult = 1.1f; healthMult = 1.1f; }
        else if (order_ == Order::WARDEN) { intMult = 1.05f; atkMult = 1.05f; healthMult = 1.5f; }
        else if (order_ == Order::TEMPLAR) { atkMult = 1.05f; healthMult = 2.0f; }

        totalAttack_ *= atkMult;
        totalInt_ *= intMult;
        defense_ = totalCon * 0.5f;
        maxHealth_ = (totalCon * 15.0f) * healthMult + hpBonus;
        maxMana_ = (totalInt_ * 10.0f) + manaBonus;
    }

    // ... Other helpers (Equip, XP, Percents, etc.) ...
    bool equipItem(std::shared_ptr<Item> item) { if (!item) return false; equipment_[item->getSlot()] = item; recalculateStats(); return true; }
    void addOverallExperience(float amount) { experience_ += amount; }
    int getLevel() const { return level_; }
    float getMaxHealth() const { return maxHealth_; }
    int getHealthPercent() const { return (int)((currentHealth_ / maxHealth_) * 100.0f); }
    int getManaPercent() const { return (int)((currentMana_ / maxMana_) * 100.0f); }
    int getStaminaPercent() const { return 100; }
    std::string getOrderName() const { return "Warden"; }
    std::string getClassName() const { return "Hybrid"; }
    int getLuckLevel() const { return 1; }
    int getAppraisalLevel() const { return 1; }

private:
    Order order_;
    int level_;
    float experience_;
    int skillPoints_;

    int gold_;
    int componentCount_;
    std::map<ManaStoneRank, int> manaStones_;

    bool isWardActive_;
    Element currentWard_;
    float bladeCharge_;
    float accumulatedChargeDamage_;
    bool ultimateCastThisBattle_;

    float currentHealth_, maxHealth_, currentMana_, maxMana_;
    float totalAttack_, totalInt_, defense_, resistBonus_;
    std::map<std::string, std::shared_ptr<Skill>> skills_;
    std::map<Slot, std::shared_ptr<Item>> equipment_;
    std::map<Element, std::vector<Spell>> spells_;
};

#endif //RIFTS_CHARACTER_H
