#include "Character.h"
#include "SmithingSystem.h"

Character::Character(Order order) : order_(order), level_(1), experience_(0.0f), skillPoints_(0),
    gold_(0), componentCount_(0), legendaryRerollMisses_(0),
    isWardActive_(false), currentWard_(Element::NONE), bladeCharge_(0.0f), accumulatedChargeDamage_(0.0f),
    ultimateCastThisBattle_(false), currentHealth_(100.0f), maxHealth_(100.0f), currentMana_(100.0f), maxMana_(100.0f) {
    initSkillTrees();
    addMetal(MetalType::IRON, 10);
    addMetal(MetalType::STEEL, 5);
    recalculateStats();
}

void Character::initSkillTrees() {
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

void Character::recalculateStats() {
    totalAttack_ = 10.0f; totalInt_ = 10.0f; float totalCon = 10.0f;
    float hpBonus = 0, manaBonus = 0;
    resistBonus_ = 0.0f;

    for (auto const& [slot, item] : equipment_) {
        if (item) {
            totalAttack_ += item->getStats().attack;
            totalInt_ += item->getStats().intelligence;
            totalCon += item->getStats().constitution;
            resistBonus_ += item->getStats().resistBonus;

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

void Character::addLoot(const DropResult& loot) {
    gold_ += loot.gold;
    componentCount_ += loot.componentCount;
    manaStones_[loot.stoneRank] += loot.stoneCount;
    for (auto& item : loot.gear) {
        inventory_.push_back(item);
    }
    reputation_.addReputation(10);
}

void Character::investPoint(const std::string& name) {
    if (skillPoints_ > 0 && skills_.count(name)) {
        if (skills_[name]->spendPoint()) {
            skillPoints_--;
            checkLightUnlock();
            recalculateStats();
        }
    }
}

void Character::checkLightUnlock() {
    if (skills_.count("Light")) return;
    if (skills_["Fire"]->isMastered() && skills_["Water"]->isMastered() &&
        skills_["Wind"]->isMastered() && skills_["Earth"]->isMastered()) {
        addSkill("Light", 50);
        aout << "!!! LIGHT MAGIC UNLOCKED !!!" << std::endl;
    }
}

void Character::castSpell(const Spell& spell) {
    if (canCastSpell(spell)) {
        currentMana_ -= spell.getManaCost();
        if (spell.tier == SpellTier::ULTIMATE) ultimateCastThisBattle_ = true;
        aout << "Casting " << spell.name << " (Level " << spell.level << ")!" << std::endl;
    }
}

void Character::takeDamage(float amount) {
    currentHealth_ -= amount;
    if (currentHealth_ < 0) currentHealth_ = 0;
}

void Character::update(float deltaTime) {
    effects_.update(deltaTime);
    float dps = effects_.getTotalDPS();
    if (dps > 0) takeDamage(dps * deltaTime);
}

float Character::getGearRatingMultiplier() const {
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

float Character::getArmorNegation() const {
    float totalRating = 0;
    for (auto const& [slot, item] : equipment_) {
        if (item) totalRating += (item->getStats().uniqueness + item->getStats().lookScore) / 2.0f;
    }
    return std::min(0.9f, totalRating * 0.1f);
}

float Character::getBlockChance() const {
    float baseBlock = 0;
    if (skills_.count("Shield")) baseBlock = (float)skills_.at("Shield")->getPoints() * 0.05f;
    float gearBonus = 0;
    for (auto const& [slot, item] : equipment_) if (item) gearBonus += item->getStats().blockChanceBonus;
    return std::min(0.95f, baseBlock + gearBonus);
}

float Character::getTotalPierce() const {
    float p = 0;
    for (auto const& [slot, item] : equipment_) if (item) p += item->getStats().pierce;
    return p;
}

std::vector<std::string> Character::getInventoryItemNames() const {
    std::vector<std::string> names;
    for (const auto& item : inventory_) names.push_back(item->getName());
    return names;
}
