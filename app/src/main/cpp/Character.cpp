#include "Character.h"
#include "SmithingSystem.h"

Character::Character(Order order, Gender gender) : order_(order), gender_(gender), level_(1), experience_(0.0f), skillPoints_(0),
    gold_(0), componentCount_(0), legendaryRerollMisses_(0),
    monsterKills_(0), currentRank_(MilitaryRank::CORPORAL), currentTitleIndex_(-1),
    guildTitle_(GuildTitle::NONE),
    isWardActive_(false), currentWard_(Element::NONE), bladeCharge_(0.0f), accumulatedChargeDamage_(0.0f),
    ultimateCastThisBattle_(false), currentHealth_(100.0f), maxHealth_(100.0f), currentMana_(100.0f), maxMana_(100.0f) {

    lastUpdateTimestamp_ = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());

    initSkillTrees();
    initManagement();

    addTitle({"Rift Recruit", 5, 5, 0});
    addTitle({"Orc Slayer", 20, 0, 0});
    equipTitle(0);

    addMetal(MetalType::IRON, 10);
    addMetal(MetalType::STEEL, 5);

    // Starter elemental bullets so the spell slots (S1-S4) have something to equip
    addSpell(Element::FIRE, SpellTier::BULLET);
    addSpell(Element::WATER, SpellTier::BULLET);
    addSpell(Element::WIND, SpellTier::BULLET);
    addSpell(Element::EARTH, SpellTier::BULLET);

    recalculateStats();
}

void Character::initManagement() {
    mines_[MetalType::IRON] = {true, 1, 1.0f}; // Start with one liberated iron mine
    mines_[MetalType::STEEL] = {false, 0, 1.0f};
    mines_[MetalType::ORICHALCUM] = {false, 0, 1.0f};
    mines_[MetalType::TITANIUM] = {false, 0, 1.0f};
    mines_[MetalType::ADAMANTIUM] = {false, 0, 1.0f};
}

float Character::getEquipmentScore() const {
    float score = 0;
    for (auto const& [slot, item] : equipment_) {
        if (item) {
            score += item->getStats().rawDamage + item->getStats().defense;
            score *= (1.0f + (int)item->getRank() * 0.2f);
        }
    }
    return score;
}

void Character::checkRankUp() {
    float eqScore = getEquipmentScore();

    if (currentRank_ == MilitaryRank::CORPORAL && level_ >= 5 && monsterKills_ >= 50) currentRank_ = MilitaryRank::SERGEANT;
    else if (currentRank_ == MilitaryRank::SERGEANT && level_ >= 10 && eqScore >= 500) currentRank_ = MilitaryRank::LIEUTENANT;
    // ... further rank requirements ...
}

void Character::hireMiner(MetalType type) {
    if (mines_.count(type)) {
        int cost = (mines_[type].activeMiners + 1) * 500;
        if (gold_ >= cost) {
            gold_ -= cost;
            mines_[type].activeMiners++;
            aout << "MANAGEMENT: Hired miner for " << (int)type << ". Total: " << mines_[type].activeMiners << std::endl;
        }
    }
}

void Character::calculateOfflineEarnings() {
    long long now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    long long secondsElapsed = now - lastUpdateTimestamp_;
    float hoursElapsed = (float)secondsElapsed / 3600.0f;

    if (hoursElapsed <= 0) return;

    float passiveMult = 1.0f;
    if (guild_) {
        if (guildTitle_ == GuildTitle::ADMINISTRATOR) passiveMult *= 1.20f;
        passiveMult *= guild_->getPassiveIncomeMultiplier();
    }

    // 1. Calculate Metal Earning from Miners
    for (auto& [type, mine] : mines_) {
        if (mine.liberated && mine.activeMiners > 0) {
            int earned = (int)(mine.activeMiners * mine.productionRate * hoursElapsed * passiveMult);
            addMetal(type, earned);
        }
    }

    // 2. Calculate Gold Salary
    int salaryEarned = (int)(ManagementSystem::getSalary(currentRank_) * hoursElapsed * passiveMult);
    gold_ += salaryEarned;

    lastUpdateTimestamp_ = now;
    aout << "MANAGEMENT: Offline earnings processed for " << hoursElapsed << " hours. Gold gained: " << salaryEarned << std::endl;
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
    addSkill("Cartographer", 10);
    // getLuckLevel()/getAppraisalLevel() read these by name for loot rolls (see LootSystem),
    // so they need real entries here or investing in them would be a permanent no-op.
    addSkill("Luck", 10);
    addSkill("Appraisal", 10);
}

void Character::dispatchMission(int missionIndex) {
    auto missions = ManagementSystem::getAvailableMissions();
    if (missionIndex >= 0 && missionIndex < missions.size()) {
        auto m = missions[missionIndex];
        if ((int)currentRank_ >= m.requiredRank) {
            long long now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
            activeMissions_.push_back({m, now + (long long)m.durationHours * 3600});
            aout << "MANAGEMENT: Dispatched squad to " << m.name << std::endl;
        }
    }
}

void Character::updateMissions(float deltaTime) {
    long long now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    for (auto it = activeMissions_.begin(); it != activeMissions_.end(); ) {
        if (now >= it->endTime) {
            // Mission Complete
            componentCount_ += it->mission.componentReward;
            aout << "MANAGEMENT: Mission " << it->mission.name << " complete! Gained " << it->mission.componentReward << " components." << std::endl;
            it = activeMissions_.erase(it);
        } else {
            ++it;
        }
    }
}

bool Character::equipSpell(const std::string& skillName) {
    if (areSpellSlotsFull()) return false;
    if (isSpellEquipped(skillName)) return false;
    equippedSpellNames_.push_back(skillName);
    return true;
}

void Character::unequipSpell(const std::string& skillName) {
    auto it = std::find(equippedSpellNames_.begin(), equippedSpellNames_.end(), skillName);
    if (it != equippedSpellNames_.end()) {
        equippedSpellNames_.erase(it);
    }
}

bool Character::isSpellEquipped(const std::string& skillName) const {
    return std::find(equippedSpellNames_.begin(), equippedSpellNames_.end(), skillName) != equippedSpellNames_.end();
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

    // Apply Guild Buffs
    if (guild_) {
        auto buffs = GuildSystem::getTitleBuffs(guildTitle_);
        totalAttack_ *= buffs.atkMult;
        totalInt_ *= buffs.intMult;
        totalCon *= (buffs.defMult + buffs.conMult) / 2.0f; // Simplified

        // Battle Royale Weekly Bonus
        totalAttack_ *= guild_->weeklyRankBonus;
        totalInt_ *= guild_->weeklyRankBonus;
        totalCon *= guild_->weeklyRankBonus;

        // Guild Technology
        totalAttack_ *= (1.0f + guild_->getTechStatBonus("Offensive Magic"));
        totalInt_ *= (1.0f + guild_->getTechStatBonus("Defensive Magic"));
    }

    // Apply Title Boosts
    if (currentTitleIndex_ >= 0 && currentTitleIndex_ < unlockedTitles_.size()) {
        totalAttack_ += unlockedTitles_[currentTitleIndex_].atkBoost;
        totalInt_ += unlockedTitles_[currentTitleIndex_].intBoost;
        totalCon += unlockedTitles_[currentTitleIndex_].defBoost;
    }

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
    updateMissions(deltaTime);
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
