#include "Character.h"
#include "MagicSystem.h"
#include "SmithingSystem.h"
#include "ShopSystem.h"
#include "LegendaryItems.h"
#include <algorithm>
#include <cctype>

Character::Character(Order order, Gender gender) : order_(order), gender_(gender), level_(1), experience_(0.0f), skillPoints_(0),
    attributePoints_(0),
    gold_(0), componentCount_(0), legendaryRerollMisses_(0),
    monsterKills_(0), currentRank_(MilitaryRank::CORPORAL), currentTitleIndex_(-1),
    guildTitle_(GuildTitle::NONE),
    isWardActive_(false), currentWard_(Element::NONE), bladeCharge_(0.0f), accumulatedChargeDamage_(0.0f),
    currentHealth_(100.0f), maxHealth_(100.0f), currentMana_(100.0f), maxMana_(100.0f) {

    lastUpdateTimestamp_ = authority().nowSeconds();
    territory_.reset(lastUpdateTimestamp_, authority().config());   // a new campaign
    villain_.reset(lastUpdateTimestamp_, authority().config());
    appearance_.gender = gender == Gender::FEMALE ? Gender::FEMALE : Gender::MALE;

    initSkillTrees();
    initManagement();

    addTitle({"Rift Recruit", 5, 5, 0});
    addTitle({"Orc Slayer", 20, 0, 0});
    equipTitle(0);

    // A little iron to start; the rest is mined (ore veins) or earned.
    addMetal(MetalType::IRON, 3);

    // Starting loadout: a one-handed sword in the right hand (drawn from
    // sword.glb, see Renderer's weapon attachment), magic from the off hand.
    equipItem(SmithingSystem::createGear("Warden's Blade", Slot::HAND_R, MetalType::IRON, 0,
                                         ManaStoneRank::COMMON, WeaponType::ONE_HANDED));
    grantOrderSet();
    grantPlaceholderItems();
    grantWeaponSamples();
    grantVanguardSet();

    // Spells come from the element trees (see syncTreeSpells()); the four
    // tier-0 offensive spells start known and equipped in the HUD slots.
    syncTreeSpells();
    equipSpell(SkillTreeData::kFireTree[0].name);
    equipSpell(SkillTreeData::kWaterTree[0].name);
    equipSpell(SkillTreeData::kWindTree[0].name);
    equipSpell(SkillTreeData::kEarthTree[0].name);

    // Known but not equipped - all 4 slots are full above.
    addWardSpell();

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

namespace {
    // Levels reached / levels available over a set of tree nodes (every
    // skill starts at level 1).
    struct MasteryTally {
        const Character& c;
        int got = 0, cap = 0;
        template<size_t N>
        void tree(const std::array<SkillTreeData::SkillNode, N>& t, int branchMask = 7) {
            for (const auto& node : t) {
                if (!(branchMask & (1 << (int) node.branch))) continue;
                got += std::max(0, c.getSkillLevel(node.name) - 1);
                cap += SkillTreeData::capOf(node) - 1;
            }
        }
    };
}

float Character::masteryPercent(OrderSystem::Mastery m) const {
    using namespace SkillTreeData;
    using OrderSystem::Mastery;
    MasteryTally t{*this};
    const int offensive = 1 << (int) Branch::OFFENSIVE, defensive = 1 << (int) Branch::DEFENSIVE,
              passive = 1 << (int) Branch::PASSIVE;
    switch (m) {
        case Mastery::MAGIC:
            for (auto* tree : {&kFireTree, &kWaterTree, &kWindTree, &kEarthTree}) t.tree(*tree, offensive | passive);
            t.tree(kSummoningTree); t.tree(kEnchantingTree); t.tree(kAlterationTree); t.tree(kTransfigurationTree);
            break;
        case Mastery::COMBAT: t.tree(kOneHandedTree); t.tree(kTwoHandedTree); t.tree(kRangedTree); break;
        case Mastery::PHYSICAL: t.tree(kAthleticismTree); t.tree(kSneakTree); break;
        case Mastery::CONDITIONING: t.tree(kAthleticismTree); break;
        case Mastery::DEFENCE: t.tree(kShieldTree); break;
        case Mastery::PROTECTION: t.tree(kSupportTree); break;
        case Mastery::DEFENSIVE_SPELLS:
            for (auto* tree : {&kFireTree, &kWaterTree, &kWindTree, &kEarthTree}) t.tree(*tree, defensive);
            break;
    }
    return t.cap > 0 ? 100.0f * t.got / t.cap : 0.0f;
}

const OrderSystem::RankStep* Character::nextRankStep() const {
    int r = (int) currentRank_;
    return r < OrderSystem::kRankStepCount ? &OrderSystem::kRankSteps[r] : nullptr;
}

bool Character::rankTrialUnlocked() const {
    const auto* step = nextRankStep();
    if (!step) return false;
    for (auto m : OrderSystem::valuedMasteries(order_))
        if (masteryPercent(m) < step->masteryPercent) return false;
    return contractsCompleted_ >= step->contracts && monsterKills_ >= step->kills;
}

void Character::promote() {
    if (!nextRankStep()) return;
    currentRank_ = (MilitaryRank) ((int) currentRank_ + 1);
    aout << "!!! PROMOTED: " << ManagementSystem::getRankName(currentRank_) << " of the " << getOrderName() << "s !!!" << std::endl;
    startContract(contractIndex_);   // contracts scale with rank
}

void Character::startContract(int index) {
    auto pool = OrderSystem::contractPool(order_ == Order::NONE ? Order::WARDEN : order_);
    contractIndex_ = index % (int) pool.size();
    contractProgress_ = 0;
    contractTarget_ = (int) std::ceil(pool[contractIndex_].baseTarget * (1.0f + 0.5f * (int) currentRank_));
}

void Character::boardEvent(Board::Task t, int amount) {
    board_.seen |= 1u << (int) t;
    boardRoll();
    auto bump = [&](Board::Slot (&slots)[3], bool weekly, bool& chest) {
        for (auto& s : slots) {
            if (s.done || s.task != (int) t) continue;
            s.progress = std::min(s.target, s.progress + amount);
            if (s.progress < s.target) continue;
            s.done = true;
            std::string pay = payBoard(weekly ? 2 : 0);
            { std::lock_guard<std::mutex> l(Board::celebrationMutex()); board_.celebrations.push_back({weekly ? 2 : 0, Board::State::text(s, weekly), pay}); }
            aout << "BOARD: " << (weekly ? "weekly" : "daily") << " done - " << Board::State::text(s, weekly) << " (" << pay << ")" << std::endl;
        }
        if (!chest && board_.allDone(slots)) {
            chest = true;
            std::string pay = payBoard(weekly ? 3 : 1);
            std::string title = weekly ? "All three of this week's tasks" : "All three of today's tasks";
            if (!weekly && board_.streak > 1) title += " · " + std::to_string(board_.streak) + " days running";
            { std::lock_guard<std::mutex> l(Board::celebrationMutex()); board_.celebrations.push_back({weekly ? 3 : 1, title, pay}); }
            aout << "BOARD: " << (weekly ? "week's" : "day's") << " chest - " << pay << std::endl;
        }
    };
    bump(board_.daily, false, board_.dailyChest);
    bump(board_.weekly, true, board_.weeklyChest);
    std::lock_guard<std::mutex> l(Board::celebrationMutex());
    if (board_.celebrations.size() > 8) board_.celebrations.erase(board_.celebrations.begin());
}

// What the board pays (docs/DUNGEONS_AND_RAIDS.md): gold and XP that grow
// with the character, stones for chests and weekly tasks. XP is a share of
// the next level, so a day's tasks are worth about half a level at any level.
std::string Character::payBoard(int kind) {
    static const char* kStone[] = {"Common", "Uncommon", "Rare", "Legendary"};
    int L = level_;
    float need = getXPToNextLevel();
    int gold = 0, stoneRank = -1, stones = 0, bars = 0;
    float xp = 0.0f;
    MetalType bar = L < 5 ? MetalType::IRON : MetalType::STEEL;
    switch (kind) {
        case 0: gold = 80 + 15 * L; xp = 0.12f * need; break;
        case 1: {
            // The day's chest on consecutive days: a streak, +10% gold a day to +50%, and a Rare stone every seventh day.
            if (board_.lastChestDay == board_.day - 1) board_.streak++;
            else if (board_.lastChestDay != board_.day) board_.streak = 1;
            board_.lastChestDay = board_.day;
            gold = (int) ((200 + 30 * L) * (1.0f + 0.1f * (float) std::min(5, board_.streak - 1)));
            xp = 0.15f * need;
            stoneRank = board_.streak % 7 == 0 ? 2 : L < 5 ? 0 : 1; stones = 1;
            break;
        }
        case 2: gold = 400 + 60 * L; xp = 0.35f * need; stoneRank = L < 5 ? 0 : 1; stones = 1; break;
        default: gold = 1500 + 150 * L; xp = 0.5f * need; stoneRank = 2; stones = 1; bars = 5; break;
    }
    addGold(gold, "board");
    if (stones > 0) grantManaStone((ManaStoneRank) stoneRank, stones);
    if (bars > 0) addMetal(bar, bars);
    std::string out = "+" + std::to_string(gold) + " gold";
    out += ";+" + std::to_string((int) xp) + " XP";
    if (stones > 0) out += ";" + std::to_string(stones) + " " + kStone[stoneRank] + " mana stone";
    if (bars > 0) out += ";" + std::to_string(bars) + (bar == MetalType::IRON ? " iron bars" : " steel bars");
    addOverallExperience(xp, "board");   // last: a level-up mid-pay mustn't change what was shown
    return out;
}

void Character::onOrderEvent(OrderSystem::ContractKind kind, int amount) {
    // The daily and weekly board counts the same things.
    switch (kind) {
        case OrderSystem::ContractKind::SLAY: boardEvent(Board::Task::SLAY, amount); break;
        case OrderSystem::ContractKind::CLEAR_WAVES: boardEvent(Board::Task::WAVES, amount); break;
        case OrderSystem::ContractKind::SPELL_HITS: boardEvent(Board::Task::SPELL_HITS, amount); break;
        case OrderSystem::ContractKind::PARRIES: boardEvent(Board::Task::PARRIES, amount); break;
        case OrderSystem::ContractKind::SLAY_LEADERS: boardEvent(Board::Task::LEADERS, amount); break;
        case OrderSystem::ContractKind::WARDS: boardEvent(Board::Task::WARDS, amount); break;
        case OrderSystem::ContractKind::DODGES: boardEvent(Board::Task::DODGES, amount); break;
    }
    if (errandOrder_ != Order::NONE && !errandDone()) {
        auto errands = OrderSystem::contractPool(errandOrder_);
        if (errands[errandIndex_ % errands.size()].kind == kind) {
            errandProgress_ = std::min(errandTarget_, errandProgress_ + amount);
            if (errandDone()) aout << "ORDER: Errand for the " << getOrderName(errandOrder_) << " done - report back" << std::endl;
        }
    }
    auto pool = OrderSystem::contractPool(order_ == Order::NONE ? Order::WARDEN : order_);
    if (contractTarget_ <= 0) startContract(contractIndex_);
    if (pool[contractIndex_].kind != kind) return;
    contractProgress_ += amount;
    if (contractProgress_ >= contractTarget_) {
        contractsCompleted_++;
        aout << "ORDER: Contract complete - " << pool[contractIndex_].title << " (" << contractsCompleted_ << " done)" << std::endl;
        startContract(contractIndex_ + 1);
    }
}

std::string Character::getArmorSummary() const {
    if (!heavyPieces_ && !lightPieces_ && !mediumPieces_) return "Armour: none";
    std::stringstream ss;
    ss << "Armour:";
    if (heavyPieces_) ss << " " << heavyPieces_ << " heavy";
    if (mediumPieces_) ss << " " << mediumPieces_ << " medium";
    if (lightPieces_) ss << " " << lightPieces_ << " light";
    int need = heavyPieces_ * ArmorSystem::kHeavyConPerPiece, have = getAttributeValue(Attribute::CONSTITUTION);
    if (need > 0) {
        ss << " - heavy needs " << need << " Constitution (have " << have << ")";
        if (have < need) ss << ": stamina penalty";
    }
    return ss.str();
}

int Character::getRenown() const {
    int recog = recognition_[0] + recognition_[1] + recognition_[2];
    return (int) currentRank_ * 100 + std::max(0, reputation_.getReputation()) / 4 + recog * 50;
}

void Character::startErrand(Order o) {
    if (o == Order::NONE || o == order_) return;
    auto pool = OrderSystem::contractPool(o);
    errandOrder_ = o;
    // Each errand for an order is the next in its pool, and grows a little
    // with the standing already earned there.
    errandIndex_ = recognition_[(int)o] % (int) pool.size();
    errandProgress_ = 0;
    errandTarget_ = (int) std::ceil(pool[errandIndex_].baseTarget * (1.0f + 0.25f * recognition_[(int)o]));
}

int Character::turnInErrand() {
    if (!errandDone()) return 0;
    int& rec = recognition_[(int)errandOrder_];
    int pay = 120 + 60 * rec;
    rec++;
    addGold(pay, "errand");
    reputation_.addReputation(40);
    errandOrder_ = Order::NONE;
    errandProgress_ = errandTarget_ = 0;
    return pay;
}

std::string Character::getErrandText() const {
    if (errandOrder_ == Order::NONE) return "";
    auto pool = OrderSystem::contractPool(errandOrder_);
    const auto& c = pool[errandIndex_ % pool.size()];
    return std::string(c.title) + ": " + c.verb + " (" + std::to_string(errandProgress_) + "/" +
           std::to_string(errandTarget_) + ")";
}

std::string Character::getContractText() const {
    auto pool = OrderSystem::contractPool(order_ == Order::NONE ? Order::WARDEN : order_);
    const auto& c = pool[contractIndex_ % pool.size()];
    return std::string(c.title) + ": " + c.verb + " (" + std::to_string(std::min(contractProgress_, contractTarget_)) +
           "/" + std::to_string(contractTarget_) + ")";
}

void Character::hireMiner(MetalType type) {
    if (mines_.count(type)) {
        // (The settlement's own mine is worked by its people: Town labour, not hired miners.)
        int cost = (mines_[type].activeMiners + 1) * 500;
        if (spendGold(cost, "hire miner")) {
            mines_[type].activeMiners++;
            aout << "MANAGEMENT: Hired miner for " << (int)type << ". Total: " << mines_[type].activeMiners << std::endl;
        }
    }
}

void Character::calculateOfflineEarnings() {
    long long now = authority().nowSeconds();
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
    addGold(salaryEarned, "salary");

    lastUpdateTimestamp_ = now;
    aout << "MANAGEMENT: Offline earnings processed for " << hoursElapsed << " hours. Gold gained: " << salaryEarned << std::endl;
}

void Character::initSkillTrees() {
    // All of the old flat skills (Offensive/Defensive Magic, Fire/Water/
    // Wind/Earth, every weapon, and every utility/crafting skill) have been
    // replaced by the tiered trees in SkillTreeData.h - see
    // Character::routeMigratedSkillExperience()/getTreeEffectiveLevel() for
    // how usage XP and game-math reads (Shield block, Appraisal, class
    // calculation, ...) were repointed at them. "Light" is the one
    // exception left as a flat skill - it's only added once
    // checkLightUnlock() actually unlocks it, not registered up front.
    auto addTree = [this](const auto& tree) {
        for (const auto& node : tree) addSkill(node.name, SkillTreeData::capOf(node));
    };
    using namespace SkillTreeData;
    addTree(kFireTree); addTree(kWaterTree); addTree(kWindTree); addTree(kEarthTree);
    for (const auto& c : HiddenMagic::combos()) addTree(HiddenMagic::nodes(c.element));   // shut until woken (investPoint)
    addTree(kOneHandedTree); addTree(kTwoHandedTree); addTree(kRangedTree); addTree(kShieldTree);
    addTree(kSmithingTree); addTree(kMiningTree); addTree(kLockpickingTree); addTree(kSneakTree); addTree(kHerbalismTree);
    addTree(kCartographerTree); addTree(kAppraisalTree); addTree(kAthleticismTree);
    addTree(kTransfigurationTree); addTree(kSupportTree); addTree(kSummoningTree);
    addTree(kEnchantingTree); addTree(kAlterationTree);
}

bool Character::dispatchMission(int missionIndex) {
    auto missions = ManagementSystem::getAvailableMissions();
    if (missionIndex < 0 || missionIndex >= (int) missions.size()) return false;
    const auto& m = missions[missionIndex];
    if ((int) currentRank_ < m.requiredRank || (int) activeMissions_.size() >= missionSlots()) return false;
    for (const auto& am : activeMissions_) if (am.mission.name == m.name) return false;   // that one is already out
    long long now = authority().nowSeconds();
    activeMissions_.push_back({m, now + (long long) m.durationHours * 3600});
    aout << "MANAGEMENT: Dispatched squad to " << m.name << " (" << activeMissions_.size() << "/" << missionSlots() << " out)" << std::endl;
    return true;
}

void Character::updateMissions(float deltaTime) {
    long long now = authority().nowSeconds();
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

void Character::awakenElement(Element e) {
    using namespace SkillTreeData;
    const SkillNode& n = e == Element::FIRE ? kFireTree[0] : e == Element::WATER ? kWaterTree[0]
                       : e == Element::WIND ? kWindTree[0] : kEarthTree[0];
    auto it = skills_.find(n.name);
    if (it != skills_.end()) it->second->setLevel(it->second->getLevel() + 2);
    syncTreeSpells();
    // Your element wakes alone: the starting slots' other elements go.
    equippedSpellNames_.clear();
    quickSpell_.clear();
    setSpellSlot(0, n.name);
}

bool Character::equipSpell(const std::string& skillName) {
    if (skillName.empty() || slotsFullFor(skillName) || isSpellEquipped(skillName)) return false;
    // Slots keep their places: the first empty one of its sort takes it.
    for (int i = 0; i < kSlots; ++i) {
        if (!slotTakes(i, skillName) || (i < (int) equippedSpellNames_.size() && !equippedSpellNames_[i].empty())) continue;
        if ((int) equippedSpellNames_.size() <= i) equippedSpellNames_.resize(i + 1);
        equippedSpellNames_[i] = skillName;
        return true;
    }
    return false;
}

void Character::unequipSpell(const std::string& skillName) {
    // The slot empties; the others stay where they are (they used to shuffle down a place).
    if (skillName.empty()) return;
    for (auto& s : equippedSpellNames_) if (s == skillName) s.clear();
    while (!equippedSpellNames_.empty() && equippedSpellNames_.back().empty()) equippedSpellNames_.pop_back();
}

bool Character::isSpellEquipped(const std::string& skillName) const {
    return !skillName.empty() && std::find(equippedSpellNames_.begin(), equippedSpellNames_.end(), skillName) != equippedSpellNames_.end();
}

void Character::recalculateStats() {
    // Base 10 plus points per invested Attribute point - see
    // investAttributePoint(). Strength hits hardest, Dexterity's speed adds
    // to it. Defense feeds in separately below since it has no "total" member.
    totalAttack_ = 10.0f + getAttributeValue(Attribute::ATTACK) * kAttackPerStrength
                 + getAttributeValue(Attribute::DEXTERITY) * kAttackPerDexterity;
    totalInt_ = 10.0f + getAttributeValue(Attribute::INTELLIGENCE) * 2.0f;
    float totalCon = 10.0f + getAttributeValue(Attribute::CONSTITUTION) * 1.0f;
    float hpBonus = 0, manaBonus = 0;
    resistBonus_ = 0.0f;

    // Armour types: each worn piece adds its class's profile.
    float armorDefense = 0, armorStamina = 0;
    magicDamageMult_ = 1.0f; damageReduction_ = 0.0f;
    heavyPieces_ = lightPieces_ = mediumPieces_ = 0;
    for (auto const& [slot, item] : equipment_) {
        if (!item || item->getArmorClass() == ArmorClass::NONE) continue;
        auto p = ArmorSystem::profile(item->getArmorClass());
        totalAttack_ += p.attack; totalInt_ += p.intelligence; totalCon += p.constitution;
        armorDefense += p.defense; manaBonus += p.maxMana; armorStamina += p.maxStamina;
        magicDamageMult_ += p.magicDamage; damageReduction_ += p.damageReduction;
        if (item->getArmorClass() == ArmorClass::HEAVY) heavyPieces_++;
        else if (item->getArmorClass() == ArmorClass::LIGHT) lightPieces_++;
        else mediumPieces_++;
    }
    // The Wanderer's set (LegendaryItems::wanderer) [placeholder bonus]: all six pieces worn.
    {
        int wanderer = 0;
        for (auto const& [slot, item] : equipment_) if (item && LegendaryItems::isWanderer(*item)) wanderer++;
        wandererSet_ = wanderer >= LegendaryItems::kWandererPieces;
        if (wandererSet_) { totalAttack_ *= 1.10f; damageReduction_ += 0.10f; }
    }
    // Heavy armour needs Constitution; short of it, stamina suffers.
    int needCon = heavyPieces_ * ArmorSystem::kHeavyConPerPiece;
    float shortfall = needCon > 0 ? std::max(0.0f, 1.0f - (float)getAttributeValue(Attribute::CONSTITUTION) / needCon) : 0.0f;
    refreshPerks();
    if (perks_.has(UtilityPerks::ALT_FEATHERWEIGHT)) shortfall *= 0.5f;   // Alteration's Featherweight
    maxStamina_ = ((100.0f + armorStamina) * (1.0f - ArmorSystem::kMaxStaminaPenalty * shortfall)) * perks_.staminaMult() + perks_.staminaFlat();
    staminaCostMult_ = 1.0f + ArmorSystem::kMaxCostPenalty * shortfall;
    currentStamina_ = std::min(currentStamina_, maxStamina_);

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

    defense_ = totalCon * 0.5f + getAttributeValue(Attribute::DEFENSE) * 2.0f + armorDefense;
    maxHealth_ = ((totalCon * 15.0f) * healthMult + hpBonus) * perks_.healthMult();   // Transfiguration's Thick Hide
    maxMana_ = (totalInt_ * 10.0f) + manaBonus;
}

void Character::addLoot(const DropResult& loot, bool credit) {
    addGold(loot.gold, "loot");
    componentCount_ += loot.componentCount;
    manaStones_[loot.stoneRank] += loot.stoneCount;
    if (loot.metalCount > 0) addMetal(loot.metal, loot.metalCount);
    for (auto& item : loot.gear) addItemToInventory(item, "loot");
    if (credit) reputation_.addReputation(10);
}

void Character::investPoint(const std::string& name) {
    if (skillPoints_ <= 0 || !skills_.count(name)) return;

    // Tiered-tree skills (see SkillTreeData.h) need their prerequisite node
    // at kPrerequisiteLevel before they can advance at all. Skills with no
    // entry in the table (every legacy flat skill) are ungated, same as
    // before.
    if (const auto* node = SkillTreeData::findNode(name)) {
        if (!isSkillOpen(*node)) return;
    }
    // Hidden magic's trees stay shut until both its elements reach Journeyman.
    if (const auto* c = HiddenMagic::comboOfSkill(name))
        if (!HiddenMagic::awake(*c, [this](const std::string& n) { return getSkillLevel(n); })) return;

    if (skills_[name]->levelUp()) {
        skillPoints_--;
        syncTreeSpells();
        checkLightUnlock();
        checkTierTitles();
        recalculateStats();
    }
}

void Character::checkLightUnlock() {
    if (skills_.count("Light")) return;
    // "Light appears once you master one of the skill trees on each
    // element" - at least one of Fire/Water/Wind/Earth's 3 branches fully
    // maxed, for all four elements (not necessarily the same branch).
    using namespace SkillTreeData;
    if (hasAnyBranchFullyMastered(kFireTree) && hasAnyBranchFullyMastered(kWaterTree) &&
        hasAnyBranchFullyMastered(kWindTree) && hasAnyBranchFullyMastered(kEarthTree)) {
        addSkill("Light", 50);
        aout << "!!! LIGHT MAGIC UNLOCKED !!!" << std::endl;
    }
}

void Character::castSpell(const Spell& spell) {
    if (canCastSpell(spell)) {
        if (spell.tier == SpellTier::ULTIMATE) ultimateReady_ = false;
        else currentMana_ -= spell.getManaCost();
        aout << "Casting " << spell.name << " (Level " << spell.level << ")!" << std::endl;
    }
}

// --- Utility perks (UtilityPerks.h) ---------------------------------------

SkillTreeData::RankAt Character::utilityRank(UtilityPerks::Skill s) const {
    using namespace SkillTreeData;
    auto lv = [this](const char* n) { return getSkillLevel(n); };
    switch (s) {
        case UtilityPerks::MINING:          return rankAt(kMiningTree, lv);
        case UtilityPerks::APPRAISAL:       return rankAt(kAppraisalTree, lv);
        case UtilityPerks::ATHLETICISM:     return rankAt(kAthleticismTree, lv);
        case UtilityPerks::CARTOGRAPHER:    return rankAt(kCartographerTree, lv);
        case UtilityPerks::SNEAK:           return rankAt(kSneakTree, lv);
        case UtilityPerks::LOCKPICKING:     return rankAt(kLockpickingTree, lv);
        case UtilityPerks::SUPPORT:         return rankAt(kSupportTree, lv);
        case UtilityPerks::SUMMONING:       return rankAt(kSummoningTree, lv);
        case UtilityPerks::ENCHANTING:      return rankAt(kEnchantingTree, lv);
        case UtilityPerks::ALTERATION:      return rankAt(kAlterationTree, lv);
        case UtilityPerks::TRANSFIGURATION: return rankAt(kTransfigurationTree, lv);
        case UtilityPerks::HERBALISM:       return rankAt(kHerbalismTree, lv);
        default:                            return {};
    }
}

void Character::refreshPerks() {
    titleBoost_ = titleTree_.boosts([this](const std::string& n) { return getSkillLevel(n); });
    UtilityPerks::Set s;
    SkillTreeData::RankAt r[UtilityPerks::kSkillCount];
    for (int k = 0; k < UtilityPerks::kSkillCount; ++k) r[k] = utilityRank((UtilityPerks::Skill) k);
    for (const auto& d : UtilityPerks::all())
        if (UtilityPerks::held(d, r[d.skill].rank, r[d.skill].level)) s.n[d.effect]++;
    perks_ = s;
}

void Character::setInFight(bool f) {
    if (f && !inFight_) { secondWindUsed_ = aegisUsed_ = reviveUsed_ = vanishUsed_ = false; shield_ = 0.0f; }
    if (!f && inFight_) { shield_ = 0.0f; endTonics(); }   // a brewed tonic lasts one fight (claude/gathering-brewing.md)
    inFight_ = f;
}

void Character::takeDamage(float amount) {
    if (amount <= 0.0f) return;
    using namespace UtilityPerks;
    amount *= perks_.hurtMult(lowHealth());                                  // Stoneskin, Beast Aspect
    amount *= tonicDamageTaken();                                            // the Bark tonic
    if (inFight_) {
        practise(UtilityPerks::ALTERATION, 0.5f);                            // blows taken change you
        if (lowHealth()) practise(UtilityPerks::TRANSFIGURATION, 0.5f);      // and the beast wakes near the end
    }
    // Sneak's Vanish: once a fight, the blow that would leave you under a fifth misses.
    if (inFight_ && perks_.has(SNK_VANISH) && !vanishUsed_ && currentHealth_ - amount < 0.2f * maxHealth_) {
        vanishUsed_ = true;
        return;
    }
    // Support's Aegis: once a fight, dropping below a third raises a shield.
    if (inFight_ && perks_.aegisShare() > 0.0f && !aegisUsed_ && currentHealth_ - amount < maxHealth_ / 3.0f) {
        aegisUsed_ = true;
        shield_ = perks_.aegisShare() * maxHealth_;
        practise(UtilityPerks::SUPPORT, 10.0f);
    }
    float soak = std::min(shield_, amount);
    shield_ -= soak; amount -= soak;
    // Support's Second Life: once a fight, a killing blow leaves you at a quarter.
    if (inFight_ && perks_.has(SUP_REVIVE) && !reviveUsed_ && currentHealth_ - amount <= 0.0f) {
        reviveUsed_ = true;
        currentHealth_ = 0.25f * maxHealth_;
        return;
    }
    currentHealth_ -= amount;
    if (currentHealth_ < healthFloor_ * maxHealth_) currentHealth_ = healthFloor_ * maxHealth_;
    if (currentHealth_ < 0) currentHealth_ = 0;
}

// --- The player's settlement (TownSystem.h) ------------------------------

static long long townNow() {
    return authority().nowSeconds();
}

bool Character::foundSettlement() {
    if (town_.founded()) return false;
    town_.found(townNow());
    updateTown();
    aout << "TOWN: Settlement founded." << std::endl;
    return true;
}

std::string Character::whyCannotBuild(BuildingType type) const {
    std::string why = town_.whyCannotBuild(type, currentRank_);
    if (!why.empty()) return why;
    if (Town::gFreeBuilds) return "";   // test runs
    BuildCost cost = Town::costFor(type, town_.level(type) + 1);
    if (gold_ < cost.gold) return "Not enough gold";
    if (getMetalCount(cost.metal) < cost.metalCount) return std::string("Not enough ") + Town::metalName(cost.metal) + " bars";
    if (componentCount_ < cost.components) return "Not enough components";
    return "";
}

bool Character::startTownBuild(BuildingType type) {
    updateTown();
    if (!whyCannotBuild(type).empty()) return false;
    BuildCost cost = Town::costFor(type, town_.level(type) + 1);
    if (Town::gFreeBuilds) cost = BuildCost{};   // test runs: nothing to pay
    if (!spendGold(cost.gold, "town build")) return false;
    metals_[cost.metal] -= cost.metalCount;
    componentCount_ -= cost.components;
    town_.startBuild(type, townNow());
    aout << "TOWN: Started " << Town::name(type) << " level " << (town_.level(type) + 1) << std::endl;
    return true;
}

bool Character::cancelTownBuild(BuildingType type) {
    updateTown(); // a build that has already finished can't be cancelled
    if (!town_.cancelBuild(type)) return false;
    if (Town::gFreeBuilds) return true;   // nothing was paid
    BuildCost cost = Town::costFor(type, town_.level(type) + 1);
    addGold(cost.gold, "build refund");
    metals_[cost.metal] += cost.metalCount;
    componentCount_ += cost.components;
    return true;
}

int Character::sellFood(int amount) {
    updateTown();
    if (!town_.founded() || town_.level(BuildingType::TRADER_HUT) < 1) return 0;
    float price = town_.foodSellPrice();
    int sold = town_.takeFood(amount);
    int earned = (int)(sold * price);
    addGold(earned, "food sale");
    return earned;
}

// Test runs (the title screen's TEST MODES): a small working town, so the
// forge, the smelter, labour and building can all be tried at once. Hall 2;
// 2 houses and 2 farms; a Mine Works, Blacksmith, Trader's Hut, Storehouse
// and Healer's Tent at level 1; 12 people, 4 each farming, mining and
// building; ore and coal in the stores. The War Room and Training Yard are
// left as empty plots to build on (the Collar Room comes with the Hall).
void Character::debugStartTown() {
    town_.deserialize("2;" + std::to_string(townNow()) + ";80;2,2,2,1,1,1,1,1,0,0,0,1;;0,0,0,0,0,0,0;12;0;4,4,4");
    ores_[MetalType::IRON] += 120;
    addMetal(MetalType::COAL, 200);
    aout << "DEBUG: a town to start with - hall " << town_.level(BuildingType::HALL) << ", people " << town_.population() << std::endl;
}

bool Character::assignTownLabour(int job, int delta) {
    updateTown();
    return town_.assign(job, delta);
}

void Character::updateTown() {
    if (!town_.founded()) return;
    auto produced = town_.advance(townNow());
    for (int i = 0; i < Town::kMetalTiers; ++i) {
        // The mine digs ore, which the smelter turns into bars. Coal is used as it comes.
        if (produced[i] <= 0) continue;
        // Mining's Foreman and Master Foreman: the town's mine digs more (the part past a whole unit by chance).
        float more = produced[i] * (perks_.mineForeman() - 1.0f);
        produced[i] += (int) more + ((rand() % 1000) / 1000.0f < more - (int) more ? 1 : 0);
        if ((MetalType)i == MetalType::COAL) addMetal(MetalType::COAL, produced[i]);
        else ores_[(MetalType)i] += produced[i];
    }
}

int Character::smeltBars(MetalType bar, int count) {
    updateTown();
    const Town::SmeltRecipe* recipe = Town::smeltRecipeFor(bar);
    if (!recipe) return 0;
    int made = town_.smeltable(bar, getOreCount(recipe->ore), getMetalCount(MetalType::COAL), count);
    if (made <= 0) return 0;
    ores_[recipe->ore] -= made;
    metals_[MetalType::COAL] -= made * recipe->coalPerIngot;
    metals_[bar] += made;
    addSkillExperience("Smithing", 2.0f * made * town_.forgeXpMult());
    return made;
}

// "components;bars0,..;miners0,..;ore0,..;stones0,.." - see saveData().
void Character::loadStock(const std::string& data) {
    try {
        std::stringstream ss(data);
        std::string part, n;
        if (std::getline(ss, part, ';') && !part.empty()) componentCount_ = std::stoi(part);
        if (std::getline(ss, part, ';')) {
            std::stringstream ms(part);
            for (int i = 0; i < Town::kMetalTiers && std::getline(ms, n, ','); ++i) metals_[(MetalType)i] = std::stoi(n);
        }
        if (std::getline(ss, part, ';')) {
            std::stringstream ms(part);
            for (int i = 0; i < Town::kMetalTiers && std::getline(ms, n, ','); ++i) {
                auto mine = mines_.find((MetalType)i);
                if (mine != mines_.end()) mine->second.activeMiners = std::stoi(n);
            }
        }
        if (std::getline(ss, part, ';')) {
            std::stringstream os(part);
            for (int i = 0; i < Town::kMetalTiers && std::getline(os, n, ','); ++i) ores_[(MetalType)i] = std::stoi(n);
        }
        if (std::getline(ss, part, ';')) {
            std::stringstream gs(part);
            for (int r = 0; r <= (int) ManaStoneRank::LEGENDARY && std::getline(gs, n, ','); ++r) manaStones_[(ManaStoneRank) r] = std::stoi(n);
        }
    } catch (...) {
        // a damaged field: keep whatever loaded so far
    }
}

void Character::update(float deltaTime) {
    effects_.update(deltaTime);
    updateMissions(deltaTime);
    townTickTimer_ += deltaTime;
    if (townTickTimer_ >= 1.0f) { townTickTimer_ = 0.0f; updateTown(); }
    perkTimer_ += deltaTime;
    if (perkTimer_ >= 0.5f) { perkTimer_ = 0.0f; refreshPerks(); }
    // Burns, bleeds and poisons (Alteration's Ironblood halves them); not a blow, so no Vanish or Aegis.
    float dps = effects_.getTotalDPS() * perks_.dotMult();
    if (dps > 0) {
        currentHealth_ -= dps * deltaTime;
        if (currentHealth_ < healthFloor_ * maxHealth_) currentHealth_ = healthFloor_ * maxHealth_;
        if (currentHealth_ < 0) currentHealth_ = 0;
    }
    // Support's Mend and Sanctuary, Transfiguration's Regrowth (never brings back the fallen).
    float heal = perks_.mendPerSec(inFight_) + perks_.regenPerSec();
    if (heal > 0.0f && currentHealth_ > 0.0f && currentHealth_ < maxHealth_) {
        currentHealth_ = std::min(maxHealth_, currentHealth_ + heal * maxHealth_ * deltaTime);
        if (perks_.mendPerSec(inFight_) > 0.0f) practise(UtilityPerks::SUPPORT, 0.3f * deltaTime);
    }

    const float kStaminaRegenPerSecond = 20.0f;
    currentStamina_ = std::min(maxStamina_, currentStamina_ + kStaminaRegenPerSecond * perks_.staminaRegenMult(inFight_) * (guarding_ ? kGuardRegenShare : 1.0f) * deltaTime);
    // Athleticism's Second Wind: once a minute in a fight, stamina refills when it runs dry.
    if (perks_.has(UtilityPerks::ATH_SECOND_WIND) && inFight_ && !secondWindUsed_ && currentStamina_ < 1.0f) {
        secondWindUsed_ = true;
        currentStamina_ = maxStamina_;
    }

    const float kManaRegenPerSecond = 4.0f;
    wardBroken_ = std::max(0.0f, wardBroken_ - deltaTime);
    if (!isWardActive_ && blockWardHP_ >= 0.0f) blockWardHP_ = std::min(wardMax_, blockWardHP_ + kBlockWardMends * wardMax_ * deltaTime);
    if (isWardActive_) {   // a ward up drains mana, and none comes back (the 3rd ward skill drains less)
        currentMana_ -= kWardDrain * (1.0f - 0.5f * wardSkill(currentWard_, 2)) * maxMana_ * deltaTime;
        if (currentWard_ == Element::WATER) currentHealth_ = std::min(maxHealth_, currentHealth_ + kWardWaterHeals * maxHealth_ * deltaTime);
        if (currentMana_ <= 0.0f) { currentMana_ = 0.0f; isWardActive_ = false; wardEnded_ = 2; }
    } else currentMana_ = std::min(maxMana_, currentMana_ + kManaRegenPerSecond * deltaTime);
}

float Character::wardAbsorb(float amount, Element attack) {
    if (!isWardActive_ || amount <= 0.0f) return amount;
    // A title's rank: the element's wards hold more (TitleTree.h).
    float k = MagicSystem::wardTakes(currentWard_, attack) / (1.0f + titleBoost(MagicSystem::getElementName(currentWard_) + "/1"));
    noteWardHit();
    float hit = amount * k;
    if (hit < wardHP_) { wardHP_ -= hit; return 0.0f; }
    float through = (hit - wardHP_) / std::max(0.01f, k);
    wardHP_ = 0.0f; isWardActive_ = false; wardEnded_ = 1;
    wardBroken_ = kWardBrokenFor * (1.0f - 0.6f * wardSkill(currentWard_, 3));   // the 4th ward skill: back sooner
    wardBurst_ = 0.35f * wardMax_ * wardSkill(currentWard_, 4);                  // the 5th: it bursts
    return through;
}

float Character::wardSkill(Element e, int tier) const {
    using namespace SkillTreeData;
    const std::array<SkillNode, 15>* nodes = e == Element::FIRE ? &kFireTree : e == Element::WATER ? &kWaterTree
        : e == Element::WIND ? &kWindTree : e == Element::EARTH ? &kEarthTree : HiddenMagic::isHidden(e) ? &HiddenMagic::nodes(e) : nullptr;
    if (!nodes || tier < 1 || tier > 4) return 0.0f;
    for (const auto& n : *nodes)
        if (n.branch == Branch::DEFENSIVE && n.tier == tier) {
            int lv = getSkillLevel(n.name);
            return lv <= 0 ? 0.0f : std::clamp((float) lv / (float) kTierCaps[tier], 0.0f, 1.0f);
        }
    return 0.0f;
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
    baseBlock = (float)getTreeEffectiveLevel(SkillTreeData::kShieldTree) * 0.05f;
    float gearBonus = 0;
    for (auto const& [slot, item] : equipment_) if (item) gearBonus += item->getStats().blockChanceBonus;
    return std::min(0.95f, (baseBlock + gearBonus) * (1.0f + titleBoost("Shield")));   // a title's rank (TitleTree.h)
}

int Character::guardRating() const {
    return (int) (10.0f + (float) level_ + 60.0f * getBlockChance() + (float) getAttributeValue(Attribute::DEFENSE) +
                  0.5f * (float) getAttributeValue(Attribute::CONSTITUTION));
}

float Character::getTotalPierce() const {
    float p = getAttributeValue(Attribute::DEXTERITY) * 0.5f;
    for (auto const& [slot, item] : equipment_) if (item) p += item->getStats().pierce;
    return p;
}

// Skill points are bucketed into three "meters" - Magic-Offense, Magic-Defense,
// and Physical - and the class falls out of which two dominate:
//   Adept   = Magic-Offense + Magic-Defense (pure caster, no physical)
//   Warrior = Magic-Offense + Physical      (attacker, no defensive magic)
//   Tank    = Physical + Magic-Defense      (defender, no offensive magic)
// If the excluded third meter is also meaningfully invested (>=20% of the
// total spent across all three), the pure archetype promotes to its hybrid:
// Tank->Crusader (+offensive magic), Warrior->Paladin (+defensive magic),
// Adept->Assassin (+physical). Utility/crafting skills (Smithing, Sneak,
// Luck, Appraisal, Lock picking, Cartographer, Alteration, Transfiguration)
// don't count toward any meter - they're orthogonal to combat role.
ClassType Character::calculateClass() const {
    // Offensive/Defensive Magic no longer exist as flat skills - absorbed
    // into each element's own Offensive/Defensive branches (see
    // SkillTreeData.h) - so these three meters now sum getTreeEffectiveLevel()
    // across the trees that replaced them. "Light" is still a real flat
    // skill (only granted once unlocked - see checkLightUnlock()).
    using namespace SkillTreeData;
    int magicOff = getTreeEffectiveLevel(kFireTree) + getTreeEffectiveLevel(kWaterTree) +
                   getTreeEffectiveLevel(kWindTree) + getTreeEffectiveLevel(kEarthTree) +
                   getTreeEffectiveLevel(kSummoningTree) + getSkillLevel("Light");
    int magicDef = getTreeEffectiveLevel(kSupportTree) + getTreeEffectiveLevel(kEnchantingTree);
    int physical = getTreeEffectiveLevel(kOneHandedTree) + getTreeEffectiveLevel(kTwoHandedTree) +
                   getTreeEffectiveLevel(kRangedTree) + getTreeEffectiveLevel(kShieldTree) +
                   getTreeEffectiveLevel(kAthleticismTree);
    int total = magicOff + magicDef + physical;

    constexpr int kMinPointsToClassify = 5;
    if (total < kMinPointsToClassify) return ClassType::ADVENTURER;

    int adeptScore = magicOff + magicDef;
    int warriorScore = magicOff + physical;
    int tankScore = physical + magicDef;

    constexpr float kHybridThreshold = 0.2f;

    if (adeptScore >= warriorScore && adeptScore >= tankScore) {
        return (physical >= total * kHybridThreshold) ? ClassType::ASSASSIN : ClassType::ADEPT;
    } else if (warriorScore >= adeptScore && warriorScore >= tankScore) {
        return (magicDef >= total * kHybridThreshold) ? ClassType::PALADIN : ClassType::WARRIOR;
    } else {
        return (magicOff >= total * kHybridThreshold) ? ClassType::CRUSADER : ClassType::TANK;
    }
}

std::string Character::getClassName() const {
    switch (calculateClass()) {
        case ClassType::ADEPT: return "Adept";
        case ClassType::WARRIOR: return "Warrior";
        case ClassType::TANK: return "Tank";
        case ClassType::CRUSADER: return "Crusader";
        case ClassType::PALADIN: return "Paladin";
        case ClassType::ASSASSIN: return "Assassin";
        default: return "Adventurer";
    }
}

std::vector<std::string> Character::getInventoryItemNames() const {
    // "name|slotInt" per entry, in inventory_ order - the index of each line
    // is the exact index equipItemFromInventory()/equipInventoryItem() expect,
    // and the Slot lets the inventory screen filter by category client-side.
    std::vector<std::string> names;
    for (const auto& item : inventory_) {
        names.push_back(item->getName() + "|" + std::to_string((int)item->getSlot()));
    }
    return names;
}

void Character::grantOrderSet() {
    // A new character wears their own order's armour: the Warden set, or
    // the Sentinels' light / Templars' heavy set as their quartermaster
    // sells it at the bottom grade.
    if (order_ != Order::SENTINEL && order_ != Order::TEMPLAR) { grantWardenSet(); return; }
    for (int piece = 0; piece < 6; ++piece) {
        ShopItem s = ShopSystem::armourPiece(order_, piece, MetalType::IRON, MilitaryRank::CORPORAL);
        auto item = SmithingSystem::createGear(s.name, s.slot, s.metal, 0, ManaStoneRank::COMMON, WeaponType::NONE);
        item->getStats().defense = 0;   // starting armour: its class profile only (getArmourDefence)
        item->setArmorClass(s.armorClass);
        if (getEquippedItem(s.slot)) inventory_.push_back(item);
        else equipment_[s.slot] = item;
    }
    recalculateStats();
}

void Character::applyStartingKit(StartingKit kit) {
    // Every new character is handed one weapon of each moveset (see the
    // constructor); the kit decides which is in hand, the rest are dropped.
    static const char* kKitWeapons[(int) StartingKit::COUNT] = {"Warden's Blade", "Steel Greatsword", "Hunter's Longbow", nullptr, "Mage Staff"};
    auto isKitWeapon = [](const std::shared_ptr<Item>& it) {
        if (!it) return false;
        for (const char* n : kKitWeapons) if (n && it->getName() == n) return true;
        return false;
    };
    std::shared_ptr<Item> chosen;
    const char* want = kit < StartingKit::COUNT ? kKitWeapons[(int) kit] : nullptr;
    auto take = [&](const std::shared_ptr<Item>& it) {
        if (want && it && it->getName() == want) chosen = it;
    };
    if (auto hand = getEquippedItem(Slot::HAND_R)) {
        take(hand);
        if (isKitWeapon(hand)) equipment_.erase(Slot::HAND_R);
    }
    for (const auto& it : inventory_) take(it);
    inventory_.erase(std::remove_if(inventory_.begin(), inventory_.end(), isKitWeapon), inventory_.end());
    if (chosen) equipment_[Slot::HAND_R] = chosen;
    // The other movesets' sample weapons (grantWeaponSamples) go too: a new
    // character carries only the kit's weapon and forges the rest from ore
    // (debug builds hand any back through the `equip` test extra).
    static const char* kSamples[] = {"Ash Spear", "Arming Longsword", "Round Shield", "Buckler", "Scutum", "Twin Blades",
        "Fighting Knife", "Caestus", "Focus Gauntlets", "Oak Staff", "Mage Staff", "Dane Axe", "Bearded Axe", "Flanged Mace", "Pollaxe",
        "Great Hammer", "Katana", "Chakram"};
    inventory_.erase(std::remove_if(inventory_.begin(), inventory_.end(), [](const std::shared_ptr<Item>& it) {
        if (!it) return false;
        for (const char* n : kSamples) if (it->getName() == n) return true;
        return false;
    }), inventory_.end());
    recalculateStats();
}

std::string Character::getOriginName(Origin o) {
    switch (o) {
        case Origin::SOLDIER:    return "Soldier";
        case Origin::HEDGE_MAGE: return "Hedge Mage";
        case Origin::SMITH:      return "Smith's Apprentice";
        case Origin::HUNTER:     return "Hunter";
        case Origin::WANDERER:   return "Wanderer";
        case Origin::ACOLYTE:    return "Acolyte";
        default:                 return "";
    }
}

std::string Character::sanitizeName(const std::string& raw) {
    std::string out;
    for (char ch : raw) {
        bool ok = std::isalnum((unsigned char)ch) || ch == ' ' || ch == '\'' || ch == '-';
        if (ok && !(ch == ' ' && (out.empty() || out.back() == ' '))) out += ch;
        if (out.size() >= 20) break;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

bool Character::orderSkillAllowed(Order order, const std::string& skill) {
    using namespace SkillTreeData;
    switch (order) {
        case Order::TEMPLAR:
            for (const char* n : {kFireTree[5].name, kWaterTree[5].name, kWindTree[5].name, kEarthTree[5].name})
                if (skill == n) return true;
            return false;
        case Order::SENTINEL:
            for (const char* n : {kOneHandedTree[0].name, kTwoHandedTree[0].name, kRangedTree[0].name,
                                  kFireTree[0].name, kWaterTree[0].name, kWindTree[0].name, kEarthTree[0].name})
                if (skill == n) return true;
            return false;
        default:
            return true;
    }
}

void Character::applyCreation(const CreationChoices& c) {
    using namespace SkillTreeData;
    name_ = sanitizeName(c.name);
    origin_ = c.origin;
    // Origin lean: a few levels in one skill line and two attribute points.
    auto raise = [this](const char* skill, int levels) {
        auto it = skills_.find(skill);
        if (it != skills_.end()) it->second->setLevel(it->second->getLevel() + levels);
    };
    auto bump = [this](Attribute a, int n) { attributes_[a] += n; };
    switch (c.origin) {
        case Origin::SOLDIER:
            raise(kOneHandedTree[0].name, 3); bump(Attribute::ATTACK, 1); bump(Attribute::CONSTITUTION, 1); break;
        case Origin::HEDGE_MAGE:
            for (const char* n : {kFireTree[0].name, kWaterTree[0].name, kWindTree[0].name, kEarthTree[0].name}) raise(n, 1);
            bump(Attribute::INTELLIGENCE, 2); break;
        case Origin::SMITH:
            raise(kSmithingTree[0].name, 3); bump(Attribute::CONSTITUTION, 1); bump(Attribute::ATTACK, 1);
            addMetal(MetalType::IRON, 10); addMetal(MetalType::STEEL, 5); break;
        case Origin::HUNTER:
            raise(kRangedTree[0].name, 3); bump(Attribute::DEXTERITY, 2); break;
        case Origin::WANDERER:
            raise(kAthleticismTree[0].name, 3); bump(Attribute::LUCK, 1); bump(Attribute::DEXTERITY, 1);
            gold_ += 150; break;   // the starting purse: part of the new character, not a grant
        case Origin::ACOLYTE:
            raise(kSupportTree[0].name, 3); bump(Attribute::DEFENSE, 1); bump(Attribute::INTELLIGENCE, 1); break;
        default: break;
    }
    // Order lean: what the order trains into its recruits (Attack stands in
    // for strength).
    switch (order_) {
        case Order::TEMPLAR:
            bump(Attribute::ATTACK, 10); bump(Attribute::CONSTITUTION, 10); bump(Attribute::DEXTERITY, 10); break;
        case Order::SENTINEL:
            bump(Attribute::ATTACK, 10); bump(Attribute::INTELLIGENCE, 10); bump(Attribute::DEXTERITY, 10); break;
        case Order::WARDEN:
            for (int a = 0; a < 6; ++a) bump((Attribute)a, 3);
            break;
        default: break;
    }
    applyStartingKit(c.kit);
    // The creator's points: whatever wasn't spent stays in the pool; going
    // unarmed leaves two more.
    int spent = 0;
    for (int a = 0; a < 6; ++a) {
        int n = std::clamp(c.attributes[a], 0, kCreationAttributePoints - spent);
        attributes_[(Attribute)a] += n;
        spent += n;
    }
    attributePoints_ += kCreationAttributePoints - spent + (c.kit == StartingKit::UNARMED ? 2 : 0);
    // Skill points go through investPoint so caps and prerequisites hold;
    // any left over stay for the skill screen.
    // The order's own points go first to the skills it allows; the rest
    // come from the free pool. Wardens' are free points too.
    int freeBudget = kCreationSkillPoints + (order_ == Order::WARDEN ? kOrderSkillPoints : 0);
    int orderBudget = order_ == Order::WARDEN ? 0 : kOrderSkillPoints;
    skillPoints_ += freeBudget;
    for (const auto& [skill, levels] : c.skills) {
        for (int i = 0; i < levels; ++i) {
            if (orderBudget > 0 && orderSkillAllowed(order_, skill)) {
                orderBudget--;
                skillPoints_++;
            } else if (freeBudget > 0) {
                freeBudget--;
            } else {
                break;
            }
            investPoint(skill);
        }
    }
    syncTreeSpells();
    recalculateStats();
    restoreAll();   // start at full health/mana/stamina for the final stats
}

void Character::grantWardenSet() {
    struct Piece { const char *name; Slot slot; MetalType metal; float block; };
    static const Piece kSet[] = {
        {"Warden's Hooded Cloak", Slot::CLOAK, MetalType::IRON, 0.0f},
        {"Warden Cuirass", Slot::TORSO, MetalType::STEEL, 0.0f},
        {"Shield-Generator Bracer", Slot::FOREARM_L, MetalType::STEEL, 0.08f},
        {"Warden Bracer", Slot::FOREARM_R, MetalType::IRON, 0.0f},
        {"Warden Leggings", Slot::LEG_L, MetalType::IRON, 0.0f},
        {"Warden Boots", Slot::FOOT_R, MetalType::IRON, 0.0f},
    };
    for (const auto &p : kSet) {
        auto item = SmithingSystem::createGear(p.name, p.slot, p.metal, 0, ManaStoneRank::COMMON, WeaponType::NONE);
        item->getStats().blockChanceBonus = p.block;
        item->getStats().defense = 0;   // starting armour: its class profile only (getArmourDefence)
        item->setArmorClass(ArmorClass::MEDIUM);
        if (getEquippedItem(p.slot)) inventory_.push_back(item);
        else equipment_[p.slot] = item;
    }
    recalculateStats();
}

void Character::syncTreeSpells() {
    using namespace SkillTreeData;
    struct ElementTree { const std::array<SkillNode, 15>* nodes; Element element; };
    std::vector<ElementTree> trees = {{&kFireTree, Element::FIRE}, {&kWaterTree, Element::WATER},
                                      {&kWindTree, Element::WIND}, {&kEarthTree, Element::EARTH}};
    // Hidden magic (HiddenMagic.h): two elements at Journeyman wake a third, and its tree opens.
    // Its first offence skill wakes at kWakeLevel, so the bolt is there to cast at once.
    auto L = [this](const std::string& n) { return getSkillLevel(n); };
    for (const auto& c : HiddenMagic::combos()) {
        if (!HiddenMagic::awake(c, L)) continue;
        const auto& nodes = HiddenMagic::nodes(c.element);
        if (auto it = skills_.find(nodes[0].name); it != skills_.end() && it->second->getLevel() < HiddenMagic::kWakeLevel)
            it->second->setLevel(HiddenMagic::kWakeLevel);
        trees.push_back({&nodes, c.element});
        if (hiddenKnown_.insert((int) c.element).second) {
            hiddenNotices_.push_back(std::string(c.name) + "|" + c.about);
            aout << "!!! HIDDEN MAGIC WOKEN: " << c.name << " !!!" << std::endl;
        }
    }
    static const SpellTier kOffensiveTiers[5] = {SpellTier::BULLET, SpellTier::BOLT, SpellTier::SPIKES,
                                                 SpellTier::WAVE, SpellTier::ULTIMATE};
    for (const auto& tree : trees) {
        for (const auto& node : *tree.nodes) {
            bool offensive = node.branch == Branch::OFFENSIVE;
            bool ward = node.branch == Branch::DEFENSIVE && node.tier == 0;
            if (!offensive && !ward) continue;
            const bool given = tree.element == givenUltimate_ && offensive && node.tier == 4;
            if (!given && !isSkillOpen(node)) continue;   // still locked
            // Node level 1..cap -> spell level 1..10.
            int level = 1 + (std::max(1, getSkillLevel(node.name)) - 1) * 9 / std::max(1, kTierCaps[node.tier] - 1);
            Spell* existing = nullptr;
            for (auto& s : spells_[tree.element]) if (s.name == node.name) existing = &s;
            if (existing) { existing->level = level; continue; }
            Spell s;
            s.name = node.name;
            s.element = tree.element;
            s.tier = ward ? SpellTier::WARD : kOffensiveTiers[node.tier];
            s.isWard = ward;
            s.level = level;
            spells_[tree.element].push_back(s);
        }
    }
}

void Character::giveUltimate(Element e) {
    if (givenUltimate_ == e) return;
    givenUltimate_ = e;
    syncTreeSpells();
    for (int i = kSkillSlots; i < kSlots; ++i)
        if (i < (int) equippedSpellNames_.size() && !equippedSpellNames_[i].empty()) return;
    for (const auto& s : spells_[e])
        if (s.tier == SpellTier::ULTIMATE) { equipSpell(s.name); return; }
}

std::string Character::bulletSpell() const {
    for (const auto& n : equippedSpellNames_)
        if (const Spell* s = findSpellByName(n); s && !s->isWard && s->tier == SpellTier::BULLET) return n;
    const Spell* best = nullptr;
    for (const auto& [element, list] : spells_)
        for (const auto& s : list)
            if (!s.isWard && s.tier == SpellTier::BULLET && (!best || getSkillLevel(s.name) > getSkillLevel(best->name))) best = &s;
    return best ? best->name : "";
}

bool Character::setQuickSpell(const std::string& name) {
    if (!name.empty()) {
        const Spell* s = findSpellByName(name);
        if (!s || s->isWard || s->tier != SpellTier::BULLET) return false;
        for (Slot slot : {Slot::HAND_R, Slot::HAND_L})
            if (auto it = getEquippedItem(slot); it && !mageHeld(*it)) unequipToInventory(slot);
    }
    quickSpell_ = name;
    return true;
}

bool Character::setSpellSlot(int slot, const std::string& spellName) {
    const Cinematic::Def* cine = Cinematic::byName(spellName);
    bool skill = cine && !cine->onAttack && knowsCinematic(cine->id);
    if (!slotTakes(slot, spellName) || (!findSpellByName(spellName) && !skill)) return false;
    unequipSpell(spellName);
    // Into exactly that slot ("slot 4" with one spell slotted went in slot 2 before).
    if ((int) equippedSpellNames_.size() <= slot) equippedSpellNames_.resize(slot + 1);
    equippedSpellNames_[slot] = spellName;
    return true;
}

void Character::grantVanguardSet() {
    static const struct { const char *name; Slot slot; } kSet[] = {
        {"Vanguard Crimson Cloak", Slot::CLOAK},
        {"Vanguard Breastplate", Slot::TORSO},
        {"Vanguard Gauntlet (Left)", Slot::FOREARM_L},
        {"Vanguard Gauntlet (Right)", Slot::FOREARM_R},
        {"Vanguard Greaves", Slot::LEG_L},
        {"Vanguard Sabatons", Slot::FOOT_R},
    };
    for (const auto &p : kSet) {
        auto item = SmithingSystem::createGear(p.name, p.slot, MetalType::STEEL, 0, ManaStoneRank::COMMON, WeaponType::NONE);
        item->getStats().defense = 0;   // starting armour: its class profile only (getArmourDefence)
        item->setArmorClass(ArmorClass::HEAVY);
        inventory_.push_back(item);
    }
}

// Saves from before gear 5 get the samples added since (the spear, longsword
// and shields were added to gear 4 after saves had it), each once.
void Character::grantMissingWeaponSamples() {
    auto has = [&](const char* n) {
        for (const auto& it : inventory_) if (it && it->getName() == n) return true;
        return false;
    };
    auto add = [&](const char* n, Slot slot, MetalType metal, WeaponType type, WeaponKind kind) {
        if (has(n)) return;
        auto w = SmithingSystem::createGear(n, slot, metal, 0, ManaStoneRank::COMMON, type);
        w->setWeaponKind(kind);
        inventory_.push_back(w);
    };
    add("Ash Spear", Slot::HAND_R, MetalType::IRON, WeaponType::TWO_HANDED, WeaponKind::SPEAR);
    add("Arming Longsword", Slot::HAND_R, MetalType::STEEL, WeaponType::TWO_HANDED, WeaponKind::LONGSWORD);
    for (const char* shield : {"Round Shield", "Buckler", "Scutum"}) add(shield, Slot::HAND_L, MetalType::IRON, WeaponType::NONE, WeaponKind::SHIELD);
    // Twin blades and the fighting knife (docs/weapon_styles/05, 06).
    add("Twin Blades", Slot::HAND_R, MetalType::STEEL, WeaponType::ONE_HANDED, WeaponKind::TWIN_BLADES);
    add("Fighting Knife", Slot::HAND_R, MetalType::STEEL, WeaponType::ONE_HANDED, WeaponKind::DAGGERS);
    // Fist weapons and the staff (07, 11): the caestus and the focus gauntlets are both fist weapons.
    add("Caestus", Slot::HAND_R, MetalType::IRON, WeaponType::ONE_HANDED, WeaponKind::FIST);
    add("Focus Gauntlets", Slot::HAND_R, MetalType::STEEL, WeaponType::ONE_HANDED, WeaponKind::FIST);
    add("Oak Staff", Slot::HAND_R, MetalType::IRON, WeaponType::TWO_HANDED, WeaponKind::STAFF);
    add("Mage Staff", Slot::HAND_R, MetalType::IRON, WeaponType::TWO_HANDED, WeaponKind::MAGE_STAFF);
    // Axes, maces and hammers (09, 10).
    add("Dane Axe", Slot::HAND_R, MetalType::STEEL, WeaponType::TWO_HANDED, WeaponKind::AXE);
    add("Bearded Axe", Slot::HAND_R, MetalType::IRON, WeaponType::ONE_HANDED, WeaponKind::AXE);
    add("Flanged Mace", Slot::HAND_R, MetalType::STEEL, WeaponType::ONE_HANDED, WeaponKind::MACE);
    add("Pollaxe", Slot::HAND_R, MetalType::STEEL, WeaponType::TWO_HANDED, WeaponKind::MACE);
    add("Great Hammer", Slot::HAND_R, MetalType::IRON, WeaponType::TWO_HANDED, WeaponKind::MACE);
    // The katana and the chakram (04, 08). The chakram is held in one hand, thrown or not.
    add("Katana", Slot::HAND_R, MetalType::STEEL, WeaponType::TWO_HANDED, WeaponKind::KATANA);
    add("Chakram", Slot::HAND_R, MetalType::STEEL, WeaponType::ONE_HANDED, WeaponKind::CHAKRAM);
}

// One weapon of each other moveset, so the two-handed and bow moves can be tried.
void Character::grantWeaponSamples() {
    {
        auto spear = SmithingSystem::createGear("Ash Spear", Slot::HAND_R, MetalType::IRON, 0, ManaStoneRank::COMMON, WeaponType::TWO_HANDED);
        spear->setWeaponKind(WeaponKind::SPEAR);
        inventory_.push_back(spear);
    }
    {
        auto ls = SmithingSystem::createGear("Arming Longsword", Slot::HAND_R, MetalType::STEEL, 0, ManaStoneRank::COMMON, WeaponType::TWO_HANDED);
        ls->setWeaponKind(WeaponKind::LONGSWORD);
        inventory_.push_back(ls);
    }
    // The three shields of sword and shield (docs/weapon_styles/02_SWORD_AND_SHIELD.md):
    // the one carried decides the style.
    for (const char* shield : {"Round Shield", "Buckler", "Scutum"}) {
        auto s = SmithingSystem::createGear(shield, Slot::HAND_L, MetalType::IRON, 0, ManaStoneRank::COMMON, WeaponType::NONE);
        s->setWeaponKind(WeaponKind::SHIELD);
        inventory_.push_back(s);
    }
    inventory_.push_back(SmithingSystem::createGear("Steel Greatsword", Slot::HAND_R, MetalType::STEEL, 0,
                                                    ManaStoneRank::COMMON, WeaponType::TWO_HANDED));
    inventory_.push_back(SmithingSystem::createGear("Hunter's Longbow", Slot::HAND_R, MetalType::STEEL, 0,
                                                    ManaStoneRank::COMMON, WeaponType::RANGED));
    grantMissingWeaponSamples();   // the twin blades and the knife
}

void Character::grantPlaceholderItems() {
    // An orc's cleaver: a second one-handed weapon (drawn with the cleaver
    // model when equipped - see Renderer::buildWeaponModel()).
    inventory_.push_back(SmithingSystem::createGear("Iron Cleaver", Slot::HAND_R, MetalType::IRON, 0,
                                                    ManaStoneRank::COMMON, WeaponType::ONE_HANDED));
    auto ring = std::make_shared<Item>("Signet of the Silver Tree", Slot::FINGER_R1);
    ring->getStats().luck = 2.0f;
    ring->getStats().defense = 1.0f;
    inventory_.push_back(ring);
    auto amulet = std::make_shared<Item>("Sentinel's Eye Amulet", Slot::NECKLACE);
    amulet->getStats().intelligence = 3.0f;
    inventory_.push_back(amulet);
}
