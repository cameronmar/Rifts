// The game's rules (see Simulation.h). Moved out of Renderer.cpp for
// BUILD_ORDER.md step 2: nothing here draws.
#include "Simulation.h"
#include "DungeonHall.h"
#include "AndroidOut.h"
#include "CombatSystem.h"
#include "EnemyCards.h"
#include "LootSystem.h"
#include "MaryTest.h"
#include "OrderSystem.h"
#include "StageManager.h"
#include "Terrain.h"
#include "Settlement.h"
#include "Utility.h"
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "SimShared.h"
#include "SpellFx.h"

// One step of the world (BUILD_ORDER.md step 2): everything that decides
// what happens, nothing that draws it. The Renderer calls it once a frame,
// then draws, playing the step's FxEvents.
Simulation::Simulation() :
        state_(GameState::BASE),
        currentWave_(0),
        currentStageIndex_(1),
        currentZone_(WorldSystem::getZone(EnvironmentType::LUSH_PLAINS)),
        player_(nullptr),
        monsterHitTimer_(0.0f),
        playerLevelUpTimer_(0.0f),
        lastKnownPlayerLevel_(1),
        dodgeTimer_(0.0f),
        rollTimer_(0.0f),
        monsterDeathTimer_(0.0f),
        isMonsterDying_(false),
        monsterAttackTimer_(0.0f),
        monsterAttackCooldown_(3.0f),
        // Center of the world plane.
        playerPos_({0, 0, 0}),
        subMapActive_(false),
        inSubMap_(false),
        currentSubMapType_(SubMapType::NONE),
        lastSafeZoneEnv_(EnvironmentType::LUSH_PLAINS) {}

void Simulation::step(float deltaTime) {
    trialResultTimer_ = std::max(0.0f, trialResultTimer_ - deltaTime);
    hudFlashTimer_.store(std::max(0.0f, hudFlashTimer_.load() - deltaTime));
    if (!player_) return;
    if (debugNoMana_.load()) player_->debugEmptyMana();
    lootCalm_ = battleOn() ? 0.0f : lootCalm_ + deltaTime;
    battle_.store(lootCalm_ < kLootCalm);
    if (ultSpend_.exchange(false)) ult_.spend();
    if (debugUltFull_.exchange(false)) ult_.refund();
    ult_.update(deltaTime);
    player_->setUltimateReady(ult_.ready());
    ultShown_.store((int) (ult_.charge * 1000.0f) | std::min(63, ult_.streak) << 10 | (ult_.ready() ? 1 << 16 : 0));
    stepUltStorm(deltaTime);
    for (const auto& e : story_.takeEvents()) {
        switch (e.kind) {
            case StoryDirector::Event::REWARD: {
                requestAutosave();   // a quest handed in
                playSfx(SFX_QUEST);
                player_->addOverallExperience((float) e.a, "quest");
                if (e.b > 0) { DropResult gold{}; gold.gold = e.b; player_->addLoot(gold); }
                aout << "REWARD: " << e.text << " +" << e.a << " XP, +" << e.b << " gold" << std::endl;
                break;
            }
            case StoryDirector::Event::TRAVEL: {
                requestAutosave();
                {   // nothing that lay here follows you: it's picked up
                    std::lock_guard<std::mutex> lock(lootMutex_);
                    for (const auto& p : ashPiles_) player_->addLoot(p.loot);
                    ashPiles_.clear();
                }
                storm_ = UltStorm{};
                // Each zone starts at its hub, the camp, with the field quiet -
                // or where its opening plays (Act 1: the Horizon Camp's cages).
                // You come to whole: the rift took a night.
                syncWorld();
                player_->restoreAll();
                isMonsterDying_ = false;
                currentMonster_ = nullptr;
                { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
                state_ = GameState::COMBAT;
                hordeMode_ = false;
                StoryDirector::Place at = story_.arrival();
                playerPos_ = {at.x, 0.0f, at.z};
                playerVelocity_ = {0, 0, 0};
                playerGroundedYInitialized_ = false;
                fieldPackTimer_ = 6.0f;
                break;
            }
            case StoryDirector::Event::TONE:
                player_->getPersonality().addChoice((ResponseType) e.a);
                break;
            case StoryDirector::Event::ITEM:   // a quest's materials, for the forge
                if (e.a >= 0 && e.a <= (int) MetalType::ADAMANTIUM) player_->addMetal((MetalType) e.a, e.b);
                else if (e.a >= 10 && e.a <= 10 + (int) ManaStoneRank::LEGENDARY) player_->grantManaStone((ManaStoneRank) (e.a - 10), e.b);
                else { DropResult parts{}; parts.componentCount = e.b; player_->addLoot(parts); }
                aout << "REWARD: " << e.text << " item " << e.a << " x" << e.b << std::endl;
                break;
            case StoryDirector::Event::TO_HUB:
                // Carried off after the opening (the raid): wake at the hub,
                // patched up by the beasts.
                player_->restoreAll();
                playerPos_ = {story_.world().wake.x, 0.0f, story_.world().wake.z};
                playerVelocity_ = {0, 0, 0};
                playerGroundedYInitialized_ = false;
                fieldPackTimer_ = 8.0f;
                break;
        }
    }
    if (storyBoundTo_) player_->setStoryPlace(story_.zone(), story_.visited());
    // Getting your breath back: a few seconds out of a fight, health comes
    // back slowly anywhere (full in about a minute), and quickly on safe
    // ground - the den (the beasts keep it) and the hub's fire (the levy post).
    if (currentMonster_ || isMonsterDying_) outOfCombat_ = 0.0f;
    else outOfCombat_ += deltaTime;
    if (outOfCombat_ > 2.0f && arrows_ < kQuiverSize && (quiverRefill_ += deltaTime) >= 0.5f) { quiverRefill_ = 0.0f; arrows_++; }
    if (outOfCombat_ > 2.0f && knives_ < kKnives && (knifeRefill_ += deltaTime) >= 0.5f) { knifeRefill_ = 0.0f; knives_++; }   // picked up again
    if (outOfCombat_ > 2.0f) throwingAxes_ = kThrowingAxes;
    if (outOfCombat_ > 2.0f && ringsOut_ > 0) {   // any still out come home
        bool flying = false;
        for (const auto& p : activeProjectiles_) flying |= p.active && p.chakram;
        if (!flying) ringsOut_ = 0;
    }
    if (storyBoundTo_ && outOfCombat_ > 4.0f) {
        float hx = playerPos_.x - Camp::x(), hz = playerPos_.z - Camp::z();
        bool safe = Terrain::ravine(playerPos_.x, playerPos_.z) > 0.05f || hx * hx + hz * hz < 8.0f * 8.0f;
        player_->heal((safe ? 0.06f : 0.016f) * deltaTime);
    }

    updateMining(deltaTime);
    updateHerbs(deltaTime);
    updateAshPiles(deltaTime);
    updateTutorial(deltaTime);
    if (debugPlay_.load()) updatePlayItself(deltaTime);
    updateFlasks(deltaTime);
    wardEvents();
    if (packCallLevel_ > 0) {   // a commander's call (bossTypeTick), answered here, outside the squad's loop
        spawnGroup({{MonsterRace::BOUDA, MonsterClass::FOOT_SOLDIER, "Tracker's Hound", 2}}, true, packCallLevel_);
        packCallLevel_ = 0;
    }
    player_->update(deltaTime);
    blowClock_ += deltaTime;
    if (player_->isDead()) {
        if (!playerDying_) {   // (no blow just now: don't blame the last thing that hit them)
            if (blowClock_ - lastBlowAt_ > 1.0f) lastBlow_ = PlayerBlow();
            recentBlows_.clear();
            aout << "COMBAT: felled by " << (lastBlow_.by.empty() ? "nothing known" : lastBlow_.by) << ", " << lastBlow_.damage << " of "
                 << lastBlow_.total << " in " << lastBlow_.blows << " blows" << std::endl;
        }
        const SkeletalModel* skel = currentPlayerSkeletal();
        if (!playerDying_ && skel && skel->hasClip("death")) {
            playerDying_ = true;
            std::string fall = styled() && !gsSheathed_ ? gsClip("death") : "death";
            playerDyingTimer_ = skel->clipDuration(fall) + 0.8f;
            triggerOneShot(playerAnim_, skel, fall);
            gsReset(); currentMove_ = -1; gsCycling_ = false;
            playerVelocity_ = {0, 0, 0};
        } else if (!playerDying_ || (playerDyingTimer_ -= deltaTime) <= 0.0f) {
            playerDying_ = false;
            handlePlayerDeath();
        }
    }
    player_->getMap().setZone(worldZone_, Terrain::meshHalfExtent(), Terrain::meshCentreX());
    // Cartographer (UtilityPerks.h): seeing further, practice for new ground, Born Explorer draws a place on arrival.
    if (player_->perks().has(UtilityPerks::MAP_EXPLORER) && explorerZone_ != worldZone_) { explorerZone_ = worldZone_; player_->getMap().revealAll(); }
    if (int fresh = player_->getMap().updateFog(playerPos_, player_->perks().revealMult()); fresh > 0)
        player_->addSkillExperience("Cartographer", 0.05f * (float) fresh);
    if ((autosaveTimer_ += deltaTime) >= kAutosaveSeconds) { autosaveTimer_ = 0.0f; requestAutosave(); }
    // Hidden magic woken (HiddenMagic.h): said, with the level-up's burst of light.
    if (std::string woke = player_->takeHiddenNotice(); !woke.empty()) {
        size_t bar = woke.find('|');
        flashNotice("Hidden magic woken: " + woke.substr(0, bar) + ". " + (bar == std::string::npos ? "" : woke.substr(bar + 1)));
        playSfx(SFX_LEVEL_UP);
        playerLevelUpTimer_ = kLevelUpDuration;
        levelUpOrigin_ = playerPos_;
        levelUpBlastHit_.clear();
        requestAutosave();
    }
    if (player_->getLevel() > lastKnownPlayerLevel_) {
        requestAutosave();
        playSfx(SFX_LEVEL_UP);
        lastKnownPlayerLevel_ = player_->getLevel();
        playerLevelUpTimer_ = kLevelUpDuration;
        levelUpOrigin_ = playerPos_;
        levelUpBlastHit_.clear();
    }

    updatePlayerMovement(deltaTime);
    stepShowpiece(deltaTime);
    stepLegends(deltaTime);
    afterPlayerMoved(deltaTime);   // (the camp and the story, drawing-side for now)

    playerGroundedPos_ = playerPos_;
    if (isPlayerWithinMapBounds(playerPos_.x, playerPos_.z)) {
        playerFalling_ = false;
        playerFallVelocityY_ = 0.0f;
        float targetGroundY = groundHeight(playerPos_.x, playerPos_.z);
        if (!playerGroundedYInitialized_) {
            // First grounded frame (stage entry/respawn) - snap instead of
            // easing in from the stale/default value.
            playerGroundedY_ = targetGroundY;
            playerGroundedYInitialized_ = true;
        } else {
            constexpr float kGroundFollowRate = 8.0f; // higher = snappier, lower = smoother
            playerGroundedY_ += (targetGroundY - playerGroundedY_) * std::min(1.0f, kGroundFollowRate * deltaTime);
        }
        playerGroundedPos_.y = playerGroundedY_ + show_.lift;   // a leaping slam in the air
    } else {
        // Walked past the terrain edge - start (or continue) free-falling
        // from wherever they were last grounded instead of the ground clamp.
        if (!playerFalling_) {
            playerFalling_ = true;
            playerFallVelocityY_ = 0.0f;
            playerFallY_ = playerGroundedY_;
            aout << "VOID-FALL TRIGGERED at playerPos (" << playerPos_.x << ", " << playerPos_.z
                 << ") stage=" << currentStageIndex_ << std::endl;
        }
        playerFallVelocityY_ -= kVoidGravity * deltaTime;
        playerFallY_ += playerFallVelocityY_ * deltaTime;
        playerGroundedPos_.y = playerFallY_;
        playerGroundedY_ = playerFallY_;
        if (playerFallY_ < kVoidDeathY) {
            handlePlayerFallDeath();
            playerGroundedPos_ = playerPos_;
            playerGroundedY_ = groundHeight(playerPos_.x, playerPos_.z);
            playerGroundedPos_.y = playerGroundedY_;
        }
    }

    // Update enemy animation state (the player's is advanced alongside its
    // movement in updatePlayerMovement()).
    updateEnemies(deltaTime);
    updateDungeon(deltaTime);

    // Update Timers & Logic
    if (monsterHitTimer_ > 0) monsterHitTimer_ -= deltaTime;
    if (playerHitTimer_ > 0) playerHitTimer_ -= deltaTime;
    if (playerLevelUpTimer_ > 0) {
        playerLevelUpTimer_ -= deltaTime;
        // Level-up blast: each enemy within reach is hit once, as the
        // leading ring reaches it.
        if (state_ == GameState::COMBAT && player_) {
            float waveRadius = levelUpWaveRadius(kLevelUpDuration - playerLevelUpTimer_);
            float damage = player_->getTotalAttack() * kLevelUpBlastDamage;
            auto reached = [&](const Vector3& pos, const Monster* who) {
                if (std::find(levelUpBlastHit_.begin(), levelUpBlastHit_.end(), who) != levelUpBlastHit_.end()) return false;
                float dx = pos.x - levelUpOrigin_.x, dz = pos.z - levelUpOrigin_.z;
                float dist = sqrtf(dx * dx + dz * dz);
                if (dist > kLevelUpWaveReach || waveRadius < dist) return false;
                levelUpBlastHit_.push_back(who);
                return true;
            };
            // The active target (at the fixed spot the draw code uses).
            if (currentMonster_ && !isMonsterDying_ && reached(enemyPos_, currentMonster_.get())) {
                aout << "COMBAT: Level-up blast wave hits for " << damage << std::endl;
                processHit(damage);
            }
            // Waiting squad members flinch and take the damage too, but it
            // can't finish them - they're not in the fight yet, so a kill
            // here would skip them out of the wave order.
            std::lock_guard<std::mutex> lock(squadMutex_);
            for (auto& member : squadMonsters_) {
                if (!member.monster || member.falling() || !reached(member.pos, member.monster.get())) continue;
                float dealt = std::min(damage, std::max(0.0f, member.monster->getHealth() - 1.0f));
                if (dealt > 0.0f) member.monster->takeDamage(dealt);
                triggerOneShot(member.anim, kindFor(member.race, MonsterClass::FOOT_SOLDIER).skel, "hit");
                aout << "COMBAT: Level-up blast wave hits a squad orc for " << dealt << std::endl;
            }
        }
    }

    if (isMonsterDying_) {
        monsterDeathTimer_ -= deltaTime;
        // The last of a wave can fall together: a new wave would pop the
        // squad's bodies away mid-fall.
        bool anyFalling = false, anyStanding = false;
        {
            std::lock_guard<std::mutex> lock(squadMutex_);
            for (const auto& m : squadMonsters_) (m.falling() ? anyFalling : anyStanding) = true;
        }
        if (monsterDeathTimer_ <= 0 && (anyStanding || !anyFalling)) {
            isMonsterDying_ = false;
            currentMonster_ = nullptr;
            if (inSubMap_) {
                // Sub-map guardian fights are a one-off detour, not part of
                // the wave count - clearing one just resumes the wave that
                // was paused when the player stepped in.
                exitSubMap();
            } else {
                // Promote the next squad member into the active target
                // instead of spawning a fresh wave - this is what makes a
                // wave of 4 enemies clear one at a time rather than all at
                // once. Carry its own idle anim state over too, so it keeps
                // animating smoothly instead of snapping to whatever pose
                // the just-killed enemy's (unrelated) anim state was in.
                // Lock scope stays tight around just the squad check/pop -
                // the no-squad-left branch below calls spawnMonster(), which
                // takes this same (non-recursive) mutex itself to repopulate
                // the squad, so it must run after the lock is released.
                bool promoted = false;
                {
                    std::lock_guard<std::mutex> lock(squadMutex_);
                    auto next = squadMonsters_.end();   // whoever's nearest takes its place
                    float nearest = 1e18f;
                    for (auto it = squadMonsters_.begin(); it != squadMonsters_.end(); ++it) {
                        if (it->falling()) continue;
                        float dx = it->pos.x - playerPos_.x, dz = it->pos.z - playerPos_.z, d2 = dx * dx + dz * dz + (unseen(it->brain) ? 1e9f : 0.0f);
                        if (d2 < nearest) { nearest = d2; next = it; }
                    }
                    if (next != squadMonsters_.end()) {
                        targetPinned_ = lockOn_;   // (locked on, the lock goes to it)
                        currentMonster_ = std::move(next->monster);
                        currentMonsterRace_ = next->race;
                        enemyAnim_ = next->anim;
                        enemyPos_ = next->pos;
                        enemyYawDeg_ = next->yawDeg;
                        enemyBrain_ = next->brain;   // (mid-swing stays mid-swing)
                        squadMonsters_.erase(next);
                        promoted = true;
                    }
                }
                if (!promoted) {
                    // In the horde, waves climb indefinitely (see the
                    // class-rotation comment in spawnMonster()); in the
                    // story, updateStory() decides what comes next.
                    if (player_) player_->onOrderEvent(OrderSystem::ContractKind::CLEAR_WAVES);
                    addTrialScore(OrderSystem::kScorePerWave * (dungeon_.on ? dungeon_.stage + dungeon_.extra : currentWave_));
                    currentWave_++;
                    // A dungeon sends its own next pull (updateDungeon).
                    if (!dungeon_.inside && (hordeMode_ || !story_.bound())) spawnMonster();
                }
            }
        }
    }

    for (auto& dt : activeDamageTexts_) {
        if (!dt.active) continue;
        dt.timer -= deltaTime;
        dt.pos.y += 1.0f * deltaTime;
        if (dt.timer <= 0) dt.active = false;
    }
    activeDamageTexts_.erase(std::remove_if(activeDamageTexts_.begin(), activeDamageTexts_.end(),
                                            [](const DamageText& d) { return !d.active; }), activeDamageTexts_.end());

    // Update Projectiles
    updateRings(deltaTime);
    for (auto& p : activeProjectiles_) {
        if (!p.active || p.chakram) continue;
        if (p.free) { flyFree(p, deltaTime); continue; }

        Vector3 dir = {p.target.x - p.pos.x, p.target.y - p.pos.y, p.target.z - p.pos.z};
        float dist = sqrtf(dir.x*dir.x + dir.y*dir.y + dir.z*dir.z);

        if (p.pierce) {
            // A piercing arrow strikes everyone it passes, once each, and flies on to the end of its line.
            for (const auto& [m, at] : foesNear(p.pos, 1.0f)) {
                if (std::find(p.struck.begin(), p.struck.end(), m) != p.struck.end()) continue;
                p.struck.push_back(m);
                hitFoe(m, p.damage, p.reel);
                fx({FxEvent::SLASH_HIT, p.pos, {dir.x / std::max(dist, 0.01f), 0.0f, dir.z / std::max(dist, 0.01f)}, Element::NONE, 0, p.reel >= 2});
            }
            fx({FxEvent::DASH, {p.pos.x, p.pos.y - 1.1f, p.pos.z}, {dir.x / std::max(dist, 0.01f), 0.0f, dir.z / std::max(dist, 0.01f)}});
            if (dist < 0.5f) { p.active = false; continue; }
        }
        if (dist < 0.5f && p.reel >= 0 && p.area > 0.0f) {
            // A skill's arrow coming down: everyone near where it lands, with the reaction it forces.
            p.active = false;
            for (const auto& [m, at] : foesNear(p.pos, p.area)) hitFoe(m, p.damage, p.reel);
            fx({FxEvent::SKID, {p.pos.x, groundHeight(p.pos.x, p.pos.z), p.pos.z}, {0, 0, 0}});
            continue;
        }
        if (dist < 0.5f) {
            p.active = false;
            if (p.isMagic) fx({FxEvent::SPELL_IMPACT, p.pos, {0, 0, 0}, p.element, p.tier});
            if (p.isMagic && player_ && currentMonster_ && !isMonsterDying_)
                player_->onOrderEvent(OrderSystem::ContractKind::SPELL_HITS);
            if (p.area > 0.0f) {
                // A volley comes down on everyone near where it lands.
                auto near = [&](const Vector3& q) { float dx = q.x - p.pos.x, dz = q.z - p.pos.z; return dx * dx + dz * dz <= p.area * p.area; };
                if (currentMonster_ && !isMonsterDying_ && near(enemyPos_)) processHit(currentMonster_->afterDefense(p.damage), "", p.skillName, false);
                std::lock_guard<std::mutex> lock(squadMutex_);
                for (auto& m : squadMonsters_) {
                    if (!m.monster || m.falling() || !near(m.pos)) continue;
                    strikeDamage_ = p.damage;
                    strikeSquadMember(m);
                }
                aout << "COMBAT: volley lands" << std::endl;
                continue;
            }
            float landed = p.damage;
            if (!p.isMagic && currentMonster_) landed = currentMonster_->afterDefense(landed);
            int rl = -1;
            if (p.isMagic && currentMonster_ && !isMonsterDying_) hiddenEffect(p.element, enemyBrain_, enemyPos_, currentMonster_.get(), landed, rl);
            if (currentMonster_ && !isMonsterDying_) landed = openedBlow(*currentMonster_, enemyBrain_, landed);
            forceFlinch_ = rl >= 1;
            processHit(landed, p.specialEffect, p.skillName, p.isHeavy);
            if (rl >= 0 && currentMonster_ && !isMonsterDying_) startReaction(enemyBrain_, *currentMonster_, enemyPos_, rl);
        } else {
            p.pos.x += (dir.x / dist) * p.speed * deltaTime;
            p.pos.y += (dir.y / dist) * p.speed * deltaTime;
            p.pos.z += (dir.z / dist) * p.speed * deltaTime;
            Vector3 heading = {dir.x / dist, dir.y / dist, dir.z / dist};
            if (p.isMagic) fx({FxEvent::SPELL_TRAIL, p.pos, heading, p.element, p.tier, false, deltaTime, p.start});
            else if (p.thrown) {
                p.spin += deltaTime * (p.thrown == 1 ? 17.0f : p.thrown == 2 ? 13.0f : 0.0f);
                if (p.thrown == 4) fx({FxEvent::ARROW, p.pos, heading});   // a skill's arrow: its streak, so it reads on a phone
            }
            else fx({FxEvent::ARROW, p.pos, heading});
        }
    }

    traceBlade(deltaTime);
}

void Simulation::easeStance(CharacterAnimState& st, const std::string& want, float deltaTime) {
    float target = want.empty() || st.stance != want || !st.oneShot.empty() ? 0.0f : 1.0f;
    float step = deltaTime / kStanceBlendSeconds;
    st.stanceWeight = target > st.stanceWeight ? std::min(target, st.stanceWeight + step)
                                               : std::max(target, st.stanceWeight - step);
    if (st.stance != want && st.stanceWeight <= 0.0f) st.stance = want;
}

bool Simulation::creatorGsDraw() const {
    if (!creatorMode_ || creatorHeld_ != WeaponType::TWO_HANDED) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    if (creatorMage()) return skel && skel->hasClip("stf_draw") && skel->hasClip("stf_cast_idle");
    return skel && skel->hasClip("gs_draw") && skel->hasClip("gs_mt_idle");
}

float Simulation::creatorGrabAt() const {
    if (creatorGsDraw()) {
        const SkeletalModel* skel = currentPlayerSkeletal();
        const char* draw = creatorMage() ? "stf_draw" : "gs_draw";
        float grab = skel->clipEvent(draw, "grab");
        float d = skel->clipDuration(draw);
        if (grab > 0.0f && d > 0.0f) return grab / d;
    }
    return kDrawGrab;
}

WeaponType Simulation::heldWeaponType() const {
    if (creatorMode_) return creatorDraw_ >= creatorGrabAt() ? creatorHeld_ : WeaponType::NONE;
    if (staffMuted()) return WeaponType::NONE;   // on the back: nothing in the hands
    auto weapon = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
    return weapon ? weapon->getWeaponType() : WeaponType::NONE;
}

// --- Enemies that think for themselves (docs/ENEMY_AI.md) ---------------
namespace {
float aiRand() { return (float) (rand() % 1000) / 1000.0f; }
}
// Seconds a waiting enemy holds back before it comes in for its turn.
float Simulation::urgeFor(EnemyBrain::Temper t) {
    switch (t) {
        case EnemyBrain::Temper::Brute: return 0.3f + 0.8f * aiRand();
        case EnemyBrain::Temper::Cautious: return 1.5f + 1.5f * aiRand();
        case EnemyBrain::Temper::Opportunist: return 1.8f + 2.0f * aiRand();
        default: return 2.5f + 2.0f * aiRand();
    }
}
float Simulation::feintChance(EnemyBrain::Temper t) {
    static const float k[] = {0.05f, 0.3f, 0.2f, 0.1f};
    return k[(int) t];
}

void Simulation::rollTemper(EnemyFighter& e) {
    using T = EnemyBrain::Temper;
    EnemyBrain& b = e.brain;
    b.rolled = true;
    if (e.monster.getName() == "Old Grey") { e.monster.debugToughen(0.8f); e.monster.scaleDamage(0.85f); }   // a captain, eased: the lunge is what's meant to hurt (tested: masher loses, parry-and-roll wins)
    if (isCollarMaster(e.monster)) e.monster.debugToughen(1.15f);   // the masher came within 2 HP of him (19 Dec); the parrier won with 88% left
    const bool first = e.monster.getName() == "Proctor Dunmore" || e.monster.getName() == "Old Grey";   // (the first bosses are tuned as they are: no skill; Old Grey has his lunge)
    b.iq = first ? 0.1f : EnemySkills::iq(e.monster, harder());
    b.skill = !first && aiRand() < (debugSkills_.load() ? 1.0f : EnemySkills::knows(e.monster)) ? EnemySkills::forRace(e.monster.getRace()) : 0;
    b.skillCool = 2.0f + 3.0f * aiRand();
    // Weights {brute, cautious, opportunist, coward} and pace, by race.
    float w[4] = {45, 25, 15, 15}, pace = 1.0f;
    switch (e.monster.getRace()) {
        case MonsterRace::LIZARD_MEN: case MonsterRace::BOG_LIZARD: w[0] = 15; w[1] = 30; w[2] = 50; w[3] = 5; pace = 1.15f; break;
        case MonsterRace::FROST_TROLL: w[0] = 80; w[1] = 20; w[2] = 0; w[3] = 0; pace = 0.85f; break;
        case MonsterRace::BOUDA: case MonsterRace::WEREWOLF: w[0] = 40; w[1] = 0; w[2] = 40; w[3] = 20; pace = 1.15f; break;
        case MonsterRace::KOBOLD: w[0] = 0; w[1] = 30; w[2] = 35; w[3] = 35; pace = 1.05f; break;
        // Wolves hunt as a pack: most circle for the flank, the rest press in; none run until they're hurt.
        case MonsterRace::WOLF: w[0] = 35; w[1] = 10; w[2] = 55; w[3] = 0; pace = 1.3f; break;
        case MonsterRace::FALLEN: w[0] = 20; w[1] = 40; w[2] = 40; w[3] = 0; break;
        default: break;
    }
    if (e.monster.getMonsterClass() >= MonsterClass::CAPTAIN) w[3] = 0;   // leaders don't run
    // Boss types [placeholder tuning] (claude/boss-types.md): the agile one flanks, quick and clever, and slips
    // roots; the caster keeps off at range behind its ward; the commander fights in among his pack.
    if (agileBoss(e.monster)) { w[0] = 10; w[1] = 0; w[2] = 90; w[3] = 0; pace = 1.35f; }
    if (casterBoss(e.monster)) { w[0] = 0; w[1] = 100; w[2] = 0; w[3] = 0; pace = 0.95f; }
    if (commanderBoss(e.monster)) { w[0] = 30; w[1] = 50; w[2] = 20; w[3] = 0; }
    if (e.monster.getName() == "Proctor Dunmore") { w[0] = 100; w[1] = w[2] = w[3] = 0; pace = proctorStage_ == 2 ? 1.25f : 0.8f; }   // straight at you; a heavy, slow (rolls get away)   // the first boss comes straight at you
    float sum = w[0] + w[1] + w[2] + w[3], r = aiRand() * sum;
    int t = 0;
    while (t < 3 && r >= w[t]) r -= w[t++];
    b.temper = (T) t;
    b.flanker = b.temper == T::Opportunist || (b.temper != T::Brute && aiRand() < 0.5f * b.iq);
    b.speedMul = pace * (0.88f + 0.27f * aiRand());
    float reach = kOrcAttackStart * e.size;
    static const float kReady[] = {0.9f, 2.2f, 1.8f, 3.0f}, kReact[] = {0.25f, 0.35f, 0.2f, 0.4f};
    b.ready = reach + kReady[t] + 0.5f * aiRand();
    if (agileBoss(e.monster)) { b.flanker = true; b.iq = std::max(b.iq, 0.8f); }
    if (casterBoss(e.monster)) b.ready = reach + 4.5f;   // keeps its distance (a lizard's skill and its ward do the work)
    b.react = kReact[t] * (0.8f + 0.4f * aiRand()) * (1.0f - 0.45f * b.iq);
    b.orbit = aiRand() < 0.5f ? -1.0f : 1.0f;
    b.orbitTimer = 1.0f + 3.0f * aiRand();
    b.wobble = 6.28f * aiRand();
    b.urge = urgeFor(b.temper) * 0.5f;
    b.roarTimer = 8.0f + 6.0f * aiRand();
    static const char* kNames[] = {"brute", "cautious", "opportunist", "coward"};
    aout << "AI: " << (t == 2 ? "an " : "a ") << kNames[t] << (b.flanker ? " (flanks)" : "") << ", pace " << b.speedMul << ", wits " << b.iq
         << (b.skill ? std::string(", knows ") + EnemySkills::def(b.skill).name : std::string()) << std::endl;
}

namespace {
bool bossFoe(const Monster& m) { return m.getMonsterClass() >= MonsterClass::CAPTAIN || EnemyCards::race(m.getRace()).boss; }
bool bossPresses(const Monster& m) { return bossFoe(m) && m.getHealth() <= kBossPressAt * m.getMaxHealth(); }
}

int Simulation::flaskMost() const { return kFlasks + (story_.hasFlag("beat_proctor") ? 1 : 0) + (player_ && player_->denFlask() ? 1 : 0); }
// The draught's strength: 40% of full health, +5% for each Thicker Draught brewed (claude/gathering-brewing.md).
float Simulation::flaskHeals() const { return kFlaskHeals + 0.05f * (float) (player_ ? player_->draughtTier() : 0); }

void Simulation::updatePlayItself(float dt) {
    const int level = debugPlay_.load();
    if ((playSay_ -= dt) <= 0.0f) {
        playSay_ = 5.0f;
        aout << "PLAY: at " << (int) playerPos_.x << "," << (int) playerPos_.z << " health " << player_->getHealthPercent() << "% potions " << flasks_ << " lesson "
             << (int) tutorial_.step << (currentMonster_ ? ", facing " + foeName(*currentMonster_) + " " + std::to_string((int) (100.0f * currentMonster_->getHealth() / std::max(1.0f, currentMonster_->getMaxHealth()))) + "%" : std::string(", nobody"))
             << ", " << story_.encounterId() << std::endl;
    }
    if (level >= 3) {
        std::string enc = story_.encounterId();
        if (enc != playEnc_ && !enc.empty()) { player_->heal(1.0f); aout << "PLAY: full health for " << enc << std::endl; }
        playEnc_ = enc;
    }
    if (playerDying_ || story_.busy()) return;
    const bool fight = currentMonster_ && !isMonsterDying_ && squadAlerted_;
    const auto step = tutorial_.step;
    const bool mash = level >= 3;   // 3: a button-masher - the lessons, then nothing but the attack button (Cameron: they should die)
    const bool parry = level == 2 || step == Tutorial::PARRY;
    if (debugAutoGuard_.load() && !parry) pcGuard_.store(false);
    debugAutoGuard_.store(parry);
    if (!fight) {
        float tx = 0.0f, tz = 0.0f;
        if (!autoTrack_.load() && (playWait_ -= dt) <= 0.0f && autoTrackTarget(tx, tz) && sqrtf((tx - playerPos_.x) * (tx - playerPos_.x) + (tz - playerPos_.z) * (tz - playerPos_.z)) > 2.6f) {
            playWait_ = 1.0f; setAutoTrack(true);
        }
        return;
    }
    if (autoTrack_.load()) { setAutoTrack(false); handleMove(0, 0); }
    if (!mash && flasks_ > 0 && player_->getHealthPercent() < 45 && !tutorial_.learning()) handleHeal();
    float close = 0.0f;   // the swing nearest landing on me
    for (const auto& t : threats_) {
        float d = sqrtf((t.pos.x - playerPos_.x) * (t.pos.x - playerPos_.x) + (t.pos.z - playerPos_.z) * (t.pos.z - playerPos_.z));
        if (t.windup >= 0.0f && d < t.reach + 0.4f) close = std::max(close, t.windup);
    }
    if (close < 0.3f) playDodged_ = false;
    // One who parries knows the red "!" (Threat::unparry): those they roll out of instead.
    if (level == 2 && !playDodged_)
        for (const auto& t : threats_) {
            float d = sqrtf((t.pos.x - playerPos_.x) * (t.pos.x - playerPos_.x) + (t.pos.z - playerPos_.z) * (t.pos.z - playerPos_.z));
            if (t.unparry && t.windup > 0.55f && d < t.reach + 2.5f) { playDodged_ = true; handleRoll(); return; }
        }
    if (close > 0.62f && !playDodged_) {   // a beginner sees two in five coming
        playDodged_ = true;
        if (step == Tutorial::DODGE) { handleDodge(); return; }
        if (step == Tutorial::ROLL) { handleRoll(); return; }
        if (!tutorial_.learning() && level < 2 && aiRand() < 0.4f) { if (aiRand() < 0.5f) handleDodge(); else handleRoll(); return; }
    }
    if (step == Tutorial::DODGE || step == Tutorial::ROLL || step == Tutorial::PARRY || drinkT_ >= 0.0f) return;
    // The Proctor's baton stuck: a player who knows steps round behind him (the test goes there at once, to check the crits).
    if (!mash && blowClock_ <= proctorStuckUntil_ && !playBehind_ && playerAnim_.oneShot != "roll" && !isDodgeClip(playerAnim_.oneShot)) {
        float a = enemyYawDeg_ * 3.14159265f / 180.0f;
        playerPos_.x = enemyPos_.x - sinf(a) * 1.3f; playerPos_.z = enemyPos_.z - cosf(a) * 1.3f;
        playerYawDeg_ = enemyYawDeg_;
        playBehind_ = true;
        aout << "PLAY: round behind the stuck Proctor" << std::endl;
    }
    if (blowClock_ > proctorStuckUntil_) playBehind_ = false;
    if ((playWait_ -= dt) > 0.0f) return;
    playWait_ = mash ? 0.2f + 0.1f * aiRand() : 0.75f + 0.3f * aiRand();
    if (step == Tutorial::MAGIC || (!mash && !tutorial_.learning() && story_.hasFlag("earth_magic") && aiRand() < 0.2f)) { handleSpell(0); return; }
    float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z, d = sqrtf(dx * dx + dz * dz);
    if (d > 6.0f) { playerYawDeg_ = yawDegFromDirection(dx, dz); }
    handleAttackHold(true); handleAttackHold(false); handleAttack(false, 120);
}

// Proctor Dunmore (Cameron, 18 Dec: "make him basically a heavy... a little bit of armor... able to be rooted").
std::string Simulation::bossHint(const Monster& m) const {
    if (isProctor(m)) {
        if (!proctorKnown_) return "Heavy.";
        return std::string("Heavy. Rolls get away from him. ") + (story_.hasFlag("proctor_back") ? "Behind him, when he's stuck." : "Something about his back...");
    }
    if (isCollarMaster(m)) return "Heavy. Keeps you at the end of his chain. Get inside it.";
    if (m.getName() == "Old Grey") return "Beast. Every third bite he lunges: dodge or roll it.";
    if (agileBoss(m)) return "Agile. Quick, and he goes for your side. Parry him; roots won't hold him.";
    if (commanderBoss(m)) return "Commander. He calls his pack in. Thin them, or cut through to him.";
    if (casterBoss(m)) return "Caster. Break his ward with its counter element, then close in.";
    return "";
}

// A boss's card line with its first-clear reward while it stands (claude/economy-guild-pitch.md).
std::string Simulation::bossCardLine(const Monster& m) const {
    std::string h = bossHint(m);
    if (bossFoe(m) && !m.getName().empty() && !story_.hasFlag("first_" + m.getName()))
        h += std::string(h.empty() ? "" : "  ") + "First clear pays triple.";
    return h;
}

void Simulation::proctorMeet(const Monster& m) {
    if (&m == proctor_) return;
    proctorKnown_ = story_.hasFlag("proctor_fought");
    if (!proctorKnown_) story_.setFlag("proctor_fought");
    proctor_ = &m; proctorStage_ = 1; proctorPlates_ = kProctorPlates; proctorWear_ = 0.0f;
    proctorStuckUntil_ = -1.0f; proctorHeldBack_ = false;
}

// A blow on him: his plates take a share of an ordinary one; heavy blows and an opened one land in full and crack them
// twice as fast. Returns what reaches him.
float Simulation::proctorBlow(Monster& m, float damage, bool heavy, bool opened) {
    if (proctorStage_ != 1 || proctorPlates_ <= 0 || damage <= 0.0f) return damage;
    const bool full = heavy || opened;
    if (!full) damage *= 1.0f - kPlateSoaks;
    proctorWear_ += kPlateWear * (full ? 2.0f : 1.0f) * damage / std::max(1.0f, m.getMaxHealth());
    static const char* kPlate[kProctorPlates] = {"His forearm plate", "A shoulder plate", "The other shoulder plate", "His breastplate"};
    while (proctorPlates_ > 0 && proctorWear_ >= 1.0f / kProctorPlates) {
        proctorWear_ -= 1.0f / kProctorPlates;
        proctorPlates_--;
        flashNotice(std::string(kPlate[kProctorPlates - 1 - proctorPlates_]) + " cracks and falls.");
        playSfxAt(SFX_IMPACT_BLUNT, enemyPos_, 1.0f);
        fx({FxEvent::SPELL_IMPACT, {enemyPos_.x, enemyPos_.y + 1.4f, enemyPos_.z}, {0, 0, 0}, Element::EARTH, 1});   // the plate bursts off
        aout << "COMBAT: a plate comes off the Proctor (" << proctorPlates_ << " left)" << std::endl;
    }
    return damage;
}

// Down the first time: what's left of his plates bursts off, he drinks, and he's up again, lighter and quicker.
void Simulation::proctorRises() {
    proctorStage_ = 2; proctorPlates_ = 0; proctorStuckUntil_ = -1.0f;
    currentMonster_->revive(kProctorSecond);
    currentMonster_->scaleDamage(0.7f);
    enemyBrain_.speedMul *= 1.5f;
    enemyBrain_.root = 0.0f;
    enemyBrain_.ai = EnemyAI::Recover;
    enemyBrain_.stun = enemyBrain_.timer = 2.2f;   // (the drink)
    enemyBrain_.strikeDone = true;
    flasks_ = std::min(flaskMost(), flasks_ + 1);
    flashNotice("He drinks something red, throws the bottle away, and gets up.");
    playSfx(SFX_SPELL);
    aout << "COMBAT: the Proctor gets up again - his second stage" << std::endl;
}

// Perfect dodge and perfect roll (Cameron, 18 Dec; the project's perfect-dodge notes): begun just before a blow that
// would have hit. Both give the stamina back and slow the moment. The dodge (you stay close) makes your next blow a
// critical; the roll (you get clear) buys a few seconds when a drink can't be knocked out of your hand.
void Simulation::perfectEvade(bool roll) {
    if (!player_ || evadePaid_ == evadeAt_) return;   // (one dodge through two blows at once is still one)
    evadePaid_ = evadeAt_;
    if (currentMonster_ && isProctor(*currentMonster_)) bossLessonDone(roll ? 3 : 2, true);
    player_->refundStamina(evadeCost_);
    slowMo_ = std::max(slowMo_, roll ? 0.5f : 0.7f);
    if (roll) { drinkSafeUntil_ = blowClock_ + 3.0f; flashNotice("Perfect roll. Time to drink."); }
    else { sureCritUntil_ = blowClock_ + 2.0f; flashNotice("Perfect dodge. Your next blow is a critical."); }
    player_->addSkillExperience("Luck", 4.0f);
    aout << "COMBAT: perfect " << (roll ? "roll" : "dodge") << std::endl;
}

// The healing potion: a moment to drink, then health back over a second or so. Getting hit, or rolling, stops the drink
// and the flask stays full; so it wants a gap in the enemy's swings.
void Simulation::updateFlasks(float dt) {
    if (healRequested_.exchange(false)) drinkWait_ = 0.35f;   // (pressed at the end of a swing: it waits for the hands)
    const int most = flaskMost();
    const float hp = player_->getHealth(), full = player_->getMaxHealth();
    if (debugAutoHeal_.load() && drinkT_ < 0.0f && healOver_ <= 0.0f && flasks_ > 0 && hp < 0.5f * full) drinkWait_ = 0.1f;
    if (outOfCombat_ > 4.0f || flasks_ > most) flasks_ = most;
    const std::string& now = playerAnim_.oneShot;
    const bool hands = !playerDying_ && now != "roll" && !isDodgeClip(now) && !isAttackClip(now);
    if (drinkT_ < 0.0f && drinkWait_ > 0.0f && !player_->isDead()) {
        drinkWait_ -= dt;
        if (flasks_ <= 0) { drinkWait_ = 0.0f; flashNotice("No potions left. They fill again when the fight is over."); }
        else if (hp >= full - 0.5f) drinkWait_ = 0.0f;
        else if (hands) { drinkWait_ = 0.0f; drinkT_ = 0.0f; drinkFrom_ = hp; playSfx(SFX_PICKUP); aout << "FLASK: drinking" << std::endl; }
    }
    if (drinkT_ >= 0.0f) {
        drinkT_ += dt;
        if ((hp < drinkFrom_ - 0.5f && blowClock_ > drinkSafeUntil_) || now == "roll" || isDodgeClip(now) || playerDying_) { drinkT_ = -1.0f; aout << "FLASK: stopped" << std::endl; }
        else if (drinkT_ >= kDrinkFor) {
            drinkT_ = -1.0f;
            flasks_--;
            if (!story_.hasFlag("drank_potion")) story_.setFlag("drank_potion");   // (the prompt's done its work: Lesson.cpp)
            healOver_ = kFlaskOver;
            activeDamageTexts_.push_back({-10.0f - flaskHeals() * full, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 1.2f, true, true});
            playSfx(SFX_SPELL);
            fx({FxEvent::CAST_BURST, {playerPos_.x, playerGroundedY_ + 1.0f, playerPos_.z}, {0, 1, 0}, Element::PLANT, 0});
            aout << "FLASK: down, " << flasks_ << " left" << std::endl;
        }
    }
    if (healOver_ > 0.0f && !playerDying_) {
        float step = std::min(dt, healOver_);
        healOver_ -= step;
        player_->healHealth(flaskHeals() * full * step / kFlaskOver);
    } else if (playerDying_) healOver_ = 0.0f;
    flasksShown_.store(std::clamp(flasks_, 0, 15) | most << 4 | (drinkT_ >= 0.0f ? 1 + (int) (14.0f * drinkT_ / kDrinkFor) : 0) << 8 | (story_.hasFlag("drank_potion") ? 1 << 12 : 0));
}

// Starts a swing: pick 0 by temperament (not the last one), 1 the quickest, 2 the heaviest.
bool Simulation::startEnemySwing(EnemyFighter& e, int pick) {
    // The shared moves, then each race's own (a rig carries only its race's - tools/races/build_enemy_moves.sh).
    static const char* kMoves[] = {"attack", "attack2", "attack3", "combo", "charged", "kick", "hook",
                                   "bash", "upslash", "reap", "triple", "slam", "leapslam", "sweep"};
    constexpr int kCount = 14, kFirstRacial = 7;
    // Taste by temperament {brute, cautious, opportunist, coward}.
    static const float kTaste[kCount][4] = {{3, 3, 2, 2}, {3, 2, 1, 1}, {2, 2, 2, 1}, {2, 2, 3, 1},
                                            {3, 1, 1, 0.5f}, {1.5f, 1, 2.5f, 1}, {0.5f, 2, 2, 3},
                                            {2, 1.5f, 1, 1}, {2, 1.5f, 2, 0.5f}, {2, 1, 1, 0.5f}, {2, 1, 2, 0.5f},
                                            {3, 1.5f, 1, 0.5f}, {2, 1, 2, 0.5f}, {1.5f, 1.5f, 3, 1.5f}};
    EnemyBrain& b = e.brain;
    b.casting = 0;
    if (pick == 3) {
        // The pounce: a running leap from range (the beast-men's own).
        if (!e.skel || !e.skel->hasClip("pounce")) return false;
        triggerOneShot(e.anim, e.skel, "pounce");
        b.strikeDone = false; b.hitIndex = 0; b.rmYaw = e.yawDeg; b.ai = EnemyAI::Attack;
        b.lastSwing = -1;
        aout << "AI: pounce" << std::endl;
        return true;
    }
    int n = 0, avail[kCount];
    for (int i = 0; i < kCount; i++) if (e.skel && e.skel->hasClip(kMoves[i])) avail[n++] = i;
    if (n == 0) return false;
    int chosen = avail[0];
    // Its skill: a blow that leaves something on you, its name over its head and its colour on the ground. Never a feint,
    // never a snatched blow at an opening: you always see it coming.
    const int force = debugSkills_.load();
    if (b.skill && !b.feint && pick != 1 && (force || (b.skillCool <= 0.0f && skillGap_ <= 0.0f && aiRand() < 0.45f + 0.4f * b.iq))) {
        static const char* kWith[EnemySkills::COUNT][4] = {{}, {"upslash", "charged", "attack2", "attack"}, {"attack3", "charged", "attack2", "attack"},
            {"slam", "leapslam", "charged", "attack2"}, {"reap", "charged", "attack2", "attack"}, {"attack3", "upslash", "attack2", "attack"}};
        for (const char* c : kWith[b.skill]) {
            if (!c || !e.skel->hasClip(c)) continue;
            chosen = (int) (std::find_if(kMoves, kMoves + kCount, [&](const char* m) { return std::string(m) == c; }) - kMoves);
            b.casting = b.skill;
            b.skillCool = 13.0f - 5.0f * b.iq + 3.0f * aiRand();
            skillGap_ = 4.0f - 1.5f * b.iq;
            activeDamageTexts_.push_back({-6.0f - 0.1f * (float) b.skill, {e.pos.x, e.pos.y + 2.7f * e.size, e.pos.z}, 1.3f, true, true});
            playSfxAt(SFX_SPELL, e.pos, 0.7f);
            aout << "AI: " << foeName(e.monster) << " winds up " << EnemySkills::def(b.skill).name << " (rated " << EnemySkills::rating(e.monster)
                 << ", your guard " << guardRating() << ") with " << c << std::endl;
            break;
        }
    }
    // The other races' blows (SkeletalModel::learn) are for the clever.
    const float tricks = std::clamp((b.iq - 0.2f) / 0.5f, 0.0f, 1.0f);
    if (pick != 0 && tricks < 0.5f) {
        int own = 0;
        for (int i = 0; i < n; i++) if (!e.skel->learned(kMoves[avail[i]])) avail[own++] = avail[i];
        if (own) n = own;
    }
    if (b.casting) {
    } else if (pick == 0) {
        float w[kCount], sum = 0.0f;
        for (int k = 0; k < n; k++) {
            int i = avail[k];
            w[k] = kTaste[i][(int) b.temper] * (i >= kFirstRacial ? 1.5f : 1.0f);   // a race's own moves show
            if (e.skel->learned(kMoves[i])) w[k] *= isProctor(e.monster) && (i == 4 || i == 11) && proctorStage_ != 2 ? 1.0f : 0.6f * tricks;   // (his heavies: the charged overhead, the slam)
            if (i == b.lastSwing && n > 1) w[k] = 0.0f;
            if (b.lunge && (i == 3 || i == 5)) w[k] *= 2.0f;               // the travelling ones carry a lunge
            if (bossPresses(e.monster) && enemyMove(e.skel, kMoves[i]).damage >= kBossHeavy) w[k] *= 2.0f;   // a boss, half spent
            if (playerRead_.blocking && (i == 5 || i == 4 || i == 7 || i == 13)) w[k] *= i == 5 || i == 4 ? 2.5f + 3.0f * b.iq : 1.0f + 3.0f * b.iq;   // a kick or a charged blow at a raised guard
            sum += w[k];
        }
        float r = aiRand() * sum;
        for (int k = 0; k < n; k++) { if (r < w[k] || k == n - 1) { chosen = avail[k]; break; } r -= w[k]; }
    } else if (pick == 1) {
        // An opening: one of its two quickest blows (so it isn't always the same one).
        std::sort(avail, avail + n, [&](int x, int y) { return enemyMove(e.skel, kMoves[x]).hits[0] < enemyMove(e.skel, kMoves[y]).hits[0]; });
        chosen = avail[n > 1 && (aiRand() < 0.5f || avail[0] == b.lastSwing) ? 1 : 0];
    } else {
        float best = -1.0f;
        for (int k = 0; k < n; k++) {
            float v = enemyMove(e.skel, kMoves[avail[k]]).damage;
            if (v > best) { best = v; chosen = avail[k]; }
        }
    }
    // Old Grey: every third swing his lunging bite, wound up slower so it can be seen and dodged.
    if (e.monster.getName() == "Old Grey" && pick == 0 && !b.casting) {
        int at = -1;
        for (int k = 0; k < n; k++) if (std::string(kMoves[avail[k]]) == "attack2") at = avail[k];
        if (at >= 0 && (++greySwings_ % 3 == 0) && blowClock_ - greyLungeAt_ >= kGreyLungeGap) { chosen = at; greyLungeAt_ = blowClock_; }
        else if (at >= 0 && chosen == at && n > 1) for (int k = 0; k < n; k++) if (avail[k] != at) { chosen = avail[k]; break; }
    }
    // The Proctor's lessons: every other swing is the next one's kind, plain ones between.
    if (isProctor(e.monster)) {
        bossLessonSwing_ = 0;
        if (pick == 0 && !b.casting && bossLessonsPending() && proctorSwings_++ % 2 == 1) {
            int want = !story_.hasFlag("pl_parry") ? 1 : !story_.hasFlag("pl_dodge") ? 2 : 3;
            const char* clip = want == 1 ? "attack" : want == 2 ? "kick" : "charged";
            for (int k = 0; k < n; k++) if (std::string(kMoves[avail[k]]) == clip) { chosen = avail[k]; bossLessonSwing_ = want; }
        }
    }
    b.lastSwing = chosen;
    triggerOneShot(e.anim, e.skel, kMoves[chosen]);
    if (greyLunge(e.monster, kMoves[chosen])) { e.anim.oneShotRate = 0.6f; aout << "AI: Old Grey gathers for his lunge" << std::endl; }
    // Now and then a cry as it comes in (a heavy move always).
    if (chosen >= 4 || rand() % 3 == 0) if (int cry = raceCry(e.monster.getRace(), false); cry >= 0) playSfxAt(cry, e.pos, 0.8f);
    b.strikeDone = false;
    b.hitIndex = 0;
    b.rmYaw = e.yawDeg;
    b.ai = EnemyAI::Attack;
    if (chosen >= 3) aout << "AI: " << kMoves[chosen] << std::endl;
    return true;
}

const Simulation::EnemyMoveInfo& Simulation::enemyMove(const SkeletalModel* skel, const std::string& clip) {
    static std::map<std::pair<const SkeletalModel*, std::string>, EnemyMoveInfo> cache;
    auto key = std::make_pair(skel, clip);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    EnemyMoveInfo m;
    const char* limb = "RightHand";
    int want = 1;
    if (clip == "combo") { want = 2; m.damage = 0.7f; m.shove = 1.5f; }
    else if (clip == "charged") { m.damage = 1.7f; m.shove = 5.5f; m.reach = 1.1f; }
    else if (clip == "kick") { limb = "RightFoot"; m.damage = 0.5f; m.shove = 8.0f; m.reach = 0.9f; m.kick = true; }
    else if (clip == "hook") { limb = "LeftHand"; m.damage = 0.5f; m.reach = 0.8f; m.shove = 1.0f; }
    else if (clip == "attack2") { m.damage = 1.2f; m.shove = 3.5f; }
    else if (clip == "bash") { limb = "LeftHand"; m.damage = 0.6f; m.shove = 6.0f; m.kick = true; }
    else if (clip == "upslash") { m.damage = 1.3f; m.shove = 3.0f; }
    else if (clip == "reap") { want = 2; m.damage = 0.9f; m.reach = 1.25f; m.shove = 3.0f; }
    else if (clip == "triple") { want = 3; m.damage = 0.55f; m.shove = 1.2f; }
    else if (clip == "slam") { m.damage = 2.0f; m.reach = 1.2f; m.shove = 7.0f; m.aoe = true; }
    else if (clip == "leapslam") { m.damage = 1.6f; m.reach = 1.1f; m.shove = 6.0f; m.aoe = true; }
    else if (clip == "sweep") { limb = "RightFoot"; m.damage = 0.6f; m.shove = 4.0f; m.kick = true; }
    else if (clip == "pounce") { limb = nullptr; m.damage = 1.3f; m.shove = 5.0f; m.reach = 1.1f; }
    float dur = skel ? skel->clipDuration(clip) : 0.0f;
    m.hits[0] = dur > 0.0f ? dur * kOrcImpactFraction : 0.5f;
    if (!limb) m.hits[0] = dur * 0.8f;   // the pounce lands as it comes down
    int j = skel && limb ? skel->jointIndex(limb) : -1;
    if (skel && limb && j < 0) j = skel->jointIndex("Head");   // a beast bites (the wolf has no hands)
    if (skel && j >= 0 && dur > 0.2f) {
        // The blow lands where the limb moves fastest (Meshy's clips have no events).
        constexpr float kStep = 1.0f / 30.0f;
        std::vector<float> skin, speed;
        std::vector<Vector3> origins;
        Vector3 prev{0, 0, 0};
        for (float t = 0.0f; t <= dur; t += kStep) {
            skel->poseSkinMatrices(clip, t, "", 0.0f, 0.0f, skin, &origins);
            Vector3 p = j < (int) origins.size() ? origins[j] : Vector3{0, 0, 0};
            float dx = p.x - prev.x, dy = p.y - prev.y, dz = p.z - prev.z;
            speed.push_back(t > 0.0f ? sqrtf(dx * dx + dy * dy + dz * dz) : 0.0f);
            prev = p;
        }
        std::vector<int> found;
        for (int k = 0; k < want; k++) {
            int best = -1;
            for (int i = 3; i + 1 < (int) speed.size(); i++) {
                bool apart = true;
                for (int f : found) if (std::abs(i - f) < 9) apart = false;
                if (apart && (best < 0 || speed[i] > speed[best])) best = i;
            }
            if (best >= 0) found.push_back(best);
        }
        std::sort(found.begin(), found.end());
        if (!found.empty()) {
            m.nHits = (int) found.size();
            for (int k = 0; k < m.nHits; k++) m.hits[k] = found[k] * kStep;
        }
    }
    aout << "AI: move " << clip << " lands at " << m.hits[0] << (m.nHits > 1 ? ", " + std::to_string(m.hits[1]) : "")
         << (m.nHits > 2 ? ", " + std::to_string(m.hits[2]) : "") << " of " << dur << " s" << std::endl;
    return cache[key] = m;
}

const Simulation::LocoClip& Simulation::locoClip(const SkeletalModel* skel, const std::string& clip) {
    static std::map<std::pair<const SkeletalModel*, std::string>, LocoClip> cache;
    auto key = std::make_pair(skel, clip);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    LocoClip l;
    float dur = skel && skel->hasClip(clip) ? skel->clipDuration(clip) : 0.0f;
    if (dur > 0.0f && skel->hasRootMotion(clip)) {
        Vector3 m = skel->rootMotion(clip, dur);
        float len = sqrtf(m.x * m.x + m.z * m.z);
        if (len > 1e-4f) { l.x = m.x / len; l.z = m.z / len; l.speed = len * skel->normScale() / dur; }
    }
    return cache[key] = l;
}

int Simulation::enemyGuard(const CharacterAnimState& a) {
    if ((a.oneShot == "dodge" && a.oneShotTime < 0.85f) || (a.oneShot == "roll" && a.oneShotTime < 0.9f)) return 1;
    if (a.oneShot == "block" && a.oneShotTime < 0.95f) return 2;
    return 0;
}

Simulation::PlayerRead Simulation::readPlayer() {
    PlayerRead r;
    if (!player_) return r;
    r.blocking = blockActive() || guardUp_;
    r.drinking = drinkT_ >= 0.0f;
    r.rolling = playerAnim_.oneShot == "roll" && currentPlayerSkeletal() && playerAnim_.oneShotTime < currentPlayerSkeletal()->clipDuration("roll") * 0.5f;
    const SkeletalModel* skel = currentPlayerSkeletal();
    const std::string& c = playerAnim_.oneShot;
    if (skel && !c.empty() && currentMove_ >= 0 && skel->hasClip(c)) {
        float open = -1.0f, close = -1.0f;
        bool heavy = strikeHeavy_;
        for (const auto& ev : skel->clipEvents(c)) {
            if (ev.first == "hit_open" && open < 0.0f) open = ev.second;
            else if (ev.first == "hit_close") close = ev.second;
            else if (ev.first == "knockback") heavy = true;
        }
        float dur = skel->clipDuration(c), t = playerAnim_.oneShotTime;
        if (open < 0.0f || close < open) { open = dur * 0.4f; close = dur * 0.6f; }
        r.windingHeavy = heavy && t < open;
        r.winding = t < open;
        r.open = t > close + 0.05f;   // the swing is spent: its recovery
        if (c != readClip_ || t < readT_ - 0.05f) ++swingCounter_;
    }
    readClip_ = c;
    readT_ = playerAnim_.oneShotTime;
    r.swing = swingCounter_;
    if (player_->getStaminaPercent() < 12) r.open = true;
    return r;
}

void Simulation::updateEnemyBrain(EnemyFighter& e, float deltaTime, bool& parryOpen) {
    EnemyBrain& brain = e.brain;
    // Whoever is nearest: the player, or an ally standing (a territory battle).
    Vector3 tgt = playerPos_;
    Ally* foe = nullptr;
    if (!allies_.empty()) {
        float best = (playerPos_.x - e.pos.x) * (playerPos_.x - e.pos.x) + (playerPos_.z - e.pos.z) * (playerPos_.z - e.pos.z);
        for (auto& a : allies_) {
            if (a.down()) continue;
            float d = (a.pos.x - e.pos.x) * (a.pos.x - e.pos.x) + (a.pos.z - e.pos.z) * (a.pos.z - e.pos.z);
            if (d < best) { best = d; foe = &a; tgt = a.pos; }
        }
    }
    float dx = tgt.x - e.pos.x, dz = tgt.z - e.pos.z;
    float dist = sqrtf(dx * dx + dz * dz);
    float toPlayerYaw = yawDegFromDirection(dx, dz);
    float reach = kOrcAttackStart * e.size;
    bool reacting = e.anim.oneShot == "hit";
    brain.disarmed = std::max(0.0f, brain.disarmed - deltaTime);
    brain.wardFlare = std::max(0.0f, brain.wardFlare - deltaTime * 2.5f);
    if (!brain.wardRaised && squadAlerted_ && !e.monster.isDead()) enemyRaisesWard(e);
    if (squadAlerted_ && !e.monster.isDead()) bossTypeTick(e, deltaTime);
    brain.guardDown = std::max(0.0f, brain.guardDown - deltaTime);
    brain.slow = std::max(0.0f, brain.slow - deltaTime);    // hidden magic (HiddenMagic.h)
    brain.root = std::max(0.0f, brain.root - deltaTime);
    brain.blind = std::max(0.0f, brain.blind - deltaTime);
    if (reacting && brain.ai == EnemyAI::Attack) {
        // A hit interrupts the swing: no damage from it.
        brain.strikeDone = true;
        brain.ai = EnemyAI::Recover;
        brain.timer = 0.4f;
    }
    if (brain.reel.holds()) {
        // Staggered, knocked back or thrown (cinematic combat B): it can't act until it's over.
        brain.strikeDone = true;
        brain.ai = EnemyAI::Recover;
        brain.timer = std::max(brain.timer, 0.3f);
        brain.vel = {0, 0, 0};
        return;
    }
    if (!brain.rolled) rollTemper(e);
    // Berserk (docs/ENEMY_ROLES.md): a werewolf or a Frenzied enemy badly hurt roars once, then
    // comes on faster and never backs off.
    bool rage = e.monster.raging();
    if (rage && !brain.raged && !reacting && brain.ai != EnemyAI::Attack) {
        brain.raged = true;
        triggerOneShot(e.anim, e.skel, "taunt");
        brain.ai = EnemyAI::Notice;
        brain.move = EnemyBrain::Move::Engage;
        float dd = sqrtf((playerPos_.x - e.pos.x) * (playerPos_.x - e.pos.x) + (playerPos_.z - e.pos.z) * (playerPos_.z - e.pos.z));
        if (dd < 12.0f) camShake_ = std::max(camShake_, 0.35f);
        aout << "AI: berserk" << std::endl;
    }
    const bool press = bossPresses(e.monster);
    if (press && !rage && !brain.raged && !reacting && brain.ai != EnemyAI::Attack && brain.stun <= 0.0f) {   // a boss's second half
        brain.raged = true;
        triggerOneShot(e.anim, e.skel, "taunt");
        brain.ai = EnemyAI::Notice;
        brain.move = EnemyBrain::Move::Engage;
        camShake_ = std::max(camShake_, 0.35f);
        aout << "AI: " << foeName(e.monster) << " presses harder" << std::endl;
    }
    if (rage) { brain.retreat = 0.0f; if (brain.move == EnemyBrain::Move::Retreat) brain.move = EnemyBrain::Move::Engage; }
    float pace = (e.monster.has(AFFIX_SWIFT) ? 1.3f : 1.0f) * (rage ? 1.35f : 1.0f);
    const float iq = brain.iq;
    brain.skillCool = std::max(0.0f, brain.skillCool - deltaTime);
    float gapMul = (1.0f - 0.35f * iq) * (e.monster.has(AFFIX_SWIFT) ? 0.75f : 1.0f) * (rage ? 0.6f : press ? 0.75f : 1.0f);
    {
        // Hurt: the wary back off after a couple of blows, a coward after one.
        float hp = e.monster.getHealth();
        brain.hurtTimer = std::max(0.0f, brain.hurtTimer - deltaTime);
        brain.retreat = std::max(0.0f, brain.retreat - deltaTime);
        if (brain.lastHp >= 0.0f && hp < brain.lastHp - 0.01f) {
            brain.hurtCount = brain.hurtTimer > 0.0f ? brain.hurtCount + 1 : 1;
            brain.hurtTimer = 1.5f;
            if (!foe && ((brain.temper == EnemyBrain::Temper::Cautious && brain.hurtCount >= 2) ||
                         brain.temper == EnemyBrain::Temper::Coward)) {
                brain.retreat = std::max(brain.retreat, brain.temper == EnemyBrain::Temper::Coward ? 1.2f : 0.8f);
                brain.move = EnemyBrain::Move::Retreat;
                brain.punish = false;
            }
        }
        brain.lastHp = hp;
    }
    if (e.skel && !e.anim.oneShot.empty() && e.skel->hasRootMotion(e.anim.oneShot)) {
        // A travelling move: it goes where the clip's steps take it, turned to the
        // way it faced when the move began - but never on into its target.
        const std::string& c = e.anim.oneShot;
        if (brain.rmClip != c || e.anim.oneShotTime < brain.rmT) { brain.rmClip = c; brain.rmPrev = e.skel->rootMotion(c, e.anim.oneShotTime); }
        brain.rmT = e.anim.oneShotTime;
        Vector3 m = e.skel->rootMotion(c, e.anim.oneShotTime);
        float mx = m.x - brain.rmPrev.x, mz = m.z - brain.rmPrev.z;
        brain.rmPrev = m;
        float yr = brain.rmYaw * (3.14159265f / 180.0f), cy = cosf(yr), sy = sinf(yr);
        float k = e.skel->normScale() * e.drawScale;
        float wx = (cy * mx + sy * mz) * k, wz = (-sy * mx + cy * mz) * k;
        if (!(dist < reach * 0.6f && wx * dx + wz * dz > 0.0f)) { e.pos.x += wx; e.pos.z += wz; }
    } else {
        brain.rmClip.clear();
    }
    brain.defendCool = std::max(0.0f, brain.defendCool - deltaTime);
    brain.pounceCool = std::max(0.0f, brain.pounceCool - deltaTime);
    if (!foe && playerRead_.winding && playerRead_.swing != brain.seenSwing && e.anim.oneShot.empty() &&
        (brain.ai == EnemyAI::Chase || brain.ai == EnemyAI::Recover)) {
        // The player swings at it: it may sidestep, roll aside or take it on its weapon.
        brain.seenSwing = playerRead_.swing;
        float py = playerYawDeg_ * (3.14159265f / 180.0f);
        float facedBy = dist > 0.001f ? -(sinf(py) * dx + cosf(py) * dz) / dist : 1.0f;
        if (dist < 3.6f && facedBy > 0.3f && brain.defendCool <= 0.0f && !brain.opened) {
            // {block, dodge, roll} by temperament; leaders are better at it.
            static const float kDefend[4][3] = {{0.08f, 0.0f, 0.0f}, {0.15f, 0.08f, 0.02f}, {0.03f, 0.12f, 0.08f}, {0.02f, 0.1f, 0.1f}};
            const float* c = kDefend[(int) brain.temper];
            float boost = (e.monster.getMonsterClass() >= MonsterClass::ELITE ? 1.5f : 1.0f) * (1.0f + 1.2f * iq);
            float r = aiRand();
            const char* how = r < c[0] * boost ? "block" : r < (c[0] + c[1]) * boost ? "dodge" : r < (c[0] + c[1] + c[2]) * boost ? "roll" : nullptr;
            if (how && e.skel && e.skel->hasClip(how)) {
                triggerOneShot(e.anim, e.skel, how);
                brain.ai = EnemyAI::Recover;
                brain.timer = e.skel->clipDuration(how) * 0.85f;
                brain.defendCool = 3.5f - 1.5f * iq;
                brain.rmYaw = toPlayerYaw + (aiRand() < 0.5f ? 90.0f : -90.0f);   // a roll goes aside
                aout << "AI: " << how << "s the player's swing" << std::endl;
            }
        }
    }
    switch (brain.ai) {
        case EnemyAI::Idle:
            if (dist < kOrcNoticeRange * (player_ ? player_->perks().noticeMult() : 1.0f)) squadAlerted_ = true;   // Sneak
            if (!squadAlerted_) break;
            if (e.leader) {
                brain.ai = EnemyAI::Notice;
                triggerOneShot(e.anim, e.skel, "taunt");
                rush_ = 2.5f;
            } else {
                brain.ai = EnemyAI::Recover;
                brain.timer = (rand() % 100) / 100.0f * kJoinFightMaxDelay
                              + (player_ && player_->perks().has(UtilityPerks::SNK_UNNOTICED) ? 1.0f : 0.0f);   // Sneak's Unnoticed
            }
            break;
        case EnemyAI::Notice:
            e.yawDeg = turnToward(e.yawDeg, toPlayerYaw, kOrcTurnRateDegPerSec * deltaTime);
            if (e.anim.oneShot.empty()) brain.ai = EnemyAI::Chase;
            break;
        case EnemyAI::Chase: {
            // On its feet in the fight (docs/ENEMY_AI.md): it waits its turn circling
            // at its own distance, closes to strike when its urge or an opening comes,
            // and backs off when hurt or when a heavy blow is coming.
            using Move = EnemyBrain::Move;
            using Temper = EnemyBrain::Temper;
            brain.shootCool = std::max(0.0f, brain.shootCool - deltaTime);
            if (e.anim.oneShot == "shoot") {
                // Drawing: it turns to the player, and looses at the release.
                e.yawDeg = turnToward(e.yawDeg, toPlayerYaw, kOrcTurnRateDegPerSec * 0.8f * deltaTime);
                float rel = e.skel ? e.skel->clipDuration("shoot") * 0.62f : 0.6f;
                if (!brain.loosed && e.anim.oneShotTime >= rel) {
                    brain.loosed = true;
                    float yr = e.yawDeg * 0.0174533f;
                    Vector3 from{e.pos.x + sinf(yr) * 0.6f, e.pos.y + 1.5f * e.size, e.pos.z + cosf(yr) * 0.6f};
                    Vector3 to{playerPos_.x, playerPos_.y + 1.2f, playerPos_.z};
                    float ax = to.x - from.x, ay = to.y - from.y, az = to.z - from.z, al = sqrtf(ax * ax + ay * ay + az * az);
                    if (al > 0.1f) {
                        auto atk = CombatSystem::calculateMonsterAttack(e.monster, *player_);
                        const float speed = 24.0f;
                        enemyArrows_.push_back({from, {ax / al * speed, ay / al * speed, az / al * speed}, atk.damage * 0.8f, 1.5f,
                                                foeName(e.monster), EnemyCards::race(e.monster.getRace()).name, e.monster.getLevel(), &e.monster});
                        aout << "AI: an archer looses" << std::endl;
                    }
                }
            }
            if (reacting || !e.anim.oneShot.empty()) { brain.vel = {0, 0, 0}; break; }
            if (e.monster.archer() && !foe && !rage && brain.move != Move::Engage && brain.shootCool <= 0.0f && dist > 4.0f &&
                dist < 20.0f && e.skel && e.skel->hasClip("shoot")) {
                float aimOff = std::fabs(std::fmod(toPlayerYaw - e.yawDeg + 540.0f, 360.0f) - 180.0f);
                if (aimOff < 25.0f) {
                    triggerOneShot(e.anim, e.skel, "shoot");
                    brain.loosed = false;
                    brain.shootCool = 2.6f + 1.4f * aiRand();
                    brain.vel = {0, 0, 0};
                    break;
                }
            }
            if (e.leader && !foe && crowd_.size() >= 3 && (brain.roarTimer -= deltaTime) <= 0.0f && dist > reach * 1.3f) {
                // The war cry: every one of them comes in together for a few seconds.
                brain.roarTimer = 10.0f + 6.0f * aiRand();
                triggerOneShot(e.anim, e.skel, "taunt");
                brain.ai = EnemyAI::Notice;
                rush_ = 3.0f;
                aout << "AI: war cry - they all come in" << std::endl;
                break;
            }
            float ux = dist > 0.001f ? dx / dist : 0.0f, uz = dist > 0.001f ? dz / dist : 1.0f;
            float py = playerYawDeg_ * (3.14159265f / 180.0f);
            // How squarely the player faces it (1 = straight at it).
            float faced = dist > 0.001f ? -(sinf(py) * ux + cosf(py) * uz) : 0.0f;
            if ((brain.think -= deltaTime) <= 0.0f) {
                float thought = brain.react * (0.7f + 0.6f * aiRand());
                brain.think = thought;
                if (brain.retreat > 0.0f) brain.move = Move::Retreat;
                else if (brain.move == Move::Retreat) { brain.move = Move::Hold; brain.urge = urgeFor(brain.temper) * (1.0f - 0.4f * iq); }
                if (brain.move != Move::Retreat) {
                    float hpShare = e.monster.getHealth() / std::max(1.0f, e.monster.getMaxHealth());
                    if (e.monster.archer() && !foe && !rage) {
                        // An archer keeps its distance: it backs off when the player comes close and
                        // only fights hand to hand when cornered (docs/ENEMY_ROLES.md).
                        brain.ready = std::max(brain.ready, 9.0f);
                        if (dist < 3.0f) brain.move = Move::Engage;   // cornered (a wall at its back): it fights
                        else if (dist < 6.0f && brain.retreat <= 0.0f) { brain.retreat = 1.4f; brain.move = Move::Retreat; }
                        else brain.move = Move::Hold;
                    } else if (foe) {
                        brain.move = Move::Engage;   // a soldier of the band: straight at them
                    } else if (playerRead_.windingHeavy && dist < reach * 1.7f && faced > 0.5f && brain.temper != Temper::Brute && !rage) {
                        brain.retreat = 0.7f; brain.move = Move::Retreat; brain.punish = false;
                    } else if (brain.temper == Temper::Coward && !brain.fledOnce && hpShare < 0.4f && !rage) {
                        brain.fledOnce = true; brain.retreat = 2.5f; brain.move = Move::Retreat; brain.punish = false;
                        aout << "AI: a coward flees, badly hurt" << std::endl;
                    } else if (brain.move == Move::Hold) {
                        brain.urge -= thought;
                        int cap = rush_ > 0.0f || rage ? 99 : iq > 0.6f ? 4 : 3;   // (2, and 3 for brutes, before 17 Dec)
                        bool opening = playerRead_.open && dist < reach + 3.0f && brain.temper != Temper::Coward &&
                                       (brain.temper == Temper::Opportunist || aiRand() < 0.3f + 0.5f * iq);
                        // A potion at the lips, seen from a few strides off: the cleverer, the surer it comes.
                        bool potion = playerRead_.drinking && dist < reach + 6.0f && aiRand() < 0.1f + 0.9f * iq;
                        if (potion && !opening) aout << "AI: comes for the potion" << std::endl;
                        opening = opening || potion;
                        if (opening || ((brain.urge <= 0.0f || rush_ > 0.0f) && attackers_ < cap)) {
                            brain.move = Move::Engage;
                            brain.punish = opening;
                            ++attackers_;
                            static const float kLunge[] = {0.5f, 0.25f, 0.4f, 0.1f};
                            brain.lunge = aiRand() < kLunge[(int) brain.temper];
                            static const char* kT[] = {"brute", "cautious", "opportunist", "coward"};
                            aout << "AI: " << kT[(int) brain.temper] << " comes in from the "
                                 << (faced > 0.5f ? "front" : faced > -0.5f ? "side" : "back") << std::endl;
                        }
                    }
                }
            }
            // Where it wants to be.
            float bx = -ux, bz = -uz;   // the way from its target to it
            Vector3 want;
            float speed;
            if (brain.move == Move::Engage) {
                want = {tgt.x + bx * reach * 0.85f, 0.0f, tgt.z + bz * reach * 0.85f};
                speed = dist > 6.0f ? kOrcRunSpeed : kOrcWalkSpeed * 1.6f;
            } else {
                brain.wobble += deltaTime * (0.8f + 0.3f * brain.speedMul);
                float r = brain.move == Move::Retreat ? brain.ready + 2.5f : brain.ready + 0.5f * sinf(brain.wobble);
                if ((brain.orbitTimer -= deltaTime) <= 0.0f) {
                    brain.orbitTimer = 2.5f + 3.0f * aiRand();
                    if (aiRand() < 0.45f) brain.orbit = -brain.orbit;
                }
                float ang = atan2f(bx, bz);
                float ahead = 0.35f * brain.orbit;   // radians round the ring it means to drift
                speed = kOrcWalkSpeed * 0.9f;
                if (brain.flanker && !foe && brain.move == Move::Hold) {
                    // The sly ones work round to the player's side or back.
                    float behind = atan2f(-sinf(py), -cosf(py)) + 0.6f * brain.orbit;
                    float delta = std::fmod(behind - ang + 9.42477796f, 6.28318531f) - 3.14159265f;
                    ahead = std::clamp(delta, -1.0f, 1.0f);
                    if (fabsf(delta) > 1.0f) speed = kOrcRunSpeed * 0.8f;
                } else if (!foe) {
                    // The rest keep in front of the player (within ~70 degrees of
                    // where they face), turning back at the edge of that arc.
                    float front = atan2f(sinf(py), cosf(py));
                    float off = std::fmod(ang - front + 9.42477796f, 6.28318531f) - 3.14159265f;
                    if (fabsf(off) > 1.2f) {
                        ahead = std::clamp(-off * 0.8f, -1.0f, 1.0f);
                        brain.orbit = off > 0.0f ? -1.0f : 1.0f;
                        if (fabsf(off) > 1.9f) speed = kOrcRunSpeed * 0.7f;
                    } else if (off * brain.orbit > 0.9f) {
                        brain.orbit = -brain.orbit;   // the edge of the arc: back the other way
                        ahead = 0.35f * brain.orbit;
                    }
                }
                ang += ahead;
                want = {tgt.x + sinf(ang) * r, 0.0f, tgt.z + cosf(ang) * r};
                // Spread out: no two wait in the same spot.
                for (const Vector3& o : crowd_) {
                    float ox = e.pos.x - o.x, oz = e.pos.z - o.z, od = sqrtf(ox * ox + oz * oz);
                    if (od < 0.01f || od > 2.4f) continue;
                    want.x += ox / od * (2.4f - od) * 1.2f;
                    want.z += oz / od * (2.4f - od) * 1.2f;
                }
            }
            float wx = want.x - e.pos.x, wz = want.z - e.pos.z, wd = sqrtf(wx * wx + wz * wz);
            float sp = wd < 0.15f ? 0.0f : std::min(speed * brain.speedMul * pace * brain.hexPace(), wd * 2.0f);
            float mx = wd > 0.001f ? wx / wd : 0.0f, mz = wd > 0.001f ? wz / wd : 0.0f;
            // Going round solid things (a fire pit, a boulder, a silo): a few
            // times a second it feels a step ahead; if something would push
            // it back, it tries further round each way until a way is clear,
            // and keeps to that side while it goes round.
            if (sp > 0.0f && (brain.watch += deltaTime) >= 0.25f) {
                brain.watch = 0.0f;
                auto blocked = [&](float ax, float az) {
                    Vector3 p{e.pos.x + ax * 1.3f, 0.0f, e.pos.z + az * 1.3f}, q = p;
                    solidsCollide(q, 0.6f);
                    siloCollide(q, 0.6f);
                    float qx = q.x - p.x, qz = q.z - p.z;
                    return qx * qx + qz * qz > 0.02f;
                };
                float steer = 0.0f;
                if (blocked(mx, mz)) {
                    bool found = false;
                    for (int k = 1; k <= 5 && !found; ++k)
                        for (int side : {brain.detourSide, -brain.detourSide}) {
                            float a = 0.5236f * (float) k * (float) side;   // 30 degrees a try
                            float rx = mx * cosf(a) - mz * sinf(a), rz = mx * sinf(a) + mz * cosf(a);
                            if (!blocked(rx, rz)) { steer = a; brain.detourSide = side; found = true; break; }
                        }
                }
                brain.detour = steer;
            }
            if (brain.detour != 0.0f) {
                float c = cosf(brain.detour), sn = sinf(brain.detour);
                float rx = mx * c - mz * sn, rz = mx * sn + mz * c;
                mx = rx; mz = rz;
            }
            // Eases into its new pace instead of snapping to it.
            float ease = std::min(1.0f, deltaTime * 5.0f);
            brain.vel.x += (mx * sp - brain.vel.x) * ease;
            brain.vel.z += (mz * sp - brain.vel.z) * ease;
            e.pos.x += brain.vel.x * deltaTime;
            e.pos.z += brain.vel.z * deltaTime;
            // Faces its target; walking round it turns partly into the way it goes,
            // and it steps back facing it.
            float v = sqrtf(brain.vel.x * brain.vel.x + brain.vel.z * brain.vel.z);
            e.moving = v > 0.3f;
            e.running = v > kOrcWalkSpeed * 1.7f;
            float faceYaw = toPlayerYaw;
            brain.backing = false;
            e.anim.walkClip = "walk";
            if (e.moving) {
                float along = (brain.vel.x * ux + brain.vel.z * uz) / v;
                float travelYaw = yawDegFromDirection(brain.vel.x, brain.vel.z);
                float off = std::fmod(travelYaw - toPlayerYaw + 540.0f, 360.0f) - 180.0f;
                // Its own footwork where the rig has it: facing its target, it steps back or
                // sidesteps with the clip whose travel matches, played at its pace.
                float yr = toPlayerYaw * (3.14159265f / 180.0f), cy = cosf(yr), sy = sinf(yr);
                float lx = (cy * brain.vel.x - sy * brain.vel.z) / v, lz = (sy * brain.vel.x + cy * brain.vel.z) / v;
                auto matchPace = [&](const LocoClip& l) {
                    float clipSpeed = l.speed * e.drawScale;
                    e.locoRate = clipSpeed > 0.05f ? std::clamp(v / clipSpeed, 0.6f, 1.6f) : 1.0f;
                };
                const char* step = nullptr;
                float best = 0.5f;
                if (!e.running && along < 0.6f)
                    for (const char* c : {"strafeL", "strafeR"}) {
                        if (!e.skel || !e.skel->hasClip(c)) continue;
                        const LocoClip& l = locoClip(e.skel, c);
                        float d = l.x * lx + l.z * lz;
                        if (d > best) { best = d; step = c; }
                    }
                if (along < -0.4f && e.skel && e.skel->hasClip("back") && (!step || along < -0.7f)) {
                    brain.backing = true; e.anim.walkClip = "back"; e.locoRate = 1.0f;
                } else if (step) {
                    e.anim.walkClip = step; matchPace(locoClip(e.skel, step));
                } else if (along < -0.4f) { brain.backing = true; e.locoRate = -0.85f; }
                else if (e.running || along > 0.6f) faceYaw = travelYaw;
                else faceYaw = toPlayerYaw + off * 0.55f;
            }
            e.yawDeg = turnToward(e.yawDeg, faceYaw, kOrcTurnRateDegPerSec * deltaTime);
            // Swings: in reach, or a lunge from a stride or two out.
            float aim = std::fabs(std::fmod(toPlayerYaw - e.yawDeg + 540.0f, 360.0f) - 180.0f);
            if (brain.move == Move::Engage && !foe && brain.pounceCool <= 0.0f && dist > reach + 1.2f && dist < reach + 5.0f &&
                aim < 25.0f && swingGap_ <= 0.0f && e.skel && e.skel->hasClip("pounce") && aiRand() < 0.03f) {
                // A beast leaps the last strides.
                if (startEnemySwing(e, 3)) {
                    brain.pounceCool = 7.0f;
                    brain.vel = {0, 0, 0};
                    swingGap_ = kSwingGap;
                    break;
                }
            }
            if (brain.move == Move::Engage && !foe && isCollarMaster(e.monster) && brain.pounceCool <= 0.0f && dist > reach + 1.0f && dist < 5.5f &&
                aim < 30.0f && swingGap_ <= 0.0f && e.skel && e.skel->hasClip("hook")) {
                // The Collar-Master throws his collar on its chain at one who keeps out of reach.
                triggerOneShot(e.anim, e.skel, "hook");
                e.anim.oneShotRate = 0.65f;   // (wound up slow enough to see, the red "!" over him)
                brain.strikeDone = false; brain.hitIndex = 0; brain.rmYaw = e.yawDeg; brain.ai = EnemyAI::Attack; brain.lastSwing = -1; brain.casting = 0;
                brain.pounceCool = 8.0f;
                brain.vel = {0, 0, 0};
                swingGap_ = kSwingGap;
                aout << "AI: the Collar-Master throws his collar" << std::endl;
                break;
            }
            if (!foe && brain.move == Move::Hold && dist <= reach && aim < kChanceAim && !e.monster.archer()) {
                // The chance (15 Dec): the player has come within its reach in front of it. It
                // doesn't wait for its turn: it swings (once the last enemy's swing is kSwingGap old).
                brain.move = Move::Engage;
                brain.punish = false;
                brain.lunge = false;
                ++attackers_;
                aout << "AI: takes its chance" << std::endl;
            }
            bool inReach = dist <= reach || (brain.lunge && !foe && dist <= reach + 2.2f && aim < 30.0f);
            // Nothing lands on a roll: the clever let it finish, and swing at the end of it.
            if (!foe && playerRead_.rolling && iq > 0.3f) inReach = false;
            if (brain.move == Move::Engage && inReach && (swingGap_ <= 0.0f || brain.punish)) {
                // (and the more you parry, the more the clever feint)
                brain.feint = !brain.punish && !foe && debugSkills_.load() == 0 && aiRand() < std::min(0.55f, feintChance(brain.temper) + iq * (0.08f + 0.12f * parryHabit_));
                int pick = brain.punish ? 1 : (playerRead_.blocking && brain.temper == Temper::Brute) ? 2 : 0;
                if (collarFollow_ && isCollarMaster(e.monster)) { pick = 2; collarFollow_ = false; }   // dragged in: his heaviest
                if (debugSkills_.load() == 2) pick = 0;
                if (!startEnemySwing(e, pick)) break;
                if (brain.punish) aout << "AI: punishes an opening" << std::endl;
                if (brain.lunge && dist > reach) aout << "AI: lunges" << std::endl;
                brain.vel = {0, 0, 0};
                brain.lunge = brain.lunge && dist > reach;
                swingGap_ = kSwingGap * (rush_ > 0.0f ? 0.6f : 1.0f) * gapMul;
            }
            break;
        }
        case EnemyAI::Attack: {
            // Small tracking turn during the wind-up only.
            const EnemyMoveInfo mv = moveOf(e.monster, e.skel, e.anim.oneShot);
            float impact = mv.hits[std::min(brain.hitIndex, mv.nHits - 1)];
            float mReach = kOrcReach * e.size * mv.reach;
            bool wasDone = brain.strikeDone;
            if (e.anim.oneShotTime < impact * 0.7f)
                e.yawDeg = turnToward(e.yawDeg, toPlayerYaw, kOrcTurnRateDegPerSec * (0.4f + 0.3f * iq) * deltaTime);
            if (brain.lunge && e.anim.oneShotTime < impact * 0.85f && dist > reach * 0.75f) {
                // The lunge: it closes the last strides as it winds up.
                float s = std::min(kOrcRunSpeed * 1.4f * brain.speedMul * pace * brain.hexPace() * deltaTime, dist - reach * 0.7f);
                if (s > 0.0f && dist > 0.001f) { e.pos.x += dx / dist * s; e.pos.z += dz / dist * s; }
            }
            if (brain.feint && !brain.strikeDone && e.anim.oneShotTime >= impact - kParryWindow * 0.45f) {
                // The feint: the swing is checked just before it lands. A parry pressed
                // into it is spent, and the real blow comes straight after.
                brain.feint = false;
                brain.strikeDone = true;
                beginCrossfade(e.anim);
                e.anim.oneShot.clear();
                e.anim.oneShotTime = 0.0f;
                bool baited = parryPending_.exchange(false) || blowClock_ <= parryUntil_;
                if (!foe && baited) {
                    aout << "AI: feint baited the parry - the real blow follows" << std::endl;
                    startEnemySwing(e, 1);
                } else {
                    aout << "AI: feint" << std::endl;
                    brain.ai = EnemyAI::Recover;
                    brain.timer = 0.35f;
                }
                break;
            }
            if (!foe && bossLessonSwing_ && !bossLessonNow_ && isProctor(e.monster) && !brain.strikeDone && dist <= mReach + 0.3f &&
                e.anim.oneShotTime >= impact - 0.3f) {
                bossLessonNow_ = bossLessonSwing_;
                bossLessonSlow_.store(true);
                aout << "LESSON: the Proctor's blow slows - " << bossLessonFlag(bossLessonNow_) << ", try " << bossLessonTries_[bossLessonNow_] + 1 << std::endl;
            }
            if (debugAutoEvade_.load() && !foe && !brain.strikeDone && !brain.feint && dist <= mReach + 0.5f &&
                e.anim.oneShotTime >= impact - 0.15f && e.anim.oneShotTime < impact && blowClock_ - evadeAt_ > 1.2f) {
                if (debugAutoEvade_.load() == 2) handleRoll(); else handleDodge();
            }
            if (debugAutoGuard_.load() && !foe && !brain.strikeDone && !brain.feint && dist <= mReach) {
                if (e.anim.oneShotTime >= impact - 0.12f && e.anim.oneShotTime < impact) pressGuard(true);
            }
            parryOpen = parryOpen || (!brain.strikeDone && e.anim.oneShotTime >= impact - kParryWindow &&
                                      dist <= mReach);
            if (foe && !brain.strikeDone && e.anim.oneShotTime >= impact) {
                // The blow falls on an ally.
                brain.strikeDone = true;
                if (dist <= mReach) {
                    float dmg = e.monster.getDamage() / EnemyCards::kHitHarder * mv.damage * (brain.disarmed > 0.0f ? 0.5f : 1.0f);
                    foe->hp -= dmg;
                    foe->hitFlash = kHitFlashDuration;
                    activeDamageTexts_.push_back({dmg, {foe->pos.x, foe->pos.y + 2.2f, foe->pos.z}, 1.0f, true, true});
                    if (foe->down()) {
                        triggerOneShot(foe->anim, playerSkeletalFor(foe->female), "death");
                        aout << "COMBAT: an ally falls" << std::endl;
                    } else if (foe->anim.oneShot.empty()) {
                        triggerOneShot(foe->anim, playerSkeletalFor(foe->female), "hit");
                    }
                }
            }
            if (!foe && !brain.strikeDone && e.anim.oneShotTime >= impact && parryPending_.exchange(false)) {
                // Parried: the blow is turned aside and the enemy staggers.
                brain.strikeDone = true;
                triggerOneShot(e.anim, e.skel, "hit");
                e.hitFlash = kHitFlashDuration;
                stunFromParry(brain);
                {
                    // Its blade knocked back past it: it reels (cinematic combat B), a captain less so.
                    int tier = e.monster.getMonsterClass() >= MonsterClass::GENERAL ? 0 : 1;
                    brain.reel.cool = 0.0f;
                    startReaction(brain, e.monster, e.pos, tier);
                }
                activeDamageTexts_.push_back({-2.0f, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 0.9f, true, true});
                player_->addSkillExperience("Luck", 4.0f);
                aout << "COMBAT: Parried the swing - enemy staggered" << std::endl;
                tutorial_.parried(story_.hasFlag("awakened"));
                playSfx(SFX_PARRY);
                player_->onOrderEvent(OrderSystem::ContractKind::PARRIES);
                addTrialScore(OrderSystem::kScoreParry);
                break;
            }
            if (!foe && !brain.strikeDone && e.anim.oneShotTime >= impact) {
                brain.strikeDone = true;
                float yawRad = e.yawDeg * (3.14159265f / 180.0f);
                float facing = dist > 0.001f ? (sinf(yawRad) * dx + cosf(yawRad) * dz) / dist : 1.0f;
                // Rolling or side-stepping through the swing avoids it.
                const SkeletalModel* pSkel = currentPlayerSkeletal();
                float evadeFor = playerAnim_.oneShot == "roll" ? 0.7f : isDodgeClip(playerAnim_.oneShot) ? 0.6f : 0.0f;
                bool evaded = evadeFor > 0.0f && pSkel &&
                              playerAnim_.oneShotTime < pSkel->clipDuration(playerAnim_.oneShot) * evadeFor;
                // Sand in its eyes (HiddenMagic.h): it swings wide two times in five.
                if (!evaded && brain.blind > 0.0f && dist <= mReach && rand() % 5 < 2) {
                    activeDamageTexts_.push_back({-1.0f, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 0.9f, true, true});
                    aout << "COMBAT: a blinded enemy swings wide" << std::endl;
                } else if (evaded && dist <= mReach) {
                    if ((facing >= kOrcReachCos || mv.aoe) && blowClock_ - evadeAt_ <= kPerfectEvade + 0.05f && evadeAt_ - evadePrev_ >= kEvadeMashGap)
                    {
                        perfectEvade(playerAnim_.oneShot == "roll");
                        // The Proctor's heavy, rolled through: the baton goes into the ground. Not twice running.
                        if (playerAnim_.oneShot == "roll" && isProctor(e.monster) && proctorStage_ == 1 && mv.damage >= kBossHeavy) {
                            if (proctorHeldBack_) proctorHeldBack_ = false;
                            else {
                                proctorHeldBack_ = true;
                                proctorStuckUntil_ = blowClock_ + kBatonStuck;
                                brain.ai = EnemyAI::Recover;
                                brain.stun = brain.timer = kBatonStuck;
                                flashNotice("His baton's stuck in the ground. Hit him.");
                                aout << "COMBAT: the Proctor's baton sticks in the ground" << std::endl;
                            }
                        }
                    }
                    activeDamageTexts_.push_back({-1.0f, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 0.9f, true, true});
                    aout << "COMBAT: Dodged the orc's swing" << std::endl;
                    playSfx(SFX_DODGE);
                    player_->onOrderEvent(OrderSystem::ContractKind::DODGES);
                    addTrialScore(OrderSystem::kScoreDodge);
                } else if (dist <= mReach && (facing >= kOrcReachCos || mv.aoe)) {
                    float gy = playerYawDeg_ * (3.14159265f / 180.0f);
                    float toFront = dist > 0.001f ? (sinf(gy) * (e.pos.x - playerPos_.x) + cosf(gy) * (e.pos.z - playerPos_.z)) / dist : 1.0f;
                    bool perfect = false, guarded = guardTakes(toFront, kGuardStamina * std::clamp(mv.damage, 0.6f, 2.0f), mv.kick || (bossFoe(e.monster) && mv.damage >= kBossHeavy &&
                        !(brain.casting && guardRating() >= EnemySkills::rating(e.monster))), perfect);
                    if (perfect) {
                        if (isProctor(e.monster)) bossLessonDone(1, true);
                        if (player_->isWardActive()) wardRiposte(e);
                        parryHabit_ = std::min(3.0f, parryHabit_ + 1.0f);
                        // Laid open: it reels, and the next blow ends it (openedBlow). The player turns to it.
                        if (dist > 0.001f) playerYawDeg_ = yawDegFromDirection(e.pos.x - playerPos_.x, e.pos.z - playerPos_.z);
                        triggerOneShot(e.anim, e.skel, "hit");
                        e.hitFlash = kHitFlashDuration;
                        stunFromParry(brain);
                        brain.stun = brain.timer = kOpenFor;
                        brain.opened = true;
                        brain.reel.cool = 0.0f;
                        startReaction(brain, e.monster, e.pos, 1);
                        slowMo_ = std::max(slowMo_, 0.35f);
                        camPunch_ = std::max(camPunch_, 0.6f);
                        player_->addSkillExperience("Luck", 4.0f);
                        tutorial_.parried(story_.hasFlag("awakened"));
                        legendParry();
                        player_->onOrderEvent(OrderSystem::ContractKind::PARRIES);
                        addTrialScore(OrderSystem::kScoreParry);
                        aout << "COMBAT: perfect parry - " << foeName(e.monster) << " is laid open" << std::endl;
                        break;
                    }
                    auto result = CombatSystem::calculateMonsterAttack(e.monster, *player_);
                    result.damage *= mv.damage * (guarded ? 1.0f - kGuardHeldShare : 1.0f);
                    if (storyBoundTo_ && !hordeMode_ && !dungeon_.inside && story_.encounterId() == "back_block")
                        result.damage /= EnemyCards::kHitHarder;   // the lesson fight teaches at the old strength
                    if (brain.disarmed > 0.0f) result.damage *= 0.5f;   // its weapon was torn aside
                    bool blocked = guarded;
                    if (parryWindow_ && result.damage > 0) {
                        // A parry (the short blade, the catching hand) turns a blow from the front aside.
                        float py = playerYawDeg_ * (3.14159265f / 180.0f);
                        float toE = dist > 0.001f ? (sinf(py) * (e.pos.x - playerPos_.x) + cosf(py) * (e.pos.z - playerPos_.z)) / dist : 1.0f;
                        if (toE > 0.35f) {
                            result.damage = 0;
                            blocked = true;
                            stunFromParry(brain);
                            if (e.skel && e.skel->hasClip("hit")) triggerOneShot(e.anim, e.skel, "hit");   // it reels
                            aout << "COMBAT: parried" << std::endl;
                            tutorial_.parried(story_.hasFlag("awakened"));
                            legendParry();
                        }
                    }
                    bool shieldBlock = shieldUser() && blockActive();
                    bool weaponBlock = !shieldBlock && blockWindow_ && (fstArmed() || stfArmed() || mhArmed());   // a ward, the staff's haft
                    if (mv.kick && (shieldBlock || weaponBlock)) aout << "COMBAT: kicked past the guard" << std::endl;
                    if (!blocked && !mv.kick && (shieldBlock || weaponBlock) && result.damage > 0) {
                        // The shield faces the blow: within ~70 deg of where the player faces.
                        float py = playerYawDeg_ * (3.14159265f / 180.0f);
                        float toE = dist > 0.001f ? (sinf(py) * (e.pos.x - playerPos_.x) + cosf(py) * (e.pos.z - playerPos_.z)) / dist : 1.0f;
                        if (toE > 0.35f && player_->consumeStamina(kBlockStamina)) {
                            int st = shieldStyle();
                            float share = shieldBlock ? kBlockShare[st] : kWeaponBlockShare;
                            if (shieldBlock && st == 2 && alliesNear(playerPos_, 3.0f) > 0) share = std::min(0.95f, share + 0.1f);   // the wall, shoulder to shoulder
                            result.damage *= 1.0f - share;
                            blocked = true;
                            if (shieldBlock) player_->addSkillExperience("Shield", 1.0f);
                            aout << "COMBAT: blocked (" << (int) (share * 100) << "%)" << std::endl;
                        }
                    }
                    if (!blocked && result.damage > 0 && playerAnim_.oneShot == "kat_iai_noto" && !gsSheathed_) {
                        // The slow return to the scabbard (04_KATANA.md: "a vulnerable window"):
                        // both hands busy on blade and saya, nothing to turn the blow with.
                        result.damage *= kNotoVulnerable;
                        aout << "COMBAT: caught sheathing" << std::endl;
                    }
                    if (brain.casting && result.damage > 0.0f && aegis_ <= 0.0f) { landSkill(e, blocked); brain.casting = 0; }
                    if (bossLessonNow_ && isProctor(e.monster)) result.damage *= kBossLessonHurts;   // a lesson's blow lands gently
                    if (debugTough_.load() || aegis_ > 0.0f) result.damage = 0;   // (last, so blocks and parries still log); the aegis (cinematic skills)
                    {
                        const bool burns = player_->isWardActive() && player_->getCurrentWard() == Element::FIRE && result.damage > 0.0f;
                        const float before = result.damage;
                        result.damage = player_->wardAbsorb(result.damage, e.monster.getAttackElement());   // the ward takes what gets past the guard
                        if (burns && before > result.damage) {   // a fire ward burns whoever strikes it
                            allyBlow_ = true; hitFoe(&e.monster, Character::kWardFireBurns * (before - result.damage), -1); allyBlow_ = false;
                        }
                    }
                    if (collarThrow(e.monster, e.anim.oneShot) && dist > 1.8f) {
                        // Caught by the collar: dragged to his feet, and his heaviest comes next.
                        Vector3 to = {playerPos_.x - e.pos.x, 0.0f, playerPos_.z - e.pos.z};
                        float l = std::max(0.01f, sqrtf(to.x * to.x + to.z * to.z));
                        playerPos_.x = e.pos.x + to.x / l * 1.5f; playerPos_.z = e.pos.z + to.z / l * 1.5f;
                        playerVelocity_ = {0, 0, 0};
                        collarFollow_ = true;
                        brain.punish = true;
                        flashNotice("The collar catches you. He drags you in.");
                        aout << "COMBAT: caught by the Collar-Master's collar, dragged in" << std::endl;
                    }
                    playSfx(result.damage > 0 && !blocked ? SFX_HURT : blocked ? SFX_CLANG : SFX_BLOCK);
                    if (result.damage > 0) {
                        noteBlow(mv.aoe ? PlayerBlow::SLAM : mv.kick ? PlayerBlow::KICK : mv.damage >= 1.4f ? PlayerBlow::HEAVY : PlayerBlow::STRIKE,
                                 foeName(e.monster), EnemyCards::race(e.monster.getRace()).name, e.monster.getLevel(), result.damage, &e.monster);
                        player_->takeDamage(result.damage);
                        if (e.monster.has(AFFIX_VAMPIRIC) && !blocked) {
                            // Vampiric: each blow that lands gives back a little of its own health.
                            e.monster.heal(e.monster.getMaxHealth() * 0.05f);
                        }
                        playerHitTimer_ = kHitFlashDuration;
                        activeDamageTexts_.push_back({result.damage, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 1.0f, true, true});
                        if (dist > 0.001f) {
                            playerVelocity_.x += dx / dist * mv.shove;
                            playerVelocity_.z += dz / dist * mv.shove;
                        }
                        float share = result.damage / std::max(1.0f, player_->getMaxHealth());
                        if (!blocked) flinchFrom(e.pos, share);
                        if (blocked) {
                            // Held on the shield: no flinch.
                        } else if (styled() && !gsSheathed_) {
                            // The greatsword: a big hit cuts a move short unless
                            // it's in an armour window; the reaction's weight
                            // follows the blow's.
                            bool inMove = currentMove_ >= 0 && isGsSet(currentMoveset_);
                            if (inMove && share >= kGsInterruptShare && !gsArmor_) {
                                triggerOneShot(playerAnim_, currentPlayerSkeletal(), gsClip("hit_heavy"));
                                currentMove_ = -1; gsCycling_ = false; gsReset();
                                aout << "COMBAT: greatsword move interrupted" << std::endl;
                            } else if (!inMove && (playerAnim_.oneShot.empty() || isHitClip(playerAnim_.oneShot))) {
                                triggerOneShot(playerAnim_, currentPlayerSkeletal(),
                                               gsClip(share >= 0.18f ? "stagger" : share >= 0.08f ? "hit_heavy" : "hit_light"));
                            }
                        } else if (playerAnim_.oneShot.empty() || playerAnim_.oneShot == "hit")
                            triggerOneShot(playerAnim_, currentPlayerSkeletal(), "hit");
                        aout << "!!! MONSTER ATTACK! Dealt " << result.damage << (player_->guarding() ? " (guarded)" : "") << " damage. Player HP: "
                             << player_->getHealthPercent() << "% !!!" << std::endl;
                    } else {
                        aout << "!!! MONSTER ATTACK " << result.specialEffect << " !!!" << std::endl;
                    }
                } else {
                    aout << "COMBAT: Orc swing missed (dist " << dist << ")" << std::endl;
                }
            }
            if (!wasDone && brain.strikeDone && mv.aoe && brain.ai == EnemyAI::Attack) {
                // A slam: the ground bursts around it and the camera feels it.
                float gy = groundHeight(e.pos.x, e.pos.z);
                for (int i = 0; i < 24; ++i) {
                    float a = 6.2832f * i / 24.0f, sp = 3.0f + aiRand() * 2.5f;
                    fx({FxEvent::DUST, {e.pos.x + sinf(a) * 0.6f, gy + 0.2f, e.pos.z + cosf(a) * 0.6f}, {sinf(a) * sp, 1.0f + aiRand() * 2.0f, cosf(a) * sp}});
                }
                if (dist < 10.0f) camShake_ = std::max(camShake_, 0.8f * (1.0f - dist / 10.0f) + 0.2f);
                aout << "AI: slam lands" << std::endl;
            }
            if (!wasDone && brain.strikeDone && brain.ai == EnemyAI::Attack && !e.anim.oneShot.empty() &&
                brain.hitIndex + 1 < mv.nHits) {
                brain.hitIndex++;            // a combo: the next blow is still to come
                brain.strikeDone = false;
            }
            if (e.anim.oneShot.empty()) {
                brain.ai = EnemyAI::Recover;
                // Spread, so a crowd's swings don't come in volleys.
                brain.timer = ((brain.temper == EnemyBrain::Temper::Brute ? 0.3f : 0.45f) + aiRand() * 0.7f) * (1.0f - 0.4f * iq);
                // The clever don't stop at one: straight on with a quick second blow, now and then a third.
                if (!foe && iq > 0.3f && brain.chain < (iq > 0.65f ? 2 : 1) && dist <= reach * 1.15f && !playerRead_.rolling && debugSkills_.load() == 0 &&
                    !reacting && brain.temper != EnemyBrain::Temper::Coward && aiRand() < 0.55f * iq) {
                    brain.feint = false;
                    if (startEnemySwing(e, 1)) {
                        ++brain.chain;
                        brain.lunge = brain.punish = false;
                        swingGap_ = std::max(swingGap_, kSwingGap * gapMul);
                        aout << "AI: follows on" << std::endl;
                        break;
                    }
                }
                brain.chain = 0;
                brain.lunge = brain.punish = false;
                // A brute often presses on; the wary step back out; the rest wait their turn again.
                if (rage || (bossFoe(e.monster) && aiRand() < (press ? 0.6f : 0.3f)) || (brain.temper == EnemyBrain::Temper::Brute && aiRand() < 0.4f)) brain.move = EnemyBrain::Move::Engage;
                else if (brain.temper == EnemyBrain::Temper::Cautious || brain.temper == EnemyBrain::Temper::Coward) {
                    brain.retreat = 0.8f; brain.move = EnemyBrain::Move::Retreat;
                } else { brain.move = EnemyBrain::Move::Hold; brain.urge = urgeFor(brain.temper) * (1.0f - 0.4f * iq); }
            }
            break;
        }
        case EnemyAI::Recover:
            if (brain.stun > 0.0f) {
                // Stunned by a parry: it stands reeling, doesn't turn to follow, and can't strike.
                brain.stun -= deltaTime;
                brain.vel = {0, 0, 0};
                e.moving = e.running = false;
                if (brain.stun > 0.0f) { brain.timer = std::max(brain.timer, brain.stun); break; }
                brain.opened = false;
            }
            e.yawDeg = turnToward(e.yawDeg, toPlayerYaw, kOrcTurnRateDegPerSec * deltaTime);
            brain.timer -= deltaTime;
            if (brain.timer <= 0.0f && !reacting) brain.ai = EnemyAI::Chase;
            break;
    }
}

float Simulation::harder() const {
    if (dungeon_.inside) return std::min(0.3f, 0.15f * (float) dungeon_.tier + 0.015f * (float) dungeon_.rift);
    if (hordeMode_) return std::min(0.3f, 0.015f * (float) currentWave_);
    return 0.0f;
}

// A skill's blow has reached the player (a roll, a dodge and a perfect parry never get here). A guard holds it if it's
// rated for it; otherwise it leaves what it leaves.
void Simulation::landSkill(const EnemyFighter& e, bool guarded) {
    const auto& s = EnemySkills::def(e.brain.casting);
    const int need = EnemySkills::rating(e.monster), have = guardRating();
    const Vector3 over{playerPos_.x, playerPos_.y + 2.6f, playerPos_.z};
    if (guarded && have >= need) {
        activeDamageTexts_.push_back({-8.0f, over, 1.2f, true, true});
        aout << "COMBAT: your guard holds off " << s.name << " (" << have << " against " << need << ")" << std::endl;
        return;
    }
    float worse = 1.0f + 0.15f * (float) (int) e.monster.getMonsterClass();
    player_->getEffects().renew(s.effect, s.seconds, s.share * worse * player_->getMaxHealth() / s.seconds, s.does);
    activeDamageTexts_.push_back({-7.0f - 0.1f * (float) e.brain.casting, over, 1.3f, true, true});
    aout << "COMBAT: " << s.name << " lands: " << s.does << " for " << s.seconds << " s" << (guarded ? " (through the guard)" : "") << std::endl;
    if (guarded && ratingSaid_ <= 0.0f) {
        ratingSaid_ = 40.0f;
        flashNotice(std::string(s.name) + " went through your guard. It takes a guard rating of " + std::to_string(need) + "; yours is " + std::to_string(have) + ".");
    }
}

void Simulation::noteThreat(const EnemyFighter& e) {
    if (e.brain.ai == EnemyAI::Attack || (e.brain.ai == EnemyAI::Chase && e.brain.move == EnemyBrain::Move::Engage)) ++attackersTally_;
    Threat t{e.pos, e.yawDeg, kOrcReach * e.size, -1.0f};
    if (e.brain.ai == EnemyAI::Attack && !e.brain.strikeDone && !e.anim.oneShot.empty()) {
        const EnemyMoveInfo mv = moveOf(e.monster, e.skel, e.anim.oneShot);
        int i = std::min(e.brain.hitIndex, mv.nHits - 1);
        float from = i > 0 ? mv.hits[i - 1] : 0.0f, impact = mv.hits[i];
        t.reach *= mv.reach;
        t.ring = mv.aoe;
        t.skill = e.brain.casting;
        t.heavy = bossFoe(e.monster) && mv.damage >= kBossHeavy;
        t.unparry = mv.kick || (t.heavy && !(e.brain.casting && guardRating() >= EnemySkills::rating(e.monster)));   // as guardTakes' kick (Cameron: which can't be parried wasn't plain)
        t.head = 2.35f * e.size;
        if (impact > from) t.windup = std::clamp((e.anim.oneShotTime - from) / (impact - from), 0.0f, 1.0f);
    }
    threats_.push_back(t);
}

void Simulation::updateEnemies(float deltaTime) {
    threats_.clear();
    const SkeletalModel* eSkel = currentEnemySkeletal();
    bool fighting = state_ == GameState::COMBAT && currentMonster_ && player_ && !playerDying_;
    bool engagedActive = fighting && !isMonsterDying_;
    bool enemyMoving = false, enemyRunning = false;
    float engagedRate = 1.0f;
    bool parryOpen = false;
    swingGap_ = std::max(0.0f, swingGap_ - deltaTime);
    rush_ = std::max(0.0f, rush_ - deltaTime);
    skillGap_ = std::max(0.0f, skillGap_ - deltaTime);
    parryHabit_ = std::max(0.0f, parryHabit_ - 0.04f * deltaTime);
    ratingSaid_ = std::max(0.0f, ratingSaid_ - deltaTime);
    attackers_ = attackersTally_;
    attackersTally_ = 0;
    playerRead_ = readPlayer();
    crowd_.clear();
    if (engagedActive) crowd_.push_back(enemyPos_);
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& m : squadMonsters_) if (!m.falling() && m.monster) crowd_.push_back(m.pos);
    }

    // Out of the dark: it gathers, then trails off whoever steps from it. Nobody acts unseen.
    auto emerge = [&](EnemyBrain& b, const Vector3& at) {
        if (b.emerge <= 0.0f) return;
        fx({FxEvent::DARK, {at.x, groundHeight(at.x, at.z), at.z}, {0, 0, 0}, Element::NONE, 0, unseen(b), deltaTime});
        b.emerge = std::max(0.0f, b.emerge - deltaTime);
    };
    if (currentMonster_) emerge(enemyBrain_, enemyPos_);   // (the dying too: none stays black)
    if (engagedActive) {
        EnemyFighter e{*currentMonster_, enemyPos_, enemyYawDeg_, enemyAnim_, enemyBrain_, monsterHitTimer_, eSkel, engagedSize(), true};
        e.drawScale = engagedKind().drawScale;
        if (!unseen(enemyBrain_)) { updateEnemyBrain(e, deltaTime, parryOpen); noteThreat(e); }
        enemyMoving = e.moving;
        enemyRunning = e.running;
        engagedRate = e.locoRate;
        enemyPos_.x += enemyKnock_.x * deltaTime;
        enemyPos_.z += enemyKnock_.z * deltaTime;
    } else if (currentMonster_ && enemyBrain_.reel.active()) {
        // Falling: a body knocked back or thrown still travels.
        enemyPos_.x += enemyKnock_.x * deltaTime;
        enemyPos_.z += enemyKnock_.z * deltaTime;
    }
    float knockDecay = expf(-9.0f * deltaTime);
    float airDecay = expf(-1.2f * deltaTime);   // thrown: little to slow it till it lands
    if (currentMonster_) stepReaction(enemyBrain_, enemyPos_, enemyKnock_, deltaTime, isMonsterDying_);
    float kdE = enemyBrain_.reel.y > 0.0f ? airDecay : knockDecay;
    enemyKnock_ = {enemyKnock_.x * kdE, 0.0f, enemyKnock_.z * kdE};
    advanceAnimState(enemyAnim_, eSkel, enemyMoving, enemyRunning, deltaTime, engagedRate);

    // The music's cue (Music.kt): a fight once an enemy has noticed the player, a
    // boss fight against a captain or worse (or a story boss that can't fall yet),
    // the underground, the Horizon Camp's music near its hub, else the ground's own.
    {
        bool alert = engagedActive && enemyBrain_.ai != EnemyAI::Idle;
        if (fighting && !alert) {
            std::lock_guard<std::mutex> lock(squadMutex_);
            for (const auto& m : squadMonsters_) if (!m.falling() && m.brain.ai != EnemyAI::Idle) { alert = true; break; }
        }
        bool boss = alert && (currentMonster_->getMonsterClass() >= MonsterClass::CAPTAIN || currentMonster_->healthFloor() > 0.0f);
        const auto& hub = Terrain::world().hub;
        float hx = playerPos_.x - hub.x, hz = playerPos_.z - hub.z;
        int cue = boss ? kMusicBoss : alert ? kMusicBattle : indoors() || inDungeon() ? kMusicUnder
                : worldZone_ == StoryData::kSteppe && hx * hx + hz * hz < 50.0f * 50.0f ? kMusicCamp : kMusicGround;
        musicCue_.store(cue);
    }

    // The rest of the wave fight at the same time.
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (auto& m : squadMonsters_) {
            m.hitFlash = std::max(0.0f, m.hitFlash - deltaTime);
            if (m.monster) emerge(m.brain, m.pos);
            m.pos.x += m.knock.x * deltaTime;
            m.pos.z += m.knock.z * deltaTime;
            if (m.monster) stepReaction(m.brain, m.pos, m.knock, deltaTime, m.falling());
            float kd = m.brain.reel.y > 0.0f ? airDecay : knockDecay;
            m.knock = {m.knock.x * kd, 0.0f, m.knock.z * kd};
            EnemyKind kind = kindFor(m.race, MonsterClass::FOOT_SOLDIER);
            if (m.falling()) {
                m.deathTimer -= deltaTime;
                if (m.deathTimer <= 0.0f) { m.deathTimer = 0.0f; m.monster.reset(); }
                advanceAnimState(m.anim, kind.skel, false, false, deltaTime);
                continue;
            }
            EnemyFighter e{*m.monster, m.pos, m.yawDeg, m.anim, m.brain, m.hitFlash, kind.skel, kind.size, false};
            e.drawScale = kind.drawScale;
            if (fighting && !unseen(m.brain)) { updateEnemyBrain(e, deltaTime, parryOpen); noteThreat(e); }
            advanceAnimState(m.anim, kind.skel, e.moving, e.running, deltaTime, e.locoRate);
        }
        squadMonsters_.erase(std::remove_if(squadMonsters_.begin(), squadMonsters_.end(),
                             [](const SquadMonster& m) { return !m.monster; }), squadMonsters_.end());
    }
    parryWindowOpen_.store(parryOpen);
    updateEnemyArrows(deltaTime);
    if (player_) player_->setInFight(state_ == GameState::COMBAT && !playerDying_);
    updateShades(deltaTime);
    updateHiddenMagic(deltaTime);
    updateAllies(deltaTime);
    if (state_ == GameState::COMBAT) resolveBodyCollisions();
    // Everyone stays on the ground they've walked to. (Their height was only set where they appeared: the
    // squad is drawn at it, so far enough over a slope they sank to the shoulders, and shots at the engaged
    // enemy went to its old height. A thrown body's own height is apart from this, in its Reaction.)
    if (currentMonster_) enemyPos_.y = groundHeight(enemyPos_.x, enemyPos_.z);
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (auto& m : squadMonsters_) m.pos.y = groundHeight(m.pos.x, m.pos.z);
    }
    refreshTargetCard(deltaTime);
}

// An enemy's name as the target card has it: a story enemy's own, or its race and class, with any elite modifiers.
std::string Simulation::foeName(const Monster& m) {
    std::string who = m.getName().empty()
        ? EnemyCards::race(m.getRace()).name + " " + EnemyCards::className(m.getMonsterClass()) : m.getName();
    if (m.affixes()) who = m.affixTitle() + " " + who;
    static const char* kRank[7] = {"Standard", "Good", "Fine", "Epic", "Unique", "Legendary", "Mythical"};
    return m.rareBy() > 0 ? std::string(kRank[(int) m.rank()]) + " " + who : who;   // a rare one says what it is
}

// Called just before a blow takes its health.
void Simulation::noteBlow(PlayerBlow::Kind kind, const std::string& by, const std::string& race, int level, float damage, const void* from) {
    if (!player_ || playerDying_ || player_->isDead()) return;   // (blows on the fallen aren't what felled them)
    constexpr float kRecent = 8.0f;
    recentBlows_.erase(std::remove_if(recentBlows_.begin(), recentBlows_.end(),
                                      [&](const RecentBlow& b) { return blowClock_ - b.at > kRecent; }), recentBlows_.end());
    recentBlows_.push_back({blowClock_, damage, from});
    PlayerBlow b;
    b.kind = kind; b.by = by; b.race = race; b.level = level; b.damage = damage;
    b.share = damage / std::max(1.0f, player_->getMaxHealth());
    b.blows = (int) recentBlows_.size();
    b.over = blowClock_ - recentBlows_.front().at;
    std::vector<const void*> foes;
    for (const auto& r : recentBlows_) {
        b.total += r.damage;
        if (std::find(foes.begin(), foes.end(), r.from) == foes.end()) foes.push_back(r.from);
    }
    b.foes = (int) foes.size();
    b.spent = player_->getStaminaPercent() < 12;
    lastBlow_ = b; lastBlowAt_ = blowClock_;
}

// The archers' arrows in flight (docs/ENEMY_ROLES.md).
void Simulation::updateEnemyArrows(float deltaTime) {
    if (state_ != GameState::COMBAT || !player_) { enemyArrows_.clear(); return; }
    for (auto& a : enemyArrows_) {
        if (a.life <= 0.0f) continue;
        a.life -= deltaTime;
        a.pos.x += a.vel.x * deltaTime; a.pos.y += a.vel.y * deltaTime; a.pos.z += a.vel.z * deltaTime;
        if (a.pos.y < groundHeight(a.pos.x, a.pos.z)) { a.life = 0.0f; continue; }
        float dx = a.pos.x - playerPos_.x, dy = a.pos.y - (playerPos_.y + 1.1f), dz = a.pos.z - playerPos_.z;
        if (dx * dx + dz * dz > 0.55f * 0.55f || fabsf(dy) > 1.0f || playerDying_) continue;
        a.life = 0.0f;
        const SkeletalModel* pSkel = currentPlayerSkeletal();
        float evadeFor = playerAnim_.oneShot == "roll" ? 0.7f : isDodgeClip(playerAnim_.oneShot) ? 0.6f : 0.0f;
        if (evadeFor > 0.0f && pSkel && playerAnim_.oneShotTime < pSkel->clipDuration(playerAnim_.oneShot) * evadeFor) {
            activeDamageTexts_.push_back({-1.0f, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 0.9f, true, true});
            playSfx(SFX_DODGE);
            aout << "COMBAT: dodged an arrow" << std::endl;
            continue;
        }
        // A raised shield facing the arrow stops it.
        float py = playerYawDeg_ * (3.14159265f / 180.0f), vl = sqrtf(a.vel.x * a.vel.x + a.vel.z * a.vel.z);
        bool fromFront = vl > 0.01f && -(sinf(py) * a.vel.x + cosf(py) * a.vel.z) / vl > 0.35f;
        if (shieldUser() && blockActive() && fromFront) {
            activeDamageTexts_.push_back({-3.0f, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 0.9f, true, true});
            playSfx(SFX_BLOCK);
            aout << "COMBAT: an arrow thuds into the shield" << std::endl;
            continue;
        }
        bool perfect = false;
        bool guarded = guardTakes(vl > 0.01f ? -(sinf(py) * a.vel.x + cosf(py) * a.vel.z) / vl : 1.0f, kGuardStamina * 0.6f, false, perfect);
        if (perfect) { aout << "COMBAT: an arrow struck out of the air" << std::endl; continue; }
        float dmg = debugTough_.load() || aegis_ > 0.0f ? 0.0f : a.damage * (guarded ? 1.0f - kGuardHeldShare : 1.0f);
        aout << "COMBAT: an arrow hits for " << dmg << std::endl;
        if (dmg <= 0.0f) continue;
        dmg = player_->wardAbsorb(dmg, Element::NONE);
        if (dmg <= 0.0f) continue;
        noteBlow(PlayerBlow::ARROW, a.by, a.race, a.level, dmg, a.from);
        player_->takeDamage(dmg);
        playerHitTimer_ = kHitFlashDuration;
        if (!guarded) flinchFrom({a.pos.x - a.vel.x, 0.0f, a.pos.z - a.vel.z}, dmg / std::max(1.0f, player_->getMaxHealth()));
        activeDamageTexts_.push_back({dmg, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 1.0f, true, true});
        playSfx(SFX_HURT);
        if (playerAnim_.oneShot.empty() || playerAnim_.oneShot == "hit") triggerOneShot(playerAnim_, currentPlayerSkeletal(), "hit");
    }
    enemyArrows_.erase(std::remove_if(enemyArrows_.begin(), enemyArrows_.end(), [](const EnemyArrow& a) { return a.life <= 0.0f; }),
                       enemyArrows_.end());
}

// A move's blow against this much defense.
float Simulation::playerBlowOn(float defense, int move) const {
    return EnemyCards::afterDefense(player_->getStrikePower() * movesOf(movesetInHand())[move].damageMul, defense);
}

// A hit from an enemy with this card, after the player's armour.
float Simulation::blowOnPlayer(float damage) const {
    return damage * (1.0f - player_->getArmorNegation()) * (1.0f - player_->getDamageReduction());
}

void Simulation::resolveBodyCollisions() {
    // Every body is a circle on the ground. The player is pushed out of
    // orcs (they are far heavier), orcs push each other apart evenly. A few
    // passes settle a crowd.
    std::vector<Vector3*> orcs;
    std::vector<float> radius;
    if (currentMonster_ && !isMonsterDying_) { orcs.push_back(&enemyPos_); radius.push_back(kOrcBodyRadius * engagedSize()); }
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& m : squadMonsters_) {
        if (m.falling()) continue;
        orcs.push_back(&m.pos);
        radius.push_back(kOrcBodyRadius * kindFor(m.race, MonsterClass::FOOT_SOLDIER).size);
    }
    for (int pass = 0; pass < 3; pass++) {
        for (size_t k = 0; k < orcs.size(); k++) {
            Vector3* o = orcs[k];
            float dx = playerPos_.x - o->x, dz = playerPos_.z - o->z;
            float d = sqrtf(dx * dx + dz * dz), minD = kPlayerBodyRadius + radius[k];
            if (d >= minD) continue;
            if (d < 1e-4f) { dx = 0.0f; dz = 1.0f; d = 1.0f; }
            playerPos_.x = o->x + dx / d * minD;
            playerPos_.z = o->z + dz / d * minD;
        }
        for (size_t a = 0; a < orcs.size(); a++) {
            for (size_t b = a + 1; b < orcs.size(); b++) {
                float dx = orcs[b]->x - orcs[a]->x, dz = orcs[b]->z - orcs[a]->z;
                float d = sqrtf(dx * dx + dz * dz), minD = radius[a] + radius[b];
                if (d >= minD) continue;
                if (d < 1e-4f) { dx = 1.0f; dz = 0.0f; d = 1.0f; }
                float push = (minD - d) * 0.5f;
                orcs[a]->x -= dx / d * push; orcs[a]->z -= dz / d * push;
                orcs[b]->x += dx / d * push; orcs[b]->z += dz / d * push;
            }
        }
    }
    clampToMapBounds(playerPos_);
    for (Vector3* o : orcs) clampToMapBounds(*o);
    siloCollide(playerPos_, 0.4f);
    for (Vector3* o : orcs) siloCollide(*o, 0.6f);
    // Tree trunks and boulders are solid.
    solidsCollide(playerPos_, 0.4f);
    for (Vector3* o : orcs) solidsCollide(*o, 0.6f);
}

void Simulation::spawnMonster() {
    // player_ guard: startHordeMode()/enterStage() can be reached (e.g. the
    // HUD's Gauntlet button/tab) before initializeCharacter() has ever run,
    // in which case player_ is still null - this used to dereference it
    // unconditionally a few lines down (Monster's constructor takes
    // Character&), crashing with a null pointer dereference in
    // Character::getMaxHealth() via Monster::calculateScaling().
    if (state_ != GameState::COMBAT || !player_) return;

    // Escalating class rotation - Commander/General only start showing up on longer
    // Gauntlet runs, since horde mode's wave count climbs indefinitely.
    MonsterClass mc = MonsterClass::FOOT_SOLDIER;
    if (currentWave_ % 20 == 0) mc = MonsterClass::GENERAL;
    else if (currentWave_ % 10 == 0) mc = MonsterClass::COMMANDER;
    else if (currentWave_ % 5 == 0) mc = MonsterClass::CAPTAIN;
    else if (currentWave_ % 3 == 0) mc = MonsterClass::ELITE;

    // Sub-map encounters are a one-off "guardian" fight, tougher than
    // whatever the wave cycle would otherwise spawn.
    if (inSubMap_) mc = (MonsterClass)std::min((int)MonsterClass::GENERAL, (int)mc + 1);

    // ORC is the default/Orc Forest race - the only enemy with a dedicated
    // rig/mesh (see currentEnemyModel()/currentEnemySkeletal()). Every other
    // race shares that same Orc mesh with just a color tint, so using one
    // of them here would still look like an orc on screen despite a
    // different race name/log line - stick with the one race whose name
    // actually matches what's rendered.
    MonsterRace race = MonsterRace::ORC;
    // Every 4th wave is a Lizard-Men warband (they have their own rig now).
    if (hasEnemyRig(MonsterRace::LIZARD_MEN) && currentWave_ % 4 == 0 && mc < MonsterClass::CAPTAIN) race = MonsterRace::LIZARD_MEN;
    if (currentStageIndex_ > 1) {
        if (currentZone_.env == EnvironmentType::SANDY_DESERT) race = MonsterRace::CAEL_HARAN;
        else if (currentZone_.env == EnvironmentType::FIERY_CITADEL) race = MonsterRace::DEMON;
        else if (currentStageIndex_ == 4) race = MonsterRace::FALLEN;
    }
    // The land decides who comes: on the tundra a Frost Troll leads the
    // orcs, in the swamp the whole warband is Bog Lizardmen.
    MonsterRace squadRace = race;
    if (currentStageIndex_ <= 1 && !inSubMap_) {
        Terrain::Biome here = Terrain::biome(playerPos_.x, playerPos_.z);
        if (here.tundra > 0.5f && hasEnemyRig(MonsterRace::FROST_TROLL)) race = MonsterRace::FROST_TROLL;
        else if (here.swamp > 0.5f && hasEnemyRig(MonsterRace::BOG_LIZARD)) race = squadRace = MonsterRace::BOG_LIZARD;
    }
    if (int forced = gDebugRace.load(); forced >= 0 && hasEnemyRig((MonsterRace) forced)) race = squadRace = (MonsterRace) forced;
    // Commander and General waves are led by one of the Fallen; its warband stays as it was.
    if (hasEnemyRig(MonsterRace::FALLEN) && mc >= MonsterClass::COMMANDER && !inSubMap_) race = MonsterRace::FALLEN;

    currentMonster_ = std::make_unique<Monster>(race, mc, currentWave_);
    maybeRare(*currentMonster_);
    if (debugTough_.load()) currentMonster_->debugToughen(8.0f);
    currentMonsterRace_ = race;
    // The wave gathers a few strides ahead of wherever the player stands.
    enemyPos_ = {playerPos_.x, 0.0f, playerPos_.z - 7.0f};
    clampToMapBounds(enemyPos_);
    enemyPos_.y = groundHeight(enemyPos_.x, enemyPos_.z);
    enemyYawDeg_ = 0.0f;   // facing the player (+Z)
    enemyBrain_ = EnemyBrain{};
    squadAlerted_ = false;
    swingGap_ = 0.0f;

    // 4 concurrent rigged orcs per wave: currentMonster_ above is always the
    // locked target; the other 3 are squadMonsters_ (fully rigged/animated,
    // fighting at the same time as currentMonster_ - see updateEnemies()) and
    // get promoted into currentMonster_ one at a time as each kill clears
    // (see the isMonsterDying_ handling in render()). Sub-map
    // guardian fights stay a single one-off encounter.
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        squadMonsters_.clear();
        if (!inSubMap_) {
            static constexpr Vector3 kSquadOffsets[] = {{-2.5f, 0, -0.5f}, {2.5f, 0, 0.5f}, {0.0f, 0, -1.5f}};
            for (Vector3 off : kSquadOffsets) {
                Vector3 pos = {enemyPos_.x + off.x, 0.0f, enemyPos_.z + off.z};
                clampToMapBounds(pos);
                pos.y = groundHeight(pos.x, pos.z);
                SquadMonster member{std::make_unique<Monster>(squadRace, MonsterClass::FOOT_SOLDIER, currentWave_), squadRace, pos};
                if (debugTough_.load()) member.monster->debugToughen(8.0f);
                maybeRare(*member.monster);
                if (currentWave_ >= 6 && aiRand() < 0.1f) member.monster->rollAffixes(1);   // now and then, late in a run
                member.anim.time = (float)(rand() % 100) / 100.0f * 1.5f; // stagger idle phase so they don't move in lockstep
                squadMonsters_.push_back(std::move(member));
            }
        }
        comeFromDark(0, true);
    }

    static const char* kRaceNames[] = {"Beast-Men", "Cael-Haran", "Ironblood", "Demon", "Fallen", "Angelic", "Human", "Lizard-Men", "Orc", "Frost Troll", "Bog Lizardman", "Bouda", "Kobold", "Werewolf", "Wolf"};
    static const char* kClassNames[] = {"Foot Soldier", "Elite", "Captain", "Commander", "General"};
    aout << "--- WAVE " << currentWave_ << ": " << kClassNames[(int)mc] << " " << currentMonster_->affixTitle() << " " << kRaceNames[(int)race]
         << " appeared! (HP: " << currentMonster_->getHealth() << ", XP: " << currentMonster_->getXPReward()
         << ", +" << squadMonsters_.size() << " squad) ---" << std::endl;
}

void Simulation::spawnProjectile(Vector3 start, Vector3 target, float damage, bool isMagic, const std::string& specialEffect, Element element, const std::string& skillName, bool isHeavy, int tier) {
    // A spell's speed suits its shape (SpellFx: what its name says): Flame Lash's whip cracks out fast;
    // the funnels (Cinderstorm, Cyclone Burst, Maelstrom) and the walls (Pyroclasm, Tsunami Surge,
    // Tectonic Slam) roll along the ground slowly enough to be seen coming.
    float speed = 20.0f;
    if (isMagic) {
        const bool f = element == Element::FIRE, wa = element == Element::WATER, wi = element == Element::WIND, ea = element == Element::EARTH;
        if (f && tier == (int) SpellTier::BOLT) speed = 26.0f;
        else if ((f || wa || wi) && tier == (int) SpellTier::SPIKES) speed = 9.0f;
        else if ((f || wa || ea) && tier == (int) SpellTier::WAVE) speed = 11.0f;
    }
    activeProjectiles_.push_back({start, target, speed, damage, true, isMagic, element, specialEffect, skillName, isHeavy, tier});
    activeProjectiles_.back().start = start;
}

void Simulation::spellStrike(const Monster* m, const Spell& spell, float scale, const std::string& skill, int reel) {
    if (!m || !player_) return;
    if (currentMonster_ && m == currentMonster_.get()) {
        if (isMonsterDying_) return;
        auto r = CombatSystem::calculateDamageToMonster(*player_, *currentMonster_, spell);
        hiddenEffect(spell.element, enemyBrain_, enemyPos_, m, r.damage * scale, reel);
        forceFlinch_ = reel >= 1;
        processHit(openedBlow(*currentMonster_, enemyBrain_, r.damage * scale), r.specialEffect, skill, reel >= 2);
        if (reel >= 0 && currentMonster_) startReaction(enemyBrain_, *currentMonster_, enemyPos_, reel);
        return;
    }
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& s : squadMonsters_) {
        if (s.monster.get() != m || s.falling()) continue;
        auto r = CombatSystem::calculateDamageToMonster(*player_, *s.monster, spell);
        hiddenEffect(spell.element, s.brain, s.pos, m, r.damage * scale, reel);
        forceFlinch_ = reel >= 1;
        hurtSquadMember(s, openedBlow(*s.monster, s.brain, r.damage * scale), skill, reel >= 2);
        if (reel >= 0 && s.monster) startReaction(s.brain, *s.monster, s.pos, reel);
        return;
    }
}

// --- Hidden magic's signature effects (HiddenMagic.h) ---------------------------------

void Simulation::hiddenEffect(Element el, EnemyBrain& b, const Vector3& pos, const Monster* m, float dealt, int& reel) {
    if (!HiddenMagic::isHidden(el) || !player_) return;
    using namespace HiddenMagic;
    switch (el) {
        case Element::ICE:   b.slow = std::max(b.slow, kIceSlow); break;                       // slowed
        case Element::SAND:  b.blind = std::max(b.blind, kSandBlind); break;                   // swings go wide
        case Element::BLAST: reel = std::max(reel, 2); break;                                   // knocked back
        case Element::PLANT:                                                                    // rooted, and you're healed
            b.root = std::max(b.root, kPlantRoot);
            player_->healHealth(dealt * kPlantHeal);
            break;
        case Element::LAVA:                                                                     // burning ground
            lavaPools_.push_back({{pos.x, groundHeight(pos.x, pos.z), pos.z}, kLavaLife, dealt * kLavaDps, 0.0f});
            break;
        case Element::LIGHTNING:                                                                // leaps to the next one
            if (dealt > 1.0f) chains_.push_back({pos, m, dealt * kChainShare});
            break;
        default: break;
    }
}

void Simulation::updateHiddenMagic(float deltaTime) {
    // A lightning strike leaps once to the nearest other enemy (after the hit, outside its lock).
    std::vector<Chain> chains;
    chains.swap(chains_);
    for (const auto& c : chains) {
        const Monster* best = nullptr; Vector3 bestAt{}; float bd = 1e9f;
        for (const auto& [m, at] : foesNear(c.from, HiddenMagic::kChainRange)) {
            if (m == c.skip) continue;
            float d = (at.x - c.from.x) * (at.x - c.from.x) + (at.z - c.from.z) * (at.z - c.from.z);
            if (d < bd) { bd = d; best = m; bestAt = at; }
        }
        if (!best) continue;
        allyBlow_ = true;   // the leap is the spell's, not a new blow: no ambush, no Drinker Rune
        hitFoe(best, c.damage, 0);
        allyBlow_ = false;
        for (int k = 0; k <= 4; ++k) {
            float u = k / 4.0f;
            fx({FxEvent::CAST_GLOW, {c.from.x + (bestAt.x - c.from.x) * u, c.from.y + 1.3f + 0.2f * sinf(u * 9.0f),
                                     c.from.z + (bestAt.z - c.from.z) * u}, {0, 0, 0}, Element::LIGHTNING, 1});
        }
        fx({FxEvent::SPELL_IMPACT, {bestAt.x, bestAt.y + 1.2f, bestAt.z}, {0, 0, 0}, Element::LIGHTNING, 1});
    }
    // Lava burns whoever stands in it, half a second at a time.
    for (auto& p : lavaPools_) {
        p.life -= deltaTime;
        p.tick -= deltaTime;
        if (p.tick > 0.0f) continue;
        p.tick = 0.5f;
        fx({FxEvent::SPELL_IMPACT, {p.pos.x, p.pos.y + 0.2f, p.pos.z}, {0, 0, 0}, Element::LAVA, 0});
        for (const auto& [m, at] : foesNear(p.pos, HiddenMagic::kLavaRadius)) { allyBlow_ = true; hitFoe(m, p.dps * 0.5f, -1); allyBlow_ = false; }
    }
    lavaPools_.erase(std::remove_if(lavaPools_.begin(), lavaPools_.end(), [](const LavaPool& p) { return p.life <= 0.0f; }), lavaPools_.end());
}

// --- The element ultimates (docs/ULTIMATES.md) ---------------------------------

void Simulation::beginUltimate(const std::string& name) {
    aegis_ = std::max(aegis_, 5.0f);
    cutIn_ = 0.9f;
    cutInShot_ = 1.25f;
    pickCutSide();
    cineCue(name);
    camPunch_ = std::max(camPunch_, 0.8f);
}

// Every foe between `from` and `to` metres of `at`. once: only those the wave hasn't reached yet.
void Simulation::stormHit(const Vector3& at, float from, float to, float share, int reel, bool once) {
    for (const auto& [m, p] : foesNear(at, to)) {
        float dx = p.x - at.x, dz = p.z - at.z;
        if (dx * dx + dz * dz < from * from) continue;
        if (once) {
            if (std::find(storm_.struck.begin(), storm_.struck.end(), m) != storm_.struck.end()) continue;
            storm_.struck.push_back(m);
        }
        spellStrike(m, storm_.spell, storm_.scale * share, storm_.skill, reel);
    }
}

// Draws the foes within r toward `at` (metres a second) and round it. The big ones hold their ground better.
void Simulation::moveFoes(const Vector3& at, float r, float in, float round, float dt) {
    auto move = [&](Vector3& p, MonsterClass cls) {
        float dx = at.x - p.x, dz = at.z - p.z, d = sqrtf(dx * dx + dz * dz);
        if (d > r || d < 1.3f) return;
        float k = (cls >= MonsterClass::CAPTAIN ? 0.3f : 1.0f) * dt;
        Vector3 q = {p.x + (dx / d * in + dz / d * round) * k, p.y, p.z + (dz / d * in - dx / d * round) * k};
        solidsCollide(q, 0.5f, q.y);
        siloCollide(q, 0.5f);
        if (inHall_) DungeonHall::collide(q, 0.5f, 0.0f, 0.0f);
        p.x = q.x; p.z = q.z;
    };
    if (currentMonster_ && !isMonsterDying_) move(enemyPos_, currentMonster_->getMonsterClass());
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& m : squadMonsters_) if (m.monster && !m.falling()) move(m.pos, m.monster->getMonsterClass());
}

void Simulation::startUltStorm() {
    storm_ = UltStorm{};
    storm_.on = true;
    storm_.element = activeCast_.element;
    storm_.spell = activeCast_.spell;
    storm_.skill = activeCast_.skill;
    storm_.scale = activeCast_.scale;
    // Round the caster with a staff; otherwise where it's aimed.
    Vector3 at = playerPos_;
    if (activeCast_.hands != CAST_STAFF) {
        float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
        at = spellTarget() ? enemyPos_ : Vector3{playerPos_.x + sinf(yaw) * 5.0f, 0.0f, playerPos_.z + cosf(yaw) * 5.0f};
    }
    at.y = groundHeight(at.x, at.z);
    storm_.at = at;
    fx({FxEvent::SPELL_IMPACT, {at.x, at.y + 1.2f, at.z}, {0, 0, 0}, storm_.element, (int) SpellTier::ULTIMATE});   // its circle, burned into the ground
    playSfx(SFX_SWING_HEAVY);
    aout << "ULTIMATE: " << storm_.spell.name << " at " << at.x << "," << at.z << ", " << foesNear(at, kUltRadius).size() << " within " << kUltRadius << " m" << std::endl;
}

// All of it at once: everyone in reach is thrown, and the world slows to see it.
void Simulation::ultFinale() {
    const Vector3& c = storm_.at;
    const int nova = (int) SpellTier::NOVA;
    fx({FxEvent::SPELL_IMPACT, {c.x, c.y + 1.2f, c.z}, {0, 0, 0}, storm_.element, (int) SpellTier::ULTIMATE});
    fx({FxEvent::SLAM, c, {0, 0, 0}, Element::NONE, 0, true, kUltRadius / 3.2f});
    for (int k = 0; k < 7; k++) {
        float a = 6.2832f * k / 7, r = kUltRadius * 0.55f;
        Vector3 p = {c.x + sinf(a) * r, 0.0f, c.z + cosf(a) * r};
        p.y = groundHeight(p.x, p.z);
        fx({FxEvent::SPELL_IMPACT, {p.x, p.y + 1.2f, p.z}, {0, 0, 0}, storm_.element, nova});
    }
    int n = (int) foesNear(c, kUltRadius).size();
    stormHit(c, 0.0f, kUltRadius, 1.6f, (int) Reaction::LAUNCH - 1);
    cineCue("!");
    camShake_ = std::max(camShake_, 1.4f);
    camPunch_ = std::max(camPunch_, 1.0f);
    hitStop_ = std::max(hitStop_, 0.12f);
    slowMo_ = std::max(slowMo_, 0.8f);
    playSfxAt(SFX_THUD, c);
    playSfx(SFX_HIT_HEAVY);
    aout << "ULTIMATE: " << storm_.spell.name << " ends on " << n << std::endl;
}

void Simulation::stepUltStorm(float dt) {
    if (!storm_.on || dt <= 0.0f) return;
    if (!player_ || playerDying_) { storm_ = UltStorm{}; return; }
    storm_.t += dt;
    const float t = storm_.t, R = kUltRadius;
    const Vector3 c = storm_.at;
    auto ground = [&](float a, float r) {
        Vector3 p = {c.x + sinf(a) * r, 0.0f, c.z + cosf(a) * r};
        p.y = groundHeight(p.x, p.z);
        return p;
    };
    auto burst = [&](const Vector3& p, SpellTier tier) { fx({FxEvent::SPELL_IMPACT, {p.x, p.y + 1.2f, p.z}, {0, 0, 0}, storm_.element, (int) tier}); };
    float ends = 2.6f;
    if (!storm_.finished) switch (storm_.element) {
        case Element::WATER: {
            // A wall of water runs out from the middle, then drags everyone back in with it.
            ends = 2.5f;
            while (storm_.beat < 8 && t >= 0.16f * storm_.beat) {
                float r = R * (storm_.beat + 1) / 8.0f;
                for (int k = 0, n = 4 + storm_.beat; k < n; k++) burst(ground(6.2832f * k / n + 0.4f * storm_.beat, r), SpellTier::SPIKES);
                stormHit(c, 0.0f, r, 0.5f, 1, true);
                playSfxAt(SFX_THUD, c, 0.6f);
                camShake_ = std::max(camShake_, 0.45f);
                ++storm_.beat;
            }
            if (t > 1.35f) {
                moveFoes(c, R, 6.5f, 2.0f, dt);
                float r = R * std::max(0.1f, 1.0f - (t - 1.35f) / 1.15f);
                for (int k = 0; k < 4; k++) {
                    float a = 1.5708f * k + t * 2.5f;
                    Vector3 p = ground(a, r);
                    fx({FxEvent::SPELL_TRAIL, {p.x, p.y + 0.7f, p.z}, {-sinf(a), 0.0f, -cosf(a)}, storm_.element, (int) SpellTier::SPEARS, false, dt});
                }
            }
            break;
        }
        case Element::WIND: {
            // A cyclone: it draws them in and whirls them round.
            ends = 2.6f;
            moveFoes(c, R, 4.0f, 6.0f, dt);
            for (int k = 0; k < 5; k++) {
                float up = fmodf(t * 1.1f + k * 0.2f, 1.0f);             // each arm climbs, wider as it goes
                float a = t * 7.0f + 1.2566f * k + up * 5.0f, r = 1.2f + 3.8f * up;
                Vector3 p = ground(a, r);
                fx({FxEvent::SPELL_TRAIL, {p.x, c.y + 0.4f + 7.0f * up, p.z}, {cosf(a), 0.25f, -sinf(a)}, storm_.element, (int) SpellTier::SPEARS, false, dt});
            }
            while (storm_.beat < 6 && t >= 0.4f * (storm_.beat + 1)) {
                stormHit(c, 0.0f, R, 0.1f, 0);
                burst(ground(1.9f * storm_.beat, 2.5f + 1.2f * storm_.beat), SpellTier::SPIKES);
                playSfxAt(SFX_SWING_HEAVY, c, 0.8f);
                camShake_ = std::max(camShake_, 0.35f);
                ++storm_.beat;
            }
            break;
        }
        case Element::EARTH: {
            // The ground breaks open in rings, each further out, and then all of it heaves.
            ends = 2.1f;
            while (storm_.beat < 5 && t >= 0.3f * storm_.beat) {
                float r = R * (storm_.beat + 1) / 5.0f;
                for (int k = 0, n = 4 + 2 * storm_.beat; k < n; k++) {
                    Vector3 p = ground(6.2832f * k / n + 0.5f * storm_.beat, r - R / 10.0f);
                    burst(p, SpellTier::SPIKES);
                    if (k % 2 == 0) fx({FxEvent::SLAM, p, {0, 0, 0}, Element::NONE, 0, true, 0.75f});
                }
                stormHit(c, r - R / 5.0f, r, 0.5f, 1);
                playSfxAt(SFX_THUD, c);
                camShake_ = std::max(camShake_, 0.8f);
                ++storm_.beat;
            }
            break;
        }
        default: {
            // Fire: burning rock out of the sky, on them and round them, and last the one that ends it.
            ends = 2.9f;
            while (storm_.beat < 13 && t >= 0.15f * storm_.beat) {
                bool last = storm_.beat == 12;
                Vector3 to = ground(aiRand() * 6.2832f, R * 0.8f * sqrtf(aiRand()));
                if (auto foes = foesNear(c, R); !last && storm_.beat % 2 == 0 && !foes.empty()) to = foes[(storm_.beat / 2) % foes.size()].second;
                if (last) to = c;
                to.y = groundHeight(to.x, to.z);
                storm_.rocks.push_back({{to.x - 5.0f, to.y + 17.0f, to.z - 3.0f}, to, 0.0f, last ? 1.05f : 0.6f});
                ++storm_.beat;
            }
            for (size_t i = 0; i < storm_.rocks.size();) {
                auto& k = storm_.rocks[i];
                k.t += dt;
                bool big = k.life > 1.0f;
                float u = std::min(1.0f, k.t / k.life);
                Vector3 d = {k.to.x - k.from.x, k.to.y - k.from.y, k.to.z - k.from.z};
                float len = std::max(0.1f, sqrtf(d.x * d.x + d.y * d.y + d.z * d.z));
                fx({FxEvent::SPELL_TRAIL, {k.from.x + d.x * u, k.from.y + d.y * u, k.from.z + d.z * u}, {d.x / len, d.y / len, d.z / len},
                    storm_.element, (int) (big ? SpellTier::ULTIMATE : SpellTier::SPEARS), false, dt});
                if (u < 1.0f) { ++i; continue; }
                Vector3 to = k.to;
                storm_.rocks.erase(storm_.rocks.begin() + i);
                if (big) continue;   // the finale is its landing
                burst(to, SpellTier::SPEARS);
                fx({FxEvent::SLAM, to, {0, 0, 0}, Element::NONE, 0, true, 0.8f});
                stormHit(to, 0.0f, 3.0f, 0.35f, 1);
                playSfxAt(SFX_THUD, to, 0.8f);
                camShake_ = std::max(camShake_, 0.55f);
            }
            break;
        }
    }
    if (!storm_.finished && t >= ends) {
        storm_.finished = true;
        storm_.t = 100.0f;
        ultFinale();
    } else if (storm_.finished && t > 101.2f) storm_ = UltStorm{};   // (the camera stays wide to see them land)
}

// --- Out of the dark (the close views; Cameron, 29 Nov) ----------------------

Vector3 Simulation::darkSpot(float sideDeg, float dist) const {
    auto at = [&](float deg, float d) {
        float a = camYawRad_ + deg * (3.14159265f / 180.0f);   // the camera looks along (-sin, -cos)
        return Vector3{playerPos_.x - sinf(a) * d, 0.0f, playerPos_.z - cosf(a) * d};
    };
    float here = groundHeight(playerPos_.x, playerPos_.z);
    // The first open ground near the way asked for: further round first, then nearer.
    for (float d = dist; d >= 8.0f; d -= 2.0f)
        for (float turn : {0.0f, 12.0f, -12.0f, 26.0f, -26.0f, 45.0f, -45.0f, 70.0f, -70.0f, 100.0f, -100.0f, 140.0f, -140.0f}) {
            Vector3 p = at(sideDeg + turn, d), q = p;
            clampToMapBounds(q);
            solidsCollide(q, 1.0f);
            siloCollide(q, 1.0f);
            if (fabsf(q.x - p.x) + fabsf(q.z - p.z) > 0.01f) continue;
            p.y = groundHeight(p.x, p.z);
            if (fabsf(p.y - here) < 2.5f) return p;
        }
    Vector3 p = at(sideDeg, 7.0f);
    clampToMapBounds(p);
    p.y = groundHeight(p.x, p.z);
    return p;
}

void Simulation::comeFromDark(size_t firstSquad, bool leader) {
    if (!closeView()) return;
    auto facing = [&](const Vector3& p) { return yawDegFromDirection(playerPos_.x - p.x, playerPos_.z - p.z); };
    const bool place = !indoors();   // (a room has no dark edge to come from: they come out of it where they stand)
    float side = (aiRand() < 0.5f ? -1.0f : 1.0f) * (25.0f + 20.0f * aiRand());
    if (leader) {
        if (place) { enemyPos_ = darkSpot(side, 15.0f); enemyYawDeg_ = facing(enemyPos_); }
        enemyBrain_.emerge = kEmergeTime;
    }
    int n = 0;
    for (size_t i = firstSquad; i < squadMonsters_.size(); i++, n++) {
        SquadMonster& m = squadMonsters_[i];
        float turn = 14.0f * (float) (n / 2 + 1) * (n % 2 ? -1.0f : 1.0f);
        if (place) { m.pos = darkSpot(side + turn, 15.0f + 1.5f * (float) (n % 3)); m.yawDeg = facing(m.pos); }
        m.brain.emerge = kEmergeTime + 0.15f * (float) (n + 1);   // one after another
    }
    squadAlerted_ = true;   // they come for you (so far off they wouldn't have noticed)
    aout << "DARK: " << n + (leader ? 1 : 0) << " come out of the dark, " << (place ? "off to one side" : "where they stand");
    if (leader) aout << ", the first " << hypotf(enemyPos_.x - playerPos_.x, enemyPos_.z - playerPos_.z) << " m off";
    aout << std::endl;
}

void Simulation::flyFree(Projectile& p, float deltaTime) {
    Vector3 d = {p.target.x - p.pos.x, p.target.y - p.pos.y, p.target.z - p.pos.z};
    float dist = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    auto burst = [&] {
        p.active = false;
        fx({FxEvent::SPELL_IMPACT, p.pos, {0, 0, 0}, p.element, p.tier});
    };
    if (dist < 0.1f) { burst(); return; }
    Vector3 heading = {d.x / dist, d.y / dist, d.z / dist};
    // In short steps, so a long frame can't carry it through anyone or a thin wall.
    for (float left = std::min(dist, p.speed * deltaTime); left > 0.0f;) {
        float go = std::min(left, 0.4f);
        left -= go;
        p.pos = {p.pos.x + heading.x * go, p.pos.y + heading.y * go, p.pos.z + heading.z * go};
        auto foes = foesNear(p.pos, 0.9f);
        if (!foes.empty()) {
            const Monster* m = foes.front().first;
            burst();
            player_->onOrderEvent(OrderSystem::ContractKind::SPELL_HITS);
            spellStrike(m, p.spell, p.scale, p.skillName, -1);
            aout << "COMBAT: a free spell hit someone" << std::endl;
            return;
        }
        Vector3 q = p.pos;
        solidsCollide(q, 0.1f, p.pos.y);
        siloCollide(q, 0.1f);
        if (fabsf(q.x - p.pos.x) + fabsf(q.z - p.pos.z) > 0.01f || p.pos.y < groundHeight(p.pos.x, p.pos.z)) {
            aout << "COMBAT: a free spell hit the scenery" << std::endl;
            burst();
            return;
        }
    }
    fx({FxEvent::SPELL_TRAIL, p.pos, heading, p.element, p.tier, false, deltaTime, p.start});
}

void Simulation::processHit(float damage, const std::string& specialEffect, const std::string& skillName, bool isHeavy) {
    // isMonsterDying_ guard: without it, landing another hit during the
    // ~1s death animation re-enters the isDead() branch below on an
    // already-dead monster - re-granting XP/loot/kills every hit and
    // re-resetting monsterDeathTimer_, which (with fast enough input) can
    // stall it at 1.0 forever and freeze the wave/squad from ever advancing.
    if (!currentMonster_ || isMonsterDying_) return;

    damage *= ambush(!squadAlerted_ && enemyBrain_.ai == EnemyAI::Idle);
    if (player_ && !allyBlow_) damage *= player_->fates().collarDamageMult();   // the generals in your collars (FateSystem.h)
    if (isProctor(*currentMonster_)) {
        proctorMeet(*currentMonster_);
        // His baton's stuck: from his back, every blow's a critical. Nothing says so; they find it.
        float dx = playerPos_.x - enemyPos_.x, dz = playerPos_.z - enemyPos_.z, d = sqrtf(dx * dx + dz * dz), a = enemyYawDeg_ * 3.14159265f / 180.0f;
        if (blowClock_ <= proctorStuckUntil_ && d > 0.01f && (sinf(a) * dx + cosf(a) * dz) / d <= kBehindCos && damage > 0.0f) {
            critRolled_ = 1;
            aout << "COMBAT: from behind the stuck Proctor, a sure critical" << std::endl;
            if (!story_.hasFlag("proctor_back") && ++proctorBackCrits_ >= 3) story_.setFlag("proctor_back");   // found: his card says so
        }
    }
    const bool crit = rollCrit(skillName) && damage > 0.0f;
    const bool rocked = crit || forceFlinch_ || forceTier_ >= 1;
    forceFlinch_ = false;
    if (crit) { damage *= Character::kCritDamage; hitStop_ = std::max(hitStop_, 0.07f); aout << "COMBAT: a critical hit" << std::endl; }
    if (isProctor(*currentMonster_)) damage = proctorBlow(*currentMonster_, damage, isHeavy, enemyBrain_.opened);
    damage = enemyWardTakes(enemyBrain_, *currentMonster_, damage, skillName);   // its ward first, if it has one
    float hpBefore = currentMonster_->getHealth();
    currentMonster_->takeDamage(damage);
    if (dealtOn_ != currentMonster_.get()) { dealtOn_ = currentMonster_.get(); dealtPlayer_ = dealtGuild_ = 0.0f; }
    if (guildBlow_) dealtGuild_ += hpBefore - currentMonster_->getHealth();   // (hired hands are the player's own)
    else dealtPlayer_ += hpBefore - currentMonster_->getHealth();
    drinkLife(hpBefore - currentMonster_->getHealth());
    if (player_ && !allyBlow_ && player_->unarmed()) player_->practise(UtilityPerks::TRANSFIGURATION, 0.5f);
    if (!allyBlow_) tutorial_.landed(story_.hasFlag("awakened"));   // the lessons count the player's own blows only
    monsterHitTimer_ = kHitFlashDuration;
    playSfx(isHeavy ? SFX_HIT_HEAVY : SFX_HIT);
    { static const int kImpact[5] = {SFX_IMPACT_BLADE, SFX_IMPACT_BLADE, SFX_IMPACT_BLUNT, SFX_IMPACT_AXE, SFX_IMPACT_BLADE};
      playSfxAt(kImpact[weaponSoundClass()], enemyPos_, 0.8f); }
    // A boss holds its swing through a flinch (Cameron: mashing a boss should get you killed); a parry or a heavy blow still stops it.
    const bool holdsSwing = bossFoe(*currentMonster_) && enemyBrain_.ai == EnemyAI::Attack && !enemyBrain_.strikeDone;
    if (rocked && holdsSwing) aout << "COMBAT: " << foeName(*currentMonster_) << " shrugs it off mid-swing" << std::endl;
    if (rocked && !holdsSwing && !noFlinch_ && !currentMonster_->has(AFFIX_UNSTOPPABLE)) triggerOneShot(enemyAnim_, currentEnemySkeletal(), "hit");

    // Add "Damage Text" proxy (a small cube that floats up). A story boss at its health
    // floor (Monster::setHealthFloor) shrugs the blow off: "Blocked" (-3), not a number.
    float shown = damage > 0.0f && currentMonster_->healthFloor() > 0.0f && hpBefore - currentMonster_->getHealth() <= 0.0f ? -3.0f : damage;
    activeDamageTexts_.push_back({shown, {enemyPos_.x, enemyPos_.y + 2.5f, enemyPos_.z}, 1.0f, true, false, crit});

    if (!specialEffect.empty()) aout << "COMBAT: " << specialEffect << std::endl;
    aout << "COMBAT: HIT! Damage: " << damage << " Monster HP: " << currentMonster_->getHealth() << std::endl;

    if (player_ && !skillName.empty()) player_->addCombatSkillExperience(skillName, 5.0f, isHeavy);

    if (currentMonster_->isDead() && isProctor(*currentMonster_) && proctorStage_ == 1) { proctorRises(); return; }
    if (currentMonster_->isDead()) {
        aout << "--- MONSTER DEFEATED! ---" << std::endl;
        playSfx(SFX_ENEMY_DIE);
        if (int cry = raceCry(currentMonster_->getRace(), true); cry >= 0) playSfxAt(cry, enemyPos_);
        isMonsterDying_ = true;
        monsterDeathTimer_ = 1.0f;
        // Rigged enemies fall with their death clip and are removed when it ends.
        if (const SkeletalModel* eSkel = currentEnemySkeletal(); eSkel && eSkel->hasClip("death")) {
            triggerOneShot(enemyAnim_, eSkel, "death");
            monsterDeathTimer_ = std::max(1.0f, eSkel->clipDuration("death") + 0.4f);
        }

        grantKillRewards(*currentMonster_, enemyPos_, skillName, isHeavy);
    }
}

void Simulation::grantKillRewards(const Monster& monster, const Vector3& pos, const std::string& skillName, bool isHeavy) {
    if (!player_) return;
    cineKill_ = std::max(cineKill_, isHeavy ? 2 : 1);

    if (!skillName.empty()) player_->addCombatSkillExperience(skillName, 10.0f, isHeavy);

    // Spawn Dust Particles - grounded at the monster's actual death spot
    // rather than a flat y, so they don't pop out of thin air above/below
    // the visible (undulating) forest terrain.
    float deathGroundY = groundHeight(pos.x, pos.z);
    const bool crumbles = !hasSoul(monster.getRace());   // the soul rule: the soulless go to ash (updateAshPiles)
    if (!crumbles)
        for (int i = 0; i < 30; ++i) {
            Vector3 vel = { (float)(rand()%100-50)/20.0f, (float)(rand()%100)/20.0f, (float)(rand()%100-50)/20.0f };
            fx({FxEvent::DUST, {pos.x, deathGroundY + 1, pos.z}, vel});
        }

    auto drops = LootSystem::generateLoot(monster, player_->getLevel(), player_->getLuckLevel(), &player_->perks());
    // A guild call's shares (by the work done) and a boss's first clear (claude/economy-guild-pitch.md).
    float share = 1.0f;
    if (guildCalledOn_ == &monster && dealtOn_ == &monster && dealtPlayer_ + dealtGuild_ > 0.0f) {
        share = dealtPlayer_ / (dealtPlayer_ + dealtGuild_);
        auto part = [share](int n) { return (int) floorf((float) n * share); };
        drops.gold = part(drops.gold); drops.stoneCount = part(drops.stoneCount);
        drops.componentCount = part(drops.componentCount); drops.metalCount = part(drops.metalCount);
        if (share < 0.3f) drops.gear.clear();   // [placeholder] a carried player doesn't take the gear
        flashNotice("Your share of the work: " + std::to_string((int) roundf(100.0f * share)) + "%. The guild takes the rest.");
        aout << "GUILD: share " << share << " (you " << (int) dealtPlayer_ << ", guild " << (int) dealtGuild_ << ")" << std::endl;
    }
    if (guildCalledOn_ == &monster)   // the guild goes home with the boss down
        allies_.erase(std::remove_if(allies_.begin(), allies_.end(), [](const Ally& a) { return a.guildmate >= 0; }), allies_.end());
    float firstClear = 1.0f;
    if (bossFoe(monster) && !monster.getName().empty() && !story_.hasFlag("first_" + monster.getName())) {
        story_.setFlag("first_" + monster.getName());
        firstClear = 3.0f;   // [placeholder] the first clear pays triple
        drops.gold *= 3;
        player_->addShards(5, "first clear");   // gems are earned in play [placeholder: 5 a boss]
        flashNotice("First clear: triple the reward, and 5 gems.");
        aout << "GUILD: first clear of " << monster.getName() << std::endl;
    }
    player_->practise(UtilityPerks::APPRAISAL, 1.0f + (float) (int) monster.getMonsterClass());
    {
        // The pile or pouch is there once the death clip ends (the soulless go to ash then).
        AshPile p;
        p.pos = {pos.x, deathGroundY, pos.z};
        p.loot = drops;
        p.ash = crumbles;
        p.hall = inHall_ && dungeon_.on;
        const SkeletalModel* skel = namedKind(monster, kindFor(monster.getRace(), monster.getMonsterClass())).skel;
        p.delay = skel && skel->hasClip("death") ? std::max(0.6f, skel->clipDuration("death") - 0.1f) : 0.9f;
        std::lock_guard<std::mutex> lock(lootMutex_);
        p.serial = ++ashSerial_;
        ashPiles_.push_back(p);
        if ((int) ashPiles_.size() > kAshPileCap) {   // too many to keep: the oldest is picked up for you
            player_->addLoot(ashPiles_.front().loot);
            ashPiles_.erase(ashPiles_.begin());
        }
    }
    ult_.kill((int) monster.getMonsterClass());
    player_->incrementKills();
    legendKill(monster, pos);
    dropLegendary(monster);
    if (monster.getMonsterClass() >= MonsterClass::ELITE) flasks_ = std::min(flaskMost(), flasks_ + 1);
    // The first boss, beaten: a weapon of the kind you carry, well ahead of its time, and a fourth potion for good.
    if (storyBoundTo_ && !hordeMode_ && !dungeon_.inside && story_.encounterId() == "proctor" && monster.getName() == "Proctor Dunmore") {
        story_.setFlag("beat_proctor");
        flasks_ = flaskMost();
        auto held = player_->getEquippedItem(Slot::HAND_R);
        if (auto prize = LootSystem::prize(held ? held->getWeaponKind() : WeaponKind::NONE, EquipmentRank::UNIQUE, player_->getLevel() + 2, "Proctor's")) {
            player_->addItemToInventory(prize, "prize");
            player_->celebrate(6, "Proctor Dunmore", prize->getName() + ";A fourth potion, for good");
            aout << "BOSS: beaten, " << prize->getName() << " " << prize->getStats().rawDamage << " damage" << std::endl;
        }
        requestAutosave();
    }
    story_.onKill((int) monster.getRace(), monster.getName());
    // The Horde's kinds count as Beast Men too ("Ambush the tribute guards").
    MonsterRace r = monster.getRace();
    if (r == MonsterRace::KOBOLD || r == MonsterRace::WEREWOLF || r == MonsterRace::BOUDA)
        story_.onKill((int) MonsterRace::BEAST_MEN, "");
    aout << "[KILLS: " << player_->getMonsterKills() << "]" << std::endl;
    int killClass = (int) monster.getMonsterClass();
    if (monster.getMonsterClass() >= MonsterClass::CAPTAIN) player_->onOrderEvent(OrderSystem::ContractKind::SLAY_LEADERS);
    addTrialScore(OrderSystem::kScorePerKillRank * (killClass + 1));

    int levelBeforeXP = player_->getLevel();
    float xpReward = monster.getXPReward() * share * (firstClear > 1.0f ? 2.0f : 1.0f);
    player_->addOverallExperience(xpReward, "kill");
    aout << "XP GAINED: " << xpReward << " (" << player_->getExperience() << "/" << player_->getXPToNextLevel()
         << " to Level " << (player_->getLevel() + 1) << ")" << std::endl;
    if (player_->getLevel() > levelBeforeXP) {
        aout << "!!! LEVEL UP! Now Level " << player_->getLevel() << " - " << player_->getSkillPoints()
             << " skill points available !!!" << std::endl;
    }

    aout << "LOOT DROPPED: " << drops.gold << " Gold, " << drops.stoneCount << " Mana Stones, " << drops.componentCount << " Components, "
         << drops.metalCount << " bars, " << (drops.gear.empty() ? std::string("no gear") : drops.gear[0]->getName()) << " (rank " << (int) monster.rank() << ")." << std::endl;

    // Spawn Loot Particles
    for (int i = 0; i < 10; ++i) {
        Vector3 vel = { (float)(rand()%100-50)/30.0f, (float)(rand()%100)/20.0f, (float)(rand()%100-50)/30.0f };
        fx({i < 5 ? FxEvent::LOOT_GOLD : FxEvent::LOOT_STONE, {pos.x, deathGroundY + 0.5f, pos.z}, vel});
    }
}

// Called from the UI thread on every joystick touch event - just records
// the stick vector. Movement itself happens per frame in
// updatePlayerMovement(), so speed no longer depends on how often the
// touchscreen reports events, and holding the stick still keeps moving.
void Simulation::handleMove(float dx, float dy) {
    float len = sqrtf(dx * dx + dy * dy);
    if (len > 1.0f) { dx /= len; dy /= len; } // circular, so diagonals aren't faster
    moveInputX_.store(dx);
    moveInputY_.store(dy);
}

void Simulation::updatePlayerMovement(float deltaTime) {
    const SkeletalModel* skel = currentPlayerSkeletal();
    // Authored clip speeds -> world units/s for the rig as actually drawn.
    float worldPerModelUnit = skel ? skel->normScale() * playerBodyScale() : 1.1f;
    float walkSpeed = kWardenWalkSpeedModel * worldPerModelUnit;
    float runSpeed = kWardenRunSpeedModel * worldPerModelUnit;
    if (player_) {   // Sprint, Long Stride, Pathfinder, Old Roads, Wolf's Run (UtilityPerks.h)
        float pace = player_->perks().runMult();
        runSpeed *= pace;
        if (player_->perks().has(UtilityPerks::MAP_PATHFINDER)) walkSpeed *= 1.03f;
        if (player_->slowed()) { walkSpeed *= 0.65f; runSpeed *= 0.6f; }   // an enemy's skill (EnemySkills.h); a roll is still a roll
        if (player_->isWardActive()) {   // a ward's extra (claude/wards.md): wind quickens your step, earth weighs it
            const float k = player_->getCurrentWard() == Element::WIND ? 1.1f : player_->getCurrentWard() == Element::EARTH ? 0.92f : 1.0f;
            walkSpeed *= k; runSpeed *= k;
        }
    }
    if (playerDying_) {
        // Hold the last frame of the fall instead of standing back up.
        if (skel && isDeathClip(playerAnim_.oneShot)) {
            // The greatsword leaves the hands partway through the fall.
            float drop = skel->clipEvent(playerAnim_.oneShot, "sword_drop");
            if (drop >= 0.0f && !gsDropped_ && playerAnim_.oneShotTime >= drop) {
                gsDropped_ = true;
                gsDropT_ = 0.0f;
                std::copy(gsGripM_, gsGripM_ + 16, gsDropM_);
            }
            if (gsDropped_) gsDropT_ += deltaTime;
            if (playerAnim_.oneShotTime + deltaTime >= skel->clipDuration(playerAnim_.oneShot) - 0.05f) return;
        }
        advanceAnimState(playerAnim_, skel, false, false, deltaTime);
        return;
    }

    bool canMove = player_ && (state_ == GameState::BASE || state_ == GameState::COMBAT);

    // Stick -> unit direction + 0..1 throw (rescaled past the deadzone).
    float sx = moveInputX_.load(), sy = moveInputY_.load();
    float stickLen = sqrtf(sx * sx + sy * sy);
    lastStick_ = canMove ? stickLen : 0.0f;
    Vector3 stickDir = {0, 0, 0};
    float stick = 0.0f;
    if (canMove && stickLen > kStickDeadzone) {
        // Screen-relative: rotate by the camera's yaw so "up" is always away from the camera.
        float c = cosf(camYawRad_), s = sinf(camYawRad_);
        float ux = sx / stickLen, uz = sy / stickLen;
        stickDir = {ux * c + uz * s, 0, -ux * s + uz * c};
        stick = std::min(1.0f, (stickLen - kStickDeadzone) / (1.0f - kStickDeadzone));
        autoTrack_.store(false);   // the stick takes over from auto-track
    }
    // Auto-track (the HUD's AUTO): run to the tracked quest's waypoint while the
    // stick is let go, going round solid things on the way. It waits while a
    // fight is on, and stops on arrival.
    else if (canMove && autoTrack_.load()) {
        float tx = 0.0f, tz = 0.0f;
        bool fight = state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_;
        if (!autoTrackTarget(tx, tz)) autoTrack_.store(false);
        else if (!fight && !playerDying_) {
            float dx = tx - playerPos_.x, dz = tz - playerPos_.z;
            float d = sqrtf(dx * dx + dz * dz);
            const float there = autoTrackPerson() ? Camp::kTalkRange - 0.4f : 2.5f;   // (2.5 m from Rewi, the ammo locker was what you could use)
            if (d < there) { autoTrack_.store(false); if (!story_.inEncounter()) autoArrived_.store(true); }   // (said over a fight or its closing scene, it's only in the way)
            else {
                float ux = dx / d, uz = dz / d;
                // Stuck (barely moved in a second while running): go round the other way.
                autoStuckTimer_ += deltaTime;
                if (autoStuckTimer_ >= 1.0f) {
                    float mx = playerPos_.x - autoStuckFrom_.x, mz = playerPos_.z - autoStuckFrom_.z;
                    if (mx * mx + mz * mz < 0.5f * 0.5f) { autoSide_ = -autoSide_; autoSteer_ = 0.0f; autoHold_ = 0.0f; autoSteerTimer_ = 0.0f; }
                    autoStuckTimer_ = 0.0f;
                    autoStuckFrom_ = playerPos_;
                }
                autoHold_ -= deltaTime;
                if ((autoSteerTimer_ -= deltaTime) <= 0.0f) {
                    autoSteerTimer_ = 0.2f;
                    // A way is blocked if something stands in it within 3 m (two probes: a wall
                    // was only seen 1.4 m off, too late to turn smoothly).
                    auto blockedAt = [&](float ax, float az, float r) {
                        Vector3 p{playerPos_.x + ax * r, 0.0f, playerPos_.z + az * r}, q = p;
                        solidsCollide(q, 0.5f);
                        siloCollide(q, 0.5f);
                        float mx = q.x - p.x, mz = q.z - p.z;
                        return mx * mx + mz * mz > 0.02f;
                    };
                    auto blocked = [&](float ax, float az) {
                        return blockedAt(ax, az, 1.4f) || (d > 3.0f && blockedAt(ax, az, 2.8f));
                    };
                    if (!blocked(ux, uz)) {
                        if (autoHold_ <= 0.0f) autoSteer_ = 0.0f;   // straight on, once the detour has had its time
                    } else {
                        // Keep the side already chosen while it's open (no flip-flopping at a wall).
                        float found = 0.0f;
                        for (int k = 1; k <= 6 && found == 0.0f; ++k)
                            for (int side : {autoSide_, -autoSide_}) {
                                float a = 0.5236f * (float) k * (float) side;
                                if (!blocked(ux * cosf(a) - uz * sinf(a), ux * sinf(a) + uz * cosf(a))) { found = a; autoSide_ = side; break; }
                            }
                        if (found != 0.0f) { autoSteer_ = found; autoHold_ = 0.6f; }
                    }
                }
                if (autoSteer_ != 0.0f) {
                    float c = cosf(autoSteer_), s = sinf(autoSteer_);
                    float rx = ux * c - uz * s, rz = ux * s + uz * c;
                    ux = rx; uz = rz;
                }
                stickDir = {ux, 0, uz};
                stick = 1.0f;
            }
        }
    }

    // Button presses queued by the UI thread (consumed every frame so a
    // press during another action is dropped rather than buffered).
    bool wantDodge = dodgeRequested_.exchange(false);
    updateLock(deltaTime);
    if (switchTargetRequested_.exchange(false)) cycleTarget();
    bool wantRoll = rollRequested_.exchange(false);
    bool wantAttack = attackAnimRequested_.exchange(false) && drinkT_ < 0.0f;   // (not with a flask at your lips)
    bool wantParry = parryAnimRequested_.exchange(false);
    {   // The PC's guard (F; guardTakes has what it does): the body holds the crossed-forearms guard (guard_x,
        // tools/warden/guard_pose.py) - into it on the press, held while the key is, let go with it. A blow's
        // flinch or a parry doesn't break it: the guard comes straight back. Weapons without the clip show the
        // style's parry motion on the press.
        // (A press and lift between two frames is still a press.)
        bool guard = pcGuardTap_.exchange(false) || pcGuard_.load();
        const std::string& now = playerAnim_.oneShot;
        guardOut_ = std::max(0.0f, guardOut_ - deltaTime);
        if (guard && !pcGuardWas_) {
            guardFresh_ = blowClock_ - guardAt_ > kGuardMash;
            guardAt_ = blowClock_;
            // A swing whose blow has landed gives way to the guard, as it does to a roll.
            if (freeMove_ && isAttackClip(now) && currentMove_ >= 0 && strikeDone_ && !gsCycling_) {
                stepLeft_ = 0.0f; playerAnim_.layered = false; currentMove_ = -1; comboQueued_ = false;
                beginCrossfade(playerAnim_);
                playerAnim_.oneShot.clear(); playerAnim_.oneShotTime = 0.0f; playerAnim_.oneShotRate = 1.0f;
            }
        }
        // A swing, a dodge or a roll leaves you open: the guard is only up once the body is free.
        if (debugAutoGuard_.load() && guard && blowClock_ - guardAt_ > 0.3f) pcGuard_.store(false);
        guardUp_ = guard && guardOut_ <= 0.0f && !isCastClip(now) && !isAttackClip(now) && !isDodgeClip(now) && now != "roll";
        // A perfect parry is in the press: for kPerfectGuard after it, held or let go (a tap counts).
        if (guardUp_ && guardFresh_ && blowClock_ - guardAt_ <= kPerfectGuard) parryUntil_ = guardAt_ + kPerfectGuard;
        else if (isAttackClip(now)) parryUntil_ = -1.0f;   // swinging instead
        if (player_) player_->setGuarding(guardUp_);
        updateBlockWard(guardUp_);
        if (guardUp_ && stick <= 0.0f && !firstPerson() && !lockedOn()) {
            // Standing with the guard up, you turn to whoever is swinging at you (the swing nearest landing), or else to the
            // nearest of them: it only holds what comes from in front. (In first person you look where you look.)
            const Threat* to = nullptr;
            float best = 1e9f;
            for (const auto& t : threats_) {
                float d = sqrtf((t.pos.x - playerPos_.x) * (t.pos.x - playerPos_.x) + (t.pos.z - playerPos_.z) * (t.pos.z - playerPos_.z));
                if (d > 6.0f) continue;
                float rank = t.windup >= 0.0f && d < t.reach + 0.5f ? -t.windup : 1.0f + d;
                if (rank < best) { best = rank; to = &t; }
            }
            if (to) playerYawDeg_ = turnToward(playerYawDeg_, yawDegFromDirection(to->pos.x - playerPos_.x, to->pos.z - playerPos_.z), 540.0f * deltaTime);
        }
        bool inGuard = now == "guard_x";
        if (guard && skel && skel->hasClip("guard_x") && !inGuard &&
            !isCastClip(now) &&   // (a spell cast with the guard still held used to be lost to it)
            !isAttackClip(now) && !isDodgeClip(now) && now != "roll") {   // (a swing, dodge or roll finishes first)
            triggerOneShot(playerAnim_, skel, "guard_x");
            currentMove_ = -1;
            if (pcGuardWas_) playerAnim_.oneShotTime = kGuardHoldAt;   // back into it after a flinch: straight to the hold
            inGuard = true;
        }
        // The guard is the chest and arms only: the legs walk (or stand) under it, at half speed (Cameron, 15 Dec).
        if (inGuard && playerAnim_.oneShot == "guard_x") playerAnim_.layered = true;
        if (guard && !pcGuardWas_ && skel && !skel->hasClip("guard_x") && (now.empty() || now == "hit")) {
            std::string clip = styled() ? gsClip("parry") : "parry";
            if (skel->hasClip(clip)) { triggerOneShot(playerAnim_, skel, clip); currentMove_ = -1; }
        }
        if (guard && inGuard && playerAnim_.oneShotTime >= kGuardHoldAt) {
            playerAnim_.oneShotTime = kGuardHoldAt;
            playerAnim_.oneShotRate = 0.0f;   // held
        }
        if (!guard && inGuard) {   // let go: back to the stance
            beginCrossfade(playerAnim_);
            playerAnim_.oneShot.clear();
            playerAnim_.oneShotTime = 0.0f;
            playerAnim_.oneShotRate = 1.0f;
        }
        pcGuardWas_ = guard;
        // The sword turns over in the hand as the guard comes up, and back as it goes (Renderer's buildHeldModel).
        float want = playerAnim_.oneShot == "guard_x" ? 1.0f : 0.0f;
        float step = deltaTime / kGuardGripTurn;
        guardGrip_ = want > guardGrip_ ? std::min(want, guardGrip_ + step) : std::max(want, guardGrip_ - step);
    }

    // What the current one-shot allows: roll/attack own the player's
    // movement until they finish (their root motion moves the player), the
    // dodge holds still until kDodgeCancelableAt, and hit/parry reactions
    // give way as soon as the stick moves.
    const std::string& action = playerAnim_.oneShot;
    float actionDuration = (skel && !action.empty()) ? std::max(0.001f, skel->clipDuration(action)) : 1.0f;
    bool dodgeLocked = isDodgeClip(action) && playerAnim_.oneShotTime / actionDuration < kDodgeCancelableAt;
    bool dashing = dodgeTimer_ > 0.0f || rollTimer_ > 0.0f; // fallback bursts when a rig lacks the clip
    bool attacking = isAttackClip(action) && !(action == "bow_aim_walk" ||
                     (bowAtFull_ && (action == "bow_long_draw_hold" || action == "bow_kyu_raise_draw")));
    bool casting = isCastClip(action);
    bool busy = action == "roll" || attacking || casting || dodgeLocked || dashing ||
                action == "gs_zw_grip_switch" || action == "gs_zw_grip_return";

    float yawRad = playerYawDeg_ * (3.14159265f / 180.0f);
    Vector3 facing = {sinf(yawRad), 0, cosf(yawRad)};
    auto startRootMotionAction = [&](const char* clipName) {
        triggerOneShot(playerAnim_, skel, clipName);
        playerAnim_.oneShotRate *= player_->perks().dodgeSpeedMult();   // Alteration's Timeslip
        rootMotionPrev_ = {0, 0, 0};
        rootMotionYawDeg_ = playerYawDeg_;
        playerVelocity_ = {0, 0, 0};
    };

    if (debugNoMana_.load()) player_->debugEmptyMana();
    // The quick attack set to a spell: a tap casts it (a hold is still the weapon's heavy, and the
    // release that ends a held cycle isn't a tap). Out of mana or collared, the weapon swings.
    if (wantAttack && canMove && !attackHeavyRequested_.load() && !(styled() && gsPressCycled_) && quickCast()) wantAttack = false;

    // A swing whose blow has landed gives way to a dodge or roll (free movement).
    bool cancelSwing = freeMove_ && attacking && currentMove_ >= 0 && strikeDone_ && !gsCycling_;
    if (canMove && (!busy || cancelSwing) && (wantRoll || wantDodge)) {
        if (cancelSwing) { stepLeft_ = 0.0f; playerAnim_.layered = false; }
        // consumeStamina() is what makes stamina an actual dodge/roll gate
        // (and feeds Athleticism's stamina-depletion XP).
        // Athleticism: Light Step makes both cheaper; Featherfoot lets 1 roll in 3 go free.
        float dodgeCost = (wantRoll ? kRollStaminaCost : kDodgeStaminaCost) * player_->perks().dodgeCostMult() * player_->tonicDodgeCost();
        if (wantRoll && player_->perks().has(UtilityPerks::ATH_FEATHERFOOT) && rand() % 3 == 0) dodgeCost = 0.0f;
        if (player_->consumeStamina(dodgeCost)) {
            evadePrev_ = evadeAt_; evadeAt_ = blowClock_; evadeCost_ = dodgeCost;
            if (wantRoll) {
                Vector3 dir = (stick > 0.0f) ? stickDir : facing;
                playerYawDeg_ = yawDegFromDirection(dir.x, dir.z);
                if (sprArmed() && skel && skel->hasRootMotion("spr_vault")) {
                    startRootMotionAction("spr_vault");
                } else if (skel && skel->hasRootMotion("roll")) {
                    startRootMotionAction("roll");
                } else {
                    dashDir_ = dir;
                    dashSpeed_ = kRollSpeed;
                    rollTimer_ = kRollDuration;
                }
                aout << "INPUT: Executing Roll!" << std::endl;
                tutorial_.rolled(true);
                legendDodge();
                playSfx(SFX_DODGE);
            } else {
                // The dodge clip is an in-place evasive lean, so the player
                // holds position for it rather than sliding.
                std::string side = styled() && !gsSheathed_ ? gsClip("dodge") : "dodge";
                if (skel && skel->hasClip(side)) {
                    if (gsCycling_) { gsCycling_ = false; currentMove_ = -1; gsReset(); }
                    triggerOneShot(playerAnim_, skel, side);
                    playerVelocity_ = {0, 0, 0};
                } else {
                    dashDir_ = (stick > 0.0f) ? stickDir : Vector3{-facing.x, 0, -facing.z};
                    dashSpeed_ = kDodgeSpeed;
                    dodgeTimer_ = kDodgeDuration;
                }
                player_->addSkillExperience("Luck", 1.0f);
                aout << "INPUT: Executing Dodge!" << std::endl;
                tutorial_.dodged(true);
                legendDodge();
                playSfx(SFX_DODGE);
            }
        } else {
            aout << "INPUT: Not enough stamina to " << (wantRoll ? "roll" : "dodge") << "!" << std::endl;
        }
    } else if (canMove && wantAttack && skel && (!busy || attacking) && !(styled() && gsPressCycled_)) {
        bool heavy = attackHeavyRequested_.load();
        int set = movesetInHand();
        if (isGsSet(set)) {
            if (gsSheathed_ && set != KAT_IAI_SET) { gsSheathed_ = false; gsSheath_.clear(); }   // a swing pulls it straight off the back
            if (set == MONTANTE_SET) heavy = false;   // the montante's hold is the cycle, not a heavy
        }
        int len = comboLengthOf(set);
        const char* bowClip = nullptr;
        if (set >= BOW_HORSE_SET && set <= BOW_KYU_SET && !attacking && !heavy) {
            float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
            if (currentMonster_ && dx * dx + dz * dz < kBashRange * kBashRange) bowClip = "bow_melee_bash";
            else if (set == BOW_HORSE_SET && stick > 0.3f) {
                float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
                float len2 = sqrtf(dx * dx + dz * dz);
                float toward = len2 > 0.01f ? (stickDir.x * dx + stickDir.z * dz) / len2 : 1.0f;
                bowClip = toward < -0.3f ? "bow_horse_back_shot" : "bow_horse_run_shot";   // moving away: shoot behind
                (void) yaw;
            }
        }
        if (set >= SPR_QIANG_SET && set <= SPR_SHLD_SET && !attacking && !heavy && currentMonster_ && !isMonsterDying_) {
            float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
            float d2 = dx * dx + dz * dz;
            if (d2 > kThrowRange * kThrowRange && d2 < kLockOnRange * kLockOnRange) bowClip = "spr_throw";
        }
        if (bowClip) {
            startMove(0, skel, bowClip);
        } else if (!attacking) {
            bool continueCombo = !heavy && comboGraceTimer_ > 0.0f && lastMove_ >= 0 && lastMove_ < len - 1;
            startMove(heavy ? kHeavyMove : (continueCombo ? comboNext(set, lastMove_) : 0), skel);
        } else if (heavy && isGsSet(currentMoveset_) && currentMoveset_ != MONTANTE_SET) {
            // A grip or guard change out of a swing: now if it's finished, else when it is.
            if (gsCancel_) startMove(kHeavyMove, skel); else gsHeavyQueued_ = true;
        } else if (!heavy && currentMove_ >= 0 && currentMove_ < comboLengthOf(currentMoveset_) - 1) {
            comboQueued_ = true;   // chained when this hit reaches its chainAt
        }
    } else if (canMove && wantParry && skel && (!busy || attacking)) {
        // A parry cuts a swing short. The spadone answers it at once.
        if (styled() && gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }
        if ((gsArmed() && gsStyle() == GsStyle::SPADONE) || ssArmed() || sprArmed() || lsArmed() || tbArmed() || dgArmed() || fstArmed() || (stfArmed() && !staffMuted()) || axArmed() || mhArmed() || katArmed() || chkArmed()) {   // a counter at once
            gsCycling_ = false;
            startMove(kExtraMove, skel);
        } else {
            std::string clip = styled() ? gsClip("parry") : "parry";
            gsCycling_ = false;
            triggerOneShot(playerAnim_, skel, clip);
            currentMove_ = -1;
            gsReset();
        }
        comboQueued_ = false;
    }
    // The release that ended a cycle isn't a tap.
    if (wantAttack && gsPressCycled_ && !attackHeld_.load()) gsPressCycled_ = false;

    // The casts activeCast_ is thrown with (SimShared.h).
    auto castSet = [&]() -> CastSet {
        if (activeCast_.spell.isWard) return activeCast_.plain ? CastSet{kWardPlain, 1} : wardCastFor(activeCast_.wardMove, activeCast_.hands);
        return activeCast_.plain ? CastSet{kCastCombo, 3} : castSetFor(activeCast_.element, activeCast_.tier, activeCast_.hands);
    };
    // Off-hand cast: start a queued one when free (or chain it once the
    // current cast has released its spell).
    {
        bool haveCast;
        { std::lock_guard<std::mutex> lock(castMutex_); haveCast = !castQueue_.empty(); }
        const CastStep& now = castSet().steps[castStep_];
        bool chainCast = casting && castReleased_ && now.chainAt >= 0.0f && playerAnim_.oneShotTime >= now.chainAt;
        if (haveCast && canMove && skel && skel->hasClip("cast") && (!busy || chainCast)) {
            const CastStep* was = castSet().steps;   // the casts being chained from
            { std::lock_guard<std::mutex> lock(castMutex_); activeCast_ = castQueue_.front(); castQueue_.erase(castQueue_.begin()); }
            // The combo goes on while the same set of casts is thrown; another starts its own.
            auto inRight = player_->getEquippedItem(Slot::HAND_R);
            activeCast_.hands = inRight ? (inRight->getWeaponKind() == WeaponKind::MAGE_STAFF ? CAST_STAFF : CAST_ARMED)
                              : player_->getEquippedItem(Slot::HAND_L) ? CAST_ARMED : CAST_BARE;
            if (activeCast_.hands == CAST_STAFF && gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }   // straight off the back
            CastSet set = castSet();
            if (!skel->hasClip(set.steps[0].clip)) { activeCast_.plain = true; set = {kCastCombo, 3}; }
            int step = chainCast && set.steps == was ? castStep_ + 1 : 0;
            if (step >= set.count || !skel->hasClip(set.steps[step].clip)) step = 0;
            castStep_ = step;
            const CastStep& next = set.steps[step];
            lockOnNearest();   // face the target before the spell leaves the hand
            triggerOneShot(playerAnim_, skel, next.clip);
            playSfx(SFX_SPELL);
            playerAnim_.oneShotRate = next.rate;
            activeCast_.scale = next.damageScale;
            if (activeCast_.tier == (int) SpellTier::ULTIMATE) beginUltimate(activeCast_.spell.name);
            aout << "COMBAT: Spell combo cast " << (step + 1) << " (" << next.clip << ")" << std::endl;
            castReleased_ = false;
            // On the move the chest and arms cast over running legs, as the combo cuts do. (It used to
            // stop the player, then let the stick slide them along in the whole-body pose.)
            playerAnim_.layered = freeMove_ && lastStick_ > 0.25f;
            if (!playerAnim_.layered) playerVelocity_ = {0, 0, 0};
        }
    }
    // Knocked out of a cast before the spell left the hand: it's lost (the hand's glow used to stay lit).
    if (!castReleased_ && !isCastClip(playerAnim_.oneShot)) {
        castReleased_ = true;
        if (activeCast_.tier == (int) SpellTier::ULTIMATE) ult_.refund();   // it never left the hand
        aout << "COMBAT: cast interrupted" << std::endl;
    }
    if (isCastClip(playerAnim_.oneShot)) {
        if (freeMove_ && !playerAnim_.layered && stick > 0.3f) {   // the stick pushed mid-cast
            beginCrossfade(playerAnim_);
            playerAnim_.layered = true;
        }
        const CastStep& cast = castSet().steps[castStep_];
        if (!castReleased_ && offhandValid_.load()) {
            fx({FxEvent::CAST_GLOW, castPoint(cast.hand == 2 ? 0 : cast.hand), playerPos_, activeCast_.element, activeCast_.tier, false, deltaTime});
            float face = playerYawDeg_ * (3.14159265f / 180.0f);
            fx({FxEvent::CAST_CIRCLE, castCircleAt(cast.hand, activeCast_.tier), {sinf(face), 0.0f, cosf(face)}, activeCast_.element, activeCast_.tier, false,
                std::clamp(playerAnim_.oneShotTime / cast.release, 0.0f, 1.0f)});
            if (cast.hand == 2) fx({FxEvent::CAST_GLOW, castPoint(1), playerPos_, activeCast_.element, activeCast_.tier, false, deltaTime});
        }
        if (!castReleased_ && playerAnim_.oneShotTime + deltaTime * playerAnim_.oneShotRate >= cast.release) {
            castReleased_ = true;
            tutorial_.cast(true);
            Vector3 hand = castPoint(cast.hand), castFrom = castCircleAt(cast.hand, activeCast_.tier);
            static const char* kFrom[] = {"left hand", "right hand", "both hands", "staff"};
            aout << "COMBAT: cast with the " << kFrom[cast.hand] << ", reaching " << hypotf(hand.x - playerPos_.x, hand.z - playerPos_.z)
                 << " m; its circle " << hypotf(castFrom.x - playerPos_.x, castFrom.z - playerPos_.z) << " m ahead, "
                 << castFrom.y - groundHeight(playerPos_.x, playerPos_.z) << " m up" << std::endl;
            if (activeCast_.spell.isWard) {
                raiseWard(activeCast_.element, activeCast_.spell.level);
                playSfx(SFX_SWING_HEAVY);
            } else {
            {
                float face = playerYawDeg_ * (3.14159265f / 180.0f);
                fx({FxEvent::CAST_BURST, castFrom, {sinf(face), 0.0f, cosf(face)}, activeCast_.element, activeCast_.tier});
            }
            if (cast.clip[0] == 'm') {   // a styled cast (mag_): the blow's own sound
                playSfx(activeCast_.tier >= (int) SpellTier::SPIKES ? SFX_SWING_HEAVY : SFX_SWING_LIGHT);
            }
            if (activeCast_.tier == (int) SpellTier::ULTIMATE) {
                startUltStorm();
            } else if (spellTarget()) {
                auto result = CombatSystem::calculateDamageToMonster(*player_, *currentMonster_, activeCast_.spell);
                spawnProjectile(castFrom, {enemyPos_.x, enemyPos_.y + 1.2f, enemyPos_.z}, result.damage * activeCast_.scale, true, result.specialEffect, activeCast_.element, activeCast_.skill, false, activeCast_.tier);
                aout << "COMBAT: spell released at the target" << std::endl;
            } else {
                // Nobody to aim at: straight ahead, level with the circle.
                float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
                spawnProjectile(castFrom, {castFrom.x + sinf(yaw) * kLockOnRange, castFrom.y, castFrom.z + cosf(yaw) * kLockOnRange},
                                0.0f, true, "", activeCast_.element, activeCast_.skill, false, activeCast_.tier);
                Projectile& p = activeProjectiles_.back();
                p.free = true;
                p.spell = activeCast_.spell;
                p.scale = activeCast_.scale;
                aout << "COMBAT: spell released straight ahead" << std::endl;
            }
            }   // (not a ward)
        }
        if (stick > 0.0f && castReleased_ && playerAnim_.oneShotTime >= cast.cancelAt) {
            beginCrossfade(playerAnim_);
            playerAnim_.oneShot.clear();
            playerAnim_.oneShotTime = 0.0f;
        }
    }

    if (currentMove_ >= 0 && isAttackClip(playerAnim_.oneShot) && skel && !skel->clipEvents(playerAnim_.oneShot).empty()) {
        // A greatsword move: its own events say when it hits and when it can
        // chain or be cancelled.
        const std::string clip = playerAnim_.oneShot;
        float t0 = playerAnim_.oneShotTime, t1 = t0 + deltaTime * playerAnim_.oneShotRate;
        float dur = skel->clipDuration(clip);
        gsEvents(skel, clip, t0, std::min(t1, dur));
        bool drawHold = (clip == "bow_long_draw_hold" || clip == "bow_kyu_raise_draw" || clip == "bow_aim_walk");
        if (drawHold && currentMove_ == kHeavyMove) {
            if (!attackHeld_.load()) {
                // Let go: the arrow leaves, harder the longer it was held at full draw.
                bool kyu = currentMoveset_ == BOW_KYU_SET;
                float charge = bowAtFull_ ? 1.0f + std::min(1.0f, bowCharge_) * (kyu ? 1.2f : 0.8f) : 0.5f;
                startMove(kExtraMove, skel);
                strikeDamage_ *= charge;
                if (kyu && charge > 1.9f) aout << "COMBAT: a perfect shot" << std::endl;
            } else if (bowAtFull_) {
                bowCharge_ += deltaTime;
                const std::string hold = currentMoveset_ == BOW_KYU_SET ? "bow_kyu_raise_draw" : "bow_long_draw_hold";
                if (stick > 0.0f && skel->hasClip("bow_aim_walk")) {
                    if (clip != "bow_aim_walk") { beginCrossfade(playerAnim_); playerAnim_.oneShot = "bow_aim_walk"; playerAnim_.oneShotTime = 0.0f; }
                    playerAnim_.oneShotRate = 1.0f;
                    if (playerAnim_.oneShotTime + deltaTime >= skel->clipDuration("bow_aim_walk")) playerAnim_.oneShotTime = 0.0f;
                } else {
                    if (clip != hold) { beginCrossfade(playerAnim_); playerAnim_.oneShot = hold; }
                    playerAnim_.oneShotTime = std::max(0.0f, skel->clipEvent(hold, "draw_full"));
                    playerAnim_.oneShotRate = 0.0f;   // held at full draw
                }
                lockOnNearest();   // the aim stays on the target
            }
        } else if (clip == "kat_iai_ready" && currentMove_ == kHeavyMove && bowAtFull_) {
            // Iai: still, the hand on the hilt; let go and the draw-cut carries the charge.
            if (attackHeld_.load()) {
                bowCharge_ += deltaTime;
                playerAnim_.oneShotTime = std::max(0.0f, skel->clipEvent(clip, "draw_full"));
                playerAnim_.oneShotRate = 0.0f;
                lockOnNearest();
            } else {
                float charge = 1.0f + kIaiChargeMax * std::min(1.0f, bowCharge_ / 1.5f);
                bowAtFull_ = false;
                startMove(0, skel);
                strikeDamage_ *= charge;
                aout << "COMBAT: iai draw x" << charge << std::endl;
            }
        } else if ((clip == "fst_foc_cast_charged" || clip == "stf_cast_channel" || clip == "chk_nih_finger_spin") && currentMove_ == kHeavyMove && bowAtFull_) {
            // A held cast: the hands hold the gathered power at draw_full while
            // ATK is held, the charge growing; let go and the cast goes on.
            if (attackHeld_.load()) {
                bowCharge_ += deltaTime;
                playerAnim_.oneShotTime = std::max(0.0f, skel->clipEvent(clip, "draw_full"));
                playerAnim_.oneShotRate = 0.0f;
                lockOnNearest();
            } else {
                castCharge_ = 1.0f + std::min(1.0f, bowCharge_ / 1.5f);   // double at 1.5 s held
                playerAnim_.oneShotRate = 1.0f;
                bowAtFull_ = false;
                aout << "COMBAT: charged cast x" << castCharge_ << std::endl;
            }
        } else if (gsCycling_ && t1 >= dur - 1e-4f) {
            // The figure-eight goes round again while the button is held (and
            // the stamina lasts), stepping in or back with the stick.
            if (attackHeld_.load() && player_->consumeStamina(kCycleStaminaPerPass)) {
                float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
                float along = stick > 0.0f ? (stickDir.x * sinf(yaw) + stickDir.z * cosf(yaw)) * stick : 0.0f;
                const char* next = along > 0.4f ? "gs_mt_cycle_advance" : along < -0.4f ? "gs_mt_cycle_retreat" : "gs_mt_cycle";
                bool ownLoop = clip.rfind("tb_", 0) == 0 || clip.rfind("stf_", 0) == 0;   // the weave, the bo's spin
                if (ownLoop) next = clip.c_str();
                else if (!skel->hasClip(next)) next = "gs_mt_cycle";
                if (clip != next) { beginCrossfade(playerAnim_); playerAnim_.oneShot = next; }
                playerAnim_.oneShotTime = t0 - dur;   // advanceAnimState() adds this frame's step
                rootMotionPrev_ = {0, 0, 0};
                lockOnNearest();
                strikeHits_.clear();
                gsEvents(skel, next, 0.0f, std::max(0.0f, t1 - dur));
            } else {
                gsCycling_ = false;
                if (clip.rfind("tb_", 0) == 0 || clip.rfind("stf_", 0) == 0) startMove(kExtraMove, skel);   // the weave ends in the spin, the bo's in the sweep
                else startMove(kHeavyMove, skel);   // out of breath or let go: the spin clears the ground
            }
        } else if (gsHeavyQueued_ && gsCancel_ && currentMove_ < kHeavyMove) {
            startMove(kHeavyMove, skel);
        } else if (comboQueued_ && strikeDone_ && gsCancel_ && currentMove_ < comboLengthOf(currentMoveset_) - 1) {
            if (currentMoveset_ == LS_LICH_SET) chain_ = std::min(3, chain_ + 1);
            startMove(comboNext(currentMoveset_, currentMove_), skel);
            if (currentMoveset_ == LS_LICH_SET && chain_ > 0) {
                strikeDamage_ *= 1.0f + kChainBonus * chain_;
                aout << "COMBAT: chained x" << chain_ << std::endl;
            }
        } else if (stick > 0.0f && gsCancel_ && !gsCycling_) {
            beginCrossfade(playerAnim_);   // the swing is done - let the player move off
            std::string guard = skel->clipGuard(clip);
            if (!guard.empty()) gsIron_ = guard == "iron" || guard == "low";
            playerAnim_.oneShot.clear();
            playerAnim_.oneShotTime = 0.0f;
            lastMove_ = currentMove_;
            comboGraceTimer_ = kComboGrace;
            currentMove_ = -1;
            gsReset();
        }
    } else if (currentMove_ >= 0 && isAttackClip(playerAnim_.oneShot)) {
        const AttackMove& move = movesOf(currentMoveset_)[currentMove_];
        float nextTime = playerAnim_.oneShotTime + deltaTime * move.rate;
        if (!strikeDone_ && nextTime >= move.impact && move.damageMul > 0.0f) {   // (a guard change strikes nothing)
            if (currentMoveset_ == BOW_SET) looseArrow(); else performMeleeStrike();
            strikeDone_ = true;
        }
        if (comboQueued_ && strikeDone_ && move.chainAt >= 0.0f && playerAnim_.oneShotTime >= move.chainAt) {
            startMove(comboNext(currentMoveset_, currentMove_), skel);
        } else if (stick > 0.0f && playerAnim_.oneShotTime >= move.cancelAt) {
            beginCrossfade(playerAnim_); // swing is done - let the player move off
            playerAnim_.oneShot.clear();
            playerAnim_.oneShotTime = 0.0f;
            lastMove_ = currentMove_;
            comboGraceTimer_ = kComboGrace;
            currentMove_ = -1;
        }
    } else {
        if (currentMove_ >= 0) {   // clip just finished (or was interrupted)
            lastMove_ = currentMove_;
            comboGraceTimer_ = kComboGrace;
            gsReset();
            gsCycling_ = false;
            chain_ = 0;
            grabbed_ = false;
            parryWindow_ = false;
        }
        currentMove_ = -1;
        comboQueued_ = false;
        comboGraceTimer_ = std::max(0.0f, comboGraceTimer_ - deltaTime);
    }

    const std::string& current = playerAnim_.oneShot;
    dashing = dodgeTimer_ > 0.0f || rollTimer_ > 0.0f;
    // Free movement: before its blow lands, a swing can be steered toward the stick (or a
    // target ahead), and the blow follows the new facing; a cut short of its target steps in.
    if (freeMove_ && currentMove_ >= 0 && !current.empty() && isAttackClip(current) && !strikeDone_ && show_.kind == Showpiece::NONE) {
        float want = playerYawDeg_;
        bool turn = false;
        if (currentMonster_ && !isMonsterDying_) {
            float tx = enemyPos_.x - playerPos_.x, tz = enemyPos_.z - playerPos_.z;
            float td = sqrtf(tx * tx + tz * tz);
            float fy = playerYawDeg_ * 0.0174533f;
            float ahead = td > 0.01f ? (stick > 0.0f ? (stickDir.x * tx + stickDir.z * tz) / td
                                                     : (sinf(fy) * tx + cosf(fy) * tz) / td) : 0.0f;
            if (lockedOn() || (td < kStepInReach + 1.0f && ahead > 0.5f)) { want = yawDegFromDirection(tx, tz); turn = true; }   // aim at the foe ahead
        }
        if (!turn && stick > 0.0f) { want = yawDegFromDirection(stickDir.x, stickDir.z); turn = true; }
        if (turn) {
            float delta = std::fmod(want - playerYawDeg_ + 540.0f, 360.0f) - 180.0f;
            float maxTurn = kSwingSteerDegPerSec * deltaTime;
            playerYawDeg_ = std::fmod(playerYawDeg_ + std::clamp(delta, -maxTurn, maxTurn) + 540.0f, 360.0f) - 180.0f;
            rootMotionYawDeg_ = playerYawDeg_;   // the blow lands along the new facing
        }
    }
    if (stepLeft_ > 0.0f) {
        float go = std::min(stepLeft_, kStepInSpeed * deltaTime);
        playerPos_.x += stepDir_.x * go;
        playerPos_.z += stepDir_.z * go;
        stepLeft_ -= go;
        if (strikeDone_ || current.empty()) stepLeft_ = 0.0f;
    }
    // Pushing the stick mid-swing takes a combo cut onto the move (the legs run under it).
    if (freeMove_ && isComboTap(currentMoveset_, currentMove_) && !playerAnim_.layered && stick > 0.3f &&
        !current.empty() && isAttackClip(current) && show_.kind == Showpiece::NONE && !gsCycling_ &&
        movesOf(currentMoveset_)[currentMove_].damageMul > 0.0f && skel &&
        playerAnim_.oneShotTime < 0.8f * skel->clipDuration(current)) {
        beginCrossfade(playerAnim_);
        playerAnim_.layered = true;
    }
    if (skel && !current.empty() && skel->hasRootMotion(current) && !playerAnim_.layered) {
        // Root-motion action: move by exactly the clip's own travel this
        // frame, turned to the facing the action started with - the feet
        // and the body's path stay in sync by construction.
        float nextTime = std::min(playerAnim_.oneShotTime + deltaTime * playerAnim_.oneShotRate, skel->clipDuration(current));
        float motionTime = playerAnim_.rollEase && current == "roll" ? rollWarp(skel, nextTime)
                         : playerAnim_.cine ? cineWarp(skel, current, nextTime) : nextTime;
        Vector3 motion = skel->rootMotion(current, motionTime);
        float dx = motion.x - rootMotionPrev_.x, dz = motion.z - rootMotionPrev_.z;
        rootMotionPrev_ = motion;
        // Swings: the sideways lurch in the clip steadies with mastery
        // (forward steps stay - they carry the blow).
        if (currentMove_ >= 0) dx *= 1.0f - kSwingSteadyAtMastery * swingMastery_;
        // Athleticism's Long Roll: rolls carry further.
        if (player_ && (current == "roll" || current == "spr_vault")) { float m = player_->perks().dodgeReachMult(); dx *= m; dz *= m; }
        // A performed blow or cast (tools/warden/moves.py) stops short of whoever it's aimed at, not in them.
        if (dz > 0.0f && skel->clipPolished(current) && (isAttackClip(current) || isCastClip(current)) && show_.kind == Showpiece::NONE && currentMonster_ && !isMonsterDying_ &&
            !currentMonster_->isDead() && state_ == GameState::COMBAT) {
            float ex = enemyPos_.x - playerPos_.x, ez = enemyPos_.z - playerPos_.z, ed = sqrtf(ex * ex + ez * ez);
            float yr = rootMotionYawDeg_ * (3.14159265f / 180.0f);
            if (ed > 0.01f && (sinf(yr) * ex + cosf(yr) * ez) / ed > 0.5f)
                dz = std::min(dz, std::max(0.0f, ed - (kStrikeOffset + 0.45f * engagedSize())) / worldPerModelUnit);
        }
        float actionYaw = rootMotionYawDeg_ * (3.14159265f / 180.0f);
        float c = cosf(actionYaw), s = sinf(actionYaw);
        // Same yaw rotation Utility::buildModelMatrix() applies to the mesh.
        playerPos_.x += (c * dx + s * dz) * worldPerModelUnit;
        playerPos_.z += (-s * dx + c * dz) * worldPerModelUnit;
        // A whole-body swing drifts a little with the stick (free movement).
        float drift = freeMove_ && currentMove_ >= 0 && isAttackClip(current) && show_.kind == Showpiece::NONE ? kSwingDrift * runSpeed * stick : 0.0f;
        playerVelocity_ = {stickDir.x * drift, 0, stickDir.z * drift};
    } else if (dashing) {
        // Fixed-speed burst (only for rigs without a roll/dodge clip).
        playerVelocity_ = {dashDir_.x * dashSpeed_, 0, dashDir_.z * dashSpeed_};
        dodgeTimer_ = std::max(0.0f, dodgeTimer_ - deltaTime);
        rollTimer_ = std::max(0.0f, rollTimer_ - deltaTime);
        if (dodgeTimer_ <= 0.0f && rollTimer_ <= 0.0f) {
            float exitSpeed = std::min(dashSpeed_, runSpeed);
            playerVelocity_ = {dashDir_.x * exitSpeed, 0, dashDir_.z * exitSpeed};
        }
    } else {
        bool holdStill = isDodgeClip(current) && playerAnim_.oneShotTime /
                std::max(0.001f, skel ? skel->clipDuration(current) : 1.0f) < kDodgeCancelableAt;
        if (stick > 0.0f && !holdStill && (isHitClip(current) || isParryClip(current) || isDodgeClip(current) ||
                                           current == "gs_sp_guard_change" || current == "gs_sp_guard_change_back")) {
            // Moving cuts a reaction short (crossfading into locomotion).
            beginCrossfade(playerAnim_);
            playerAnim_.oneShot.clear();
            playerAnim_.oneShotTime = 0.0f;
        }

        float targetSpeed = 0.0f;
        if (stick > 0.0f && !holdStill) {
            if (stick < kWalkRunSplit) {
                float t = stick / kWalkRunSplit;
                targetSpeed = walkSpeed * (0.4f + (1.15f - 0.4f) * t);
            } else {
                float t = (stick - kWalkRunSplit) / (1.0f - kWalkRunSplit);
                targetSpeed = runSpeed * (0.8f + (1.0f - 0.8f) * t);
            }
        }
        if (playerAnim_.layered && !current.empty() && current != "guard_x")
            targetSpeed = std::min(targetSpeed, freeMove_ ? runSpeed * layeredRunShare(weaponWeight(current)) : walkSpeed * kLayeredSpeed);
        if (blocking_) targetSpeed = std::min(targetSpeed, walkSpeed * 0.6f);   // behind a raised shield
        if (playerAnim_.oneShot == "guard_x") targetSpeed *= kGuardMoveShare;   // the PC's held guard: half speed
        if (drinkT_ >= 0.0f) targetSpeed *= 0.5f;                               // drinking
        if (bowAtFull_) targetSpeed = std::min(targetSpeed, walkSpeed * 0.5f);  // at full draw
        // Locked on, you go round your target or back from it facing it: not as fast as running at it.
        const bool locked = lockedOn();
        if (locked && stick > 0.0f) {
            float ex = enemyPos_.x - playerPos_.x, ez = enemyPos_.z - playerPos_.z, el = std::max(0.01f, sqrtf(ex * ex + ez * ez));
            float along = (stickDir.x * ex + stickDir.z * ez) / el;   // 1 straight at it, -1 straight back
            float share = along > 0.7f ? 1.0f : along > -0.5f ? kLockSideShare : kLockBackShare;
            targetSpeed = std::min(targetSpeed, runSpeed * share);
        }
        Vector3 targetVel = {stickDir.x * targetSpeed, 0, stickDir.z * targetSpeed};
        float currentSpeed = sqrtf(playerVelocity_.x * playerVelocity_.x + playerVelocity_.z * playerVelocity_.z);
        float rate = (targetSpeed > currentSpeed) ? kMoveAcceleration : kMoveDeceleration;
        float diffX = targetVel.x - playerVelocity_.x, diffZ = targetVel.z - playerVelocity_.z;
        float diffLen = sqrtf(diffX * diffX + diffZ * diffZ);
        float maxStep = rate * deltaTime;
        if (diffLen <= maxStep) {
            playerVelocity_ = targetVel;
        } else {
            playerVelocity_.x += diffX / diffLen * maxStep;
            playerVelocity_.z += diffZ / diffLen * maxStep;
        }

        // Turn toward the stick (not the velocity) so facing responds as
        // soon as the thumb moves, at a capped rate so it reads as a turn.
        // Until the spell leaves the hand a cast faces its target, whichever way the legs go.
        bool aiming = isCastClip(current) && !castReleased_ && spellTarget();
        aiming = aiming || locked;
        if ((stick > 0.0f || aiming) && !holdStill) {
            float targetYaw = aiming ? yawDegFromDirection(enemyPos_.x - playerPos_.x, enemyPos_.z - playerPos_.z)
                                     : yawDegFromDirection(stickDir.x, stickDir.z);
            float delta = std::fmod(targetYaw - playerYawDeg_ + 540.0f, 360.0f) - 180.0f;
            float maxTurn = kTurnRateDegPerSec * deltaTime;
            playerYawDeg_ += std::max(-maxTurn, std::min(delta, maxTurn));
            playerYawDeg_ = std::fmod(playerYawDeg_ + 540.0f, 360.0f) - 180.0f;
        }
    }

    playerPos_.x += playerVelocity_.x * deltaTime;
    playerPos_.z += playerVelocity_.z * deltaTime;
    Vector3 unclamped = playerPos_;
    clampToMapBounds(playerPos_);
    if (inHall_) siloCollide(playerPos_, 0.4f);   // the hall's walls, fighting or not (the bodies' own pass is only in a fight)
    if (playerPos_.x != unclamped.x) playerVelocity_.x = 0.0f; // stop pushing into the world edge
    if (playerPos_.z != unclamped.z) playerVelocity_.z = 0.0f;

    // Locomotion clip + playback rate from actual ground speed: the walk/run
    // switch sits halfway between the walk zone's top speed and the run
    // zone's bottom, and the rate stretches each clip to the current speed
    // so planted feet stay planted.
    float speed = sqrtf(playerVelocity_.x * playerVelocity_.x + playerVelocity_.z * playerVelocity_.z);
    float gaitSwitchSpeed = (walkSpeed * 1.15f + runSpeed * 0.8f) * 0.5f;
    bool moving = speed > 0.1f;
    bool running = speed > gaitSwitchSpeed;
    float playbackRate = running ? speed / runSpeed : speed / walkSpeed;
    playbackRate = std::max(0.5f, std::min(playbackRate, 1.6f));
    // Backing away from what it's casting at: the legs run backwards.
    if (playerAnim_.layered && isCastClip(playerAnim_.oneShot) && moving) {
        float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
        if ((playerVelocity_.x * sinf(yaw) + playerVelocity_.z * cosf(yaw)) < -0.3f * speed) playbackRate = -playbackRate;
    }
    updateGreatsword(skel, deltaTime, stick, stickDir, canMove);
    bool gsOut = styled() && !gsSheathed_;
    playerAnim_.idleClip = gsOut ? gsClip("idle") : "idle";
    // The starting sword's own walk and run (tools/warden/sw_walk.py): the blade carried out from the hip, the
    // trunk leaning into the way he goes.
    bool swLoco = !gsOut && skel && movesetInHand() == ONE_HANDED_SET && skel->hasClip("sw_walk");
    playerAnim_.walkClip = gsOut ? gsClip("walk") : swLoco ? "sw_walk" : "walk";
    playerAnim_.runClip = gsOut ? gsClip("run") : swLoco ? "sw_run" : "run";
    if (lockedOn() && moving && skel) {
        // Its footwork while it faces its target: the step whose travel is nearest the way it's going, at that pace.
        float yaw = playerYawDeg_ * (3.14159265f / 180.0f), cy = cosf(yaw), sy = sinf(yaw);
        float lx = (cy * playerVelocity_.x - sy * playerVelocity_.z) / speed, lz = (sy * playerVelocity_.x + cy * playerVelocity_.z) / speed;
        if (lz < 0.7f) {
            const char* step = nullptr;
            float best = 0.35f;
            for (const char* c : {"strafeL", "strafeR"}) {
                if (!skel->hasClip(c)) continue;
                const LocoClip& l = locoClip(skel, c);
                float d = l.x * lx + l.z * lz;
                if (l.speed > 0.0f && d > best) { best = d; step = c; }
            }
            if (lz < -0.8f && skel->hasClip("back")) {   // straight back: the fighting step back (in place, about 1.5 m/s as drawn)
                playerAnim_.walkClip = playerAnim_.runClip = "back";
                playbackRate = std::clamp(speed / 1.5f, 0.6f, 1.9f);
            } else if (step) {
                playerAnim_.walkClip = playerAnim_.runClip = step;
                playbackRate = std::clamp(speed / (locoClip(skel, step).speed * playerBodyScale()), 0.6f, 2.6f);
            } else if (lz < -0.3f) playbackRate = -fabsf(playbackRate);
        }
    }
    {   // which walk plays, when it changes (a check for the weapon's own walk)
        static std::string lastWalk;
        if (playerAnim_.walkClip != lastWalk) { lastWalk = playerAnim_.walkClip; aout << "ANIM: walk " << lastWalk << " (moveset " << movesetInHand() << ")" << std::endl; }
    }
    advanceAnimState(playerAnim_, skel, moving, running, deltaTime, playbackRate);
    // Footsteps: two a locomotion cycle, by the ground underfoot (the walk and
    // run clips plant a foot near the start and the middle of their loop).
    if (skel && moving && playerAnim_.oneShot.empty() && !playerDying_) {
        float d = skel->clipDuration(playerAnim_.clip);
        if (d > 0.05f) {
            float ph = fmodf(playerAnim_.time, d) / d;
            for (float at : {0.02f, 0.52f})
                if ((footPhase_ < at && ph >= at) || (footPhase_ > ph && (ph >= at || footPhase_ < at)))
                    { pushSfx(surfaceAt(playerPos_.x, playerPos_.z), running ? 200 : 150, 128); break; }
            footPhase_ = ph;
        }
    } else footPhase_ = 0.0f;
}

void Simulation::handleAttack(bool isHeavy, long long durationMs) {
    // The button swings any time, fight or no fight (Cameron, 29 Nov: "even not in combat the fight
    // button doesn't work"): out of a fight the blow just cuts the air (every strike and throw checks
    // for a fight itself).
    if (!player_ || playerDying_) return;
    // (An attack is only an attack: the guard parries, on the PC and the phone alike. Cameron, 17 Dec 2026.)

    // The swing itself starts on the render thread (updatePlayerMovement())
    // and deals its damage there at the clip's impact moments, to whatever
    // is in front of the player - this used to fire a homing projectile at
    // the enemy's spot that hit from anywhere, whichever way the player
    // faced.
    attackHeavyRequested_.store(isHeavy);
    attackAnimRequested_.store(true);
}

void Simulation::handleAttackHold(bool down) {
    if (down) {
        attackDownMs_.store(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
        gsPressCycled_ = false;
    }
    attackHeld_.store(down);
}

void Simulation::setGreatswordStyle(int style) {
    style = std::clamp(style, 0, 2);
    gsStyle_.store(style);
    if (player_) player_->setGreatswordStyle(style);
    gsHalf_ = gsIron_ = false;   // each style starts in its first guard
    aout << "STYLE: greatsword style " << style << std::endl;
}

int Simulation::greatswordStyle() const { return player_ ? player_->getGreatswordStyle() : gsStyle_.load(); }

Simulation::GsStyle Simulation::gsStyle() const {
    return (GsStyle) std::clamp(player_ ? player_->getGreatswordStyle() : gsStyle_.load(), 0, 2);
}

WeaponKind Simulation::heldKind() const {
    auto w = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
    return w ? w->getWeaponKind() : WeaponKind::NONE;
}

int Simulation::sprStyle() const { return player_ ? std::clamp(player_->getFightingStyle(WeaponKind::SPEAR), 0, 2) : 0; }

bool Simulation::sprArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldKind() != WeaponKind::SPEAR) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("spr_qiang_idle") && skel->hasClip("spr_walk");
}

int Simulation::katStyle() const { return player_ ? std::clamp(player_->getFightingStyle(WeaponKind::KATANA), 0, 1) : 0; }

bool Simulation::katArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldKind() != WeaponKind::KATANA) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("kat_iai_ready") && skel->hasClip("kat_walk");
}

int Simulation::chkStyle() const { return player_ ? std::clamp(player_->getFightingStyle(WeaponKind::CHAKRAM), 0, 1) : 0; }

bool Simulation::chkArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldKind() != WeaponKind::CHAKRAM) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("chk_nih_idle") && skel->hasClip("chk_walk");
}

// A chakram leaves the hand at the engaged enemy, curving (`curve`: which
// way and how much), to strike it and up to kRingBounces more, then come back.
void Simulation::throwRing(float curve) {
    if (ringsOut_ >= kRings) { aout << "COMBAT: no rings in hand" << std::endl; return; }
    ringsOut_++;
    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
    Vector3 from = {playerPos_.x + sinf(yaw) * 0.6f, playerGroundedY_ + 1.3f, playerPos_.z + cosf(yaw) * 0.6f};
    Vector3 to = currentMonster_ && !isMonsterDying_ ? Vector3{enemyPos_.x, enemyPos_.y + 1.1f, enemyPos_.z}
                                                     : Vector3{from.x + sinf(yaw) * 8.0f, from.y, from.z + cosf(yaw) * 8.0f};
    spawnProjectile(from, to, strikeDamage_ * castCharge_, false, "", Element::NONE, strikeSkill_, false);
    Projectile& r = activeProjectiles_.back();
    r.chakram = true;
    r.bounces = heldLegend() == Legend::ENDLESS_RING ? 2 * kRingBounces + 1 : kRingBounces;   // twice as many foes
    r.curve = curve;
    r.speed = 13.0f;
    castCharge_ = 1.0f;
    aout << "COMBAT: ring thrown (" << ringsOut_ << " out)" << std::endl;
}

// Thrown rings: out along a curve, a strike, on to the next foe or home.
void Simulation::updateRings(float deltaTime) {
    for (auto& p : activeProjectiles_) {
        if (!p.active || !p.chakram) continue;
        if (p.returning) p.target = {playerPos_.x, playerGroundedY_ + 1.3f, playerPos_.z};
        Vector3 d = {p.target.x - p.pos.x, p.target.y - p.pos.y, p.target.z - p.pos.z};
        float dist = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
        if (dist < (p.returning ? 0.7f : 0.5f)) {
            if (p.returning && p.shield) { p.active = false; aout << "COMBAT: the shield comes back to the arm" << std::endl; continue; }
            if (p.returning) {
                p.active = false;
                ringsOut_ = std::max(0, ringsOut_ - 1);
                aout << "COMBAT: ring caught" << std::endl;
                const SkeletalModel* skel = currentPlayerSkeletal();
                if (chkArmed() && skel && playerAnim_.oneShot.empty() && !playerDying_) triggerOneShot(playerAnim_, skel, "chk_nih_catch");
                continue;
            }
            // A strike on whoever is here, then the next nearest it hasn't struck - or home.
            auto near = [&](const Vector3& q, float r) { float dx = q.x - p.pos.x, dz = q.z - p.pos.z; return dx * dx + dz * dz <= r * r; };
            if (p.shield) {
                // A thrown shield: whoever is here staggers.
                for (const auto& [m, at] : foesNear(p.pos, 1.3f))
                    if (std::find(p.struck.begin(), p.struck.end(), m) == p.struck.end()) { p.struck.push_back(m); hitFoe(m, p.damage, p.reel); break; }
                playSfx(SFX_CLANG);
            } else if (currentMonster_ && !isMonsterDying_ && near(enemyPos_, 1.2f) &&
                std::find(p.struck.begin(), p.struck.end(), currentMonster_.get()) == p.struck.end()) {
                p.struck.push_back(currentMonster_.get());
                processHit(currentMonster_->afterDefense(p.damage), "", p.skillName, false);
            } else {
                std::lock_guard<std::mutex> lock(squadMutex_);
                for (auto& m : squadMonsters_)
                    if (m.monster && !m.falling() && near(m.pos, 1.2f) &&
                        std::find(p.struck.begin(), p.struck.end(), m.monster.get()) == p.struck.end()) {
                        p.struck.push_back(m.monster.get());
                        strikeDamage_ = p.damage;
                        strikeSquadMember(m);
                        break;
                    }
            }
            fx({FxEvent::SLASH_HIT, p.pos, {0.8f, 0.0f, 0.6f}, Element::NONE, 0, false});
            bool next = false;
            if (p.bounces > 0) {
                std::lock_guard<std::mutex> lock(squadMutex_);
                float best = 6.0f * 6.0f;
                for (auto& m : squadMonsters_) {
                    if (!m.monster || m.falling() || std::find(p.struck.begin(), p.struck.end(), m.monster.get()) != p.struck.end()) continue;
                    float dx = m.pos.x - p.pos.x, dz = m.pos.z - p.pos.z;
                    if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; p.target = {m.pos.x, m.pos.y + 1.1f, m.pos.z}; next = true; }
                }
                if (!next && currentMonster_ && !isMonsterDying_ &&
                    std::find(p.struck.begin(), p.struck.end(), currentMonster_.get()) == p.struck.end()) {
                    p.target = {enemyPos_.x, enemyPos_.y + 1.1f, enemyPos_.z};
                    next = true;
                }
            }
            if (next) { p.bounces--; p.damage *= 1.1f; aout << "COMBAT: ring bounces on" << std::endl; }   // each bounce builds
            else p.returning = true;
            continue;
        }
        Vector3 dir = {d.x / dist, d.y / dist, d.z / dist};
        if (!p.returning && p.curve != 0.0f) {
            // Bend the flight: a sideways pull that fades as it closes in.
            float k = p.curve * std::min(1.0f, dist / 3.0f);
            dir = {dir.x + dir.z * k, dir.y, dir.z - dir.x * k};
            float l = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
            dir = {dir.x / l, dir.y / l, dir.z / l};
        }
        p.pos = {p.pos.x + dir.x * p.speed * deltaTime, p.pos.y + dir.y * p.speed * deltaTime, p.pos.z + dir.z * p.speed * deltaTime};
        if (p.shield) p.spin += deltaTime * 14.0f;   // the shield itself is drawn (drawThrownWeapons), spinning
        else fx({FxEvent::CHAKRAM, p.pos, dir});
        if (p.returning && dist > 40.0f) { p.active = false; ringsOut_ = std::max(0, ringsOut_ - 1); }   // lost: it comes home anyway
    }
}

int Simulation::axStyle() const {
    auto w = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
    if (w && w->getWeaponType() == WeaponType::TWO_HANDED) return 0;   // the Dane axe
    return player_ && player_->getFightingStyle(WeaponKind::AXE) == 2 ? 2 : 1;
}

bool Simulation::axArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldKind() != WeaponKind::AXE) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("ax_dane_idle") && skel->hasClip("ax_walk");
}

int Simulation::mhStyle() const {
    auto w = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
    if (!w) return 0;
    if (w->getName().find("Pollaxe") != std::string::npos) return 1;
    return w->getWeaponType() == WeaponType::TWO_HANDED ? 2 : 0;   // a great hammer, or the mace
}

bool Simulation::mhArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldKind() != WeaponKind::MACE) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("mh_mace_idle") && skel->hasClip("mh_walk");
}

int Simulation::fstStyle() const { return player_ ? std::clamp(player_->getFightingStyle(WeaponKind::FIST), 0, 2) : 0; }

bool Simulation::fstArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldKind() != WeaponKind::FIST) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("fst_cae_idle") && skel->hasClip("fst_walk");
}

bool Simulation::mageStaff() const { return !creatorMode_ && heldKind() == WeaponKind::MAGE_STAFF; }

bool Simulation::staffMuted() const { return mageStaff() && storyBoundTo_ && story_.magicHeld(); }

const Spell* Simulation::tapSpell() const {
    if (!player_) return nullptr;
    std::string name = player_->mageHands() ? player_->getQuickSpell() : "";
    if (name.empty() && mageStaff()) name = player_->bulletSpell();
    return name.empty() ? nullptr : player_->findSpellByName(name);
}

// A mage's staff is always the caster's (2). A melee staff is the quarterstaff (0) or bojutsu (1); one
// saved on the old caster's style is the quarterstaff.
int Simulation::stfStyle() const {
    if (heldKind() == WeaponKind::MAGE_STAFF) return 2;
    return player_ && player_->getFightingStyle(WeaponKind::STAFF) == 1 ? 1 : 0;
}

bool Simulation::stfArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || staffMuted() || (heldKind() != WeaponKind::STAFF && heldKind() != WeaponKind::MAGE_STAFF)) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("stf_qs_idle") && skel->hasClip("stf_walk");
}

// A weapon's `cast` (the focus gauntlets, the caster's staff): the first
// equipped spell if it can be cast, else raw force paid in mana. A held cast's
// charge multiplies it; the palm strike's is a burst on whoever it hits.
void Simulation::weaponCast(const std::string& clip) {
    if (!player_) return;
    if (clip == "fst_foc_ward") { aout << "COMBAT: ward raised" << std::endl; return; }   // the block is the ward
    const bool mage = mageStaff();
    bool fighting = mage ? spellTarget() : state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_;
    Element element = Element::NONE;
    std::string skill = strikeSkill_;
    int tier = 0;
    float damage = player_->getStrikePower() * 0.9f;
    std::string first = player_->firstSpell();
    const Spell* spell = mage ? tapSpell() : first.empty() ? nullptr : player_->findSpellByName(first);
    if (mage && (!spell || !player_->canCastSpell(*spell))) {   // magic or nothing: no raw force from its strike power
        hudFlash_.store(9);
        hudFlashTimer_.store(1.5f);
        castCharge_ = 1.0f;
        aout << "COMBAT: the mage's staff has no mana to cast with" << std::endl;
        return;
    }
    if (!spell) aout << "COMBAT: no spell slotted - raw force" << std::endl;
    else if (!player_->canCastSpell(*spell)) aout << "COMBAT: not enough mana for " << spell->name << " - raw force" << std::endl;
    if (spell && !spell->isWard && player_->canCastSpell(*spell) && (fighting || mage)) {
        aout << "COMBAT: weapon casts " << spell->name << std::endl;
        player_->castSpell(*spell);
        if (fighting) damage = CombatSystem::calculateDamageToMonster(*player_, *currentMonster_, *spell).damage;
        element = spell->element;
        skill = MagicSystem::getElementName(element);
        tier = (int) spell->tier;
        player_->addSkillExperience(skill, 1.0f);
    } else if (!player_->spendMana(kForceMana)) {
        aout << "COMBAT: no mana to cast" << std::endl;
        return;
    }
    damage *= castCharge_;
    const float charge = castCharge_;
    castCharge_ = 1.0f;
    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
    if (!fighting && mage) {   // straight ahead, as any spell with nobody to aim at
        Vector3 at = castCircleAt(3, tier);
        fx({FxEvent::CAST_BURST, at, {sinf(yaw), 0.0f, cosf(yaw)}, element, tier});
        spawnProjectile(at, {at.x + sinf(yaw) * kLockOnRange, at.y, at.z + cosf(yaw) * kLockOnRange}, 0.0f, true, "", element, skill, false, tier);
        Projectile& p = activeProjectiles_.back();
        p.free = true;
        p.spell = *spell;
        p.scale = charge;
        aout << "COMBAT: weapon cast straight ahead (x" << charge << ")" << std::endl;
        return;
    }
    if (!fighting) { aout << "COMBAT: cast (no target)" << std::endl; return; }
    bool staff = clip.rfind("stf_", 0) == 0;
    if (clip == "fst_foc_palm_strike") {
        // A burst from the palm on whoever it struck.
        float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
        if (dx * dx + dz * dz < 2.5f * 2.5f) {
            fx({FxEvent::SPELL_IMPACT, {enemyPos_.x, enemyPos_.y + 1.2f, enemyPos_.z}, {0, 0, 0}, element, tier});
            processHit(damage * 0.5f, "", skill, false);
        }
        aout << "COMBAT: palm burst" << std::endl;
        return;
    }
    Vector3 from = {playerPos_.x + sinf(yaw) * 0.6f, playerGroundedY_ + (staff ? 1.9f : 1.4f), playerPos_.z + cosf(yaw) * 0.6f};
    if (clip == "stf_cast_ground") {
        // The butt on the ground: the spell breaks out round the caster.
        Vector3 at = {playerPos_.x + sinf(yaw) * 1.2f, playerGroundedY_ + 0.2f, playerPos_.z + cosf(yaw) * 1.2f};
        spawnProjectile(at, at, damage, true, "", element, skill, false, tier);
        activeProjectiles_.back().area = 3.0f;
        aout << "COMBAT: ground cast (x" << damage << ")" << std::endl;
        return;
    }
    from = castCircleAt(staff ? 3 : 0, tier);   // out of a circle, like any spell
    fx({FxEvent::CAST_BURST, from, {sinf(yaw), 0.0f, cosf(yaw)}, element, tier});
    spawnProjectile(from, {enemyPos_.x, enemyPos_.y + 1.2f, enemyPos_.z}, damage, true, "", element, skill, false, tier);
    aout << "COMBAT: weapon cast " << damage << std::endl;
}

// The caestus's ground slam: a shockwave on everyone round the blow.
void Simulation::areaBlow() {
    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
    Vector3 at = {playerPos_.x + sinf(yaw) * 0.8f, playerGroundedY_ + 0.2f, playerPos_.z + cosf(yaw) * 0.8f};
    spawnProjectile(at, at, strikeDamage_ * 0.8f, false, "", Element::NONE, strikeSkill_, true);
    activeProjectiles_.back().area = 2.8f;
    fx({FxEvent::DUST, at, {0, 0, 0}});
    aout << "COMBAT: shockwave" << std::endl;
}

int Simulation::tbStyle() const { return player_ ? std::clamp(player_->getFightingStyle(WeaponKind::TWIN_BLADES), 0, 1) : 0; }

bool Simulation::tbArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldKind() != WeaponKind::TWIN_BLADES) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("tb_weave_idle") && skel->hasClip("tb_walk");
}

int Simulation::dgStyle() const { return player_ ? std::clamp(player_->getFightingStyle(WeaponKind::DAGGERS), 0, 2) : 0; }

bool Simulation::dgArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldKind() != WeaponKind::DAGGERS) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("dg_rev_idle") && skel->hasClip("dg_walk");
}

// A thrown knife (dg_throw_*): off the belt at the engaged enemy, turned
// spreadDeg aside (the fan).
void Simulation::throwKnife(float spreadDeg) {
    if (knives_ <= 0) { aout << "COMBAT: no knives left" << std::endl; return; }
    knives_--;
    if (state_ != GameState::COMBAT || !currentMonster_ || isMonsterDying_) {
        aout << "COMBAT: knife thrown at nothing (" << knives_ << " left)" << std::endl;
        return;
    }
    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
    Vector3 from = {playerPos_.x + sinf(yaw) * 0.5f, playerGroundedY_ + 1.5f, playerPos_.z + cosf(yaw) * 0.5f};
    Vector3 to = {enemyPos_.x, enemyPos_.y + 1.1f, enemyPos_.z};
    if (spreadDeg != 0.0f) {
        float a = spreadDeg * (3.14159265f / 180.0f), dx = to.x - from.x, dz = to.z - from.z;
        to.x = from.x + dx * cosf(a) + dz * sinf(a);
        to.z = from.z - dx * sinf(a) + dz * cosf(a);
    }
    spawnProjectile(from, to, strikeDamage_, false, "", Element::NONE, strikeSkill_, false);
    activeProjectiles_.back().speed = 18.0f;
    activeProjectiles_.back().thrown = 1;
    aout << "COMBAT: knife thrown (" << knives_ << " left)" << std::endl;
}

int Simulation::lsStyle() const { return player_ ? std::clamp(player_->getFightingStyle(WeaponKind::LONGSWORD), 0, 2) : 0; }

bool Simulation::lsArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldKind() != WeaponKind::LONGSWORD) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("ls_lich_idle") && skel->hasClip("ls_walk");
}

bool Simulation::shieldUser() const {
    return ssArmed() || (sprArmed() && sprStyle() == 2 && shieldStyle() != 0);
}

bool Simulation::gsArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldWeaponType() != WeaponType::TWO_HANDED) return false;
    if (heldKind() != WeaponKind::GREATSWORD) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("gs_walk") && skel->hasClip("gs_mt_idle");
}

std::string Simulation::gsClip(const char* role) const {
    std::string r = role;
    if (katArmed()) {
        if (r == "idle") return katStyle() == 0 && gsSheathed_ ? "kat_iai_ready" : "kat_ken_idle";
        if (r == "parry") return "kat_dodge";
        return "kat_" + r;
    }
    if (chkArmed()) {
        if (r == "idle") return chkStyle() == 1 ? "chk_held_idle" : "chk_nih_idle";
        if (r == "parry") return "chk_dodge";
        return "chk_" + r;
    }
    if (axArmed()) {
        if (r == "idle") return axStyle() == 0 ? "ax_dane_idle" : "ax_beard_idle";
        if (r == "parry") return "ax_dodge";
        return "ax_" + r;
    }
    if (mhArmed()) {
        int st = mhStyle();
        if (r == "idle") return st == 1 ? "mh_poll_idle" : st == 2 ? "mh_great_idle" : "mh_mace_idle";
        if (r == "parry") return "mh_dodge";
        return "mh_" + r;
    }
    if (fstArmed()) {
        int st = fstStyle();
        if (r == "idle") return st == 1 ? "fst_pank_idle" : st == 2 ? "fst_foc_idle" : "fst_cae_idle";
        if (r == "parry") return "fst_dodge";
        return "fst_" + r;
    }
    if (stfArmed()) {
        int st = stfStyle();
        if (r == "idle") return st == 1 ? "stf_bo_idle" : st == 2 ? "stf_cast_idle" : "stf_qs_idle";
        if (r == "parry") return "stf_dodge";
        return "stf_" + r;
    }
    if (tbArmed()) {
        if (r == "idle") return tbStyle() == 1 ? "tb_ls_idle" : "tb_weave_idle";
        if (r == "parry") return "tb_dodge";
        return "tb_" + r;
    }
    if (dgArmed()) {
        if (r == "idle") return dgStyle() == 0 ? "dg_rev_idle" : "dg_lock_idle";
        if (r == "parry") return "dg_dodge";
        return "dg_" + r;
    }
    if (lsArmed()) {
        int st = lsStyle();
        if (r == "idle") return st == 1 ? "ls_fior_idle" : st == 2 ? (gsHalf_ ? "ls_harn_idle" : "ls_lich_idle") : "ls_lich_idle";
        if (r == "parry") return "ls_dodge";
        return "ls_" + r;
    }
    if (sprArmed()) {
        int st = sprStyle() == 2 && !shieldStyle() ? 0 : sprStyle();
        if (r == "idle") {
            if (st == 2) return blocking_ ? "spr_shld_brace" : "spr_shld_idle";
            return st == 1 ? (gsIron_ ? "spr_fior_idle_low" : "spr_fior_idle_high") : "spr_qiang_idle";
        }
        if (r == "parry") return "spr_dodge";
        return "spr_" + r;   // walk, run, dodge, hit_light, hit_heavy, stagger, death
    }
    if (bowArmed()) {
        int st = bowStyle();
        if (r == "idle") return st == 1 ? "bow_long_idle" : st == 2 ? "bow_kyu_idle" : "bow_horse_idle";
        if (r == "parry") return "bow_dodge";
        return "bow_" + r;   // walk, run, dodge, hit_light, hit_heavy, stagger, death
    }
    if (ssArmed()) {
        int st = shieldStyle();
        if (r == "idle") {
            if (blocking_) return st == 2 ? "ss_wall_brace" : "ss_shield_raise";
            return st == 1 ? "ss_buck_idle" : st == 2 ? "ss_wall_idle" : "ss_round_idle";
        }
        if (r == "walk" || r == "run") {
            if (blocking_) return st == 2 ? "ss_wall_advance" : "ss_shield_raise";
            return "ss_" + r;
        }
        if (r == "parry") return st == 1 ? "ss_buck_bind" : "ss_shield_raise";
        return "ss_" + r;   // dodge, hit_light, hit_heavy, stagger, death
    }
    GsStyle st = gsStyle();
    if (r == "idle") {
        if (st == GsStyle::ZWEIHANDER) return gsHalf_ ? "gs_zw_half_idle" : "gs_zw_idle";
        if (st == GsStyle::SPADONE) return gsIron_ ? "gs_sp_guard_iron" : "gs_sp_guard_head";
        return "gs_mt_idle";
    }
    if (r == "walk" || r == "run" || r == "dodge" || r == "hit_light" || r == "hit_heavy" || r == "death") return "gs_" + r;
    if (r == "stagger") return "gs_stagger";
    if (r == "parry") return st == GsStyle::SPADONE ? "gs_sp_parry_riposte" : "gs_block";
    return r;
}

void Simulation::gsReset() {
    gsWindow_ = gsCancel_ = gsArmor_ = blockWindow_ = parryWindow_ = false;
    bowAtFull_ = false;
    bowCharge_ = 0.0f;
}

int Simulation::shieldStyle() const {
    auto s = player_ ? player_->getEquippedItem(Slot::HAND_L) : nullptr;
    if (!s || s->getWeaponKind() != WeaponKind::SHIELD) return 0;
    const std::string& n = s->getName();
    if (n.find("Buckler") != std::string::npos) return 1;
    if (n.find("Scutum") != std::string::npos || n.find("Tower") != std::string::npos) return 2;
    return 3;
}

bool Simulation::ssArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldWeaponType() != WeaponType::ONE_HANDED || !shieldStyle()) return false;
    if (heldKind() != WeaponKind::SWORD) return false;   // (the axe and the mace have shield styles of their own)
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("ss_walk") && skel->hasClip("ss_round_idle");
}

std::string Simulation::styledCode() const {
    if (gsArmed()) return "gs";
    if (ssArmed()) return "ss";
    if (bowArmed()) return "bow";
    if (sprArmed()) return "spr";
    if (lsArmed()) return "ls";
    if (tbArmed()) return "tb";
    if (dgArmed()) return "dg";
    if (fstArmed()) return "fst";
    if (stfArmed()) return "stf";
    if (axArmed()) return "ax";
    if (mhArmed()) return "mh";
    if (katArmed()) return "kat";
    if (chkArmed()) return "chk";
    return {};
}

int Simulation::bowStyle() const { return player_ ? std::clamp(player_->getFightingStyle(WeaponKind::BOW), 0, 2) : 0; }

bool Simulation::bowArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldWeaponType() != WeaponType::RANGED) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("bow_horse_idle") && skel->hasClip("bow_walk");
}

// A shot's release: the arrow leaves (a volley's comes down on an area).
void Simulation::bowRelease(const std::string& clip) {
    if (arrows_ <= 0) { aout << "COMBAT: the quiver is empty" << std::endl; return; }
    arrows_--;
    if (clip == "bow_long_volley") {
        if (state_ != GameState::COMBAT || !currentMonster_ || isMonsterDying_) return;
        float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
        Vector3 from = {playerPos_.x + sinf(yaw) * 0.6f, playerGroundedY_ + 1.9f, playerPos_.z + cosf(yaw) * 0.6f};
        spawnProjectile(from, {enemyPos_.x, enemyPos_.y + 0.3f, enemyPos_.z}, strikeDamage_, false, "", Element::NONE, strikeSkill_, false);
        activeProjectiles_.back().area = kVolleyRadius;
        activeProjectiles_.back().speed = 14.0f;
        return;
    }
    // Piercing Shot (Recruit Marksman 5): a shot at a foe 5 m or more off flies on through its line.
    if (canShow(Cinematic::PIERCING_SHOT) && cineCool_[Cinematic::PIERCING_SHOT] <= 0.0f && state_ == GameState::COMBAT &&
        currentMonster_ && !isMonsterDying_) {
        float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z, d = sqrtf(dx * dx + dz * dz);
        if (d >= 5.0f && d <= kBowRange) {
            float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
            Vector3 from = {playerPos_.x + sinf(yaw) * 0.6f, playerGroundedY_ + 1.45f, playerPos_.z + cosf(yaw) * 0.6f};
            Vector3 to = {from.x + dx / d * 16.0f, groundHeight(from.x + dx / d * 16.0f, from.z + dz / d * 16.0f) + 1.2f, from.z + dz / d * 16.0f};
            skillArrow(from, to, strikeDamage_ * 1.6f, 2, true, 42.0f);
            cineCool_[Cinematic::PIERCING_SHOT] = Cinematic::kSkills[Cinematic::PIERCING_SHOT].cooldown;
            camPunch_ = std::max(camPunch_, 0.5f);
            aout << "COMBAT: showpiece - piercing shot" << std::endl;
            return;
        }
    }
    looseArrow();
}

void Simulation::skillArrow(const Vector3& from, const Vector3& to, float damage, int tier, bool pierce, float speed, float area) {
    spawnProjectile(from, to, damage, false, "", Element::NONE, strikeSkill_, tier >= 2);
    Projectile& p = activeProjectiles_.back();
    p.speed = speed;
    p.thrown = 4;   // drawn as an arrow, point first
    p.reel = tier;
    p.pierce = pierce;
    p.area = area;
}

// --- Legendaries that change moves (Legendary.h, docs/LEGENDARIES.md) ----------------------

int Simulation::heldLegend() const {
    if (!player_) return Legend::NONE;
    auto w = player_->getEquippedItem(Slot::HAND_R);
    if (!w || !w->getLegend()) return Legend::NONE;
    // Only while it's the weapon in use: its kind's effect, whatever the style.
    return Legend::def(w->getLegend()).kind == w->getWeaponKind() ? w->getLegend() : Legend::NONE;
}

float Simulation::legendBase() const {
    float lv = player_ ? (float) player_->getLevel() : 1.0f;
    return std::max(strikeDamage_, 8.0f + 3.0f * lv);
}

void Simulation::legendBlow(const Monster* who, const Vector3& pos) {
    int lg = heldLegend();
    if (lg == Legend::NONE || !who) return;
    bool first = strikeHits_.size() == 1;   // the swing's first foe: once a swing
    // A big blow: a heavy cut, the held or extra move, or a combo's finishing cut (as blowTier has it).
    bool big = strikeHeavy_ || currentMove_ >= kHeavyMove ||
               (currentMove_ > 0 && currentMove_ == comboLengthOf(currentMoveset_) - 1);
    float base = legendBase();
    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
    Vector3 fwd = {sinf(yaw), 0.0f, cosf(yaw)};
    LegendEvent e{};
    switch (lg) {
        case Legend::ECHOING_EDGE:
            if (!first || ++legendSwings_ % 3) return;
            e.kind = LegendEvent::WAVE; e.t = 0.05f; e.damage = 0.8f * base; e.dir = fwd; e.element = Element::LIGHT;
            break;
        case Legend::FAULTLINE:
            if (!first || !big) return;
            e.kind = LegendEvent::LINE; e.t = 0.1f; e.damage = 0.7f * base; e.dir = fwd; e.tier = 2; e.element = Element::EARTH;
            e.pos = playerPos_;
            {   // along the cut: towards the one it struck
                float dx = pos.x - playerPos_.x, dz = pos.z - playerPos_.z, d = sqrtf(dx * dx + dz * dz);
                if (d > 0.3f) e.dir = {dx / d, 0.0f, dz / d};
            }
            break;
        case Legend::EMBER_RIPOSTE:
            if (!first || emberCharges_ <= 0) return;
            emberCharges_--;
            for (int k = 1; k <= 3; ++k) {
                LegendEvent b{};
                b.kind = LegendEvent::HIT; b.t = 0.8f * (float) k; b.who = who; b.damage = 0.15f * base; b.element = Element::FIRE;
                legendQueue_.push_back(b);
            }
            aout << "LEGEND: Ember Riposte - burning (" << emberCharges_ << " left)" << std::endl;
            return;
        case Legend::STORMREACH:
            if (!first) return;
            e.kind = LegendEvent::CHAIN; e.t = 0.12f; e.who = who; e.pos = pos; e.radius = 5.0f; e.damage = 0.5f * base;
            e.tier = 0; e.element = Element::LIGHTNING;
            break;
        case Legend::SECOND_MOON:
            e.kind = LegendEvent::HIT; e.t = 0.35f; e.who = who; e.damage = 0.5f * strikeDamage_; e.tier = 0; e.element = Element::LIGHT;
            break;
        case Legend::QUAKEFIST:
            if (!first || ++legendSwings_ % 4) return;
            e.kind = LegendEvent::AREA; e.t = 0.08f; e.pos = playerPos_; e.radius = 3.0f; e.damage = 0.4f * base; e.tier = 3;
            e.element = Element::EARTH;
            break;
        case Legend::REAVERS_CLEAVE:
            if (!first) return;
            e.kind = LegendEvent::AREA; e.t = 0.06f; e.who = who; e.pos = pos; e.radius = 2.5f; e.damage = 0.5f * strikeDamage_; e.tier = 1;
            e.element = Element::METAL;
            break;
        case Legend::BELLBREAKER:
            if (!first || !big) return;
            e.kind = LegendEvent::AREA; e.t = 0.05f; e.pos = pos; e.radius = 3.0f; e.damage = 0.3f * base; e.tier = 2;
            e.guardBreak = true; e.element = Element::METAL;
            break;
        default: return;
    }
    legendQueue_.push_back(e);
}

void Simulation::legendParry() {
    if (heldLegend() != Legend::EMBER_RIPOSTE) return;
    emberCharges_ = 3;
    if (bladeValid_) fx({FxEvent::SPELL_IMPACT, bladeNow_.tip, {0, 0, 0}, Element::FIRE, 1});
    aout << "LEGEND: Ember Riposte - the blade takes fire" << std::endl;
}

void Simulation::legendDodge() {
    int lg = heldLegend();
    if (lg == Legend::GALE_STEP) {
        LegendEvent e{};
        e.kind = LegendEvent::AREA; e.t = 0.15f; e.pos = playerPos_; e.radius = 2.8f; e.damage = 0.6f * legendBase(); e.tier = 1;
        e.element = Element::WIND;
        legendQueue_.push_back(e);
        aout << "LEGEND: Gale Step" << std::endl;
    } else if (lg == Legend::EMBERSTEP) {
        emberTrail_ = 0.9f;
        emberDrop_ = 0.0f;
        aout << "LEGEND: Emberstep" << std::endl;
    }
}

void Simulation::legendKill(const Monster& monster, const Vector3& pos) {
    if (heldLegend() != Legend::HUNGRY_KNIVES) return;
    LegendEvent e{};
    e.kind = LegendEvent::KNIFE; e.t = 0.15f; e.who = &monster; e.pos = pos; e.damage = legendBase();
    legendQueue_.push_back(e);
}

void Simulation::legendArrow(const Vector3& from, const Vector3& to) {
    if (heldLegend() != Legend::SPLITWIND || ++legendArrows_ % 3) return;
    for (float deg : {-12.0f, 12.0f}) {
        float a = deg * (3.14159265f / 180.0f), dx = to.x - from.x, dz = to.z - from.z;
        Vector3 t = {from.x + dx * cosf(a) + dz * sinf(a), to.y, from.z - dx * sinf(a) + dz * cosf(a)};
        spawnProjectile(from, t, strikeDamage_, false, "", Element::NONE, strikeSkill_, false);
        activeProjectiles_.back().pierce = true;
    }
    aout << "LEGEND: Splitwind - the arrow splits" << std::endl;
}

void Simulation::stepLegends(float dt) {
    // Emberstep: the trail of burning ground, a patch every fifth of a second while the dodge lasts.
    if (emberTrail_ > 0.0f) {
        emberTrail_ -= dt;
        emberDrop_ -= dt;
        if (emberDrop_ <= 0.0f) {
            emberDrop_ = 0.2f;
            firePatches_.push_back({{playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, 4.0f, 0.0f});
        }
    }
    for (auto& f : firePatches_) {
        f.life -= dt;
        f.tick -= dt;
        if (f.tick > 0.0f) continue;
        f.tick = 0.5f;
        for (const auto& [m, at] : foesNear(f.pos, 1.3f)) hitFoe(m, 0.12f * legendBase(), -1);
    }
    firePatches_.erase(std::remove_if(firePatches_.begin(), firePatches_.end(), [](const FirePatch& f) { return f.life <= 0.0f; }),
                       firePatches_.end());
    if (legendQueue_.empty()) return;
    std::vector<LegendEvent> due;
    for (auto& e : legendQueue_) e.t -= dt;
    for (auto it = legendQueue_.begin(); it != legendQueue_.end();)
        if (it->t <= 0.0f) { due.push_back(*it); it = legendQueue_.erase(it); } else ++it;
    for (const auto& e : due) {
        switch (e.kind) {
            case LegendEvent::HIT: {
                Vector3 at;
                if (!posOf(e.who, at)) break;
                hitFoe(e.who, e.damage, e.tier);
                fx({FxEvent::SPELL_IMPACT, {at.x, at.y + 1.2f, at.z}, {0, 0, 0}, e.element, 0});
                aout << "LEGEND: a delayed blow (" << (int) e.damage << ")" << std::endl;
                break;
            }
            case LegendEvent::AREA: {
                int areaHits = 0;
                fx({FxEvent::SLAM, e.pos, {0, 0, 0}, Element::NONE, 0, false, e.tier >= 2 ? 1.6f : 1.0f});
                for (int k = 0; k < 14; ++k) {
                    float a = 6.2831853f * k / 14.0f;
                    fx({FxEvent::DUST, {e.pos.x + sinf(a) * e.radius * 0.6f, e.pos.y + 0.4f, e.pos.z + cosf(a) * e.radius * 0.6f},
                        {sinf(a) * 3.0f, 1.2f, cosf(a) * 3.0f}});
                }
                for (const auto& [m, at] : foesNear(e.pos, e.radius)) {
                    if (m == e.who) continue;
                    hitFoe(m, e.damage, e.tier);
                    fx({FxEvent::SPELL_IMPACT, {at.x, at.y + 1.1f, at.z}, {0, 0, 0}, e.element, 0});
                    areaHits++;
                }
                aout << "LEGEND: a burst of " << e.radius << " m strikes " << areaHits << std::endl;
                if (e.guardBreak) {
                    auto crack = [&](EnemyBrain& b, const Vector3& p) {
                        float dx = p.x - e.pos.x, dz = p.z - e.pos.z;
                        if (dx * dx + dz * dz <= e.radius * e.radius) b.guardDown = 3.0f;
                    };
                    if (currentMonster_ && !isMonsterDying_) crack(enemyBrain_, enemyPos_);
                    std::lock_guard<std::mutex> lock(squadMutex_);
                    for (auto& s : squadMonsters_) if (s.monster && !s.falling()) crack(s.brain, s.pos);
                }
                playSfxAt(SFX_THUD, e.pos, 0.6f);
                break;
            }
            case LegendEvent::WAVE: {
                Vector3 from = {playerPos_.x + e.dir.x * 0.8f, playerGroundedY_ + 1.2f, playerPos_.z + e.dir.z * 0.8f};
                Vector3 to = {from.x + e.dir.x * 9.0f, from.y, from.z + e.dir.z * 9.0f};
                spawnProjectile(from, to, e.damage, true, "", e.element, strikeSkill_, false);
                activeProjectiles_.back().speed = 20.0f;
                activeProjectiles_.back().pierce = true;
                aout << "LEGEND: Echoing Edge - the crescent" << std::endl;
                break;
            }
            case LegendEvent::LINE: {
                // The crack runs from your feet, a metre at a time, throwing back whoever stands on it.
                std::vector<const Monster*> struck;
                for (int k = 1; k <= 6; ++k) {
                    Vector3 p = {e.pos.x + e.dir.x * (float) k, 0.0f, e.pos.z + e.dir.z * (float) k};
                    p.y = groundHeight(p.x, p.z);
                    for (int d = 0; d < 4; ++d)
                        fx({FxEvent::DUST, {p.x, p.y + 0.2f, p.z}, {(d - 1.5f) * 0.8f, 2.5f + d * 0.4f, (d % 2 ? 0.6f : -0.6f)}});
                    for (const auto& [m, at] : foesNear(p, 1.4f)) {
                        if (std::find(struck.begin(), struck.end(), m) != struck.end()) continue;
                        struck.push_back(m);
                        hitFoe(m, e.damage, e.tier);
                    }
                }
                Vector3 end = {e.pos.x + e.dir.x * 6.0f, 0.0f, e.pos.z + e.dir.z * 6.0f};
                end.y = groundHeight(end.x, end.z);
                fx({FxEvent::SLAM, end, {0, 0, 0}, Element::NONE, 0, false, 1.4f});
                playSfxAt(SFX_THUD, end, 0.8f);
                camShake_ = std::max(camShake_, 0.5f);
                aout << "LEGEND: Faultline - the crack strikes " << struck.size() << std::endl;
                break;
            }
            case LegendEvent::CHAIN: {
                const Monster* best = nullptr;
                Vector3 bestAt{};
                float bd = e.radius * e.radius;
                for (const auto& [m, at] : foesNear(e.pos, e.radius)) {
                    if (m == e.who) continue;
                    float dx = at.x - e.pos.x, dz = at.z - e.pos.z, d = dx * dx + dz * dz;
                    if (d < bd) { bd = d; best = m; bestAt = at; }
                }
                if (!best) { aout << "LEGEND: Stormreach - no one near to leap to" << std::endl; break; }
                hitFoe(best, e.damage, e.tier);
                aout << "LEGEND: Stormreach - the lightning leaps" << std::endl;
                for (int k = 0; k <= 4; ++k) {   // the bolt between them
                    float u = k / 4.0f;
                    fx({FxEvent::CAST_GLOW, {e.pos.x + (bestAt.x - e.pos.x) * u, e.pos.y + 1.3f + 0.2f * sinf(u * 9.0f),
                                             e.pos.z + (bestAt.z - e.pos.z) * u}, {0, 0, 0}, Element::LIGHTNING, 1});
                }
                fx({FxEvent::SPELL_IMPACT, {bestAt.x, bestAt.y + 1.2f, bestAt.z}, {0, 0, 0}, Element::LIGHTNING, 1});
                break;
            }
            case LegendEvent::KNIFE: {
                const Monster* best = nullptr;
                Vector3 bestAt{};
                float bd = 12.0f * 12.0f;
                for (const auto& [m, at] : foesNear(playerPos_, 12.0f)) {
                    if (m == e.who) continue;
                    float dx = at.x - playerPos_.x, dz = at.z - playerPos_.z, d = dx * dx + dz * dz;
                    if (d < bd) { bd = d; best = m; bestAt = at; }
                }
                if (!best) break;
                Vector3 from = {playerPos_.x, playerGroundedY_ + 1.5f, playerPos_.z};
                spawnProjectile(from, {bestAt.x, bestAt.y + 1.1f, bestAt.z}, e.damage, false, "", Element::NONE, strikeSkill_, false);
                activeProjectiles_.back().speed = 18.0f;
                activeProjectiles_.back().thrown = 1;
                aout << "LEGEND: Hungry Knives - a knife at the next" << std::endl;
                break;
            }
        }
    }
}

// Named legendaries (LegendaryItems::named): a captain or greater can drop one, a slaver camp's
// master more often; most are for the weapon in your hand. Given once, then bound.
void Simulation::dropLegendary(const Monster& monster) {
    if (!player_ || monster.getMonsterClass() < MonsterClass::CAPTAIN) return;
    const std::string& n = monster.getName();
    bool master = n == "Slave-Master" || n == "Slave-Driver";
    float chance = monster.getMonsterClass() >= MonsterClass::COMMANDER ? 0.25f : master ? 0.15f : 0.08f;
    if (forceLegendDrop_) { chance = 1.0f; forceLegendDrop_ = false; }
    if (aiRand() >= chance * LootSystem::luckMult(player_->getLuckLevel())) return;
    auto held = player_->getEquippedItem(Slot::HAND_R);
    WeaponKind kind = held ? held->getWeaponKind() : WeaponKind::NONE;
    if (Legend::forKind(kind) == Legend::NONE || aiRand() < 0.4f) kind = Legend::def(1 + (int) (aiRand() * (Legend::COUNT - 1)) % (Legend::COUNT - 1)).kind;
    bool raidBoss = monster.getMonsterClass() >= MonsterClass::GENERAL;
    auto item = LegendaryItems::named(kind, player_->getLevel(), held ? held->getStats().rawDamage : 0.0f,
                                      raidBoss);
    if (!item) return;
    player_->addItemToInventory(item, "legendary");
    player_->celebrate(5, item->getName(), std::string(Legend::def(item->getLegend()).text) + ";Given once, then bound");
    aout << "LEGEND: " << monster.getName() << " dropped " << item->getName() << " (" << Legend::kindNoun(kind) << ")" << std::endl;
}

void Simulation::hitFoe(const Monster* m, float damage, int tier) {
    if (!m) return;
    if (currentMonster_ && m == currentMonster_.get()) {
        if (isMonsterDying_) return;
        forceFlinch_ = tier >= 1;
        processHit(currentMonster_->afterDefense(damage), "", strikeSkill_, tier >= 2);
        if (tier >= 0) startReaction(enemyBrain_, *currentMonster_, enemyPos_, tier);
        return;
    }
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& s : squadMonsters_) {
        if (s.monster.get() != m || s.falling()) continue;
        float saved = strikeDamage_;
        strikeDamage_ = damage;
        forceFlinch_ = tier >= 1;
        strikeSquadMember(s);
        strikeDamage_ = saved;
        if (s.monster && tier >= 0) startReaction(s.brain, *s.monster, s.pos, tier);
        return;
    }
}

bool Simulation::gsTrailOn() const {
    const SkeletalModel* skel = currentPlayerSkeletal();
    if (!skel || playerAnim_.oneShot.empty()) return true;
    const auto& ev = skel->clipEvents(playerAnim_.oneShot);
    if (ev.empty()) return true;
    bool on = false;
    for (const auto& e : ev) {
        if (e.second > playerAnim_.oneShotTime) break;
        if (e.first == "trail_on") on = true;
        else if (e.first == "trail_off") on = false;
    }
    return on;
}

void Simulation::gsDisarm(const Monster* who) {
    auto tear = [&](EnemyBrain& b) {
        b.disarmed = kGsDisarmSeconds;
        b.strikeDone = true;
        b.ai = EnemyAI::Recover;
        b.timer = 1.6f;
    };
    if (currentMonster_ && who == currentMonster_.get()) { tear(enemyBrain_); return; }
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& m : squadMonsters_)
        if (m.monster.get() == who) { tear(m.brain); triggerOneShot(m.anim, kindFor(m.race, MonsterClass::FOOT_SOLDIER).skel, "hit"); }
}

void Simulation::gsEvents(const SkeletalModel* skel, const std::string& clip, float t0, float t1) {
    const auto& ev = skel->clipEvents(clip);
    for (size_t k = 0; k < ev.size(); k++) {
        const auto& [name, t] = ev[k];
        if (!(t > t0 || (t0 <= 0.0f && t <= 0.0f)) || t > t1) continue;
        if (name == "hit_open") {
            // Each window may strike everyone again (the montante's passes).
            gsWindow_ = true;
            strikeHits_.clear();
            strikeHeavy_ = false;
            for (size_t j = k + 1; j < ev.size() && ev[j].first != "hit_close"; j++)
                if (ev[j].first == "knockback") strikeHeavy_ = true;
        } else if (name == "hit_close") {
            performMeleeStrike();   // whoever stands in the strike zone and the blade missed
            gsWindow_ = false;
            strikeDone_ = true;
        } else if (name == "cancel_open") {
            gsCancel_ = true;
        } else if (name == "armor_open") {
            gsArmor_ = true;
        } else if (name == "armor_close") {
            gsArmor_ = false;
        } else if (name == "release" && clip == "spr_throw") {
            if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_) {
                float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
                Vector3 from = {playerPos_.x + sinf(yaw) * 0.6f, playerGroundedY_ + 1.7f, playerPos_.z + cosf(yaw) * 0.6f};
                spawnProjectile(from, {enemyPos_.x, enemyPos_.y + 1.2f, enemyPos_.z}, strikeDamage_ * 1.4f, false, "", Element::NONE, strikeSkill_, true);
                activeProjectiles_.back().thrown = 3;
                aout << "COMBAT: spear thrown" << std::endl;
            }
            strikeDone_ = true;
        } else if (name == "release" && clip.rfind("bow_", 0) == 0) {
            bowRelease(clip);
            strikeDone_ = true;
        } else if (name == "release" && clip.rfind("dg_", 0) == 0) {
            int n = 0;   // which knife of the fan this is
            for (size_t j = 0; j < k; j++) if (ev[j].first == "release") n++;
            throwKnife(clip == "dg_throw_fan" ? (n - 1) * 12.0f : 0.0f);
            strikeDone_ = true;
        } else if (name == "release" && clip.rfind("ax_", 0) == 0) {
            // A thrown axe, tumbling end over end.
            if (throwingAxes_ <= 0) { aout << "COMBAT: no axes left to throw" << std::endl; }
            else {
                throwingAxes_--;
                if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_) {
                    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
                    Vector3 from = {playerPos_.x + sinf(yaw) * 0.6f, playerGroundedY_ + 1.8f, playerPos_.z + cosf(yaw) * 0.6f};
                    spawnProjectile(from, {enemyPos_.x, enemyPos_.y + 1.2f, enemyPos_.z}, strikeDamage_, false, "", Element::NONE, strikeSkill_, true);
                    activeProjectiles_.back().speed = 15.0f;
                    activeProjectiles_.back().thrown = 2;
                }
                aout << "COMBAT: axe thrown (" << throwingAxes_ << " left)" << std::endl;
            }
            strikeDone_ = true;
        } else if (name == "release" && clip.rfind("chk_", 0) == 0) {
            int n = 0;
            for (size_t j = 0; j < k; j++) if (ev[j].first == "release") n++;
            throwRing(clip == "chk_held_throw_close" ? 0.0f : n == 0 ? 0.45f : -0.45f);   // the second curves the other way
            strikeDone_ = true;
        } else if (name == "catch") {
            aout << "COMBAT: catch" << std::endl;
        } else if (name == "unsheathe" && clip.rfind("kat_", 0) == 0) {
            gsSheathed_ = false;
            gsSheath_.clear();
        } else if (name == "sheathe" && clip.rfind("kat_", 0) == 0) {
            gsSheathed_ = true;
            aout << "COMBAT: noto - sheathed" << std::endl;
        } else if (name == "stun") {
            // A blow to the helm: whoever it struck is stunned.
            if (currentMonster_ && !isMonsterDying_ &&
                std::find(strikeHits_.begin(), strikeHits_.end(), currentMonster_.get()) != strikeHits_.end()) {
                enemyBrain_.strikeDone = true;
                enemyBrain_.ai = EnemyAI::Recover;
                enemyBrain_.timer = std::max(enemyBrain_.timer, kStunSeconds);
                aout << "COMBAT: stunned" << std::endl;
            }
        } else if (name == "cast") {
            weaponCast(clip);
        } else if (name == "area") {
            areaBlow();
        } else if (name == "unsheathe") {
            knives_ = std::min(kKnives, knives_ + 3);
            aout << "COMBAT: knives drawn (" << knives_ << ")" << std::endl;
        } else if (name == "parry_open") {
            parryWindow_ = true;
        } else if (name == "parry_close") {
            parryWindow_ = false;
        } else if (name == "backstab") {
            // Round behind the engaged enemy, and the stab lands double.
            if (currentMonster_ && !isMonsterDying_) {
                float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
                if (dx * dx + dz * dz < 4.0f * 4.0f) {
                    float ey = enemyYawDeg_ * (3.14159265f / 180.0f);
                    playerPos_ = {enemyPos_.x - sinf(ey) * 1.0f, playerPos_.y, enemyPos_.z - cosf(ey) * 1.0f};
                    playerYawDeg_ = rootMotionYawDeg_ = enemyYawDeg_;
                    strikeDamage_ *= kBackstabBonus;
                    aout << "COMBAT: backstab" << std::endl;
                }
            }
        } else if (name == "draw_full") {
            bowAtFull_ = true;
        } else if (name == "block_open") {
            blockWindow_ = true;
        } else if (name == "block_close") {
            blockWindow_ = false;
        } else if (name == "grab" && clip.rfind("ss_", 0) != 0) {   // ls_, tb_, dg_: the enemy is drawn in and held
            if (currentMonster_ && !isMonsterDying_) {
                float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
                if (dx * dx + dz * dz < 3.0f * 3.0f) {
                    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
                    enemyPos_ = {playerPos_.x + sinf(yaw) * 0.9f, enemyPos_.y, playerPos_.z + cosf(yaw) * 0.9f};   // drawn in
                    enemyYawDeg_ = playerYawDeg_ + 180.0f;
                    enemyBrain_.strikeDone = true;
                    enemyBrain_.ai = EnemyAI::Recover;
                    enemyBrain_.timer = std::max(enemyBrain_.timer, 1.5f);
                    triggerOneShot(enemyAnim_, currentEnemySkeletal(), "hit");
                    grabbed_ = true;
                    aout << "COMBAT: grappled" << std::endl;
                }
            }
        } else if (name == "throw") {
            if (grabbed_ && currentMonster_ && !isMonsterDying_) {
                float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
                enemyKnock_ = {sinf(yaw) * kThrowDistance * 3.0f, 0.0f, cosf(yaw) * kThrowDistance * 3.0f};
                enemyBrain_.ai = EnemyAI::Recover;
                enemyBrain_.timer = 2.0f;   // down, getting up
                triggerOneShot(enemyAnim_, currentEnemySkeletal(), "hit");
                processHit(currentMonster_->afterDefense(strikeDamage_ * 0.6f), "", strikeSkill_, true);
                aout << "COMBAT: thrown" << std::endl;
            }
            grabbed_ = false;
        } else if (name == "disarm" && (clip.rfind("ls_", 0) == 0 || clip.rfind("tb_", 0) == 0 || clip.rfind("dg_", 0) == 0)) {
            if (currentMonster_ && !isMonsterDying_) gsDisarm(currentMonster_.get());
        } else if (name == "grab" && clip.rfind("ss_", 0) == 0) {
            // The shield pins or drags aside the engaged enemy's guard: it reels.
            if (currentMonster_ && !isMonsterDying_) {
                float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
                if (dx * dx + dz * dz < 3.0f * 3.0f) {
                    enemyBrain_.strikeDone = true;
                    enemyBrain_.ai = EnemyAI::Recover;
                    enemyBrain_.timer = std::max(enemyBrain_.timer, 1.2f);
                    triggerOneShot(enemyAnim_, currentEnemySkeletal(), "hit");
                    aout << "COMBAT: guard pinned" << std::endl;
                }
            }
        } else if (name == "grip_switch") {
            gsHalf_ = clip.size() > 11 && clip.compare(clip.size() - 11, 11, "grip_switch") == 0;
        } else if (name == "disarm") {
            for (const Monster* who : strikeHits_) gsDisarm(who);
            if (!strikeHits_.empty()) aout << "COMBAT: disarmed " << strikeHits_.size() << std::endl;
        }
        // footstep_l/_r, trail_on/_off (gsTrailOn), parry_open/_close and
        // feint are read where they matter, or are for later (dust, sound).
    }
}

void Simulation::updateGreatsword(const SkeletalModel* skel, float deltaTime, float stick, const Vector3& stickDir, bool canMove) {
    if (!styled() || !skel) {
        gsSheath_.clear();
        gsCycling_ = false;
        blocking_ = false;
        return;
    }
    // A shield (sword and shield, the spear's shield style): a held press
    // raises it; letting go lowers it.
    if (shieldUser()) {
        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        bool want = attackHeld_.load() && now - attackDownMs_.load() >= (long long) (kBlockHoldSeconds * 1000) &&
                    canMove && !playerDying_ && playerAnim_.oneShot.empty();
        if (want && !blocking_) {
            if (gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }
            gsPressCycled_ = true;   // its release isn't a tap
            aout << "COMBAT: shield up" << std::endl;
        }
        if (!attackHeld_.load()) blocking_ = false;
        else if (want) blocking_ = true;
    } else {
        blocking_ = false;
    }
    if (!playerDying_) gsDropped_ = false;
    // A guard the last clip ended in (the spadone's thrust ends in porta di ferro).
    if (!playerAnim_.oneShot.empty()) {
        float d = skel->clipDuration(playerAnim_.oneShot);
        if (playerAnim_.oneShotTime + deltaTime * playerAnim_.oneShotRate >= d) {
            std::string guard = skel->clipGuard(playerAnim_.oneShot);
            if (!guard.empty()) gsIron_ = guard == "iron" || guard == "low";
        }
    }
    if (katArmed() && playerAnim_.oneShot == "kat_iai_chiburi" &&
        playerAnim_.oneShotTime + deltaTime * playerAnim_.oneShotRate >= skel->clipDuration("kat_iai_chiburi"))
        startMove(kExtraMove, skel);   // the flick done, the slow return to the scabbard
    // The montante: a held press keeps the blade going round.
    if (lsArmed() && attackHeld_.load() && !gsPressCycled_ && canMove && !playerDying_ && playerAnim_.oneShot.empty()) {
        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        if (now - attackDownMs_.load() >= (long long) (kCycleHoldSeconds * 1000)) {
            if (gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }
            gsPressCycled_ = true;
            startMove(kHeavyMove, skel);
        }
    }
    if ((tbArmed() || dgArmed() || fstArmed() || (stfArmed() && !staffMuted()) || axArmed() || mhArmed() || katArmed() || chkArmed()) && attackHeld_.load() && !gsPressCycled_ && canMove && !playerDying_ && playerAnim_.oneShot.empty()) {
        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        bool loop = (tbArmed() && tbStyle() == 0) || (stfArmed() && stfStyle() == 1);   // the weave, the bo's spin
        if (now - attackDownMs_.load() >= (long long) (kCycleHoldSeconds * 1000) &&
            (!loop || player_->consumeStamina(kCycleStaminaPerPass * 0.6f))) {
            bool iai = katArmed() && katStyle() == 0;   // the iai fighter waits in the scabbard
            if (gsSheathed_ && !iai) { gsSheathed_ = false; gsSheath_.clear(); }
            gsPressCycled_ = true;
            startMove(kHeavyMove, skel);
            if (loop) { gsCycling_ = true; aout << "COMBAT: held loop" << std::endl; }
        }
    }
    if (sprArmed() && sprStyle() != 2 && attackHeld_.load() && !gsPressCycled_ && canMove && !playerDying_ && playerAnim_.oneShot.empty()) {
        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        if (now - attackDownMs_.load() >= (long long) (kCycleHoldSeconds * 1000)) {
            if (gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }
            gsPressCycled_ = true;
            if (sprStyle() == 1) { gsIron_ = !gsIron_; aout << "COMBAT: spear guard " << (gsIron_ ? "low" : "high") << std::endl; }
            else startMove(kHeavyMove, skel);
        }
    }
    if (bowArmed() && attackHeld_.load() && !gsPressCycled_ && canMove && !playerDying_ && playerAnim_.oneShot.empty()) {
        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        if (now - attackDownMs_.load() >= (long long) (kCycleHoldSeconds * 1000)) {
            if (gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }
            gsPressCycled_ = true;
            startMove(kHeavyMove, skel);
            aout << "COMBAT: draw" << std::endl;
        }
    }
    if (gsArmed() && gsStyle() == GsStyle::MONTANTE && attackHeld_.load() && !gsCycling_ && !gsPressCycled_ && canMove && !playerDying_) {
        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        bool free = playerAnim_.oneShot.empty() ||
                    (currentMove_ >= 0 && currentMoveset_ == MONTANTE_SET && gsCancel_);
        if (now - attackDownMs_.load() >= (long long) (kCycleHoldSeconds * 1000) && free &&
            player_->consumeStamina(kCycleStaminaPerPass)) {
            if (gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }
            float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
            float along = stick > 0.0f ? (stickDir.x * sinf(yaw) + stickDir.z * cosf(yaw)) * stick : 0.0f;
            const char* variant = along > 0.4f ? "gs_mt_cycle_advance" : along < -0.4f ? "gs_mt_cycle_retreat" : "gs_mt_cycle";
            startMove(kExtraMove, skel, skel->hasClip(variant) ? variant : "gs_mt_cycle");
            gsCycling_ = true;
            gsPressCycled_ = true;
            aout << "COMBAT: montante cycle" << std::endl;
        }
    }
    if (gsCycling_ && !attackHeld_.load() && playerAnim_.oneShot.rfind("gs_mt_cycle", 0) == 0) {
        gsCycling_ = false;
        startMove(kHeavyMove, skel);   // let go: the spin clears the ground
    }
    // Drawn when a fight starts, on the back again a while after it ends -
    // over the arms only, so it can happen on the move.
    if (gsSheath_.empty()) {
        bool fighting = outOfCombat_ < 0.5f;
        bool quiet = playerAnim_.oneShot.empty() && currentMove_ < 0 && !playerDying_;
        std::string code = styledCode();
        bool iai = katArmed() && katStyle() == 0;   // the iai fighter draws only to cut
        if (gsSheathed_ && fighting && quiet && !iai && skel->hasClip(code + "_draw")) {
            gsSheath_ = code + "_draw"; gsSheathT_ = 0.0f;
        } else if (!gsSheathed_ && outOfCombat_ > kGsSheatheAfter && quiet && !blocking_ && skel->hasClip(code + "_sheathe")) {
            gsSheath_ = code + "_sheathe"; gsSheathT_ = 0.0f;
            gsHalf_ = false; gsIron_ = false;
        }
    }
    if (!gsSheath_.empty()) {
        float t0 = gsSheathT_;
        gsSheathT_ += deltaTime;
        bool drawing = gsSheath_.size() > 5 && gsSheath_.compare(gsSheath_.size() - 5, 5, "_draw") == 0;
        float grab = skel->clipEvent(gsSheath_, drawing ? "grab" : "release");
        if (grab >= 0.0f && t0 < grab && gsSheathT_ >= grab) gsSheathed_ = !drawing;
        if (gsSheathT_ >= skel->clipDuration(gsSheath_)) gsSheath_.clear();
        if (!playerAnim_.oneShot.empty() && !isHitClip(playerAnim_.oneShot)) {
            // Something else took the arms: finish at once.
            gsSheathed_ = !drawing && gsSheathT_ >= grab ? true : drawing ? false : gsSheathed_;
            gsSheath_.clear();
        }
    }
}

// Starts one move from the one-handed moveset: plays its clip (moving the
// player by its root motion) and locks in this swing's damage and skill.
int Simulation::movesetInHand() const {
    // Collared, with nothing but your hands; or a mage's staff and no magic yet to cast with it (it
    // never swings, and anyone who chose it in the creator would have had no attack at all).
    if (story_.unarmed() || staffMuted()) return UNARMED_SET;
    auto weapon = player_->getEquippedItem(Slot::HAND_R);
    WeaponType type = weapon ? weapon->getWeaponType() : WeaponType::NONE;
    if (bowArmed()) return bowStyle() == 1 ? BOW_LONG_SET : bowStyle() == 2 ? BOW_KYU_SET : BOW_HORSE_SET;
    if (katArmed()) return katStyle() == 1 ? KAT_KEN_SET : KAT_IAI_SET;
    if (chkArmed()) return chkStyle() == 1 ? CHK_HELD_SET : CHK_NIH_SET;
    if (axArmed()) return axStyle() == 0 ? AX_DANE_SET : axStyle() == 2 ? AX_THROW_SET : AX_BEARD_SET;
    if (mhArmed()) return mhStyle() == 1 ? MH_POLL_SET : mhStyle() == 2 ? MH_GREAT_SET : MH_MACE_SET;
    if (fstArmed()) return fstStyle() == 1 ? FST_PANK_SET : fstStyle() == 2 ? FST_FOC_SET : FST_CAE_SET;
    if (stfArmed()) return stfStyle() == 1 ? STF_BO_SET : stfStyle() == 2 ? STF_CAST_SET : STF_QS_SET;
    if (tbArmed()) return tbStyle() == 1 ? TB_LS_SET : TB_WEAVE_SET;
    if (dgArmed()) return dgStyle() == 1 ? DG_LOCK_SET : dgStyle() == 2 ? DG_THROW_SET : DG_REV_SET;
    if (lsArmed()) return lsStyle() == 1 ? LS_FIOR_SET : lsStyle() == 2 ? (gsHalf_ ? LS_HALF_SET : LS_HARN_SET) : LS_LICH_SET;
    if (sprArmed()) return sprStyle() == 1 ? SPR_FIOR_SET : (sprStyle() == 2 && shieldStyle()) ? SPR_SHLD_SET : SPR_QIANG_SET;
    if (ssArmed()) {
        switch (shieldStyle()) {
            case 1: return SS_BUCK_SET;
            case 2: return SS_WALL_SET;
            default: return SS_ROUND_SET;
        }
    }
    if (type == WeaponType::TWO_HANDED && gsArmed()) {
        switch (gsStyle()) {
            case GsStyle::ZWEIHANDER: return gsHalf_ ? ZW_HALF_SET : ZW_LONG_SET;
            case GsStyle::SPADONE: return gsIron_ ? SP_IRON_SET : SP_HEAD_SET;
            default: return MONTANTE_SET;
        }
    }
    return type == WeaponType::TWO_HANDED ? TWO_HANDED_SET
         : type == WeaponType::RANGED ? BOW_SET
         : type == WeaponType::ONE_HANDED ? ONE_HANDED_SET : UNARMED_SET;
}

void Simulation::startMove(int move, const SkeletalModel* skel, const char* clipOverride) {
    // The moveset follows what's in hand; a combo keeps the set it began with.
    if (move == 0 || move >= kHeavyMove || currentMove_ < 0) {
        currentMoveset_ = movesetInHand();
    }
    if (move >= movesIn(currentMoveset_)) return;
    if (currentMoveset_ == KAT_IAI_SET && !clipOverride) {
        // Sheathed, every cut is the draw-cut; drawn, the draw-cut is the finishing cut.
        if (gsSheathed_ && (move == 1 || move == 2 || move == kExtraMove)) move = 0;
        else if (!gsSheathed_ && move == 0) move = 1;
        else if (!gsSheathed_ && move == kHeavyMove) move = 2;   // drawn: hold to flick and sheathe
    }
    // Out of throwing axes: the axe in hand chops (the set's last move) until they're picked up.
    if (currentMoveset_ == AX_THROW_SET && throwingAxes_ <= 0 && !clipOverride) move = kExtraMove;
    const AttackMove& m = movesOf(currentMoveset_)[move];
    const char* clipName = clipOverride ? clipOverride : m.clip;
    if (!skel || !skel->hasClip(clipName)) return;
    // A swing chained from a swing blends in quickly (the poses are near); from standing or walking it takes the
    // ordinary blend, as the stance is far from the move's first pose (a short one popped, 15 Dec 2026).
    bool fromSwing = isAttackClip(playerAnim_.oneShot);
    triggerOneShot(playerAnim_, skel, clipName);
    if (cineClip(clipName) && fromSwing) playerAnim_.fadeRemaining = playerAnim_.fadeLen = kSwingCrossfadeSeconds;
    gsReset();
    gsHeavyQueued_ = false;
    // A grip or guard change isn't a swing.
    bool swing = m.damageMul > 0.0f;
    if (swing) {
        static const int kSwing[5] = {SFX_SWING, SFX_SWING_LIGHT, SFX_SWING_BLUNT, SFX_SWING_AXE, SFX_BOW};
        int c = weaponSoundClass();
        playSfx(c == 0 && move == kHeavyMove ? SFX_SWING_HEAVY : kSwing[c]);
    }
    // Mastery of the weapon in hand quickens the swing (looser and slower
    // while learning, crisp at mastery).
    {
        auto w = player_->getEquippedItem(Slot::HAND_R);
        swingMastery_ = player_->weaponMastery(w ? w->getWeaponType() : WeaponType::NONE);
    }
    playerAnim_.oneShotRate = m.rate * (1.0f + kSwingSpeedAtMastery * swingMastery_) * (1.0f + player_->swingSpeedBonus())
                              * player_->perks().swingMult(player_->lowHealth());   // Alteration's Haste, Beast Aspect
    rootMotionPrev_ = {0, 0, 0};
    lockOnNearest();
    if (currentMoveset_ == BOW_SET && state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_) {
        float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
        if (dx * dx + dz * dz < kBowRange * kBowRange) playerYawDeg_ = yawDegFromDirection(dx, dz);   // archers aim further
    }
    rootMotionYawDeg_ = playerYawDeg_;   // strikes land along this facing
    // On the move, a light weapon's first two combo cuts swing over walking legs;
    // heavies, finishers and the heavy weapons take the whole body.
    // Free movement: every combo cut of every weapon does, root motion or not (the legs run
    // under it instead); the held moves and the showpieces stay whole-body.
    playerAnim_.layered = freeMove_
        ? swing && isComboTap(currentMoveset_, move) && !clipOverride && lastStick_ > 0.25f
        : swing && (move == 0 || move == 1) && lastStick_ > 0.25f && weaponWeight(clipName) <= 1 &&
          cineClip(clipName) && !skel->hasRootMotion(clipName);
    if (!playerAnim_.layered) playerVelocity_ = {0, 0, 0};
    stepLeft_ = 0.0f;
    currentMove_ = move;
    strikeDone_ = false;
    if (skel->clipEvent(clipName, "hit_open") < 0.0f && skel->clipEvent(clipName, "release") < 0.0f &&
        !skel->clipEvents(clipName).empty())
        strikeDone_ = true;   // a move with no blow of its own (a clinch, a guard change) chains on at cancel_open
    strikeHits_.clear();
    comboQueued_ = false;
    strikeHeavy_ = move == kHeavyMove && !isGsSet(currentMoveset_);
    strikeDamage_ = player_->getStrikePower() * m.damageMul;
    castCharge_ = 1.0f;
    if (currentMoveset_ == SS_WALL_SET && alliesNear(playerPos_, 3.0f) > 0) strikeDamage_ *= 1.15f;
    if (!swing) { aout << "COMBAT: " << clipName << std::endl; return; }
    if (!clipOverride) startShowpiece(move == kHeavyMove, move > 0 && isComboTap(currentMoveset_, move), skel);   // cinematic combat C
    if (show_.kind != Showpiece::NONE) playerAnim_.layered = false;   // a showpiece takes the whole body
    // A cut whose target is just out of reach (and ahead) steps in to it.
    else if (freeMove_ && currentMonster_ && !isMonsterDying_ && !currentMonster_->isDead() && currentMoveset_ != BOW_SET) {
        float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z, d = sqrtf(dx * dx + dz * dz);
        float stop = kStrikeOffset + 0.45f * engagedSize();
        float yaw = playerYawDeg_ * 0.0174533f;
        if (d > stop + 0.25f && d < kStepInReach && (sinf(yaw) * dx + cosf(yaw) * dz) / d > 0.3f) {
            stepDir_ = {dx / d, 0, dz / d};
            // (less what a performed move, tools/warden/moves.py, itself travels by the time it lands)
            float own = skel->clipPolished(clipName) && skel->hasRootMotion(clipName) && !playerAnim_.layered
                        ? std::max(0.0f, skel->rootMotion(clipName, std::max(0.0f, blowTime(skel, clipName))).z) * skel->normScale() * playerBodyScale() : 0.0f;
            stepLeft_ = std::max(0.0f, d - stop - own);
            playerYawDeg_ = yawDegFromDirection(dx, dz);
            rootMotionYawDeg_ = playerYawDeg_;
        }
    }
    // Which skill the swing feeds comes from the equipped weapon's type
    // (see Item::getWeaponType); unarmed/untyped falls back to Athleticism.
    strikeSkill_ = "Athleticism";
    if (auto weapon = player_->getEquippedItem(Slot::HAND_R)) {
        switch (weapon->getWeaponType()) {
            case WeaponType::ONE_HANDED: strikeSkill_ = "One-Handed"; break;
            case WeaponType::TWO_HANDED: strikeSkill_ = "Two-Handed"; break;
            case WeaponType::RANGED:     strikeSkill_ = "Ranged"; break;
            default: break;
        }
    }
    player_->addCombatSkillExperience(strikeSkill_, 1.0f, strikeHeavy_ || (isGsSet(currentMoveset_) && move >= kHeavyMove));
    aout << "COMBAT: " << clipName << " [" << move << "] - damage " << strikeDamage_ << ", speed x" << playerAnim_.oneShotRate
         << ", arc x" << (1.0f + player_->arcBonus()) << std::endl;
}

// The engaged slot and a squad member trade places (the old target rejoins the squad).
void Simulation::swapEngagedWith(int i) {
    SquadMonster& m = squadMonsters_[i];
    std::swap(currentMonster_, m.monster);
    std::swap(currentMonsterRace_, m.race);
    std::swap(enemyAnim_, m.anim);
    std::swap(enemyPos_, m.pos);
    std::swap(enemyYawDeg_, m.yawDeg);
    std::swap(enemyBrain_, m.brain);
}

void Simulation::lockOnNearest() {
    if (state_ != GameState::COMBAT || !currentMonster_ || isMonsterDying_ || inSubMap_) return;
    auto dist2 = [&](const Vector3& p) { float dx = p.x - playerPos_.x, dz = p.z - playerPos_.z; return dx * dx + dz * dz; };
    // A pinned target (TGT button) holds while it's in range.
    if (targetPinned_ && dist2(enemyPos_) > (kLockOnRange + 4.0f) * (kLockOnRange + 4.0f)) targetPinned_ = lockOn_ = false;
    if (!targetPinned_) {
        std::lock_guard<std::mutex> lock(squadMutex_);
        float best = sqrtf(dist2(enemyPos_)) - kLockOnStickiness;
        int pick = -1;
        for (int i = 0; i < (int) squadMonsters_.size(); i++) {
            if (squadMonsters_[i].falling() || unseen(squadMonsters_[i].brain)) continue;
            float d = sqrtf(dist2(squadMonsters_[i].pos));
            if (d < best || (unseen(enemyBrain_) && pick < 0)) { best = d; pick = i; }
        }
        if (pick >= 0) swapEngagedWith(pick);
    }
    if (!unseen(enemyBrain_) && dist2(enemyPos_) <= kLockOnRange * kLockOnRange) {
        playerYawDeg_ = yawDegFromDirection(enemyPos_.x - playerPos_.x, enemyPos_.z - playerPos_.z);
        rootMotionYawDeg_ = playerYawDeg_;
    }
}

// The lock, each frame: held off with the button, dropped when the target's left behind or the fight's been over a while.
void Simulation::updateLock(float dt) {
    if (unlockTargetRequested_.exchange(false) && lockOn_) { lockOn_ = targetPinned_ = false; aout << "COMBAT: lock let go" << std::endl; }
    if (lockOn_) {
        if (lockedOn()) {
            lockIdle_ = 0.0f;
            float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
            if (dx * dx + dz * dz > (kLockOnRange + 4.0f) * (kLockOnRange + 4.0f)) { lockOn_ = targetPinned_ = false; aout << "COMBAT: lock lost, too far" << std::endl; }
        } else if ((lockIdle_ += dt) > 4.0f) { lockOn_ = targetPinned_ = false; aout << "COMBAT: lock off, nobody left" << std::endl; }
    }
    lockShown_.store(lockedOn());
}

// The target button: locks on to the nearest; locked already, the next enemy clockwise around the player (within lock
// range) becomes the target, and stays it until it dies (then the nearest is) or is left behind. With only one about, a
// second press lets go.
void Simulation::cycleTarget() {
    if (state_ != GameState::COMBAT || !currentMonster_ || isMonsterDying_ || inSubMap_) return;
    if (!lockOn_) {
        targetPinned_ = false;
        lockOnNearest();   // (turns to it, if it's in range)
        float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
        if (unseen(enemyBrain_) || dx * dx + dz * dz > kLockOnRange * kLockOnRange) return;
        lockOn_ = targetPinned_ = true;
        aout << "COMBAT: locked on to " << foeName(*currentMonster_) << std::endl;
        return;
    }
    std::lock_guard<std::mutex> lock(squadMutex_);
    float a0 = atan2f(enemyPos_.x - playerPos_.x, enemyPos_.z - playerPos_.z);
    float best = 1e9f;
    int pick = -1;
    for (int i = 0; i < (int) squadMonsters_.size(); i++) {
        if (squadMonsters_[i].falling() || unseen(squadMonsters_[i].brain)) continue;
        float dx = squadMonsters_[i].pos.x - playerPos_.x, dz = squadMonsters_[i].pos.z - playerPos_.z;
        if (dx * dx + dz * dz > kLockOnRange * kLockOnRange) continue;
        float delta = fmodf(atan2f(dx, dz) - a0 + 4.0f * 3.14159265f, 2.0f * 3.14159265f);
        if (delta < 1e-3f) delta += 2.0f * 3.14159265f;
        if (delta < best) { best = delta; pick = i; }
    }
    if (pick < 0) { lockOn_ = targetPinned_ = false; aout << "COMBAT: lock let go" << std::endl; return; }
    swapEngagedWith(pick);
    targetPinned_ = true;
    aout << "COMBAT: target switched (" << squadMonsters_.size() + 1 << " in the warband)" << std::endl;
}

// A bow move's release: an arrow flies from the bow at the engaged enemy.
void Simulation::looseArrow() {
    if (state_ != GameState::COMBAT || !currentMonster_ || isMonsterDying_) return;
    float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
    if (dx * dx + dz * dz > kBowRange * kBowRange) return;
    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
    Vector3 from = {playerPos_.x + sinf(yaw) * 0.6f, playerGroundedY_ + 1.45f, playerPos_.z + cosf(yaw) * 0.6f};
    spawnProjectile(from, {enemyPos_.x, enemyPos_.y + 1.2f, enemyPos_.z}, strikeDamage_, false, "", Element::NONE,
                    strikeSkill_, strikeHeavy_);
    legendArrow(from, {enemyPos_.x, enemyPos_.y + 1.2f, enemyPos_.z});
}

void Simulation::performMeleeStrike() {
    if (state_ != GameState::COMBAT) return;
    float yawRad = rootMotionYawDeg_ * (3.14159265f / 180.0f);
    float zoneX = playerPos_.x + sinf(yawRad) * kStrikeOffset;
    float zoneZ = playerPos_.z + cosf(yawRad) * kStrikeOffset;
    // Whatever the blade didn't touch on its way here but stands in the
    // strike zone (a blow shouldn't pass someone by a hair).
    float reach = kStrikeRadius * (1.0f + player_->arcBonus());
    if (sprArmed()) { zoneX = playerPos_.x + sinf(yawRad) * kStrikeOffset * kSpearReach; zoneZ = playerPos_.z + cosf(yawRad) * kStrikeOffset * kSpearReach; reach *= 1.1f; }
    strikeCaught([&](const Vector3& pos, float) {
        float dx = pos.x - zoneX, dz = pos.z - zoneZ;
        return dx * dx + dz * dz <= reach * reach;
    });
    if (strikeHits_.empty()) aout << "COMBAT: Sword strike missed" << std::endl;
}

void Simulation::strikeAlongBlade(const SwipeSample& was, const SwipeSample& now) {
    if (state_ != GameState::COMBAT || currentMove_ < 0 || was.age > 0.1f) return;
    const AttackMove& move = movesOf(currentMoveset_)[currentMove_];
    const SkeletalModel* pSkel = currentPlayerSkeletal();
    if (pSkel && !pSkel->clipEvents(playerAnim_.oneShot).empty()) {
        if (!gsWindow_) return;   // a greatsword move cuts only in its hit windows
    } else if (fabsf(playerAnim_.oneShotTime - move.impact) > kBladeSweepWindow) return;
    // On the ground: the blade's reach matters, not how high the arm is. A
    // few blades across the frame's sweep, or a fast swing would skip bodies.
    constexpr int kSteps = 4;
    size_t before = strikeHits_.size();
    strikeCaught([&](const Vector3& pos, float radius) {
        for (int k = 0; k <= kSteps; k++) {
            float t = (float) k / kSteps;
            float ax = was.base.x + (now.base.x - was.base.x) * t, az = was.base.z + (now.base.z - was.base.z) * t;
            float bx = was.tip.x + (now.tip.x - was.tip.x) * t, bz = was.tip.z + (now.tip.z - was.tip.z) * t;
            float ex = bx - ax, ez = bz - az, px = pos.x - ax, pz = pos.z - az;
            float len2 = ex * ex + ez * ez;
            float along = len2 > 1e-6f ? std::clamp((px * ex + pz * ez) / len2, 0.0f, 1.0f) : 0.0f;
            float dx = px - ex * along, dz = pz - ez * along;
            if (dx * dx + dz * dz <= radius * radius) return true;
        }
        return false;
    });
    if (strikeHits_.size() > before) aout << "COMBAT: blade sweep caught " << strikeHits_.size() - before << std::endl;
}

void Simulation::strikeCaught(const std::function<bool(const Vector3&, float)>& caught) {
    if (state_ != GameState::COMBAT) return;
    // The slash mark runs the way the blade was travelling.
    Vector3 cut = bladeVelocity_;
    float cutLen = sqrtf(cut.x * cut.x + cut.y * cut.y + cut.z * cut.z);
    cut = cutLen > 0.01f ? Vector3{cut.x / cutLen, cut.y / cutLen, cut.z / cutLen} : Vector3{0.8f, 0.6f, 0.0f};
    float blockedShare = 1.0f;   // what's left of the blow after the enemy's guard
    auto land = [&](const Monster* who, const Vector3& pos, float radius, CharacterAnimState& anim, float yawDeg, EnemyBrain& brain,
                    const SkeletalModel* skel) {
        if (std::find(strikeHits_.begin(), strikeHits_.end(), who) != strikeHits_.end() || !caught(pos, radius)) return false;
        strikeHits_.push_back(who);
        int guard = brain.opened ? 0 : enemyGuard(anim);
        if (guard == 2 && strikeHeavy_) { guard = 0; aout << "COMBAT: a heavy blow breaks the guard" << std::endl; }
        if (guard == 0 && !brain.opened && who->shielded() && brain.disarmed <= 0.0f && brain.guardDown <= 0.0f) {
            // A shield bearer (docs/ENEMY_ROLES.md): a blow from its front lands on the shield,
            // unless it's heavy (knocks the shield aside for a few seconds). The hook (zw_hook_pull)
            // tears it aside the same way; from the side or behind there's no shield in the way.
            float yr = yawDeg * (3.14159265f / 180.0f);
            float px = playerPos_.x - pos.x, pz = playerPos_.z - pos.z, pd = sqrtf(px * px + pz * pz);
            bool front = pd < 0.01f || (sinf(yr) * px + cosf(yr) * pz) / pd > 0.4f;
            if (front && strikeHeavy_) {
                brain.guardDown = 3.0f;
                activeDamageTexts_.push_back({-4.0f, {pos.x, pos.y + 2.9f, pos.z}, 0.9f, true});
                aout << "COMBAT: the shield is knocked aside" << std::endl;
            } else if (front) {
                guard = 2;
                if (anim.oneShot.empty() && skel && skel->hasClip("block")) triggerOneShot(anim, skel, "block");
                aout << "COMBAT: the blow lands on the shield" << std::endl;
            }
        }
        if (guard == 1) {
            activeDamageTexts_.push_back({-1.0f, {pos.x, pos.y + 2.5f, pos.z}, 0.9f, true});
            aout << "COMBAT: the enemy evades the blow" << std::endl;
            return false;
        }
        blockedShare = guard == 2 ? 0.2f : 1.0f;
        noFlinch_ = guard == 2;
        if (guard == 2) {
            activeDamageTexts_.push_back({-3.0f, {pos.x, pos.y + 2.9f, pos.z}, 0.9f, true});
            playSfx(SFX_BLOCK);
            aout << "COMBAT: the enemy blocks the blow" << std::endl;
        }
        fx({FxEvent::SLASH_HIT, {pos.x, pos.y + 1.2f, pos.z}, cut, Element::NONE, 0, strikeHeavy_ && guard == 0});
        return true;
    };
    auto shoveFrom = [&](const Vector3& pos, int tier) {
        float kx = pos.x - playerPos_.x, kz = pos.z - playerPos_.z;
        float kd = std::max(0.001f, sqrtf(kx * kx + kz * kz));
        // By the reaction (cinematic combat B): a flinch, a stagger, a knockback's skid, a launch's throw.
        static const float kShove[4] = {2.0f, 3.5f, 14.0f, 3.8f};
        float shove = tier >= 0 ? kShove[tier] : 1.0f;
        return Vector3{kx / kd * shove, 0.0f, kz / kd * shove};
    };
    bool gaps = currentMoveset_ == LS_HALF_SET;   // the half-sword finds the gaps in armour
    bool blunt = currentMoveset_ >= MH_MACE_SET && currentMoveset_ <= MH_GREAT_SET;   // crushes through armour, staggers
    // Ironhide (docs/ENEMY_ROLES.md): plate turns an edge; a mace or hammer doesn't care,
    // the half-sword finds the gaps, a heavy blow mostly gets through.
    auto plate = [&](const Monster* m) {
        if (!m->has(AFFIX_IRONHIDE)) return 1.0f;
        float k = blunt ? 1.0f : gaps ? 0.9f : strikeHeavy_ ? 0.8f : 0.55f;
        if (k < 0.7f) aout << "COMBAT: the edge glances off plate" << std::endl;
        return k;
    };
    if (currentMonster_ && !isMonsterDying_ && land(currentMonster_.get(), enemyPos_, kOrcBodyRadius * engagedSize(), enemyAnim_,
                                                   enemyYawDeg_, enemyBrain_, currentEnemySkeletal())) {
        aout << "COMBAT: Sword strike connects with the target" << std::endl;
        bool crit = rollCrit(strikeSkill_);
        int tier = throughSwing(enemyBrain_, blowTier(*currentMonster_, engagedSize(), noFlinch_), crit);
        critRolled_ = crit; forceFlinch_ = tier >= 2;
        enemyKnock_ = shoveFrom(enemyPos_, tier);
        float through = gaps ? 0.8f : blunt ? kBluntLands : 0.0f;
        processHit(openedBlow(*currentMonster_, enemyBrain_, blockedShare * plate(currentMonster_.get()) *
                              std::max(currentMonster_->afterDefense(strikeDamage_), strikeDamage_ * through)), "", strikeSkill_, strikeHeavy_);
        if (currentMonster_) legendBlow(currentMonster_.get(), enemyPos_);
        startReaction(enemyBrain_, *currentMonster_, enemyPos_, tier);
        noFlinch_ = false;
        if (blunt && crit && !isMonsterDying_) {
            enemyBrain_.strikeDone = true;
            if (enemyBrain_.ai != EnemyAI::Recover) { enemyBrain_.ai = EnemyAI::Recover; enemyBrain_.timer = 0.5f; }
        }
    }
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& m : squadMonsters_) {
        if (!m.monster || m.falling()) continue;
        if (!land(m.monster.get(), m.pos, kOrcBodyRadius * kindFor(m.race, MonsterClass::FOOT_SOLDIER).size, m.anim, m.yawDeg, m.brain,
                  kindFor(m.race, MonsterClass::FOOT_SOLDIER).skel)) continue;
        bool crit = rollCrit(strikeSkill_);
        int tier = throughSwing(m.brain, blowTier(*m.monster, kindFor(m.race, MonsterClass::FOOT_SOLDIER).size, noFlinch_), crit);
        critRolled_ = crit; forceFlinch_ = tier >= 2;
        m.knock = shoveFrom(m.pos, tier);
        float saved = strikeDamage_;
        strikeDamage_ *= blockedShare * plate(m.monster.get());
        strikeSquadMember(m);
        strikeDamage_ = saved;
        if (m.monster) legendBlow(m.monster.get(), m.pos);
        if (m.monster) startReaction(m.brain, *m.monster, m.pos, tier);
        noFlinch_ = false;
    }
}

void Simulation::strikeSquadMember(SquadMonster& m) {
    hurtSquadMember(m, openedBlow(*m.monster, m.brain, m.monster->afterDefense(strikeDamage_)), strikeSkill_, strikeHeavy_);
}

// --- Utility perks in a fight (UtilityPerks.h) -----------------------------------

// Sneak: the first blow on enemies that haven't noticed you (Ambush, Assassin, Shadow Craft;
// Pickpocket lifts a purse). Trains Sneak whether or not the perk is held.
float Simulation::ambush(bool unseen) {
    if (!player_ || !unseen || allyBlow_) return 1.0f;
    player_->practise(UtilityPerks::SNEAK, 6.0f);
    float m = player_->perks().ambushMult();
    if (player_->perks().has(UtilityPerks::SNK_PICKPOCKET)) player_->addGold(5 + 2 * player_->getLevel(), "pickpocket");
    if (m > 1.0f) { flashNotice("Ambush!"); aout << "PERK: ambush x" << m << std::endl; }
    return m;
}

// Enchanting's Drinker Rune: blows heal you for a share of the damage they do.
void Simulation::drinkLife(float dealt) {
    if (!player_ || dealt <= 0.0f || allyBlow_) return;
    float d = player_->perks().lifeDrink();
    if (d > 0.0f && player_->getMaxHealth() > 0.0f) player_->healHealth(dealt * d);
}

// Summoning: bound shades stand with you when a fight starts and go when it ends
// (none when allies are already out, as in a territory battle). Support's Rally heals them.
void Simulation::updateShades(float deltaTime) {
    if (!player_) return;
    const auto& p = player_->perks();
    bool fight = player_->inFight();
    // The prologue's lesson fight is the player's alone (Cameron, 14 Dec: a helper made the lessons harder to do):
    // no shade stands in, and one already out goes.
    // The first boss too: it's the player's own skill he tries.
    const bool lessons = storyBoundTo_ && !hordeMode_ && !dungeon_.inside && (story_.encounterId() == "back_block" || story_.encounterId() == "proctor");
    if (lessons) {
        if (shadesOut_) { allies_.clear(); shadesOut_ = false; }
        shadeFight_ = fight;
        return;
    }
    if (fight && !shadeFight_) {
        shadeFight_ = true;
        int want = p.shades();
        if (want > 0 && allies_.empty()) {
            bool caster = p.has(UtilityPerks::SUM_CASTER);
            spawnAllies(want - (caster ? 1 : 0), caster ? 1 : 0);
            for (auto& a : allies_) { a.maxHp *= p.shadeHpMult(); a.hp = a.maxHp; a.damage *= p.shadeDmgMult(); }
            shadesOut_ = true;
            player_->practise(UtilityPerks::SUMMONING, 4.0f * (float) want);
            flashNotice(want == 1 ? "A bound shade stands with you." : std::to_string(want) + " bound shades stand with you.");
        }
    } else if (!fight && shadeFight_) {
        shadeFight_ = false;
        if (shadesOut_) { allies_.clear(); shadesOut_ = false; }
    }
    if (fight && p.has(UtilityPerks::SUP_RALLY))
        for (auto& a : allies_) if (!a.down()) a.hp = std::min(a.maxHp, a.hp + 0.02f * a.maxHp * deltaTime);
}

void Simulation::hurtSquadMember(SquadMonster& m, float dealt, const std::string& skill, bool heavy) {
    dealt *= ambush(!squadAlerted_);
    const bool crit = rollCrit(skill) && dealt > 0.0f;
    const bool rocked = crit || forceFlinch_ || forceTier_ >= 1;
    forceFlinch_ = false;
    if (crit) { dealt *= Character::kCritDamage; hitStop_ = std::max(hitStop_, 0.07f); aout << "COMBAT: a critical hit" << std::endl; }
    squadAlerted_ = true;
    dealt = enemyWardTakes(m.brain, *m.monster, dealt, skill);   // its ward first, if it has one
    float hpBefore = m.monster->getHealth();
    m.monster->takeDamage(dealt);
    drinkLife(hpBefore - m.monster->getHealth());
    m.hitFlash = kHitFlashDuration;
    playSfx(heavy ? SFX_HIT_HEAVY : SFX_HIT);
    { static const int kImpact[5] = {SFX_IMPACT_BLADE, SFX_IMPACT_BLADE, SFX_IMPACT_BLUNT, SFX_IMPACT_AXE, SFX_IMPACT_BLADE};
      playSfxAt(kImpact[weaponSoundClass()], m.pos, 0.8f); }
    const SkeletalModel* skel = kindFor(m.race, MonsterClass::FOOT_SOLDIER).skel;
    const bool holdsSwing = bossFoe(*m.monster) && m.brain.ai == EnemyAI::Attack && !m.brain.strikeDone;   // (as above)
    if (rocked && !holdsSwing && !noFlinch_ && !m.monster->has(AFFIX_UNSTOPPABLE)) triggerOneShot(m.anim, skel, "hit");
    activeDamageTexts_.push_back({dealt, {m.pos.x, m.pos.y + 2.5f, m.pos.z}, 1.0f, true, false, crit});
    aout << "COMBAT: a squad enemy is hit! Damage: " << dealt << " HP: " << m.monster->getHealth() << std::endl;
    if (player_ && !skill.empty()) player_->addCombatSkillExperience(skill, 5.0f, heavy);
    if (!m.monster->isDead()) return;
    aout << "--- SQUAD ENEMY DEFEATED! ---" << std::endl;
    playSfx(SFX_ENEMY_DIE);
    if (int cry = raceCry(m.race, true); cry >= 0) playSfxAt(cry, m.pos);
    m.deathTimer = 1.0f;
    if (skel && skel->hasClip("death")) {
        triggerOneShot(m.anim, skel, "death");
        m.deathTimer = skel->clipDuration("death") - 0.05f;   // off before the clip lets it stand
    }
    grantKillRewards(*m.monster, m.pos, skill, heavy);
}

// --- Cinematic combat B: enemy reactions (docs/CINEMATIC.md) -------------------------------------

bool Simulation::rollCrit(const std::string& skill) {
    int rolled = critRolled_;
    critRolled_ = -1;
    if (rolled >= 0) return rolled > 0;
    if (!player_ || allyBlow_ || noFlinch_ || skill.empty()) return false;   // (an ally's, a blocked one, a burn's tick)
    if (blowClock_ <= sureCritUntil_) { sureCritUntil_ = -1.0f; return true; }   // a perfect dodge's
    int forced = debugCrit_.load();
    return aiRand() < (forced >= 0 ? (float) forced / 100.0f : player_->getCritChance());
}

// A crit staggers. Anything else only rocks it: it swings on. A heavy blow still drives it back if it wasn't swinging.
int Simulation::throughSwing(const EnemyBrain& b, int tier, bool crit) const {
    if (tier < 0 || forceTier_ >= 0 || b.opened) return tier;
    if (crit) return std::max(tier, 1);
    bool swinging = b.ai == EnemyAI::Attack && !b.strikeDone;
    return !swinging && tier >= 2 ? tier : 0;
}

int Simulation::blowTier(const Monster& m, float size, bool blocked) const {
    if (m.has(AFFIX_UNSTOPPABLE)) return -1;
    const std::string& clip = playerAnim_.oneShot;
    int weight = weaponWeight(clip);
    bool blunt = currentMoveset_ >= MH_MACE_SET && currentMoveset_ <= MH_GREAT_SET;
    bool finisher = (currentMove_ > 0 && currentMove_ < kHeavyMove && currentMove_ == comboLengthOf(currentMoveset_) - 1) ||
                    (currentMove_ == kExtraMove && currentMoveset_ == ONE_HANDED_SET);
    bool special = currentMove_ >= kHeavyMove;   // the held move or the extra one: at least a stagger
    int tier = strikeHeavy_ ? 2 : (finisher || special || blunt || weight == 2) ? 1 : 0;
    if (strikeHeavy_ && weight == 2) tier = 3;   // a heavy weapon's heavy blow throws it
    if (forceTier_ >= 0) tier = std::max(tier, forceTier_);   // a cinematic skill's blow (startCinematic)
    if (blocked) tier = 0;
    // The big stand their ground: a captain or worse, a troll, a story boss.
    if ((m.getMonsterClass() >= MonsterClass::CAPTAIN || size >= 1.3f || m.healthFloor() > 0.0f) && !(isProctor(m) && proctorStage_ == 2)) tier -= 1;   // (the Proctor, lighter, can be driven back)
    if (m.getMonsterClass() >= MonsterClass::GENERAL) tier = std::min(tier, 0);
    return std::max(tier, 0);
}

void Simulation::startReaction(EnemyBrain& b, const Monster& m, const Vector3& pos, int tier) {
    Reaction& r = b.reel;
    if (tier < 0) return;
    // Poise: after a stagger or worse it takes a moment before a light blow can stagger it again.
    if (tier == 1 && r.cool > 0.0f) tier = 0;
    if (tier == 3 && r.cool > 0.0f) tier = 2;   // just back on its feet: driven back, not thrown again
    // The push: away from the player, bent a little the way the blade travelled.
    float px = pos.x - playerPos_.x, pz = pos.z - playerPos_.z, pl = sqrtf(px * px + pz * pz);
    if (pl < 1e-3f) { px = 0.0f; pz = 1.0f; } else { px /= pl; pz /= pl; }
    float cx = bladeVelocity_.x, cz = bladeVelocity_.z, cl = sqrtf(cx * cx + cz * cz);
    if (cl > 0.5f) { px += cx / cl * 0.3f; pz += cz / cl * 0.3f; pl = sqrtf(px * px + pz * pz); px /= pl; pz /= pl; }
    if (r.kind == Reaction::LAUNCH && r.down < 0.0f) {
        // Struck in the air: it's kept up (a juggle), whatever the blow.
        r.vy = std::max(r.vy, tier >= 2 ? 5.0f : 3.2f);
        r.dx = px; r.dz = pz;
        return;
    }
    static const Reaction::Kind kKind[4] = {Reaction::FLINCH, Reaction::STAGGER, Reaction::KNOCKBACK, Reaction::LAUNCH};
    if (r.active() && kKind[tier] < r.kind && r.holds()) return;   // a lesser blow doesn't cut a bigger reaction short
    float cool = r.cool;
    r = Reaction{};
    r.cool = cool;
    r.kind = kKind[tier];
    r.dx = px; r.dz = pz;
    r.roll = m.getRace() == MonsterRace::WOLF;
    static const float kPeak[4] = {7.0f, 15.0f, 24.0f, 82.0f};
    r.peak = kPeak[tier] * (0.85f + 0.3f * aiRand());
    if (r.kind == Reaction::LAUNCH) r.vy = 5.6f;   // about 0.9 m up, a second in the air
    static const char* kName[4] = {"flinch", "stagger", "knockback", "launch"};
    if (tier > 0) aout << "COMBAT: the enemy reels - " << kName[tier] << std::endl;
}

void Simulation::stepReaction(EnemyBrain& b, Vector3& pos, Vector3& knock, float dt, bool dead) {
    Reaction& r = b.reel;
    r.cool = std::max(0.0f, r.cool - dt);
    if (!r.active()) return;
    r.t += dt;
    const float t = r.t;
    auto finish = [&]() {
        float cool = r.holds() ? 1.6f : r.cool;
        r = Reaction{};
        r.cool = cool;
    };
    auto settle = [](float x) { return x * x * (3.0f - 2.0f * x); };
    float gy = groundHeight(pos.x, pos.z);
    // Its feet skid: dust kicked up behind them while the shove is still strong.
    float kv = sqrtf(knock.x * knock.x + knock.z * knock.z);
    if (r.y <= 0.0f && kv > 2.2f && r.kind >= Reaction::STAGGER) {
        r.puff -= dt;
        if (r.puff <= 0.0f) {
            r.puff = 0.05f;
            float k = std::min(kv, 6.0f) * 0.3f / kv;
            fx({FxEvent::SKID, {pos.x, gy, pos.z}, {-knock.x * k, 0.0f, -knock.z * k}});
        }
    }
    switch (r.kind) {
        case Reaction::FLINCH: {
            float e = t < 0.06f ? sinf(t / 0.06f * 1.5708f) : expf(-(t - 0.06f) * 8.0f) * cosf((t - 0.06f) * 10.0f);
            r.lean = r.peak * e;
            if (t > 0.5f) finish();
            break;
        }
        case Reaction::STAGGER: {
            // Rocked back hard, held a beat off balance, then it finds its feet with a sway.
            float e = t < 0.08f ? sinf(t / 0.08f * 1.5708f) : t < 0.32f ? 1.0f - 0.15f * (t - 0.08f) / 0.24f
                    : 0.85f * expf(-(t - 0.32f) * 5.0f) * cosf((t - 0.32f) * 7.0f);
            r.lean = r.peak * e;
            if (t > 1.0f) finish();
            break;
        }
        case Reaction::KNOCKBACK: {
            // Driven back leaning hard while it skids, then it pulls itself upright.
            float u = std::min(1.0f, std::max(0.0f, (t - 0.5f) / 0.55f));
            float e = t < 0.1f ? sinf(t / 0.1f * 1.5708f) : t < 0.5f ? 1.0f - 0.1f * (t - 0.1f) / 0.4f
                    : 0.9f * (1.0f - settle(u)) - 0.08f * sinf(u * 3.14159f);
            r.lean = r.peak * e;
            if (t > 1.15f) finish();
            break;
        }
        case Reaction::LAUNCH: {
            if (r.down < 0.0f) {
                // In the air: snappy gravity, with a hang at the top of the arc.
                float g = fabsf(r.vy) < 2.5f ? -9.0f : -22.0f;
                r.vy += g * dt;
                r.y += r.vy * dt;
                r.air = std::min(1.0f, r.air + dt / 0.12f);
                r.lean += (r.peak - r.lean) * std::min(1.0f, dt * 6.0f);   // tumbling over
                if (r.y <= 0.0f && r.vy < 0.0f) {
                    // The slam.
                    r.y = 0.0f; r.vy = 0.0f; r.down = 0.0f;
                    knock = {knock.x * 0.3f, 0.0f, knock.z * 0.3f};
                    fx({FxEvent::SLAM, {pos.x, gy, pos.z}, {0, 0, 0}, Element::NONE, 0, false, 1.0f});
                    playSfxAt(SFX_THUD, pos);
                    float dx = pos.x - playerPos_.x, dz = pos.z - playerPos_.z, d = sqrtf(dx * dx + dz * dz);
                    if (d < 12.0f) camShake_ = std::max(camShake_, 0.45f * (1.0f - d / 12.0f) + 0.1f);
                    aout << "COMBAT: slammed into the ground" << std::endl;
                }
            } else {
                r.down += dt;
                float d = r.down;
                r.y = d < 0.22f ? 0.14f * sinf(d / 0.22f * 3.14159f) : 0.0f;   // a bounce
                r.lie = std::min(1.0f, d / 0.1f);
                if (d > 0.8f) {
                    // Springs back up.
                    float u = settle(std::min(1.0f, (d - 0.8f) / 0.45f));
                    r.lean = r.peak * (1.0f - u);
                    r.lie = 1.0f - u;
                    r.air = 1.0f - u;
                }
                if (d > 1.3f || (dead && d > 0.35f)) finish();
            }
            break;
        }
        default: break;
    }
    // The fallen: its death clip lays it down, so the tilt goes (the throw and the slam stay).
    if (dead && r.active()) { r.lean *= expf(-dt * 8.0f); r.peak *= expf(-dt * 8.0f); }
}

// --- Cinematic combat C: showpiece moves and the cinematic skills (CinematicSkills.h) ---------------

// When the current move's blow lands (clip time): its first hit window, or for a move without
// markers (the plain sets' combo1..) its impact moment; 0 if it has none.
float Simulation::blowTime(const SkeletalModel* skel, const std::string& clip) const {
    float open = skel ? skel->clipEvent(clip, "hit_open") : -1.0f;
    if (open > 0.0f) return open;
    if (currentMove_ >= 0 && currentMove_ < movesIn(currentMoveset_)) {
        const AttackMove& m = movesOf(currentMoveset_)[currentMove_];
        if (clip == m.clip && m.damageMul > 0.0f) return m.impact;
    }
    return 0.0f;
}

const char* Simulation::heldTree() const {
    auto w = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
    if (!w || w->getWeaponKind() == WeaponKind::MAGE_STAFF) return nullptr;   // (two-handed, but never swung)
    switch (w->getWeaponType()) {
        case WeaponType::ONE_HANDED: return "One-Handed";
        case WeaponType::TWO_HANDED: return "Two-Handed";
        case WeaponType::RANGED: return "Ranged";
        default: return nullptr;
    }
}

std::vector<std::pair<const Monster*, Vector3>> Simulation::foesNear(const Vector3& at, float r) {
    std::vector<std::pair<const Monster*, Vector3>> out;
    auto take = [&](const Monster* m, const Vector3& p) {
        float dx = p.x - at.x, dz = p.z - at.z;
        if (dx * dx + dz * dz <= r * r) out.push_back({m, p});
    };
    if (currentMonster_ && !isMonsterDying_ && !currentMonster_->isDead() && !unseen(enemyBrain_)) take(currentMonster_.get(), enemyPos_);
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (const auto& m : squadMonsters_) if (m.monster && !m.falling() && !unseen(m.brain)) take(m.monster.get(), m.pos);
    return out;
}

bool Simulation::canShow(Cinematic::Id id) const {
    if (!strcmp(Cinematic::kSkills[id].tree, "Shield"))   // any weapon, so long as a shield is on the arm
        return gCineOn.load() && player_ && player_->knowsCinematic(id) && shieldStyle() > 0;
    const char* tree = heldTree();
    return gCineOn.load() && player_ && player_->knowsCinematic(id) && tree && !strcmp(tree, Cinematic::kSkills[id].tree);
}

void Simulation::endShow() {
    if (show_.held) playerAnim_.oneShotRate = show_.rate;
    show_ = Showpiece{};
    forceTier_ = -1;
}

void Simulation::startShowpiece(bool heavy, bool chained, const SkeletalModel* skel) {
    if (cineBusy_) return;   // a cinematic skill is starting this move itself
    if (show_.kind != Showpiece::NONE) endShow();
    const std::string& clip = playerAnim_.oneShot;
    if (!skel || state_ != GameState::COMBAT || chained) return;
    bool dash = !heavy && canShow(Cinematic::DASH_STRIKE), leap = heavy && canShow(Cinematic::LEAP_SLAM);
    // (With a shield, holding attack raises it: the charge is the shield bearer's dash, from a press.)
    bool charge = !heavy && canShow(Cinematic::SHIELD_CHARGE);
    if (!dash && !leap && !charge) return;   // not learned yet, or the weapon in hand is another tree's
    float open = blowTime(skel, clip);
    if (open <= 0.05f) return;   // a move with no blow (a guard change) or one that cuts at once
    if (!currentMonster_ || isMonsterDying_ || currentMonster_->isDead()) return;
    float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z, d = sqrtf(dx * dx + dz * dz);
    if (d < 0.01f) return;
    float ux = dx / d, uz = dz / d;
    float stop = kStrikeOffset + 0.45f * engagedSize();   // where the cut reaches it
    int near = (int) foesNear(playerPos_, 3.5f).size();
    if (charge && cineCool_[Cinematic::SHIELD_CHARGE] <= 0.0f && d > 3.0f && d < 9.0f) {
        show_.kind = Showpiece::CHARGE;
        show_.from = playerPos_;
        float go = d - stop + 0.6f;   // into it, not up to it
        show_.to = {playerPos_.x + ux * go, playerPos_.y, playerPos_.z + uz * go};
        show_.dur = std::clamp(go / 15.0f, 0.15f, 0.55f);
        cineCool_[Cinematic::SHIELD_CHARGE] = Cinematic::kSkills[Cinematic::SHIELD_CHARGE].cooldown;
        strikeHits_.clear();
        playSfx(SFX_DODGE);
        aout << "COMBAT: showpiece - shield charge (" << go << " m)" << std::endl;
    } else if (leap && leapCool_ <= 0.0f && (near >= 2 || (d > 3.0f && d < 8.0f))) {
        float go = d > 3.0f ? d - stop : 0.0f;   // to the target, or straight up among them
        beginLeap({playerPos_.x + ux * go, playerPos_.y, playerPos_.z + uz * go}, open, 1.2f + 0.12f * go, 3.0f, 1.6f);
        leapCool_ = Cinematic::kSkills[Cinematic::LEAP_SLAM].cooldown;
        aout << "COMBAT: showpiece - leaping slam (" << go << " m, " << near << " near)" << std::endl;
    } else if (dash && dashCool_ <= 0.0f && d > 3.5f && d < 9.0f) {
        show_.kind = Showpiece::DASH;
        show_.from = playerPos_;
        float go = d - stop;
        show_.to = {playerPos_.x + ux * go, playerPos_.y, playerPos_.z + uz * go};
        show_.dur = std::clamp(go / 22.0f, 0.12f, 0.3f);
        dashCool_ = Cinematic::kSkills[Cinematic::DASH_STRIKE].cooldown;
        playSfx(SFX_DODGE);
        aout << "COMBAT: showpiece - dash-strike (" << go << " m)" << std::endl;
    } else return;
    show_.clip = clip;
    playerYawDeg_ = rootMotionYawDeg_ = yawDegFromDirection(ux, uz);
    playerVelocity_ = {0, 0, 0};
    camPunch_ = std::max(camPunch_, 0.6f);
}

void Simulation::beginLeap(const Vector3& to, float openTime, float height, float radius, float strength) {
    show_.kind = Showpiece::LEAP;
    show_.from = playerPos_;
    show_.to = to;
    show_.dur = openTime;
    show_.height = height;
    show_.radius = radius;
    show_.strength = strength;
    fx({FxEvent::SLAM, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, {0, 0, 0}, Element::NONE, 0, false, 0.45f});
}

// The cinematic skills on the skill buttons: handleSpell (UI thread) asks, the step starts it here.
void Simulation::startCinematic(int id, const SkeletalModel* skel) {
    using namespace Cinematic;
    if (id < 0 || id >= COUNT || !player_ || !skel) return;
    const Def& def = kSkills[id];
    auto say = [&](const char* why) { aout << "CINE: " << def.name << " - " << why << std::endl; };
    if (!player_->knowsCinematic((Id) id)) return say("not learned");
    if (!canShow((Id) id)) return say("needs a weapon of its tree in hand");
    if (state_ != GameState::COMBAT || playerDying_) return say("not in a fight");
    if (def.rank == 4 ? !ult_.ready() : cineCool_[id] > 0.0f) return say("not ready");
    if (!currentMonster_ || isMonsterDying_ || currentMonster_->isDead()) return say("no foe");
    float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z, d = sqrtf(dx * dx + dz * dz);
    float ux = d > 0.01f ? dx / d : sinf(playerYawDeg_ * 0.0174533f), uz = d > 0.01f ? dz / d : cosf(playerYawDeg_ * 0.0174533f);
    float stop = kStrikeOffset + 0.45f * engagedSize();
    float reachOf[COUNT] = {};
    reachOf[RISING_SLASH] = 6.0f; reachOf[WHIRLWIND] = 99.0f; reachOf[BLADE_STORM] = 10.0f;
    reachOf[EARTHSPLITTER] = 99.0f; reachOf[CYCLONE] = 99.0f; reachOf[METEOR_DROP] = 12.0f;
    reachOf[ONE_ULTIMATE] = 14.0f; reachOf[TWO_ULTIMATE] = 99.0f;
    reachOf[ARROW_RAIN] = kBowRange; reachOf[VAULT_SHOT] = kBowRange; reachOf[HAIL_OF_ARROWS] = kBowRange; reachOf[RANGED_ULTIMATE] = kBowRange;
    reachOf[BULWARK_SLAM] = 99.0f; reachOf[SHIELD_TOSS] = 12.0f; reachOf[AEGIS_BREAK] = 99.0f; reachOf[SHIELD_ULTIMATE] = 99.0f;
    if (d > reachOf[id]) return say("the foe is too far");
    if (def.rank < 4 && def.stamina > 0.0f && !player_->consumeStamina(def.stamina)) return say("out of breath");
    if (show_.kind != Showpiece::NONE) endShow();
    auto play = [&](int move) {
        cineBusy_ = true;
        currentMove_ = -1;   // a fresh move, not a combo's next
        startMove(move, skel);
        cineBusy_ = false;
        show_.clip = playerAnim_.oneShot;
        return blowTime(skel, show_.clip);
    };
    playerYawDeg_ = rootMotionYawDeg_ = yawDegFromDirection(ux, uz);
    playerVelocity_ = {0, 0, 0};
    float open = 0.0f;
    switch (id) {
        case RISING_SLASH:
            open = play(0);
            show_.kind = Showpiece::RISE;
            show_.from = playerPos_;
            show_.to = d > stop ? Vector3{playerPos_.x + ux * (d - stop), playerPos_.y, playerPos_.z + uz * (d - stop)} : playerPos_;
            show_.dur = std::clamp((d - stop) / 22.0f, 0.05f, 0.2f);
            forceTier_ = 3;   // the cut throws it up
            break;
        case WHIRLWIND: case CYCLONE:
            open = play(id == CYCLONE ? kHeavyMove : 1);
            show_.kind = Showpiece::SPIN;
            show_.turns = id == CYCLONE ? 3.0f : 2.0f;
            show_.dur = id == CYCLONE ? 1.1f : 0.8f;
            show_.radius = id == CYCLONE ? 3.3f : 2.7f;
            if (id == CYCLONE) forceTier_ = 2;
            break;
        case BLADE_STORM:
            show_.kind = Showpiece::STORM;
            show_.hops = 0;
            show_.phase = 1;   // straight to the first hop
            show_.t = 1.0f;
            visited_.clear();
            open = 1.0f;
            break;
        case EARTHSPLITTER:
            open = play(kHeavyMove);
            show_.kind = Showpiece::SPLIT;
            show_.dir = {ux, 0.0f, uz};
            forceTier_ = 3;
            break;
        case ONE_ULTIMATE: {
            open = play(0);   // the wind-up, held through the cut-in
            show_.kind = Showpiece::MOON;
            show_.home = playerPos_;
            visited_.clear();
            auto foes = foesNear(playerPos_, 14.0f);
            std::sort(foes.begin(), foes.end(), [&](const auto& a, const auto& b) {
                float ax = a.second.x - playerPos_.x, az = a.second.z - playerPos_.z, bx = b.second.x - playerPos_.x, bz = b.second.z - playerPos_.z;
                return ax * ax + az * az < bx * bx + bz * bz;
            });
            for (const auto& f : foes) if (visited_.size() < 14) visited_.push_back(f.first);
            show_.damageMul = 4.0f;
            cutIn_ = 0.9f; cutInShot_ = 1.25f;
            pickCutSide();
            cineCue(def.name);
            break;
        }
        case TWO_ULTIMATE:
            open = play(kHeavyMove);
            show_.kind = Showpiece::RINGS;   // phase 0: the cut-in; then the leap (LEAP, waves 3)
            show_.to = d < 10.0f ? Vector3{playerPos_.x + ux * std::max(0.0f, d - stop), playerPos_.y, playerPos_.z + uz * std::max(0.0f, d - stop)} : playerPos_;
            show_.damageMul = 2.5f;
            cutIn_ = 0.9f; cutInShot_ = 1.25f;
            pickCutSide();
            cineCue(def.name);
            break;
        case ARROW_RAIN:
            play(0);
            show_.kind = Showpiece::RAIN;
            show_.target = enemyPos_;
            show_.hops = 0;
            show_.t = 0.0f;
            open = 1.0f;
            break;
        case VAULT_SHOT:
            play(0);
            show_.kind = Showpiece::VAULT;
            show_.from = playerPos_;
            show_.to = {playerPos_.x - ux * 4.0f, playerPos_.y, playerPos_.z - uz * 4.0f};
            show_.dur = 0.6f;
            show_.t = 0.0f;
            open = 1.0f;
            break;
        case HAIL_OF_ARROWS:
            play(0);
            show_.kind = Showpiece::HAIL;
            show_.hops = 0;
            show_.t = 0.1f;
            open = 1.0f;
            break;
        case RANGED_ULTIMATE:
            play(0);
            show_.kind = Showpiece::STARFALL;
            show_.target = enemyPos_;
            show_.hops = 0;
            show_.t = 0.0f;
            cutIn_ = 0.9f; cutInShot_ = 1.25f;
            pickCutSide();
            cineCue(def.name);
            open = 1.0f;
            break;
        case BULWARK_SLAM:
            open = play(0);
            show_.kind = Showpiece::BULWARK;
            show_.dir = {ux, 0.0f, uz};
            forceTier_ = 2;
            if (open <= 0.0f) open = 0.3f;
            break;
        case SHIELD_TOSS: {
            play(0);
            float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
            Vector3 from = {playerPos_.x + sinf(yaw) * 0.5f, playerGroundedY_ + 1.3f, playerPos_.z + cosf(yaw) * 0.5f};
            spawnProjectile(from, {enemyPos_.x, enemyPos_.y + 1.1f, enemyPos_.z}, strikeDamage_ * 1.3f, false, "", Element::NONE, strikeSkill_, false);
            Projectile& p = activeProjectiles_.back();
            p.chakram = true; p.shield = true; p.thrown = 5; p.speed = 16.0f; p.bounces = 3; p.reel = 1;
            show_ = Showpiece{};   // nothing to step: the shield flies on its own
            open = 1.0f;
            break;
        }
        case AEGIS_BREAK:
            show_.kind = Showpiece::AEGIS;
            show_.t = 0.0f;
            show_.clip = playerAnim_.oneShot;
            aegis_ = 0.75f;
            blocking_ = true;
            open = 1.0f;
            break;
        case SHIELD_ULTIMATE:
            show_.kind = Showpiece::RAMPART;
            show_.dir = {ux, 0.0f, uz};
            show_.hops = 0;
            show_.phase = 0;
            show_.t = 0.0f;
            show_.clip = playerAnim_.oneShot;
            aegis_ = 3.5f;   // the cut-in and all three drives
            cutIn_ = 0.9f; cutInShot_ = 1.25f;
            pickCutSide();
            cineCue(def.name);
            open = 1.0f;
            break;
        case METEOR_DROP: {
            open = play(kHeavyMove);
            float go = std::max(0.0f, d - stop);
            beginLeap({playerPos_.x + ux * go, playerPos_.y, playerPos_.z + uz * go}, open, 3.0f + 0.1f * go, 4.5f, 2.4f);
            // A slower clip while it soars, so the leap has time to tower.
            show_.held = true;
            show_.rate = playerAnim_.oneShotRate;
            playerAnim_.oneShotRate *= 0.55f;
            forceTier_ = 3;
            break;
        }
        default: return say("not built yet");
    }
    if (open <= 0.0f) { endShow(); return say("this weapon's move has no blow to carry it"); }
    if (def.rank == 4) { ult_.spend(); aegis_ = std::max(aegis_, 4.0f); }   // charged by kills, and nothing stops it
    else cineCool_[id] = def.cooldown;
    camPunch_ = std::max(camPunch_, 0.8f);
    aout << "CINE: " << def.name << " (" << d << " m)" << std::endl;
}

void Simulation::stepShowpiece(float dt) {
    dashCool_ = std::max(0.0f, dashCool_ - dt);
    leapCool_ = std::max(0.0f, leapCool_ - dt);
    for (float& c : cineCool_) c = std::max(0.0f, c - dt);
    aegis_ = std::max(0.0f, aegis_ - dt);
    int req = cineRequest_.exchange(-1);
    if (req >= 0) startCinematic(req, currentPlayerSkeletal());
    if (show_.kind == Showpiece::NONE) return;
    // Cut short (a dodge, a hit that staggers, the move changed): it ends where it is.
    bool ownClips = show_.kind == Showpiece::STORM || show_.kind == Showpiece::MOON || (show_.kind == Showpiece::RINGS && show_.phase == 2) ||
                    show_.kind == Showpiece::RAIN || show_.kind == Showpiece::VAULT || show_.kind == Showpiece::HAIL ||
                    show_.kind == Showpiece::STARFALL || show_.kind == Showpiece::AEGIS || show_.kind == Showpiece::RAMPART;
    if ((!ownClips && playerAnim_.oneShot != show_.clip) || playerDying_ || state_ != GameState::COMBAT) {
        show_.lift = 0.0f;
        endShow();
        return;
    }
    const SkeletalModel* skel = currentPlayerSkeletal();
    auto settle = [](float x) { return x * x * (3.0f - 2.0f * x); };
    float dx = show_.to.x - show_.from.x, dz = show_.to.z - show_.from.z, len = sqrtf(dx * dx + dz * dz);
    Vector3 dir = len > 0.01f ? Vector3{dx / len, 0.0f, dz / len} : Vector3{0, 0, 0};
    auto groundFx = [&](const Vector3& at, float k) {
        fx({FxEvent::SLAM, {at.x, groundHeight(at.x, at.z), at.z}, {0, 0, 0}, Element::NONE, 0, false, k});
    };
    // Strike everyone within r of `at` now (a skill's blow beside the blade's own).
    auto strikeAround = [&](const Vector3& at, float r, bool heavy) {
        bool wasHeavy = strikeHeavy_;
        strikeHeavy_ = heavy;
        strikeCaught([&](const Vector3& pos, float radius) {
            float ex = pos.x - at.x, ez = pos.z - at.z;
            return ex * ex + ez * ez <= (r + radius) * (r + radius);
        });
        strikeHeavy_ = wasHeavy;
    };
    float t = playerAnim_.oneShotTime;
    float open = blowTime(skel, show_.clip);
    float close = -1.0f;
    if (skel) for (const auto& e : skel->clipEvents(show_.clip)) if (e.first == "hit_close") close = e.second;
    if (close < 0.0f && open > 0.0f) close = open + 0.12f;   // a plain move: its impact moment

    switch (show_.kind) {
        case Showpiece::DASH: {
            show_.t += dt;
            float u = std::min(1.0f, show_.t / show_.dur);
            float e = 1.0f - (1.0f - u) * (1.0f - u);   // fast off the mark, easing in
            playerPos_.x = show_.from.x + dx * e;
            playerPos_.z = show_.from.z + dz * e;
            fx({FxEvent::DASH, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, dir});
            if (u >= 1.0f) endShow();
            return;
        }
        case Showpiece::LEAP: {
            // The leap rides the clip's own time: off the ground at once, landing as the blow opens.
            float u = std::clamp(t / show_.dur, 0.0f, 1.0f);
            float e = settle(u);
            playerPos_.x = show_.from.x + dx * e;
            playerPos_.z = show_.from.z + dz * e;
            // Up fast, a hang at the top, then driven down.
            float w = u < 0.45f ? sinf(u / 0.45f * 1.5708f) : 1.0f - powf((u - 0.45f) / 0.55f, 2.2f);
            show_.lift = show_.height * std::max(0.0f, w);
            if (u > 0.05f && u < 0.98f && len > 0.3f)
                fx({FxEvent::DASH, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z) + show_.lift, playerPos_.z}, dir});
            if (u >= 1.0f) {
                // The landing: the ground bursts and the blow lands on everyone close.
                show_.lift = 0.0f;
                groundFx(playerPos_, show_.strength);
                playSfxAt(SFX_THUD, playerPos_);
                camShake_ = std::max(camShake_, 0.6f + 0.2f * show_.strength);
                hitStop_ = std::max(hitStop_, 0.09f);
                if (show_.waves > 0) {
                    // Worldbreaker: the ground breaks in rings running outward.
                    cineCue("!");
                    float mul = show_.damageMul;
                    std::string clip = show_.clip;
                    Vector3 at = playerPos_;
                    endShow();
                    show_.kind = Showpiece::RINGS;
                    show_.phase = 2;
                    show_.clip = clip;
                    show_.home = at;
                    show_.damageMul = mul;
                    forceTier_ = 3;
                    show_.t = 0.0f;
                    show_.hops = 0;
                    return;
                }
                strikeAround(playerPos_, show_.radius, true);
                aout << "COMBAT: showpiece - the slam lands on " << strikeHits_.size() << std::endl;
                endShow();
            }
            return;
        }
        case Showpiece::RISE: {
            if (show_.phase == 0) {
                // In to the foe, the rising cut; once it lands, up after it.
                show_.t += dt;
                float u = std::min(1.0f, show_.t / show_.dur);
                playerPos_.x = show_.from.x + dx * u;
                playerPos_.z = show_.from.z + dz * u;
                if (strikeDone_ && t > open) {
                    float o2 = 0.0f;
                    cineBusy_ = true;
                    currentMove_ = -1;
                    startMove(1, skel);
                    cineBusy_ = false;
                    show_.clip = playerAnim_.oneShot;
                    o2 = blowTime(skel, show_.clip);
                    if (o2 <= 0.0f) { endShow(); return; }
                    show_.phase = 1;
                    show_.height = 1.5f;
                    show_.dur = o2;
                    playSfx(SFX_DODGE);
                }
                return;
            }
            // In the air with it: rise to the cut, hang through it, drop after.
            float up = std::clamp(t / std::max(0.05f, show_.dur), 0.0f, 1.0f);
            float down = close > 0.0f ? std::clamp((t - close) / 0.3f, 0.0f, 1.0f) : 0.0f;
            show_.lift = show_.height * sinf(up * 1.5708f) * (1.0f - down * down);
            // Keep with the thrown foe.
            float ex = enemyPos_.x - playerPos_.x, ez = enemyPos_.z - playerPos_.z, el = sqrtf(ex * ex + ez * ez);
            float want = kStrikeOffset + 0.4f * engagedSize();
            if (el > want && el < 6.0f && down < 1.0f) {
                float step = std::min(el - want, 9.0f * dt);
                playerPos_.x += ex / el * step;
                playerPos_.z += ez / el * step;
                playerYawDeg_ = rootMotionYawDeg_ = yawDegFromDirection(ex, ez);
            }
            if (up > 0.05f && down < 1.0f)
                fx({FxEvent::DASH, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z) + show_.lift, playerPos_.z}, {0.0f, 0.0f, 0.0f}});
            if (down >= 1.0f) {
                show_.lift = 0.0f;
                groundFx(playerPos_, 0.6f);
                endShow();
            }
            return;
        }
        case Showpiece::SPIN: {
            if (show_.phase == 0) {
                if (open <= 0.0f || t < open) return;
                // The blade out at full stretch: the clip holds there while the body spins.
                show_.phase = 1;
                show_.held = true;
                show_.rate = playerAnim_.oneShotRate;
                playerAnim_.oneShotRate = 0.0f;
                show_.t = 0.0f;
                show_.spin = 0.0f;
                show_.nextTick = 0.0f;
            }
            show_.t += dt;
            float deg = show_.turns * 360.0f / show_.dur * dt;
            show_.spin += deg;
            playerYawDeg_ += deg;
            rootMotionYawDeg_ = playerYawDeg_;
            if (show_.spin >= show_.nextTick) {
                // Each half turn sweeps everyone round you again.
                show_.nextTick += 180.0f;
                strikeHits_.clear();
                strikeAround(playerPos_, show_.radius, forceTier_ >= 2);
                playSfx(SFX_SWING_HEAVY);
                fx({FxEvent::SKID, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, {0, 0, 0}});
            }
            if (show_.spin >= show_.turns * 360.0f) endShow();   // the clip finishes its cut from here
            return;
        }
        case Showpiece::STORM: {
            show_.t += dt;
            if (show_.phase == 1) {
                // Between hops: a breath, then on to the next foe not yet cut.
                if (show_.t < 0.1f) return;
                const Monster* next = nullptr;
                Vector3 at{};
                float best = 1e9f;
                for (const auto& [m, p] : foesNear(playerPos_, 10.0f)) {
                    if (std::find(visited_.begin(), visited_.end(), m) != visited_.end()) continue;
                    float ex = p.x - playerPos_.x, ez = p.z - playerPos_.z, e2 = ex * ex + ez * ez;
                    if (e2 < best) { best = e2; next = m; at = p; }
                }
                if (!next || show_.hops >= 5) { endShow(); return; }
                visited_.push_back(next);
                cineBusy_ = true;
                currentMove_ = -1;
                startMove(show_.hops % 2, skel);
                cineBusy_ = false;
                show_.clip = playerAnim_.oneShot;
                float el = sqrtf(best), ex = at.x - playerPos_.x, ez = at.z - playerPos_.z;
                float go = el + 1.4f;   // through it and out the far side: a flash, not a step
                show_.from = playerPos_;
                show_.to = el > 0.01f ? Vector3{playerPos_.x + ex / el * go, playerPos_.y, playerPos_.z + ez / el * go} : playerPos_;
                show_.target = at;
                show_.dur = std::clamp(go / 26.0f, 0.06f, 0.2f);
                show_.t = 0.0f;
                show_.phase = 2;
                if (el > 0.01f) playerYawDeg_ = rootMotionYawDeg_ = yawDegFromDirection(ex, ez);
                playSfx(SFX_DODGE);
                return;
            }
            float u = std::min(1.0f, show_.t / show_.dur);
            playerPos_.x = show_.from.x + dx * u;
            playerPos_.z = show_.from.z + dz * u;
            fx({FxEvent::DASH, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, dir});
            if (u >= 1.0f) {
                // Arrived: the cut lands on it as you pass.
                strikeHits_.clear();
                strikeAround(show_.target, 0.8f, false);
                hitStop_ = std::max(hitStop_, 0.05f);
                ++show_.hops;
                show_.phase = 1;
                show_.t = 0.0f;
            }
            return;
        }
        case Showpiece::SPLIT: {
            if (open <= 0.0f || t < open) return;
            // The blow lands and the ground splits ahead: a burst every 50 ms, a metre further each time.
            show_.t += dt;
            int due = std::min(7, (int) (show_.t / 0.05f) + 1);
            while (show_.hops < due) {
                ++show_.hops;
                Vector3 at = {playerPos_.x + show_.dir.x * show_.hops, playerPos_.y, playerPos_.z + show_.dir.z * show_.hops};
                groundFx(at, 0.75f);
                strikeAround(at, 1.2f, true);
                if (show_.hops == 1) { playSfxAt(SFX_THUD, at); camShake_ = std::max(camShake_, 0.7f); }
            }
            if (show_.hops >= 7) endShow();
            return;
        }
        case Showpiece::MOON: {
            if (cutIn_ > 0.0f) return;   // the cut-in: held
            show_.t += dt;
            if (show_.phase == 0 || show_.phase == 1) {
                // From mark to mark in a blur, a cut at each; the blows land later, all at once.
                if (show_.phase == 0) {
                    Vector3 at;
                    while (show_.hops < (int) visited_.size() && !posOf(visited_[show_.hops], at)) ++show_.hops;
                    if (show_.hops >= (int) visited_.size()) {
                        show_.phase = 2; show_.from = playerPos_; show_.to = show_.home; show_.t = 0.0f;
                        return;
                    }
                    float ex = at.x - playerPos_.x, ez = at.z - playerPos_.z, el = sqrtf(ex * ex + ez * ez);
                    show_.from = playerPos_;
                    // Through it and out the far side.
                    show_.to = el > 0.01f ? Vector3{at.x + ex / el * 1.2f, playerPos_.y, at.z + ez / el * 1.2f} : at;
                    if (el > 0.01f) playerYawDeg_ = rootMotionYawDeg_ = yawDegFromDirection(ex, ez);
                    cineBusy_ = true; currentMove_ = -1; startMove(show_.hops % 2, skel); cineBusy_ = false;
                    show_.clip = playerAnim_.oneShot;
                    show_.dur = 0.08f;
                    show_.t = 0.0f;
                    show_.phase = 1;
                    playSfx(SFX_SWING_LIGHT);
                    return;
                }
                float u = std::min(1.0f, show_.t / show_.dur);
                playerPos_.x = show_.from.x + dx * u;
                playerPos_.z = show_.from.z + dz * u;
                fx({FxEvent::DASH, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, dir});
                if (u >= 1.0f) { ++show_.hops; show_.phase = 0; }
                return;
            }
            if (show_.phase == 2) {
                // Back to where you stood.
                float u = std::min(1.0f, show_.t / 0.12f);
                playerPos_.x = show_.from.x + dx * u;
                playerPos_.z = show_.from.z + dz * u;
                fx({FxEvent::DASH, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, dir});
                if (u >= 1.0f) { show_.phase = 3; show_.t = 0.0f; }
                return;
            }
            if (show_.t < 0.35f) return;   // a held breath
            // Every cut lands at once.
            float saved = strikeDamage_;
            strikeDamage_ *= show_.damageMul;
            forceTier_ = 3;
            strikeHits_.clear();
            for (const Monster* m : visited_) {
                Vector3 at;
                if (!posOf(m, at)) continue;
                strikeAround(at, 0.6f, true);
                fx({FxEvent::DASH, {at.x, groundHeight(at.x, at.z), at.z}, {0, 0, 0}});
            }
            // ... and the ground splits out from where you stand.
            for (int ring = 1; ring <= 3; ring++)
                for (int k = 0, n = 5 + 3 * ring; k < n; k++) {
                    float a = 6.2832f * k / n, r = 2.6f * ring;
                    groundFx({show_.home.x + sinf(a) * r, show_.home.y, show_.home.z + cosf(a) * r}, 0.8f);
                }
            strikeAround(show_.home, 8.0f, true);
            strikeDamage_ = saved;
            cineCue("!");
            camShake_ = std::max(camShake_, 1.3f);
            slowMo_ = std::max(slowMo_, 0.6f);
            hitStop_ = std::max(hitStop_, 0.12f);
            playSfx(SFX_HIT_HEAVY);
            aout << "CINE: Severing Moon lands on " << strikeHits_.size() << std::endl;
            visited_.clear();
            endShow();
            return;
        }
        case Showpiece::RINGS: {
            if (show_.phase == 0) {
                if (cutIn_ > 0.0f) return;
                // The leap: high and slow, the clip slowed to match.
                float o = blowTime(skel, show_.clip);
                if (o <= 0.0f) { endShow(); return; }
                float mul = show_.damageMul;
                Vector3 to = show_.to;
                beginLeap(to, o, 5.0f, 7.0f, 3.0f);
                show_.waves = 3;
                show_.damageMul = mul;
                show_.held = true;
                show_.rate = playerAnim_.oneShotRate;
                playerAnim_.oneShotRate *= 0.45f;
                forceTier_ = 3;
                return;
            }
            // After the landing: a ring every 0.12 s, five of them, the last 11.5 m out.
            show_.t += dt;
            int due = std::min(5, (int) (show_.t / 0.12f) + 1);
            while (show_.hops < due) {
                float r = 2.7f + 2.2f * show_.hops;
                ++show_.hops;
                int n = 6 + 3 * show_.hops;
                for (int k = 0; k < n; k++) {
                    float a = 6.2832f * k / n;
                    Vector3 at = {show_.home.x + sinf(a) * r, show_.home.y, show_.home.z + cosf(a) * r};
                    groundFx(at, 0.7f);
                }
                float saved = strikeDamage_;
                strikeDamage_ *= show_.damageMul;
                strikeAround(show_.home, r, true);
                strikeDamage_ = saved;
                playSfxAt(SFX_THUD, show_.home);
                camShake_ = std::max(camShake_, 1.0f);
            }
            if (show_.hops >= 5) { slowMo_ = std::max(slowMo_, 0.6f); cineCue("!"); aout << "CINE: Worldbreaker breaks the ground under " << strikeHits_.size() << std::endl; endShow(); }
            return;
        }
        case Showpiece::CHARGE: {
            // Behind the shield at a run: everyone in the way bowled over, once each.
            show_.t += dt;
            float u = std::min(1.0f, show_.t / show_.dur);
            playerPos_.x = show_.from.x + dx * u;
            playerPos_.z = show_.from.z + dz * u;
            fx({FxEvent::DASH, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, dir});
            forceTier_ = 2;
            strikeAround({playerPos_.x + dir.x * 0.6f, playerPos_.y, playerPos_.z + dir.z * 0.6f}, 0.9f, true);
            forceTier_ = -1;
            if (u >= 1.0f) { camShake_ = std::max(camShake_, 0.5f); playSfx(SFX_BLOCK); endShow(); }
            return;
        }
        case Showpiece::BULWARK: {
            if (open > 0.0f && t < open) return;
            Vector3 at = {playerPos_.x + show_.dir.x * 1.2f, playerPos_.y, playerPos_.z + show_.dir.z * 1.2f};
            groundFx(at, 1.3f);
            playSfxAt(SFX_THUD, at);
            playSfx(SFX_BLOCK);
            camShake_ = std::max(camShake_, 0.7f);
            strikeHits_.clear();
            strikeAround({playerPos_.x + show_.dir.x * 1.8f, playerPos_.y, playerPos_.z + show_.dir.z * 1.8f}, 2.2f, true);
            endShow();
            return;
        }
        case Showpiece::AEGIS: {
            // Braced behind the shield, untouchable; then it breaks outward.
            show_.t += dt;
            if (show_.t < 0.7f) { blocking_ = true; return; }
            blocking_ = false;
            groundFx(playerPos_, 2.0f);
            playSfxAt(SFX_THUD, playerPos_);
            playSfx(SFX_CLANG);
            camShake_ = std::max(camShake_, 0.9f);
            hitStop_ = std::max(hitStop_, 0.08f);
            float saved = strikeDamage_;
            strikeDamage_ = player_->getStrikePower() * 2.0f;
            forceTier_ = 3;
            strikeHits_.clear();
            strikeAround(playerPos_, 4.0f, true);
            strikeDamage_ = saved;
            aout << "CINE: Aegis Break throws " << strikeHits_.size() << std::endl;
            endShow();
            return;
        }
        case Showpiece::RAMPART: {
            if (cutIn_ > 0.0f) return;
            show_.t += dt;
            Vector3 f = show_.dir;
            if (show_.phase == 0) {
                // A drive forward behind the shield.
                if (show_.t == dt) { show_.from = playerPos_; show_.to = {playerPos_.x + f.x * 2.5f, playerPos_.y, playerPos_.z + f.z * 2.5f}; }
                float u = std::min(1.0f, show_.t / 0.15f);
                playerPos_.x = show_.from.x + (show_.to.x - show_.from.x) * u;
                playerPos_.z = show_.from.z + (show_.to.z - show_.from.z) * u;
                fx({FxEvent::DASH, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, f});
                if (u < 1.0f) return;
                // The wave: bursts running 6 m ahead.
                float saved = strikeDamage_;
                strikeDamage_ = player_->getStrikePower() * 2.2f;
                forceTier_ = show_.hops < 2 ? 2 : 3;
                strikeHits_.clear();
                {   // and all round, further with each drive: 5, 7 and 9 m
                    float r = 5.0f + 2.0f * show_.hops;
                    for (int k = 0; k < 14; k++) { float a = 6.2832f * k / 14; groundFx({playerPos_.x + sinf(a) * r * 0.8f, playerPos_.y, playerPos_.z + cosf(a) * r * 0.8f}, 0.7f); }
                    strikeAround(playerPos_, r, true);
                }
                for (int k = 1; k <= 6; k++) {
                    Vector3 at = {playerPos_.x + f.x * k, playerPos_.y, playerPos_.z + f.z * k};
                    groundFx(at, 0.6f + 0.15f * show_.hops);
                    strikeAround(at, 1.4f, true);
                }
                strikeDamage_ = saved;
                forceTier_ = -1;
                playSfxAt(SFX_THUD, playerPos_);
                playSfx(SFX_BLOCK);
                camShake_ = std::max(camShake_, 0.7f + 0.15f * show_.hops);
                if (++show_.hops >= 3) { cineCue("!"); aout << "CINE: Unbroken Rampart" << std::endl; endShow(); return; }
                show_.phase = 1;
                show_.t = 0.0f;
                return;
            }
            if (show_.t >= 0.25f) { show_.phase = 0; show_.t = 0.0f; }
            return;
        }
        case Showpiece::RAIN: case Showpiece::STARFALL: {
            if (cutIn_ > 0.0f) return;
            show_.t += dt;
            bool star = show_.kind == Showpiece::STARFALL;
            if (star && show_.phase == 0) {
                // One burning arrow into the sky first.
                float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
                Vector3 from = {playerPos_.x + sinf(yaw) * 0.5f, playerGroundedY_ + 1.6f, playerPos_.z + cosf(yaw) * 0.5f};
                skillArrow(from, {from.x, from.y + 14.0f, from.z}, 0.0f, -1, false, 30.0f);
                playSfx(SFX_BOW);
                show_.phase = 1;
                show_.t = 0.0f;
                return;
            }
            float wait = star ? 0.6f : 0.25f, every = star ? 0.033f : 0.045f, spread = star ? 9.0f : 2.5f;
            int count = star ? 54 : 14;
            if (show_.t < wait) return;
            int due = std::min(count, (int) ((show_.t - wait) / every) + 1);
            while (show_.hops < due) {
                ++show_.hops;
                float a = aiRand() * 6.2832f, r = spread * sqrtf(aiRand());
                Vector3 land = {show_.target.x + sinf(a) * r, 0.0f, show_.target.z + cosf(a) * r};
                land.y = groundHeight(land.x, land.z) + 0.2f;
                Vector3 from = {land.x - 1.5f, land.y + 10.0f, land.z - 1.0f};
                skillArrow(from, land, player_->getStrikePower() * (star ? 1.5f : 0.8f), star ? 3 : 1, false, 30.0f, star ? 1.3f : 1.0f);
            }
            if (show_.hops >= count) {
                if (star) { cineCue("!"); camShake_ = std::max(camShake_, 0.8f); }
                endShow();
            }
            return;
        }
        case Showpiece::VAULT: {
            // Back out of reach in a flip, and three piercing arrows in a fan at the top of it.
            show_.t += dt;
            float u = std::min(1.0f, show_.t / show_.dur);
            float e = 1.0f - (1.0f - u) * (1.0f - u);
            playerPos_.x = show_.from.x + dx * e;
            playerPos_.z = show_.from.z + dz * e;
            show_.lift = 1.7f * sinf(u * 3.14159f);
            fx({FxEvent::DASH, {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z) + show_.lift, playerPos_.z}, dir});
            if (u >= 0.5f && show_.hops == 0) {
                show_.hops = 1;
                float ex = enemyPos_.x - playerPos_.x, ez = enemyPos_.z - playerPos_.z, el = sqrtf(ex * ex + ez * ez);
                if (el > 0.01f) {
                    playerYawDeg_ = rootMotionYawDeg_ = yawDegFromDirection(ex, ez);
                    Vector3 from = {playerPos_.x + ex / el * 0.5f, playerGroundedY_ + show_.lift + 1.4f, playerPos_.z + ez / el * 0.5f};
                    for (float deg : {-12.0f, 0.0f, 12.0f}) {
                        float a = deg * (3.14159265f / 180.0f);
                        float fx2 = ex / el * cosf(a) + ez / el * sinf(a), fz2 = -ex / el * sinf(a) + ez / el * cosf(a);
                        Vector3 to = {from.x + fx2 * 16.0f, 0.0f, from.z + fz2 * 16.0f};
                        to.y = groundHeight(to.x, to.z) + 1.0f;
                        skillArrow(from, to, player_->getStrikePower() * 1.2f, 2, true, 40.0f);
                    }
                    playSfx(SFX_BOW);
                }
            }
            if (u >= 1.0f) { show_.lift = 0.0f; endShow(); }
            return;
        }
        case Showpiece::HAIL: {
            // Ten piercing shots in a second, turning from foe to foe.
            show_.t += dt;
            if (show_.t < 0.11f) return;
            show_.t = 0.0f;
            auto foes = foesNear(playerPos_, kBowRange);
            if (foes.empty() || show_.hops >= 10) { endShow(); return; }
            const auto& [m, at] = foes[show_.hops % foes.size()];
            float ex = at.x - playerPos_.x, ez = at.z - playerPos_.z, el = sqrtf(ex * ex + ez * ez);
            if (el > 0.01f) {
                playerYawDeg_ = rootMotionYawDeg_ = yawDegFromDirection(ex, ez);
                Vector3 from = {playerPos_.x + ex / el * 0.6f, playerGroundedY_ + 1.45f, playerPos_.z + ez / el * 0.6f};
                Vector3 to = {from.x + ex / el * 16.0f, 0.0f, from.z + ez / el * 16.0f};
                to.y = groundHeight(to.x, to.z) + 1.2f;
                skillArrow(from, to, player_->getStrikePower() * 0.7f, show_.hops == 9 ? 2 : 0, true, 44.0f);
                playSfx(SFX_BOW);
            }
            ++show_.hops;
            return;
        }
        default: endShow(); return;
    }
}

void Simulation::pickCutSide() {
    float yr = playerYawDeg_ * (3.14159265f / 180.0f);
    float fx = sinf(yr), fz = cosf(yr), rx = -fz, rz = fx;
    auto crowd = [&](float side) {
        Vector3 eye = {playerPos_.x + rx * 2.6f * side + fx * 0.9f, playerPos_.y, playerPos_.z + rz * 2.6f * side + fz * 0.9f};
        return foesNear(eye, 2.0f).size();
    };
    cutSide_ = crowd(-1.0f) < crowd(1.0f) ? -1.0f : 1.0f;
}

bool Simulation::posOf(const Monster* m, Vector3& at) {
    for (const auto& [f, p] : foesNear(playerPos_, 1e4f)) if (f == m) { at = p; return true; }
    return false;
}

void Simulation::handleSpell(int index) {
    if (!player_) return;
    {
        // A cinematic skill on the button: the step plays it (startCinematic). The collar takes magic, not swordplay.
        auto names = player_->getEquippedSpells();
        if (index >= 0 && index < (int) names.size())
            if (const Cinematic::Def* cine = Cinematic::byName(names[index])) { cineRequest_.store(cine->id); return; }
    }
    if (storyBoundTo_ && story_.magicHeld()) {
        // On Earth there's nothing there until it wakes; in Eden the collar takes it.
        hudFlash_.store(story_.zone() == StoryData::kSiloLine ? 1 : 2);
        hudFlashTimer_.store(2.5f);
        return;
    }
    auto equippedNames = player_->getEquippedSpells();
    if (index >= 0 && index < (int) equippedNames.size() && !equippedNames[index].empty()) {
        const Spell* spell = player_->findSpellByName(equippedNames[index]);
        if (!spell) {
            aout << "COMBAT: Equipped spell '" << equippedNames[index] << "' not found." << std::endl;
            return;
        }

        if (!spell->isWard) { queueCast(*spell); return; }
        // Pressed again while it's up: put away. Broken: not yet.
        if (player_->isWardActive() && player_->getCurrentWard() == spell->element) {
            player_->setWard(spell->element, false);
            aout << "COMBAT: ward put away" << std::endl;
            return;
        }
        if (player_->wardBrokenFor() > 0.0f) {
            flashNotice("Your ward's broken. " + std::to_string((int) std::ceil(player_->wardBrokenFor())) + " s.");
            return;
        }
        // A ward is cast like a spell now (docs/CINEMATIC.md section N): it goes up as the cast releases.
        if (const SkeletalModel* skel = currentPlayerSkeletal(); skel && skel->hasClip("cast")) { queueWard(*spell); return; }
        if (!player_->canCastSpell(*spell)) {
            aout << "COMBAT: Not enough mana to cast " << spell->name << "!" << std::endl;
            return;
        }

        player_->castSpell(*spell);

        {
            // Defensive Magic's XP comes from setWard() itself (+1 out of
            // combat / +8 in combat, on the activation edge) rather than the
            // generic elemental cast-XP below, and a ward has no
            // projectile/damage - it just raises the player's guard.
            raiseWard(spell->element, spell->level);
        }
    } else {
        aout << "INPUT: Empty spell slot " << index << ". Opening skill tree." << std::endl;
        // In a real app, we'd trigger a UI change here via JNI or return a flag
    }
}

Vector3 Simulation::castPoint(int hand) const {
    if (!offhandValid_.load()) return playerPos_;
    Vector3 left = {offhandX_.load(), offhandY_.load(), offhandZ_.load()};
    if (hand == 1) return rightHandAt_;
    if (hand == 2) return {(left.x + rightHandAt_.x) * 0.5f, (left.y + rightHandAt_.y) * 0.5f, (left.z + rightHandAt_.z) * 0.5f};
    if (hand == 3) {
        if (bladeValid_) return bladeNow_.tip;
        float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
        return {playerPos_.x + sinf(yaw) * 0.6f, playerGroundedY_ + 1.9f, playerPos_.z + cosf(yaw) * 0.6f};
    }
    return left;
}

Vector3 Simulation::castCircleAt(int hand, int tier) const {
    float yaw = playerYawDeg_ * (3.14159265f / 180.0f), sx = sinf(yaw), sz = cosf(yaw);
    float ground = groundHeight(playerPos_.x, playerPos_.z);
    float y = ground + std::max(1.3f, SpellFx::circleRadius(tier) + 0.15f);
    float ahead = hand == 3 ? 1.75f : 1.05f;
    for (float d = 0.3f; d <= ahead; d += 0.1f) {
        Vector3 p = {playerPos_.x + sx * d, y, playerPos_.z + sz * d}, q = p;
        solidsCollide(q, 0.1f, p.y);
        siloCollide(q, 0.1f);
        if (fabsf(q.x - p.x) + fabsf(q.z - p.z) > 0.01f || p.y < groundHeight(p.x, p.z) + 0.2f) { ahead = std::max(0.2f, d - 0.1f); break; }
    }
    return {playerPos_.x + sx * ahead, y, playerPos_.z + sz * ahead};
}

bool Simulation::spellTarget() const {
    if (state_ != GameState::COMBAT || !currentMonster_ || isMonsterDying_ || currentMonster_->isDead() || unseen(enemyBrain_)) return false;
    float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
    return inSubMap_ || dx * dx + dz * dz <= kLockOnRange * kLockOnRange;
}

bool Simulation::queueCast(const Spell& spell) {
    std::lock_guard<std::mutex> lock(castMutex_);
    // One cast may wait while another plays - more taps than that
    // are ignored rather than spending mana on casts that never fire.
    if (!castQueue_.empty()) return false;
    // An ultimate is once a battle: never thrown at nobody.
    if (spell.tier == SpellTier::ULTIMATE && !spellTarget()) {
        aout << "COMBAT: no one to aim " << spell.name << " at" << std::endl;
        return false;
    }
    if (!player_->canCastSpell(spell)) {
        aout << "COMBAT: " << (spell.tier == SpellTier::ULTIMATE ? "Not charged: " : "Not enough mana to cast ") << spell.name << std::endl;
        return false;
    }
    if (spell.tier == SpellTier::ULTIMATE) ultSpend_.store(true);
    player_->castSpell(spell);
    // "Using the skill on its own" - awarded on every successful cast,
    // independent of whether it goes on to hit/kill anything.
    // Fire/Water/Wind/Earth route straight into that element's
    // Offensive branch tree (see Character::routeMigratedSkillExperience()).
    std::string elementSkill = MagicSystem::getElementName(spell.element);
    if (const HiddenMagic::Combo* c = HiddenMagic::comboOf(spell.element)) {
        // Hidden magic trains its own tree (its name routes to its offence) and, a little,
        // the two elements it comes from (HiddenMagic.h).
        player_->addSkillExperience(MagicSystem::getElementName(c->a), 0.4f);
        player_->addSkillExperience(MagicSystem::getElementName(c->b), 0.4f);
    }
    player_->addSkillExperience(elementSkill, 1.0f);
    // Cast from the off (left) hand: the render thread plays the cast and fires
    // this at the release moment (see the cast block in updatePlayerMovement()).
    castQueue_.push_back({spell, spell.element, elementSkill, (int) spell.tier, 1.0f});
    return true;
}

bool Simulation::queueWard(const Spell& spell) {
    std::lock_guard<std::mutex> lock(castMutex_);
    if (!castQueue_.empty()) return false;
    if (!player_->canCastSpell(spell)) {
        aout << "COMBAT: Not enough mana to cast " << spell.name << "!" << std::endl;
        return false;
    }
    player_->castSpell(spell);
    // Its circle is a bolt's size; hidden magic is raised with its first parent's move.
    PendingCast c{spell, spell.element, "", (int) SpellTier::BOLT, 1.0f};
    if (const HiddenMagic::Combo* h = HiddenMagic::comboOf(spell.element)) c.wardMove = h->a;
    else c.wardMove = spell.element;
    castQueue_.push_back(c);
    return true;
}

// A perfect parry with a ward up (Cameron: "if you do a perfect parry with a ward, then they get burnt... the status
// effect associated with that ward"). On a boss, half as long.
void Simulation::wardRiposte(EnemyFighter& e) {
    const Element el = player_->getCurrentWard();
    const float k = bossFoe(e.monster) ? 0.5f : 1.0f;
    EnemyBrain& b = e.brain;
    const char* what = "";
    switch (el) {
        case Element::FIRE:   // burning ground under it
            lavaPools_.push_back({{e.pos.x, groundHeight(e.pos.x, e.pos.z), e.pos.z}, 3.0f * k, 0.06f * e.monster.getMaxHealth(), 0.0f});
            what = "burns"; break;
        case Element::WATER: b.slow = std::max(b.slow, 4.0f * k); what = "is soaked and slowed"; break;
        case Element::WIND:  b.reel.cool = 0.0f; startReaction(b, e.monster, e.pos, 2); what = "is blown back"; break;
        case Element::EARTH:
            if (agileBoss(e.monster)) { what = "slips the roots"; break; }   // the agile boss can't be held (boss-types.md)
            b.root = std::max(b.root, 3.0f * k); what = "is rooted"; break;
        default: { int reel = -1; hiddenEffect(el, b, e.pos, &e.monster, 0.08f * e.monster.getMaxHealth(), reel); if (reel >= 0) startReaction(b, e.monster, e.pos, reel); what = "takes the ward's magic"; break; }
    }
    aout << "COMBAT: ward riposte - " << foeName(e.monster) << " " << what << std::endl;
}

void Simulation::updateBlockWard(bool up) {
    if (!player_) return;
    const Spell* s = player_->blockWard().empty() ? nullptr : player_->findSpellByName(player_->blockWard());
    if (up && !blockWardUp_ && s && s->isWard) {
        blockWardUp_ = true;   // (pressed: it comes up now, or not at all this press)
        if (player_->isWardActive() || player_->wardBrokenFor() > 0.0f || player_->getManaPercent() < 1) return;
        player_->raiseBlockWard(s->element, s->level);
        if (player_->isWardActive()) aout << "COMBAT: the block raises " << s->name << " (" << (int) player_->wardShield() << ")" << std::endl;
    } else if (!up && blockWardUp_) {
        blockWardUp_ = false;
        if (player_->isWardActive() && s && player_->getCurrentWard() == s->element) player_->lowerBlockWard();
    }
}

// Enemy wards ([placeholder] claude/placeholder-designs.md): a captain or worse of an element raises one as the fight
// starts, a quarter of its health. Not the story's own bosses (their fights are tuned as they are).
void Simulation::bossTypeTick(EnemyFighter& e, float deltaTime) {
    EnemyBrain& b = e.brain;
    const float hp = e.monster.getHealth() / std::max(1.0f, e.monster.getMaxHealth());
    // The commander whistles up his pack: at 75% and at 40%, two more each time [placeholder].
    if (commanderBoss(e.monster) && b.calls < 2 && hp <= (b.calls == 0 ? 0.75f : 0.4f)) {
        b.calls++;
        flashNotice(foeName(e.monster) + " whistles. More of the pack come out of the grass.");
        aout << "AI: " << foeName(e.monster) << " calls his pack (" << b.calls << ")" << std::endl;
        packCallLevel_ = e.monster.getLevel();   // (they come next frame: not while the squad is being walked)
    }
    // The caster raises its ward again 8 s after it breaks [placeholder].
    if (casterBoss(e.monster) && b.wardMax > 0.0f && b.ward <= 0.0f) {
        if (b.wardBack <= 0.0f) b.wardBack = 8.0f;
        else if ((b.wardBack -= deltaTime) <= 0.0f) {
            b.ward = b.wardMax; b.wardBack = 0.0f;
            playSfxAt(SFX_SPELL, e.pos, 0.8f);
            flashNotice(foeName(e.monster) + " raises his ward again.");
            aout << "AI: " << foeName(e.monster) << " raises his ward again" << std::endl;
        }
    }
}

void Simulation::enemyRaisesWard(EnemyFighter& e) {
    EnemyBrain& b = e.brain;
    if (b.wardRaised) return;
    b.wardRaised = true;
    const Element el = e.monster.getAttackElement();
    if (el == Element::NONE || e.monster.getMonsterClass() < MonsterClass::CAPTAIN) return;
    if (storyBoundTo_ && !hordeMode_ && story_.inEncounter() && !casterBoss(e.monster)) return;   // (the caster boss: his ward is his way)
    b.wardEl = el; b.wardMax = b.ward = 0.25f * e.monster.getMaxHealth();
    playSfxAt(SFX_SPELL, e.pos, 0.8f);
    aout << "AI: " << foeName(e.monster) << " raises a " << MagicSystem::getElementName(el) << " ward (" << (int) b.ward << ")" << std::endl;
}

float Simulation::enemyWardTakes(EnemyBrain& b, const Monster& m, float damage, const std::string& skill) {
    if (b.ward <= 0.0f || damage <= 0.0f) return damage;
    Element by = Element::NONE;
    for (int i = 0; i < (int) Element::NONE; ++i) if (!skill.empty() && MagicSystem::getElementName((Element) i) == skill) by = (Element) i;
    const float k = MagicSystem::wardTakes(b.wardEl, by), hit = damage * k;
    b.wardFlare = 1.0f;
    if (hit < b.ward) { b.ward -= hit; return 0.0f; }
    const float through = (hit - b.ward) / std::max(0.01f, k);
    b.ward = 0.0f;
    flashNotice(foeName(m) + "'s ward breaks.");
    aout << "COMBAT: " << foeName(m) << "'s ward breaks" << (k > 1.0f ? " (its counter)" : "") << std::endl;
    return through;
}

void Simulation::wardEvents() {
    if (!player_) return;
    wardShown_.store(player_->isWardActive() ? std::clamp((int) std::lround(100.0f * player_->wardShield() / std::max(1.0f, player_->getMaxHealth())), 1, 100) | ((int) player_->getCurrentWard() + 1) << 8 : 0);
    int n = player_->takeWardEnded();
    if (n == 1) {
        flashNotice("Your ward shatters.");
        playSfxAt(SFX_IMPACT_BLUNT, playerPos_, 1.0f);
        aout << "COMBAT: the ward shatters" << std::endl;
        // The 5th ward skill: it bursts on everyone close, in its element (fire leaves the ground burning).
        if (float burst = player_->takeWardBurst(); burst > 0.5f) {
            const Element el = player_->getCurrentWard();
            int hit = 0;
            for (const auto& [m, at] : foesNear(playerPos_, 3.5f)) { allyBlow_ = true; hitFoe(m, burst, -1); allyBlow_ = false; hit++; }
            if (el == Element::FIRE) lavaPools_.push_back({{playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}, 3.0f, 0.15f * burst, 0.0f});
            fx({FxEvent::SPELL_IMPACT, {playerPos_.x, playerPos_.y + 1.0f, playerPos_.z}, {0, 0, 0}, el, 1});
            aout << "COMBAT: the ward bursts for " << (int) burst << " on " << hit << std::endl;
        }
    }
    else if (n == 2) { flashNotice("Out of mana: your ward fades."); aout << "COMBAT: the ward fades, no mana left" << std::endl; }
}

void Simulation::raiseWard(Element element, int level) {
    // Defensive Magic's XP comes from setWard() itself (+1 out of combat, +8 in combat, on the
    // activation edge); a ward has no projectile or damage, it raises the player's guard.
    player_->setWard(element, true, state_ == GameState::COMBAT, level);
    aout << "COMBAT: Ward raised! " << (int) player_->wardShield() << " over your health" << std::endl;
    if (state_ == GameState::COMBAT) player_->onOrderEvent(OrderSystem::ContractKind::WARDS);
    wardFxElement_.store((int) element);
}

bool Simulation::quickCast() {
    if (!player_ || creatorMode_) return false;
    if (storyBoundTo_ && story_.magicHeld()) return false;
    const bool mage = mageStaff();
    const Spell* spell = tapSpell();   // (none if the hands hold anything else that got past the bar on equipping)
    const SkeletalModel* skel = currentPlayerSkeletal();
    if (!spell || !skel || !skel->hasClip("cast")) return mage;
    {   // one already waiting: the tap is spent on it, not on a stray swing
        std::lock_guard<std::mutex> lock(castMutex_);
        if (!castQueue_.empty()) return true;
    }
    if (!queueCast(*spell)) {
        if (!mage) return false;   // the fists strike instead
        hudFlash_.store(9);        // a mage's staff never swings
        hudFlashTimer_.store(1.5f);
        return true;
    }
    aout << "COMBAT: quick attack casts " << spell->name << std::endl;
    return true;
}

// UI-thread button handlers - just queue the request; the burst itself
// (stamina check, direction, movement) starts on the render thread in
// updatePlayerMovement().
void Simulation::handleDodge() {
    dodgeRequested_.store(true);
}

void Simulation::handleRoll() {
    rollRequested_.store(true);
}

bool Simulation::setSpellSlot(int slot, const std::string& spellName) {
    return player_ && player_->setSpellSlot(slot, spellName);
}

void Simulation::toggleSpellEquip(const std::string& skillName) {
    if (!player_) return;
    if (player_->isSpellEquipped(skillName)) {
        player_->unequipSpell(skillName);
        aout << "SKILL TREE: Unequipped " << skillName << std::endl;
    } else {
        if (player_->equipSpell(skillName)) {
            aout << "SKILL TREE: Equipped " << skillName << std::endl;
        } else {
            aout << "SKILL TREE: Slots full! Cannot equip " << skillName << std::endl;
        }
    }
}

void Simulation::applyMonsterAttack() {
    if (!player_ || !currentMonster_) return;
    auto result = CombatSystem::calculateMonsterAttack(*currentMonster_, *player_);
    playSfx(result.damage > 0 ? SFX_HURT : SFX_BLOCK);
    if (result.damage > 0) {
        player_->takeDamage(result.damage);
        playerHitTimer_ = kHitFlashDuration;
        flinchFrom(enemyPos_, result.damage / std::max(1.0f, player_->getMaxHealth()));
        aout << "!!! MONSTER ATTACK! Dealt " << result.damage << (player_->guarding() ? " (guarded)" : "") << " damage. Player HP: "
             << player_->getHealthPercent() << "% !!!" << std::endl;
    } else {
        aout << "!!! MONSTER ATTACK " << result.specialEffect << " !!!" << std::endl;
    }
}

bool Simulation::isRankTrialUnlocked() const { return player_ && player_->rankTrialUnlocked(); }

// The trial runs in the hardest dungeon the character has open, from its first
// stage, stage after stage until the score is reached.
void Simulation::startRankTrial() {
    if (!player_ || !player_->rankTrialUnlocked()) return;
    int d = 0;
    for (int i = 0; i < Dungeons::count(); ++i) if (player_->getLevel() >= Dungeons::all()[i].unlockLevel) d = i;
    std::lock_guard<std::mutex> l(dungeonMutex_);
    dungeonAsk_ = {true, d, 1, 0, false, true, false};
}

void Simulation::addTrialScore(int points) {
    if (!rankTrialActive_) return;
    trialScore_ += points;
    if (trialScore_ >= trialTarget_) endRankTrial(true);
}

void Simulation::endRankTrial(bool earned) {
    rankTrialActive_ = false;
    if (earned && player_) {
        player_->promote();
        trialResult_ = "Promoted to " + ManagementSystem::getRankName(player_->getRank()) + "!";
    } else {
        trialResult_ = "Trial failed: " + std::to_string(trialScore_) + " / " + std::to_string(trialTarget_);
    }
    trialResultTimer_ = 8.0f;
    aout << "--- RANK TRIAL ENDED: " << trialResult_ << " ---" << std::endl;
    // Earned mid-fight: the stage stops there (on the next step: this runs
    // inside a kill's rewards, which still hold the monster), and the result
    // screen says so.
    if (earned && dungeon_.on) dungeon_.stopPending = true;
    if (dungeon_.inside) setStageResult(std::string("trial|") + (earned ? "1|" : "0|") + trialResult_);
}

// --- Dungeon stages ------------------------------------------------------------

void Simulation::spawnGroup(const std::vector<EncounterWave>& group, bool adds, int level) {
    if (!player_ || group.empty()) return;
    state_ = GameState::COMBAT;
    auto make = [&](const EncounterWave& w) {
        // Skarn comes at your own level every time (StoryData::scalesToPlayer).
        int lv = StoryData::scalesToPlayer(w.name) && player_ ? std::max(1, player_->getLevel()) : level;
        auto m = std::make_unique<Monster>(w.race, w.cls, lv);
        m->setName(w.name);
        maybeRare(*m);
        if (debugTough_.load()) m->debugToughen(8.0f);
        // A rift's currents (RiftRuns.h) on everything that comes through it: the modifiers on every
        // enemy, elites rolling their own back (setName cleared them), Thick Hides and Sharp Teeth.
        if (dungeon_.on && dungeon_.rift > 0) {
            if (w.cls >= MonsterClass::ELITE)
                m->rollAffixes(w.cls >= MonsterClass::COMMANDER || (dungeon_.currents & Rifts::ELITE_SURGE) ? 2 : 1);
            m->setAffixes(m->affixes() | Rifts::affixesFor(dungeon_.currents));
            m->debugToughen(Rifts::healthMul(dungeon_.currents));
            m->scaleDamage(Rifts::damageMul(dungeon_.currents));
        }
        // A title's extra damage in a territory battle (Against All Odds): the same as less health.
        if (dungeon_.on && dungeon_.territory >= 0 && dungeon_.boost > 0.0f) m->debugToughen(1.0f / (1.0f + dungeon_.boost));
        return m;
    };
    // The first of a fresh group is the locked target; the rest fight beside it.
    std::vector<const EncounterWave*> members;
    for (const auto& w : group) for (int i = 0; i < std::max(1, w.count); i++) members.push_back(&w);
    size_t first = 0;
    bool freshLeader = false;
    if (!adds || !currentMonster_) {
        freshLeader = true;
        currentMonster_ = make(*members[0]);
        currentMonsterRace_ = members[0]->race;
        // In front of you, or the first way round that's clear of buildings
        // (a fight under the silo row mustn't start inside a silo).
        float sdx = 0.0f, sdz = -1.0f;
        for (int k = 0; k < 8; k++) {
            float a = 3.14159265f * (float) k / 4.0f, dx = -sinf(a), dz = -cosf(a);
            float cx = playerPos_.x + 7.0f * dx, cz = playerPos_.z + 7.0f * dz;
            bool clear = true;
            for (const auto& place : Terrain::world().places)
                for (const auto& pc : place.pieces) {
                    float r = std::max(2.5f, Settlement::spec(pc.piece).height * 0.4f * pc.scale) + 2.5f;
                    if ((pc.x - cx) * (pc.x - cx) + (pc.z - cz) * (pc.z - cz) < r * r) clear = false;
                }
            if (clear) { sdx = dx; sdz = dz; break; }
        }
        enemyPos_ = {playerPos_.x + 7.0f * sdx, 0.0f, playerPos_.z + 7.0f * sdz};
        clampToMapBounds(enemyPos_);
        enemyPos_.y = groundHeight(enemyPos_.x, enemyPos_.z);
        enemyYawDeg_ = 0.0f;
        enemyBrain_ = EnemyBrain{};
        squadAlerted_ = false;
        swingGap_ = 0.0f;
        targetPinned_ = lockOn_;
        first = 1;
        adds = false;
    }
    std::lock_guard<std::mutex> lock(squadMutex_);
    if (!adds) squadMonsters_.clear();
    int base = adds ? (int) squadMonsters_.size() + 3 : 0;
    const size_t had = squadMonsters_.size();
    for (size_t i = first; i < members.size(); i++) {
        int slot = (int) (i - first) + base;
        Vector3 pos = {enemyPos_.x + 2.5f * (float) ((slot % 3) - 1), 0.0f, enemyPos_.z - 1.5f * (float) (slot / 3) - (adds ? 3.0f : 0.5f)};
        clampToMapBounds(pos);
        pos.y = groundHeight(pos.x, pos.z);
        SquadMonster member{make(*members[i]), members[i]->race, pos};
        member.anim.time = (float) (rand() % 100) / 100.0f * 1.5f;
        squadMonsters_.push_back(std::move(member));
    }
    comeFromDark(had, freshLeader);
    aout << "GROUP: " << members.size() << (adds ? " join the fight" : " come on") << ", led by " << members[0]->name
         << " (level " << level << ")" << std::endl;
}

// --- Allies (docs/TERRITORY_BRIEF.md step 5) ---------------------------------

namespace {
    constexpr float kAllyReach = 1.7f;        // a soldier strikes from here
    constexpr float kMageRange = 7.0f;        // a mage casts from here
    constexpr float kAllyWalk = 3.2f, kAllyRun = 5.5f;
    constexpr float kAllyFollow = 3.0f;       // with nothing to fight, they keep this near the player
    constexpr float kAllySwing = 1.3f, kMageSwing = 1.9f;
}

// [placeholder] Stand-in guildmates until there are real guilds: names, levels round yours, who's ready to help.
const Simulation::Guildmate Simulation::kGuildmates[8] = {
    {"Tavi Rook", 2, false, true, true}, {"Brannoc", 4, false, false, true}, {"Sefa Quill", 1, true, true, true},
    {"Old Hemm", 6, false, false, true}, {"Ilka", 0, true, true, false}, {"Jory Vance", 3, false, false, true},
    {"Marrow", 5, true, false, true}, {"Nell Ashby", -1, false, true, false}};

bool Simulation::guildCallable() const {
    return state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_ && bossFoe(*currentMonster_) && guildCalledOn_ != currentMonster_.get();
}

std::string Simulation::callGuild() {
    if (!guildCallable() || !player_) return "No boss to call the guild on.";
    guildCalledOn_ = currentMonster_.get();
    const int level = player_->getLevel();
    int n = 0;
    std::string names;
    for (int i = 0; i < 8; i++) {
        const Guildmate& g = kGuildmates[i];
        if (!g.ready) continue;
        Ally a;
        a.guildmate = i;
        a.mage = g.mage; a.female = g.female; a.look = i;
        // Built like a character of their level (their real gear and skills, once there are guilds): sturdier and
        // harder-hitting than hired hands.
        const float lv = (float) std::max(1, level + g.levelOffset), k = lv / (float) std::max(1, level);
        a.maxHp = a.hp = player_->getMaxHealth() * 0.8f * k;
        a.damage = (g.mage ? 14.0f : 10.0f) + (g.mage ? 5.0f : 4.0f) * lv;
        const float ang = 6.2831853f * (float) n / 6.0f;
        a.pos = {playerPos_.x + 3.0f * sinf(ang), 0.0f, playerPos_.z + 3.0f * cosf(ang)};
        a.pos.y = groundHeight(a.pos.x, a.pos.z);
        a.yawDeg = playerYawDeg_;
        a.swing = 0.3f * (float) n;
        if (!a.mage) { a.anim.idleClip = "ls_lich_idle"; a.anim.walkClip = "ls_walk"; }
        allies_.push_back(a);
        names += (names.empty() ? "" : ", ") + std::string(g.name);
        n++;
    }
    aout << "GUILD: called on " << foeName(*currentMonster_) << ", " << n << " answer: " << names << std::endl;
    flashNotice(std::to_string(n) + " of your guild answer the call: " + names + ".");
    return std::to_string(n) + " answer the call";
}

void Simulation::spawnAllies(int soldiers, int mages) {
    allies_.clear();
    shadesOut_ = false;
    int cap = std::max(0, authority().config().rosterCap - 1 + (player_ ? player_->rosterBonus() : 0));   // + the Training Yard
    soldiers = std::clamp(soldiers, 0, cap);
    mages = std::clamp(mages, 0, cap - soldiers);
    int level = player_ ? player_->getLevel() : 1;
    int n = soldiers + mages;
    for (int i = 0; i < n; ++i) {
        Ally a;
        a.mage = i >= soldiers;
        a.female = i % 3 == 1;
        a.look = i;
        // Hired hands: sturdy, but not the player's equal.
        a.maxHp = a.hp = (a.mage ? 45.0f : 70.0f) + (a.mage ? 12.0f : 20.0f) * (float) level;
        a.damage = (a.mage ? 9.0f : 6.0f) + (a.mage ? 3.0f : 2.0f) * (float) level;
        float ang = 3.14159265f + 6.2831853f * (float) i / (float) n * 0.5f - 0.8f;   // a fan behind the player
        a.pos = {playerPos_.x + 2.2f * sinf(ang), 0.0f, playerPos_.z + 2.2f * cosf(ang)};
        a.pos.y = groundHeight(a.pos.x, a.pos.z);
        a.yawDeg = playerYawDeg_;
        a.swing = 0.4f * (float) i;
        if (!a.mage) { a.anim.idleClip = "ls_lich_idle"; a.anim.walkClip = "ls_walk"; }
        a.anim.time = (float) (rand() % 100) / 100.0f;
        allies_.push_back(a);
    }
}

void Simulation::updateAllies(float deltaTime) {
    if (allies_.empty()) return;
    bool fighting = state_ == GameState::COMBAT && player_ && !playerDying_;
    for (size_t i = 0; i < allies_.size(); ++i) {
        Ally& a = allies_[i];
        const SkeletalModel* skel = playerSkeletalFor(a.female);
        a.hitFlash = std::max(0.0f, a.hitFlash - deltaTime);
        if (a.down()) {
            // Fallen: the death clip plays once and they stay down on its last frame.
            float end = skel && skel->hasClip("death") ? skel->clipDuration("death") - 0.05f : 0.0f;
            if (a.anim.oneShot == "death" && a.anim.oneShotTime < end) a.anim.oneShotTime += deltaTime;
            else if (end > 0.0f) { a.anim.oneShot.clear(); a.anim.clip = "death"; a.anim.time = end; a.anim.fadeRemaining = 0.0f; }
            continue;
        }
        a.swing = std::max(0.0f, a.swing - deltaTime);
        // The nearest enemy standing: the engaged one or one of its squad.
        Vector3 tgt{0, 0, 0};
        SquadMonster* sq = nullptr;
        bool engaged = false;
        float best = 1e9f;
        if (fighting && currentMonster_ && !isMonsterDying_) {
            float d = (enemyPos_.x - a.pos.x) * (enemyPos_.x - a.pos.x) + (enemyPos_.z - a.pos.z) * (enemyPos_.z - a.pos.z);
            best = d; tgt = enemyPos_; engaged = true;
        }
        if (fighting) {
            std::lock_guard<std::mutex> lock(squadMutex_);
            for (auto& m : squadMonsters_) {
                if (!m.monster || m.falling()) continue;
                float d = (m.pos.x - a.pos.x) * (m.pos.x - a.pos.x) + (m.pos.z - a.pos.z) * (m.pos.z - a.pos.z);
                if (d < best) { best = d; tgt = m.pos; sq = &m; engaged = false; }
            }
        }
        bool hasTarget = engaged || sq;
        float want = a.mage ? kMageRange * 0.85f : kAllyReach;
        Vector3 goal = tgt;
        if (!hasTarget) {
            // Nothing to fight: a place in a loose ring behind the player.
            float ang = playerYawDeg_ * (3.14159265f / 180.0f) + 3.14159265f + ((float) i - (float) allies_.size() / 2.0f) * 0.5f;
            goal = {playerPos_.x + kAllyFollow * sinf(ang), 0.0f, playerPos_.z + kAllyFollow * cosf(ang)};
            want = 0.4f;
        }
        float dx = goal.x - a.pos.x, dz = goal.z - a.pos.z;
        float dist = sqrtf(dx * dx + dz * dz);
        bool moving = false, running = false;
        if (dist > 0.001f) a.yawDeg = turnToward(a.yawDeg, yawDegFromDirection(dx, dz), 360.0f * deltaTime);
        if (dist > want && a.anim.oneShot.empty()) {
            running = dist > 6.0f;
            float step = std::min((running ? kAllyRun : kAllyWalk) * deltaTime, dist - want * 0.9f);
            float ux = dx / dist, uz = dz / dist;
            // Round solid things (the fire pit, a cart), as the enemies go: a few
            // times a second feel a step ahead and turn up to 150 degrees each way.
            if ((a.watch += deltaTime) >= 0.25f) {
                a.watch = 0.0f;
                auto blocked = [&](float bx, float bz) {
                    Vector3 p{a.pos.x + bx * 1.2f, 0.0f, a.pos.z + bz * 1.2f}, q = p;
                    solidsCollide(q, 0.5f);
                    siloCollide(q, 0.5f);
                    return (q.x - p.x) * (q.x - p.x) + (q.z - p.z) * (q.z - p.z) > 0.02f;
                };
                a.detour = 0.0f;
                if (blocked(ux, uz))
                    for (int k = 1; k <= 5 && a.detour == 0.0f; ++k)
                        for (int side : {a.detourSide, -a.detourSide}) {
                            float ang = 0.5236f * (float) k * (float) side;
                            float rx = ux * cosf(ang) - uz * sinf(ang), rz = ux * sinf(ang) + uz * cosf(ang);
                            if (!blocked(rx, rz)) { a.detour = ang; a.detourSide = side; break; }
                        }
            }
            if (a.detour != 0.0f) {
                float c = cosf(a.detour), sn = sinf(a.detour);
                float rx = ux * c - uz * sn, rz = ux * sn + uz * c;
                ux = rx; uz = rz;
            }
            a.pos.x += ux * step;
            a.pos.z += uz * step;
            solidsCollide(a.pos, 0.4f);
            siloCollide(a.pos, 0.4f);
            clampToMapBounds(a.pos);
            a.pos.y = groundHeight(a.pos.x, a.pos.z);
            moving = true;
        } else if (hasTarget && a.swing <= 0.0f && a.anim.oneShot.empty()) {
            // The blow: a longsword cut, or a mage's cast.
            static const char* kCuts[] = {"ls_lich_zornhau", "ls_lich_zwerchhau", "ls_lich_scheitelhau"};
            const char* clip = a.mage ? "cast" : kCuts[(i + (size_t) (a.anim.time * 10)) % 3];
            if (skel && !skel->hasClip(clip)) clip = "attack";
            triggerOneShot(a.anim, skel, clip);
            a.swing = a.mage ? kMageSwing : kAllySwing;
            if (engaged) {
                allyBlow_ = true;   // not the player's: no ambush, no Drinker Rune
                guildBlow_ = a.guildmate >= 0;
                processHit(currentMonster_->afterDefense(a.damage), "", "", false);
                allyBlow_ = guildBlow_ = false;
            } else if (sq) {
                std::lock_guard<std::mutex> lock(squadMutex_);
                if (sq->monster && !sq->falling()) { allyBlow_ = true; hurtSquadMember(*sq, sq->monster->afterDefense(a.damage), "", false); allyBlow_ = false; }
            }
        }
        advanceAnimState(a.anim, skel, moving, running, deltaTime);
    }
}

// waves x hordePerFighter x roster: every group grows, and a pull too big to
// be on screen at once is split into several (kMaxLivePull at most each).
void Simulation::scaleHorde(Dungeons::Stage& plan, int roster, float perFighter) {
    float k = std::max(1.0f, roster * perFighter);
    std::vector<std::vector<EncounterWave>> out;
    for (const auto& pull : plan.pulls) {
        std::vector<EncounterWave> part;
        int inPart = 0;
        for (const auto& w : pull) {
            // Foot soldiers multiply; a captain or a boss stays one.
            int left = w.cls >= MonsterClass::CAPTAIN ? w.count : std::max(1, (int) std::lround(w.count * k));
            while (left > 0) {
                int take = std::min(left, kMaxLivePull - inPart);
                EncounterWave c = w;
                c.count = take;
                part.push_back(c);
                left -= take;
                inPart += take;
                if (inPart >= kMaxLivePull) { out.push_back(part); part.clear(); inPart = 0; }
            }
        }
        if (!part.empty()) out.push_back(part);
    }
    plan.pulls = out;
}

void Simulation::beginDungeonStage(int d, int stage, int tier, bool band, bool trial) {
    if (!player_) return;
    d = std::clamp(d, 0, Dungeons::count() - 1);
    bool fresh = !dungeon_.inside;
    if (fresh) {
        dungeon_.returnPos = playerPos_;
        dungeon_.extra = 0;
    }
    if (trial && fresh) {
        rankTrialActive_ = true;
        trialScore_ = 0;
        trialTarget_ = player_->nextRankStep() ? player_->nextRankStep()->trialScore : 0;
        aout << "--- RANK TRIAL: reach " << trialTarget_ << " ---" << std::endl;
    }
    dungeon_.inside = true;
    dungeon_.on = true;
    dungeon_.dungeon = d;
    dungeon_.stage = std::clamp(stage, 1, Dungeons::kStages);
    dungeon_.tier = std::clamp(tier, 0, Dungeons::kTiers - 1);
    dungeon_.band = band;
    dungeon_.plan = Dungeons::stage(d, dungeon_.stage, dungeon_.tier, band, dungeon_.extra);
    dungeon_.currents = 0;
    dungeon_.overTime = false;
    if (dungeon_.rift > 0) {   // a rift run (RiftRuns.h): the tear's own rooms, in the hall its seed picks
        riftPlan_ = Rifts::plan(dungeon_.rift, player_->rifts().seed);
        dungeon_.plan = riftPlan_.stage;
        dungeon_.currents = riftPlan_.currents;
        dungeon_.dungeon = riftPlan_.hall;
        dungeon_.tier = 0;
        dungeon_.band = false;
    }
    dungeon_.pull = 0;
    dungeon_.time = 0.0f;
    dungeon_.lowest = 1.0f;
    dungeon_.gap = 1.5f;
    dungeon_.phase = 0;
    dungeon_.damage = 0.0f;
    dungeon_.lastHp = -1.0f;
    // Into the arena: the story steps aside until they come out.
    story_.abandonEncounter();
    fieldPackActive_ = false;
    hordeMode_ = false;
    currentMonster_.reset();
    isMonsterDying_ = false;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    state_ = GameState::COMBAT;
    currentWave_ = 1;
    if (fresh) {
        playerPos_ = {0, 0, 0};
        playerVelocity_ = {0, 0, 0};
        playerGroundedYInitialized_ = false;
    }
    // Each stage chosen from the result card starts whole; a trial's chain only gets its breath (finishDungeonStage).
    if (fresh || !trial) player_->restoreAll();
    { std::lock_guard<std::mutex> l(dungeonMutex_); stageResult_.clear(); }
    if (inHall_) enterHall();   // the next stage (or a rank trial's) starts back at the door
    if (dungeon_.rift > 0)
        aout << "--- RIFT: level " << dungeon_.rift << " (enemies " << dungeon_.plan.level << "), currents " << Rifts::currentNames(dungeon_.currents)
             << ", " << riftPlan_.lord << " waits, seed " << player_->rifts().seed << " ---" << std::endl;
    else
    aout << "--- DUNGEON: " << Dungeons::all()[d].name << " stage " << dungeon_.stage << (dungeon_.tier ? " (Hard)" : "")
         << (band ? " band" : " solo") << ", " << dungeon_.plan.pulls.size() << " pulls, level " << dungeon_.plan.level << " ---" << std::endl;
}

void Simulation::updateDungeon(float deltaTime) {
    DungeonAsk ask;
    {
        std::lock_guard<std::mutex> l(dungeonMutex_);
        ask = dungeonAsk_;
        dungeonAsk_ = {};
    }
    if (ask.leave) { leaveDungeon(); return; }
    if (ask.start) {
        if (!player_ || playerDying_) return;
        if (dungeon_.on) return;   // one stage at a time
        if (ask.rift > 0 && !player_->rifts().canRun(ask.rift)) { aout << "RIFT: level " << ask.rift << " isn't open" << std::endl; return; }
        dungeon_.rift = ask.territory < 0 ? std::max(0, ask.rift) : 0;
        beginDungeonStage(ask.dungeon, ask.stage, ask.tier, ask.band, ask.trial);
        dungeon_.territory = ask.territory;
        if (ask.territory < 0) { if (!inHall_) enterHall(); }
        else dungeon_.plan = Dungeons::stage(dungeon_.dungeon, dungeon_.stage, dungeon_.tier, dungeon_.band, dungeon_.extra, false);
        dungeon_.defend = ask.defend;
        dungeon_.boost = ask.boost;
        allies_.clear();
        dungeon_.roster = 1;
        if (ask.territory >= 0 && ask.soldiers + ask.mages > 0) {
            spawnAllies(ask.soldiers, ask.mages);
            dungeon_.roster = 1 + (int) allies_.size();
            scaleHorde(dungeon_.plan, dungeon_.roster, authority().config().hordePerFighter);
            aout << "--- TERRITORY BATTLE: roster " << dungeon_.roster << " (" << ask.soldiers << " soldiers, " << ask.mages
                 << " mages), " << dungeon_.plan.pulls.size() << " pulls ---" << std::endl;
        }
        return;
    }
    if (dungeon_.stopPending) {
        dungeon_.stopPending = false;
        dungeon_.on = false;
        currentMonster_.reset();
        isMonsterDying_ = false;
        { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
        state_ = GameState::BASE;
        return;
    }
    if (!dungeon_.on || !player_ || playerDying_) return;
    // Every 5 s, where everyone stands (for device tests: who isn't coming, and why).
    if ((int) (dungeon_.time / 5.0f) != (int) ((dungeon_.time + deltaTime) / 5.0f)) {
        std::stringstream ss;
        ss << "DUNGEON: status t=" << (int) dungeon_.time << " state=" << (state_ == GameState::COMBAT ? "combat" : "base")
           << " player " << (int) playerPos_.x << "," << (int) playerPos_.z;
        if (currentMonster_) ss << " | engaged ai=" << (int) enemyBrain_.ai << " at " << (int) enemyPos_.x << "," << (int) enemyPos_.z
                                << " hp " << (int) currentMonster_->getHealth();
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& m : squadMonsters_) if (m.monster) ss << " | ai=" << (int) m.brain.ai << " at " << (int) m.pos.x << "," << (int) m.pos.z;
        aout << ss.str() << std::endl;
    }
    dungeon_.time += deltaTime;
    if (dungeon_.rift > 0 && !dungeon_.overTime && dungeon_.time > Rifts::kTimeLimit) {
        dungeon_.overTime = true;   // it still closes when the lord falls, but pushes nothing
        hudFlash_.store(8);
        hudFlashTimer_.store(3.0f);
        aout << "RIFT: out of time - closing it now pays half and opens nothing" << std::endl;
    }
    dungeon_.lowest = std::min(dungeon_.lowest, player_->getHealthPercent() / 100.0f);
    {
        float hp = player_->getHealth();
        if (dungeon_.lastHp >= 0.0f && hp < dungeon_.lastHp) dungeon_.damage += dungeon_.lastHp - hp;
        dungeon_.lastHp = hp;
    }
    const auto& pulls = dungeon_.plan.pulls;
    // The boss calls its adds at two-thirds and one-third health.
    bool bossUp = dungeon_.plan.bossPull ? currentMonster_ && currentMonster_->getMonsterClass() >= MonsterClass::ELITE
                                         : dungeon_.plan.bossStage && currentMonster_ && currentMonster_->getMonsterClass() >= MonsterClass::COMMANDER;
    if ((dungeon_.plan.bossStage || dungeon_.plan.bossPull) && dungeon_.pull == (int) pulls.size() && bossUp && !isMonsterDying_) {
        float f = currentMonster_->getHealth() / std::max(1.0f, currentMonster_->getMaxHealth());
        int want = dungeon_.plan.bossStage ? (f < 0.34f ? 2 : f < 0.67f ? 1 : 0) : (f < 0.5f ? 1 : 0);
        const auto& d = Dungeons::all()[dungeon_.dungeon];
        while (dungeon_.phase < want) {
            dungeon_.phase++;
            EncounterWave add = dungeon_.rift > 0 ? riftPlan_.adds : d.adds;
            if (!dungeon_.plan.bossStage) add.count = std::min(add.count, 2);   // a lesser boss calls fewer
            if (dungeon_.band) add.count *= 2;
            spawnGroup({add}, true, dungeon_.plan.level);
            hudFlash_.store(7);
            hudFlashTimer_.store(2.5f);
        }
    }
    if (currentMonster_ || isMonsterDying_) return;
    if ((dungeon_.gap -= deltaTime) > 0.0f) return;
    if (dungeon_.pull < (int) pulls.size()) {
        spawnGroup(pulls[dungeon_.pull], false, dungeon_.plan.level);
        if (inHall_) {
            // In the hall each pull waits in its own room (the boss in the arena) until you come in.
            bool boss = dungeon_.plan.bossPull && dungeon_.pull == (int) pulls.size() - 1;
            Vector3 at = boss ? DungeonHall::kBossAt : DungeonHall::kPullAt[std::min(dungeon_.pull, DungeonHall::kPullRooms - 1)];
            enemyPos_ = {at.x, groundHeight(at.x, at.z), at.z};
            enemyYawDeg_ = 0.0f;   // facing the way in
            std::lock_guard<std::mutex> lock(squadMutex_);
            int n = (int) squadMonsters_.size(), i = 0;
            for (auto& m : squadMonsters_) {
                float a = 6.2831853f * (float) i++ / (float) std::max(1, n) + 0.4f;
                m.pos = {at.x + sinf(a) * 2.6f, 0.0f, at.z + cosf(a) * 2.0f};
                DungeonHall::collide(m.pos, 0.6f, 0.0f, 0.0f);
                m.pos.y = groundHeight(m.pos.x, m.pos.z);
                m.yawDeg = 0.0f;
            }
            squadAlerted_ = false;
            if (boss) aout << "--- DUNGEON: the boss waits in the arena ---" << std::endl;
        } else {
            squadAlerted_ = true;   // a dungeon's pull comes straight at you, wherever it gathered
        }
        dungeon_.pull++;
        dungeon_.gap = 1.5f;
        return;
    }
    finishDungeonStage();
}

void Simulation::finishDungeonStage() {
    DungeonRun& r = dungeon_;
    r.on = false;
    state_ = GameState::BASE;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    if (r.territory >= 0) {   // a territory battle: the campaign's, not the dungeon's
        int t = r.territory; r.territory = -1;
        playSfx(SFX_QUEST);
        setStageResult("terr|1|" + onTerritoryBattle(t, true, r.defend));
        return;
    }
    collectHallDrops();   // whatever still lies on the floor
    if (r.rift > 0) { finishRift(); return; }
    int stars = 1 + (r.lowest >= 0.5f ? 1 : 0) + (r.time <= r.plan.par ? 1 : 0);
    // The score (docs/DUNGEON_HALLS.md): par over your time (at most double), divided by one plus the
    // health you lost as a share of your whole. Fast and unhurt scores high.
    float maxHp = std::max(1.0f, player_->getMaxHealth());
    float pace = std::clamp(r.plan.par / std::max(1.0f, r.time), 0.25f, 2.0f);
    int score = (int) std::lround(10000.0f * pace / (1.0f + r.damage / maxHp));
    Dungeons::Progress& pr = player_->dungeonProgress(r.dungeon);
    bool first = r.extra == 0 && r.stage > pr.best[r.tier];
    if (r.extra == 0) {
        pr.best[r.tier] = std::max(pr.best[r.tier], r.stage);
        pr.stars[r.tier][r.stage - 1] = std::max(pr.stars[r.tier][r.stage - 1], stars);
    }
    Dungeons::Pay p = Dungeons::pay(r.stage, r.tier, first, stars);
    if (r.band) p.gold = p.gold * 3 / 2;
    float xp = p.xpShare * player_->getXPToNextLevel();
    player_->addGold(p.gold, "dungeon stage");
    if (p.stones > 0) player_->grantManaStone((ManaStoneRank) p.stoneRank, p.stones);
    player_->boardEvent(Board::Task::STAGES);
    if (r.stage % 5 == 0) player_->boardEvent(Board::Task::BOSSES);
    player_->addOverallExperience(xp, "dungeon stage");
    playSfx(SFX_QUEST);
    bool nextOpen = r.stage < Dungeons::kStages || (r.tier == 0 && pr.best[0] >= Dungeons::kStages);
    if (first && r.stage == Dungeons::kStages && r.tier == 0)
        onBossDefeated(Dungeons::all()[r.dungeon].id, Dungeons::all()[r.dungeon].boss.name);
    aout << "--- DUNGEON: stage " << r.stage << " cleared, " << stars << " stars, " << (int) r.time << " s (par " << (int) r.plan.par
         << "), +" << p.gold << " gold, +" << (int) xp << " XP" << (first ? ", first clear" : "") << " ---" << std::endl;
    // A rank trial goes straight on to the next stage, with a breath between.
    if (rankTrialActive_) {
        player_->heal(0.4f);
        int next = r.stage + 1;
        if (next > Dungeons::kStages) { next = Dungeons::kStages; r.extra++; }
        beginDungeonStage(r.dungeon, next, r.tier, r.band, true);
        return;
    }
    std::stringstream ss;
    ss << "won|" << r.dungeon << "|" << r.stage << "|" << r.tier << "|" << stars << "|" << (first ? 1 : 0) << "|" << p.gold << "|"
       << (int) xp << "|" << p.stoneRank << "|" << p.stones << "|" << (int) r.time << "|" << (nextOpen ? 1 : 0) << "|" << (r.band ? 1 : 0)
       << "|" << score << "|" << (int) std::lround(r.damage) << "|" << (int) std::lround(maxHp);
    aout << "--- DUNGEON: score " << score << " (" << (int) r.time << " s, par " << (int) r.plan.par << ", " << (int) r.damage
         << " damage of " << (int) maxHp << ") ---" << std::endl;
    setStageResult(ss.str());
}

// A rift closed: its lord is dead (RiftRuns.h, docs/RIFT_RUNS.md). In time it pays in full and
// opens the next level, or two at half the time; over time it pays half and opens nothing.
void Simulation::finishRift() {
    DungeonRun& r = dungeon_;
    Rifts::Progress& pr = player_->rifts();
    bool timed = r.time <= Rifts::kTimeLimit;
    Rifts::Pay p = Rifts::pay(r.rift, r.currents, r.time, timed && r.rift > pr.best);
    float maxHp = std::max(1.0f, player_->getMaxHealth());
    float pace = std::clamp(r.plan.par / std::max(1.0f, r.time), 0.25f, 2.0f);
    int score = (int) std::lround(10000.0f * pace / (1.0f + r.damage / maxHp) * (1.0f + 0.1f * (float) r.rift));
    float xp = p.xpShare * player_->getXPToNextLevel();
    player_->addGold(p.gold, "rift run");
    player_->addOverallExperience(xp, "rift run");
    pr.salvage += p.salvage;
    if (p.stones > 0) player_->grantManaStone((ManaStoneRank) p.stoneRank, p.stones);
    int openBefore = pr.open;
    pr.closed(r.rift, p.opens);
    player_->boardEvent(Board::Task::STAGES);
    player_->boardEvent(Board::Task::BOSSES);
    playSfx(SFX_QUEST);
    aout << "--- RIFT: level " << r.rift << " closed in " << (int) r.time << " s" << (timed ? "" : " (over time)") << ", +" << p.gold
         << " gold, +" << (int) xp << " XP, +" << p.salvage << " salvage, open " << openBefore << " -> " << pr.open
         << ", score " << score << " ---" << std::endl;
    std::stringstream ss;
    ss << "rwon|" << r.rift << "|" << (timed ? 1 : 0) << "|" << (int) r.time << "|" << (int) Rifts::kTimeLimit << "|" << p.gold << "|"
       << (int) xp << "|" << p.salvage << "|" << p.stoneRank << "|" << p.stones << "|" << pr.open << "|" << score << "|"
       << (int) std::lround(r.damage) << "|" << (int) std::lround(maxHp) << "|" << Rifts::currentNames(r.currents) << "|" << riftPlan_.lord << "|" << p.opens;
    setStageResult(ss.str());
}

// Into the dungeon's hall: just inside the door, facing north up the rooms (DungeonHall.h).
void Simulation::enterHall() {
    inHall_ = true;
    { std::lock_guard<std::mutex> lock(lootMutex_);
      ashPiles_.erase(std::remove_if(ashPiles_.begin(), ashPiles_.end(), [](const AshPile& p) { return p.hall; }), ashPiles_.end()); }
    playerPos_ = {DungeonHall::kStart.x, groundHeight(DungeonHall::kStart.x, DungeonHall::kStart.z), DungeonHall::kStart.z};
    playerVelocity_ = {0, 0, 0};
    playerGroundedYInitialized_ = false;
    playerYawDeg_ = yawDegFromDirection(0.0f, -1.0f);
    veinsZone_ = -2;   // the veins whole again
    aout << "--- DUNGEON: into the hall of " << Dungeons::all()[dungeon_.dungeon].name << " ---" << std::endl;
}

void Simulation::collectHallDrops() {
    if (!player_) return;
    std::lock_guard<std::mutex> lock(lootMutex_);
    int n = 0;
    for (auto it = ashPiles_.begin(); it != ashPiles_.end();) {
        if (!it->hall) { ++it; continue; }
        player_->addLoot(it->loot);
        it = ashPiles_.erase(it);
        ++n;
    }
    if (n) aout << "LOOT: " << n << " drops gathered at the clear" << std::endl;
}

float Simulation::clearTo(const Vector3& from, const Vector3& to) {
    for (float u = 0.15f; u <= 1.0f; u += 0.05f) {
        Vector3 p = {from.x + (to.x - from.x) * u, from.y + (to.y - from.y) * u, from.z + (to.z - from.z) * u}, q = p;
        solidsCollide(q, 0.35f, p.y);
        siloCollide(q, 0.35f);
        if (inHall_) DungeonHall::collide(q, 0.35f, 0.0f, 0.0f);
        if (fabsf(q.x - p.x) + fabsf(q.z - p.z) > 0.01f) return std::max(0.1f, u - 0.05f);
    }
    return 1.0f;
}

bool Simulation::battleOn() {
    if (storyBoundTo_ && !hordeMode_ && !dungeon_.inside && story_.inEncounter()) return true;   // between its waves as well
    if (currentMonster_ && !isMonsterDying_ && !currentMonster_->isDead()) return true;
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (const auto& m : squadMonsters_) if (m.monster && !m.falling() && !m.monster->isDead()) return true;
    return false;
}

bool Simulation::openLoot(int serial) {
    std::lock_guard<std::mutex> lock(lootMutex_);
    lootOpen_ = false;
    if (battle_.load()) return false;
    for (const auto& p : ashPiles_)
        if (p.serial == serial && p.burst) { lootAt_ = p.pos; lootOpen_ = true; }
    return lootOpen_;
}

void Simulation::closeLoot() {
    std::lock_guard<std::mutex> lock(lootMutex_);
    lootOpen_ = false;
}

std::vector<std::string> Simulation::lootRows() {
    std::lock_guard<std::mutex> lock(lootMutex_);
    float px = playerPos_.x - lootAt_.x, pz = playerPos_.z - lootAt_.z;
    if (!lootOpen_ || battle_.load() || px * px + pz * pz > kLootReach * kLootReach) { lootOpen_ = false; return {}; }
    int gold = 0, parts = 0, stones[8] = {}, bars[8] = {}, gear = 0;
    std::vector<std::string> items, rows;
    for (const auto& p : ashPiles_) {
        float dx = p.pos.x - lootAt_.x, dz = p.pos.z - lootAt_.z;
        if (!p.burst || p.hall != inHall_ || dx * dx + dz * dz > kLootGather * kLootGather) continue;
        gold += p.loot.gold;
        parts += p.loot.componentCount;
        stones[std::clamp((int) p.loot.stoneRank, 0, 7)] += p.loot.stoneCount;
        bars[std::clamp((int) p.loot.metal, 0, 7)] += p.loot.metalCount;
        for (const auto& g : p.loot.gear) items.push_back("3|" + std::to_string(gear++) + "|1|" + (g ? g->getName() : std::string("Gear")));
    }
    static const char* kStone[] = {"Common mana stone", "Uncommon mana stone", "Rare mana stone", "Legendary mana stone"};
    if (gold > 0) rows.push_back("0|0|" + std::to_string(gold) + "|Gold");
    for (int r = 3; r >= 0; --r) if (stones[r] > 0) rows.push_back("1|" + std::to_string(r) + "|" + std::to_string(stones[r]) + "|" + kStone[r]);
    if (parts > 0) rows.push_back("2|0|" + std::to_string(parts) + "|Components");
    for (int m = 7; m >= 0; --m) if (bars[m] > 0) rows.push_back("4|" + std::to_string(m) + "|" + std::to_string(bars[m]) + "|" + Materials::getProperties((MetalType) m).name + " Ingot");
    rows.insert(rows.end(), items.begin(), items.end());
    if (rows.empty()) lootOpen_ = false;
    return rows;
}

std::vector<int> Simulation::lootGearRanks() {
    std::lock_guard<std::mutex> lock(lootMutex_);
    std::vector<int> out;
    if (!lootOpen_) return out;
    for (const auto& p : ashPiles_) {
        float dx = p.pos.x - lootAt_.x, dz = p.pos.z - lootAt_.z;
        if (!p.burst || p.hall != inHall_ || dx * dx + dz * dz > kLootGather * kLootGather) continue;
        for (const auto& g : p.loot.gear) out.push_back(g ? (int) g->getRank() : 0);
    }
    return out;
}

// Rare enemies (Cameron, 17 Dec 2026: Luck brings them). Not a story's own people, the lesson fight's, or a battle for ground.
void Simulation::maybeRare(Monster& m) {
    if (!player_ || (!m.getName().empty() && m.getMonsterClass() != MonsterClass::FOOT_SOLDIER) || (dungeon_.on && dungeon_.territory >= 0)) return;
    if (storyBoundTo_ && !hordeMode_ && !dungeon_.inside && story_.encounterId() == "back_block") return;
    int forced = debugRare_.load(), luck = player_->getLuckLevel();
    if (forced > 0) m.makeRare(forced);
    else if (forced == 0 && aiRand() < LootSystem::rareChance(luck)) m.makeRare(LootSystem::rareSteps(luck));
    if (m.rareBy() > 0) aout << "RARE: " << foeName(m) << ", rank " << (int) m.rank() << std::endl;
}

void Simulation::takeLoot(int kind, int key) {
    std::lock_guard<std::mutex> lock(lootMutex_);
    if (!lootOpen_ || battle_.load() || !player_) return;
    int gear = 0;
    for (auto& p : ashPiles_) {
        float dx = p.pos.x - lootAt_.x, dz = p.pos.z - lootAt_.z;
        if (!p.burst || p.hall != inHall_ || dx * dx + dz * dz > kLootGather * kLootGather) continue;
        if (Loot::empty(p.loot)) continue;
        DropResult got{};
        if (kind < 0) { got = p.loot; p.loot = DropResult{}; }
        else {
            int k = key, held = (int) p.loot.gear.size();
            if (kind == Loot::GEAR) { k = key - gear; gear += held; if (k < 0 || k >= held) continue; }
            got = Loot::take(p.loot, (Loot::Kind) kind, k);
        }
        if (!Loot::empty(got)) player_->addLoot(got, Loot::empty(p.loot));
    }
    aout << "LOOT: took " << (kind < 0 ? std::string("everything") : std::to_string(kind) + "/" + std::to_string(key)) << std::endl;
}

// Ash piles (the soul rule, DIALOGUE_AND_STANDING §11): the body goes to ash as its death clip
// ends; the pile waits two minutes to be looted (the action button), then blows away.
bool Simulation::bossLessonsPending() const {
    return proctorStage_ == 1 && storyBoundTo_ && !hordeMode_ && story_.encounterId() == "proctor" && !story_.hasFlag("skip_lessons") &&
           !(story_.hasFlag("pl_parry") && story_.hasFlag("pl_dodge") && story_.hasFlag("pl_roll"));
}

void Simulation::bossLessonDone(int which, bool managed) {
    if (story_.hasFlag(bossLessonFlag(which))) return;
    story_.setFlag(bossLessonFlag(which));
    if (bossLessonNow_ == which) { bossLessonNow_ = 0; bossLessonSlow_.store(false); }
    aout << "LESSON: " << bossLessonFlag(which) << (managed ? " learned" : " moved on from") << std::endl;
}

void Simulation::updateTutorial(float dt) {
    // The Proctor wrenches his baton out with a shove that clears the space round him (claude/boss-types.md): you can't
    // stay greedy behind him.
    {
        const bool stuck = blowClock_ <= proctorStuckUntil_;
        if (proctorWasStuck_ && !stuck && currentMonster_ && isProctor(*currentMonster_) && !isMonsterDying_ && player_) {
            float dx = playerPos_.x - enemyPos_.x, dz = playerPos_.z - enemyPos_.z, d = sqrtf(dx * dx + dz * dz);
            if (d < 2.2f) {
                float k = (2.4f - d) / std::max(0.05f, d);
                playerPos_.x += dx * k; playerPos_.z += dz * k;
                playerVelocity_ = {0, 0, 0};
                flinchFrom(enemyPos_, 0.15f);
                camShake_ = std::max(camShake_, 0.35f);
                player_->takeDamage(0.03f * player_->getMaxHealth());
                aout << "COMBAT: the Proctor wrenches his baton free and shoves you off" << std::endl;
            }
        }
        proctorWasStuck_ = stuck;
    }
    // The Proctor's lessons: the slowed blow has landed (or been turned); three tries each, then it moves on.
    if (bossLessonNow_ && (!currentMonster_ || !isProctor(*currentMonster_) || isMonsterDying_ || enemyBrain_.strikeDone || enemyBrain_.ai != EnemyAI::Attack)) {
        int w = bossLessonNow_;
        bossLessonNow_ = 0; bossLessonSwing_ = 0; bossLessonSlow_.store(false);
        if (!story_.hasFlag(bossLessonFlag(w)) && ++bossLessonTries_[w] >= 3) bossLessonDone(w, false);
    }
    if (currentMonster_ && !isMonsterDying_ && isProctor(*currentMonster_) && proctorStage_ == 1)
        currentMonster_->setHealthFloor(bossLessonsPending() ? kBossLessonFloor : 0.0f);
    // The first loyalist is the one to learn on; the two after him are for practice.
    const bool here = player_ && storyBoundTo_ && !hordeMode_ && !dungeon_.inside && story_.encounterId() == "back_block";
    if (!here) {
        if (tutorial_.on()) { tutorial_.end(); aout << "TUTORIAL: over" << std::endl; }
        tutorialWakeSaid_ = false;
    } else if (!story_.busy()) {
        const bool awake = story_.hasFlag("awakened");
        if (!tutorial_.on() && story_.waveIndex() == 1 && currentMonster_ && !isMonsterDying_) {
            tutorial_.begin(story_.hasFlag("skip_lessons"), awake);
            tutorialWakeSaid_ = false;
        }
        tutorial_.update(dt, awake);
        if (tutorial_.step == Tutorial::WAKE) {
            if (awake) { tutorial_.woke(); player_->restoreAll(); }
            else if (!tutorialWakeSaid_) { tutorialWakeSaid_ = true; story_.play(StoryData::magicWakes()); }
        }
        // Neither of them falls until the lessons are done.
        if (currentMonster_ && story_.waveIndex() == 1) currentMonster_->setHealthFloor(tutorial_.learning() ? Tutorial::kFoeFloor : 0.0f);
        if (tutorial_.step != tutorialLogged_) {
            aout << "TUTORIAL: step " << (int) tutorial_.step << (tutorial_.managed ? "" : " (moved on)") << std::endl;
            // What's been given stays given, however this fight goes (HudUnlock).
            if (tutorial_.step >= Tutorial::DODGE) story_.setFlag("given_dodge");
            if (tutorial_.step >= Tutorial::ROLL) story_.setFlag("given_roll");
        }
    }
    tutorialLogged_ = tutorial_.step;
    tutorialShown_.store((int) tutorial_.step | tutorial_.hits << 4 | tutorial_.lessonsDone() << 8 |
                         (tutorial_.praise > 0.0f ? 1 << 12 : 0) | (tutorial_.managed ? 1 << 13 : 0) | bossLessonNow_ << 16);
}

void Simulation::updateAshPiles(float deltaTime) {
    std::lock_guard<std::mutex> lock(lootMutex_);
    const bool battle = battle_.load();
    for (auto it = ashPiles_.begin(); it != ashPiles_.end();) {
        AshPile& p = *it;
        p.t += deltaTime;
        if (p.burst && !battle) p.waited += deltaTime;   // its two minutes don't run while you're fighting
        if (!p.burst && p.t >= p.delay) {
            p.burst = true;
            if (p.ash) {
                playSfxAt(SFX_CRUMBLE, p.pos, 0.9f);
                for (int i = 0; i < 26; ++i) {   // ash and black fragments, up and out
                    Vector3 vel = {(rand() % 100 - 50) / 40.0f, 0.6f + (rand() % 100) / 45.0f, (rand() % 100 - 50) / 40.0f};
                    fx({FxEvent::ASH, {p.pos.x + (rand() % 100 - 50) / 120.0f, p.pos.y + 0.3f + (rand() % 100) / 90.0f, p.pos.z + (rand() % 100 - 50) / 120.0f}, vel});
                }
            }
            // What it carried spills out: coins, and a crystal for each stone.
            auto spill = [&](FxEvent::Kind kind) {
                float a = (rand() % 628) / 100.0f, out = 0.5f + (rand() % 100) / 110.0f;
                fx({kind, {p.pos.x, p.pos.y + 0.35f, p.pos.z}, {sinf(a) * out, 2.4f + (rand() % 100) / 70.0f, cosf(a) * out}});
            };
            for (int i = 0, n = std::min(8, 2 + p.loot.gold / 25); i < n && p.loot.gold > 0; ++i) spill(FxEvent::LOOT_GOLD);
            for (int i = 0, n = std::min(3, p.loot.stoneCount); i < n; ++i) spill(FxEvent::LOOT_STONE);
            playSfxAt(SFX_COIN, p.pos, 0.5f);
        }
        const bool taken = p.burst && Loot::empty(p.loot);
        const bool gone = !p.hall && p.waited > kAshPileLife;
        if (taken || gone) {
            if (gone && p.ash)   // the wind takes it
                for (int i = 0; i < 10; ++i)
                    fx({FxEvent::ASH, {p.pos.x, p.pos.y + 0.15f, p.pos.z}, {1.2f + (rand() % 100) / 80.0f, 0.3f + (rand() % 100) / 150.0f, (rand() % 100 - 50) / 60.0f}});
            it = ashPiles_.erase(it);
        } else ++it;
    }
}

// Out of the arena, back where they came in.
void Simulation::leaveDungeon() {
    if (!dungeon_.inside) return;
    if (rankTrialActive_) endRankTrial(false);
    if (dungeon_.rift > 0 && dungeon_.on) { player_->rifts().failed(); aout << "RIFT: left mid-run, the tear closes" << std::endl; }
    dungeon_.rift = 0;
    dungeon_.inside = false;
    dungeon_.on = false;
    inHall_ = false;
    { std::lock_guard<std::mutex> lock(lootMutex_);
      ashPiles_.erase(std::remove_if(ashPiles_.begin(), ashPiles_.end(), [](const AshPile& p) { return p.hall; }), ashPiles_.end()); }
    allies_.clear();
    currentMonster_.reset();
    isMonsterDying_ = false;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    state_ = GameState::BASE;
    playerPos_ = dungeon_.returnPos;
    playerVelocity_ = {0, 0, 0};
    playerGroundedYInitialized_ = false;
    player_->restoreAll();
    fieldPackTimer_ = 10.0f;
    requestAutosave();
    aout << "--- DUNGEON: left ---" << std::endl;
}

bool Simulation::pollAutosave() {
    if (!player_ || creatorMode_ || !autosaveWanted_.load()) return false;
    if (playerDying_ || player_->getHealthPercent() <= 0) return false;
    if (dungeon_.inside) return false;   // not from the arena: saved where they came from, on the way out
    if (currentMonster_ || story_.inEncounter() || story_.busy()) return false;   // not mid-fight, not mid-scene
    if (pointsDraftOpen()) return false;               // points not yet committed
    autosaveWanted_.store(false);
    autosaveTimer_ = 0.0f;
    return true;
}

// Resets to the fixed combat spot at the world's center. There's one
// world, not separate teleport-in stages, so `stageIndex` no longer picks
// between terrains/zones - kept as a parameter only because both existing
// call sites (initializeCharacter() and the portal button's
// onPortalClicked() JNI handler) always pass 1. The portal button's role
// is "return to the fight" after wandering off, not a stage teleport.
void Simulation::enterStage(int stageIndex) {
    // Reachable via onPortalClicked() before initializeCharacter() has run
    // (player_ still null) the same way startHordeMode() is - see the
    // player_ guard note in spawnMonster().
    if (!player_) return;
    state_ = GameState::COMBAT;
    currentWave_ = 1;

    // The enemy always spawns at a fixed world position (0,-5) and the
    // combat camera frames the midpoint between player and enemy - snap the
    // player back to a known spot near the terrain center so that midpoint
    // always has good margin, regardless of where the player wandered to in
    // BASE mode.
    playerPos_ = {0, 0, 0};
    playerGroundedYInitialized_ = false; // snap cleanly instead of easing in from the old position's height

    currentZone_ = WorldSystem::getZone(EnvironmentType::GREEN_FOREST);
    groundColorDirty_ = true; // see groundColorDirty_'s declaration - enterStage() can run on the UI thread

    // No sub-map (trapdoor) entrances roll here while the world is a bare
    // plane (ROADMAP.md Phase 0) - enterSubMap()/exitSubMap() stay intact
    // for when the world gets real content again.
    subMapActive_ = false;

    // The story places the player and brings the fights (updateStory()).
    hordeMode_ = false;
    fieldPackTimer_ = 6.0f;
    aout << "--- ENTERING " << currentZone_.name << " ---" << std::endl;
}

void Simulation::startHordeMode() {
    // See the player_ guard note in spawnMonster() - onGauntletClicked() is
    // reachable before initializeCharacter() has run.
    if (!player_) return;
    state_ = GameState::COMBAT;
    hordeMode_ = true;
    story_.abandonEncounter();
    currentWave_ = 1;
    playerPos_ = {0, 0, 0};
    // The origin is inside a yurt (hidden by the camera's cut while you stand in it): the enemies, who
    // can't walk through it, circled it instead of reaching you (15 Dec). Fight on the nearest open ground.
    for (float r = 0.0f; r <= 24.0f; r += 3.0f) {
        bool found = false;
        for (int k = 0; k < (r > 0.0f ? 12 : 1) && !found; ++k) {
            float a = 0.5236f * (float) k;
            Vector3 p{sinf(a) * r, 0.0f, cosf(a) * r}, q = p;
            solidsCollide(q, kHordeClearRadius);
            if (q.x == p.x && q.z == p.z) { playerPos_ = p; found = true; }
        }
        if (found) break;
    }
    playerGroundedYInitialized_ = false; // snap cleanly instead of easing in from the old position's height
    spawnMonster();
    aout << "--- THE GAUNTLET HAS BEGUN (Horde Mode) ---" << std::endl;
}

void Simulation::returnToBase() {
    // Record this as the respawn checkpoint before switching state - this is
    // the last zone the player reached BASE in safely, not wherever they
    // happen to be fighting when they later die.
    lastSafeZoneEnv_ = currentZone_.env;
    state_ = GameState::BASE;
    hordeMode_ = false;
    currentMonster_ = nullptr;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    aout << "--- RETURNING TO BASE ---" << std::endl;
}

void Simulation::enterSubMap() {
    if (currentZone_.possibleSubMaps.empty()) return;
    currentSubMapType_ = currentZone_.possibleSubMaps[rand() % currentZone_.possibleSubMaps.size()];
    inSubMap_ = true;
    subMapActive_ = false; // entrance consumed until the next stage entry rolls a new one

    static const char* kSubMapNames[] = {"Cave", "Cellar", "Crypt"};
    aout << "WORLD: Entered the " << kSubMapNames[(int)currentSubMapType_] << "! A guardian blocks the way..." << std::endl;

    spawnMonster(); // escalated to a tougher "guardian" via the inSubMap_ check inside spawnMonster()
}

void Simulation::exitSubMap() {
    inSubMap_ = false;
    currentSubMapType_ = SubMapType::NONE;
    aout << "WORLD: Sub-map cleared, returning to " << currentZone_.name << "." << std::endl;
    spawnMonster(); // resume the wave that was paused when the sub-map was entered
}

void Simulation::handlePlayerDeath() {
    if (!player_) return;
    player_->getEffects().clear();
    aout << "!!! YOU HAVE FALLEN !!! Respawning at the last safe zone..." << std::endl;
    bool wasTrial = rankTrialActive_;
    if (rankTrialActive_) endRankTrial(false);
    // Fallen in a dungeon: the stage is lost, and they come round outside it.
    if (dungeon_.inside) {
        if (dungeon_.territory >= 0) {
            int t = dungeon_.territory; dungeon_.territory = -1;
            setStageResult("terr|0|" + onTerritoryBattle(t, false, dungeon_.defend));
        } else if (dungeon_.rift > 0) {   // fallen in a rift: the tear closes behind them, a new one opens
            player_->rifts().failed();
            setStageResult("rlost|" + std::to_string(dungeon_.rift) + "|" + std::to_string(dungeon_.pull) + "|" +
                           std::to_string(dungeon_.plan.pulls.size()));
            aout << "RIFT: fallen on level " << dungeon_.rift << std::endl;
            dungeon_.rift = 0;
        } else if (!wasTrial) {
            std::stringstream ss;
            ss << "lost|" << dungeon_.dungeon << "|" << dungeon_.stage << "|" << dungeon_.tier << "|" << dungeon_.pull << "|" << dungeon_.plan.pulls.size();
            setStageResult(ss.str());
        }
        dungeon_.stopPending = false;
        dungeon_.on = false;
        isMonsterDying_ = false;
        currentMonster_ = nullptr;
        { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
        dungeon_.inside = false;
        inHall_ = false;
        { std::lock_guard<std::mutex> lock(lootMutex_);
      ashPiles_.erase(std::remove_if(ashPiles_.begin(), ashPiles_.end(), [](const AshPile& p) { return p.hall; }), ashPiles_.end()); }   // what lay on the floor stays there
        state_ = GameState::BASE;
        playerPos_ = dungeon_.returnPos;
        playerVelocity_ = {0, 0, 0};
        playerGroundedYInitialized_ = false;
        player_->restoreAll();
        fieldPackTimer_ = 10.0f;
        return;
    }

    isMonsterDying_ = false;
    currentMonster_ = nullptr;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    inSubMap_ = false;
    currentSubMapType_ = SubMapType::NONE;
    subMapActive_ = false;

    // Quest progress lives in QuestManager and isn't touched here, so the
    // player keeps working the same quest after respawning.
    currentZone_ = WorldSystem::getZone(lastSafeZoneEnv_);
    groundColorDirty_ = true;
    state_ = GameState::BASE;
    playerPos_ = {0, 0, 0};
    // In the story you wake at the camp (in the zone's opening, back at its
    // start: the cage line), and the fight that felled you can be tried again.
    if (story_.bound()) {
        story_.abandonEncounter();
        story_.resetEscorts();   // whoever you were escorting goes back to wait
        hordeMode_ = false;
        state_ = GameState::COMBAT;
        StoryDirector::Place at = story_.arrival();
        playerPos_ = {at.x, 0.0f, at.z};
        fieldPackTimer_ = 8.0f;
    }
    playerGroundedYInitialized_ = false; // snap cleanly instead of easing in from the old position's height

    player_->restoreAll();
    notifyPlayerDied();
}

void Simulation::handlePlayerFallDeath() {
    if (!player_) return;
    aout << "!!! YOU FELL INTO THE VOID !!! Respawning at the last safe zone..." << std::endl;

    lastBlow_ = PlayerBlow();
    lastBlow_.kind = PlayerBlow::FALL;
    playerFalling_ = false;
    playerFallVelocityY_ = 0.0f;
    playerFallY_ = 0.0f;

    isMonsterDying_ = false;
    currentMonster_ = nullptr;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    inSubMap_ = false;
    currentSubMapType_ = SubMapType::NONE;
    subMapActive_ = false;

    currentZone_ = WorldSystem::getZone(lastSafeZoneEnv_);
    groundColorDirty_ = true;
    state_ = GameState::BASE;
    playerPos_ = {0, 0, 0};
    playerGroundedYInitialized_ = false; // snap cleanly instead of easing in from the old position's height

    player_->restoreAll();
    notifyPlayerDied();
}

Simulation::EnemyKind Simulation::engagedKind() const {
    if (!currentMonster_ || inSubMap_) return kindFor(MonsterRace::ORC, MonsterClass::FOOT_SOLDIER);
    return namedKind(*currentMonster_, kindFor(currentMonsterRace_, currentMonster_->getMonsterClass()));
}

void Simulation::advanceAnimState(CharacterAnimState& st, const SkeletalModel* skel, bool moving, bool running, float deltaTime,
                                float playbackRate) {
    if (!skel) return;
    st.cineSkel = skel;
    st.fadeRemaining = std::max(0.0f, st.fadeRemaining - deltaTime);

    if (!st.oneShot.empty()) {
        st.oneShotTime += deltaTime * st.oneShotRate;
        if (!skel->hasClip(st.oneShot) || st.oneShotTime >= skel->clipDuration(st.oneShot)) {
            beginCrossfade(st);
            st.oneShot.clear();
            st.oneShotTime = 0.0f;
            st.layered = false;
        }
        // Layered: the legs keep walking under the swing (no crossfade: the swing hides the switch).
        if (st.layered && !st.oneShot.empty()) {
            std::string legs = moving ? (running ? st.runClip : st.walkClip) : st.idleClip;
            if (!skel->hasClip(legs)) legs = moving ? "walk" : "idle";
            if (legs != st.clip && skel->hasClip(legs)) { st.clip = legs; st.time = 0.0f; }
            st.time += deltaTime * playbackRate;
            if (st.time < 0.0f) st.time += std::max(0.01f, skel->clipDuration(st.clip));   // (run backwards)
        }
        return; // let attack/hit-react play to completion before resuming locomotion
    }
    st.layered = false;

    std::string desired = moving ? (running ? st.runClip : st.walkClip) : st.idleClip;
    if (!skel->hasClip(desired)) desired = moving ? (running ? "run" : "walk") : "idle";
    if (!skel->hasClip(desired)) desired = "idle";
    if (desired != st.clip) {
        // Walk<->run carries the stride phase across (same point in the
        // step cycle, scaled to the new clip's length) so switching gait
        // doesn't restart the step and hitch the feet.
        auto gait = [&](const std::string& c) { return c == "walk" || c == "run" || c == st.walkClip || c == st.runClip; };
        bool gaitSwap = gait(st.clip) && gait(desired);
        float phase = 0.0f;
        float oldDuration = skel->clipDuration(st.clip);
        if (gaitSwap && oldDuration > 0.0001f) phase = std::fmod(st.time, oldDuration) / oldDuration;
        beginCrossfade(st);
        st.clip = desired;
        st.time = phase * skel->clipDuration(desired);
    }
    st.time += deltaTime * playbackRate;
    if (st.time < 0.0f) {
        float d = skel->clipDuration(st.clip);
        st.time = d > 0.0001f ? std::fmod(st.time, d) + d : 0.0f;
    }
}

void Simulation::triggerOneShot(CharacterAnimState& st, const SkeletalModel* skel, const std::string& clipName) {
    if (skel && skel->hasClip(clipName)) {
        beginCrossfade(st);
        st.oneShot = clipName;
        st.oneShotTime = 0.0f;
        st.oneShotRate = 1.0f;
        st.layered = false;   // whole-body unless the caller says otherwise (a flinch or roll kept a swing's running legs)
        if (&st == &playerAnim_) {   // its own travel starts from nothing, the way the player faces (a cast kept the last swing's)
            rootMotionPrev_ = {0, 0, 0};
            rootMotionYawDeg_ = playerYawDeg_;
        }
    }
}

void Simulation::beginCrossfade(CharacterAnimState& st) {
    st.fadeClip = st.oneShot.empty() ? st.clip : st.oneShot;
    st.fadeTime = st.oneShot.empty() ? st.time : st.oneShotTime;
    if (st.cine && !st.oneShot.empty()) st.fadeTime = cineWarp(st.cineSkel, st.oneShot, st.oneShotTime);
    st.fadeRemaining = st.fadeLen = kAnimCrossfadeSeconds;
}

// --- Cinematic timing (docs/CINEMATIC.md) ---------------------------------
void Simulation::flinchFrom(const Vector3& from, float share) {
    float dx = playerPos_.x - from.x, dz = playerPos_.z - from.z;   // the way the blow pushes
    float d = sqrtf(dx * dx + dz * dz);
    if (d < 1e-3f) {
        float y = playerYawDeg_ * (3.14159265f / 180.0f);
        dx = -sinf(y); dz = -cosf(y); d = 1.0f;
    }
    flinch_.dirX = dx / d;
    flinch_.dirZ = dz / d;
    flinch_.deg = std::clamp(8.0f + share * 110.0f, 8.0f, 24.0f);
    flinch_.t = 0.0f;
}

// Every melee weapon gets the cinematic layer (GAMEPLAY_UPGRADE_1 step 2; bows don't swing).
bool Simulation::cineClip(const std::string& c) {
    static const char* kPrefixes[] = {"sw_", "gs_", "mt_", "zw_", "sp_", "ss_", "tb_", "ls_", "ax_", "mh_", "spr_", "dg_",
                                      "kat_", "fst_", "stf_", "chk_", "mag_"};
    for (const char* p : kPrefixes) if (c.rfind(p, 0) == 0) return true;
    return false;
}

// How heavy the weapon behind a clip is: 0 light (daggers, fists, the chakram),
// 1 one-handed and the longsword, 2 heavy (greatsword, axe, mace and hammer, spear, staff).
int Simulation::weaponWeight(const std::string& c) {
    static const char* kLight[] = {"dg_", "fst_", "chk_", "mag_fire_jab", "mag_fire_hook", "mag_wind_a", "mag_wind_b"};
    static const char* kHeavy[] = {"sw_heavy", "mag_earth_", "mag_water_wide", "mag_water_ult", "mag_wind_ult", "mag_staff_ground", "mag_staff_channel", "mag_fire_rise", "mag_fire_sweep", "mag_fire_cataclysm", "gs_", "mt_", "zw_", "sp_", "ax_", "mh_", "spr_", "stf_"};
    for (const char* p : kLight) if (c.rfind(p, 0) == 0) return 0;
    for (const char* p : kHeavy) if (c.rfind(p, 0) == 0) return 2;
    return 1;
}

namespace {
// A monotone cubic through (xs, ys) (Fritsch-Carlson), x in [0, 1].
float monoCurve(const float* xs, const float* ys, int n, float x) {
    int i = 0;
    while (i < n - 2 && x > xs[i + 1]) i++;
    auto slope = [&](int k) { return (ys[k + 1] - ys[k]) / (xs[k + 1] - xs[k]); };
    auto tangent = [&](int k) {
        if (k == 0) return slope(0);
        if (k == n - 1) return slope(n - 2);
        float a = slope(k - 1), b = slope(k);
        return a * b <= 0.0f ? 0.0f : 2.0f / (1.0f / a + 1.0f / b);
    };
    float h = xs[i + 1] - xs[i], t = std::clamp((x - xs[i]) / h, 0.0f, 1.0f);
    float t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * ys[i] + (t3 - 2 * t2 + t) * h * tangent(i) +
           (-2 * t3 + 3 * t2) * ys[i + 1] + (t3 - t2) * h * tangent(i + 1);
}
}

float Simulation::cineWarp(const SkeletalModel* skel, const std::string& clip, float t) {
    if (!gCineOn.load() || !skel || !cineClip(clip)) return t;
    // A performed (polished) clip has its timing laid out already, quickest as the blow lands: it gets the same
    // shape at a little over half the strength (Cameron, 14 Dec 2026: "sharper and more natural"), a breath held
    // before the snap and the blade whipped through, the blow's own moments unchanged.
    float strength = skel->clipPolished(clip) ? kPolishedSharpen : 1.0f;
    if (strength <= 0.0f) return t;
    if (clip.rfind("sw_", 0) == 0) return swordWarp(skel, clip, t);
    float open = -1.0f, close = -1.0f;
    for (const auto& e : skel->clipEvents(clip)) {
        if (e.first == "hit_open" && open < 0.0f) open = e.second;
        else if (e.first == "hit_close") close = e.second;
    }
    float dur = skel->clipDuration(clip);
    if (open <= 0.0f || close < open || t <= 0.0f || t >= dur) return t;
    int weight = weaponWeight(clip);
    if (t < open) {
        // Wind-up: most of the way to the chamber in the first 45%, a held
        // breath, then the snap into the cut. Short wind-ups (chained cuts) less.
        // Weight: a dagger barely loads; a greatsword or hammer coils and holds longer.
        static const float X[] = {0.0f, 0.45f, 0.85f, 1.0f};
        static const float Ys[3][4] = {{0.0f, 0.55f, 0.80f, 1.0f}, {0.0f, 0.62f, 0.74f, 1.0f}, {0.0f, 0.66f, 0.71f, 1.0f}};
        float k = std::clamp((open - 0.12f) / 0.25f, 0.0f, 1.0f) * strength, u = t / open;
        return open * (u + (monoCurve(X, Ys[weight], 4, u) - u) * k);
    }
    if (t <= close) return t;
    // Follow-through: whipped through in the first fifth, then a slow settle -
    // light blades snap back sooner, heavy ones carry their momentum further.
    static const float X[] = {0.0f, 0.22f, 1.0f};
    static const float Yf[3][3] = {{0.0f, 0.62f, 1.0f}, {0.0f, 0.55f, 1.0f}, {0.0f, 0.44f, 1.0f}};
    const float* Y = Yf[weight];
    float rest = dur - close, k = std::clamp((rest - 0.15f) / 0.3f, 0.0f, 1.0f) * strength, u = (t - close) / rest;
    return close + rest * (u + (monoCurve(X, Y, 3, u) - u) * k);
}

// The starting sword's moves (Cameron, 15 Dec 2026): "slow at startup, faster in the middle, then slow in
// recovery". One curve each side of the blow's middle: easing in from a slow start to the blow, the blow the
// quickest moment, easing out to a slow recovery. The blow's middle stays where it was, so the strike and its
// damage land when they did; only the pose between moves.
float Simulation::swordWarp(const SkeletalModel* skel, const std::string& clip, float t) {
    float open = -1.0f, close = -1.0f;
    for (const auto& e : skel->clipEvents(clip)) {
        if (e.first == "hit_open" && open < 0.0f) open = e.second;
        else if (e.first == "hit_close") close = e.second;
    }
    float dur = skel->clipDuration(clip);
    if (open <= 0.0f || close < open || t <= 0.0f || t >= dur) return t;
    float mid = 0.5f * (open + close), rest = dur - mid;
    // A sine ease each side of the blow: speed 1-k at the start and the end, 1+k at the blow, and no sudden change
    // of acceleration anywhere (the power curve used first made the swing jerk at the blow).
    const float k = kSwordEase, pi = 3.14159265f;
    if (t < mid) {
        float x = t / mid;
        return mid * (x - k / pi * sinf(pi * x));
    }
    float x = (t - mid) / std::max(1e-3f, rest);
    return mid + rest * (x + k / pi * sinf(pi * x));
}

// The guard meets a blow. True: it's up and takes its share (kGuardHeldShare). `perfect`: it was pressed just in time,
// and the blow does nothing, whichever side it came from (the caller turns the player to it). Held, it's no help from
// behind, a kick goes past it, and without the stamina it breaks.
bool Simulation::guardTakes(float toFront, float cost, bool kick, bool& perfect) {
    perfect = false;
    if (!player_) return false;
    const Vector3 over{playerPos_.x, playerPos_.y + 2.2f, playerPos_.z};
    // A kick, a boss's heavy, a skill past your rating: no parrying it, perfect or not - dodge or roll (the red "!").
    if (blowClock_ <= parryUntil_ && !kick) {
        perfect = true;
        activeDamageTexts_.push_back({-5.0f, over, 1.1f, true, true});
        playSfx(SFX_PARRY);
        return false;
    }
    if (!guardUp_ || toFront < 0.0f) return false;
    if (kick) { aout << "COMBAT: kicked past the guard" << std::endl; return false; }
    if (!player_->consumeStamina(cost)) {
        guardOut_ = kGuardBrokenFor; guardUp_ = false;
        activeDamageTexts_.push_back({-4.0f, over, 1.1f, true, true});
        aout << "COMBAT: your guard is broken" << std::endl;
        return false;
    }
    return true;
}

// A perfect parry's reward: the first blow on the enemy while it's open kills it outright; a captain or worse, a named
// or a story enemy loses a great bite instead.
float Simulation::openedBlow(const Monster& m, EnemyBrain& brain, float damage) {
    if (!brain.opened || allyBlow_ || damage <= 0.0f) return damage;
    brain.opened = false;
    int cls = (int) m.getMonsterClass();
    bool boss = cls >= (int) MonsterClass::CAPTAIN || m.healthFloor() > 0.0f || !m.getName().empty() || m.getRace() == MonsterRace::FALLEN;
    float out = boss ? std::max(damage * kOpenBossMult, m.getMaxHealth() * std::max(kOpenBossShare[std::clamp(cls, 0, 4)], 0.12f))
                     : std::max(damage, m.getHealth() + 1.0f);
    cineKill_ = boss ? cineKill_ : 2;
    hitStop_ = std::max(hitStop_, 0.12f);
    aout << "COMBAT: " << (boss ? "a deep blow on the open " : "one blow ends the open ") << foeName(m) << ", " << out << std::endl;
    return out;
}

void Simulation::stunFromParry(EnemyBrain& brain) {
    // A parry stuns (Cameron, 15 Dec: "at least 1-3 secs"): kParryStunMin to kParryStunMax, at random.
    brain.ai = EnemyAI::Recover;
    brain.stun = kParryStunMin + (kParryStunMax - kParryStunMin) * aiRand();
    brain.timer = std::max(brain.timer, brain.stun);
    aout << "COMBAT: stunned by the parry for " << brain.stun << " s" << std::endl;
}

float Simulation::rollWarp(const SkeletalModel* skel, float t) {
    // One sine over the whole roll (Cameron, 15 Dec): the pose and the body's travel both follow it, so the feet
    // stay with the ground; the roll still takes as long and goes as far, and the evade window is in real time.
    float dur = skel ? skel->clipDuration("roll") : 0.0f;
    if (dur <= 0.0f || t <= 0.0f || t >= dur) return t;
    const float k = kRollEase, twoPi = 6.2831853f;
    return t - k * dur / twoPi * sinf(twoPi * t / dur);
}

float Simulation::poseTimeOf(const SkeletalModel* skel, const CharacterAnimState& st) {
    if (st.oneShot.empty()) return st.time;
    if (st.rollEase && st.oneShot == "roll") return rollWarp(skel, st.oneShotTime);
    return st.cine ? cineWarp(skel, st.oneShot, st.oneShotTime) : st.oneShotTime;
}

bool Simulation::isPlayerWithinMapBounds(float worldX, float worldZ) const {
    const auto a = Terrain::playArea();
    return worldX >= a.minX && worldX <= a.maxX && worldZ >= a.minZ && worldZ <= a.maxZ;
}

void Simulation::clampToMapBounds(Vector3& pos) const {
    if (inHall_) return;   // the zone's edge isn't the hall's: the Silo Line's (z -28) cut the arena off
    constexpr float kClampInset = 0.5f;
    const auto a = Terrain::playArea();
    pos.x = std::max(a.minX + kClampInset, std::min(pos.x, a.maxX - kClampInset));
    pos.z = std::max(a.minZ + kClampInset, std::min(pos.z, a.maxZ - kClampInset));
}

bool Simulation::heldMatrix(const SkeletalModel& skel, const std::vector<float>& jointMatrices,
                            const CharacterAnimState* st, const char* hand, float* m) {
    // The weapon is in the shared weapon convention and sits at
    // jointWorld * socket (see SkeletalModel::Socket).
    const Socket* grip = skel.socket(hand);
    if (!grip || jointMatrices.size() < (size_t) (grip->joint + 1) * 16) return false;
    Utility::multiplyMatrices(m, &jointMatrices[grip->joint * 16], grip->matrix);
    // Wrist correction for this clip, eased in/out over 0.2s so the blade
    // turns rather than snaps.
    if (st && !st->oneShot.empty()) {
        auto adj = grip->clipAdjustDeg.find(st->oneShot);
        if (adj != grip->clipAdjustDeg.end()) {
            float dur = skel.clipDuration(st->oneShot);
            float w = std::max(0.0f, std::min({1.0f, st->oneShotTime / 0.2f, (dur - st->oneShotTime) / 0.2f}));
            const float d2r = 3.14159265f / 180.0f;
            float ax = adj->second.x * w * d2r, ay = adj->second.y * w * d2r, az = adj->second.z * w * d2r;
            float cx = cosf(ax), sx = sinf(ax), cy = cosf(ay), sy = sinf(ay), cz = cosf(az), sz = sinf(az);
            // Column-major Rz * Ry * Rx.
            float rot[16] = {cz * cy, sz * cy, -sy, 0,
                             cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, cy * sx, 0,
                             cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx, 0,
                             0, 0, 0, 1};
            float base[16];
            std::copy(m, m + 16, base);
            Utility::multiplyMatrices(m, base, rot);
        }
    }
    return true;
}

// The blade this step, from the player's own skeleton posed as it's drawn
// (clip, one-shot, crossfade), the held weapon on its socket, out into the
// world on the player's transform. A fast sweep of it inside a swing strikes
// whatever it passes through (strikeAlongBlade).
void Simulation::traceBlade(float deltaTime) {
    traceBladeLeft(deltaTime);
    bladeWas_ = bladeNow_;
    bool had = bladeValid_;
    bladeValid_ = false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    WeaponType held = heldWeaponType();
    float reach = heldBladeLength();
    if (!skel || !player_ || creatorMode_ || story_.unarmed() || reach <= 0.0f ||
        (held != WeaponType::ONE_HANDED && held != WeaponType::TWO_HANDED)) return;
    if (styled() && (gsSheathed_ || gsDropped_)) return;
    const CharacterAnimState& st = playerAnim_;
    const std::string& clip = st.oneShot.empty() ? st.clip : st.oneShot;
    float time = poseTimeOf(skel, st);
    float fadeWeight = fadeWeightOf(st);
    static thread_local std::vector<float> skin, joints;
    skel->poseSkinMatrices(clip, time, st.fadeClip, st.fadeTime, fadeWeight, skin, nullptr, &joints);
    float m[16];
    if (!heldMatrix(*skel, joints, &st, "RightHand", m)) return;
    const Appearance& look = player_->getAppearance();
    float bodyScale = playerBodyScale();
    float mm[16];
    Utility::buildModelMatrix(mm, playerGroundedPos_, {0, playerYawDeg_, 0},
                              {bodyScale * look.build, bodyScale * look.height, bodyScale * look.build});
    Vector3 o = skel->normOrigin();
    float s = skel->normScale();
    Vector3 pts[2];
    for (int k = 0; k < 2; k++) {
        float y = reach * (k ? 1.0f : 0.25f);
        Vector3 raw = {m[4] * y + m[12], m[5] * y + m[13], m[6] * y + m[14]};
        Vector3 p = {(raw.x - o.x) * s, (raw.y - o.y) * s, (raw.z - o.z) * s};
        pts[k] = {mm[0] * p.x + mm[4] * p.y + mm[8] * p.z + mm[12],
                  mm[1] * p.x + mm[5] * p.y + mm[9] * p.z + mm[13],
                  mm[2] * p.x + mm[6] * p.y + mm[10] * p.z + mm[14]};
    }
    // The arc reaches further than the blade with Strength and Dexterity.
    float arc = 1.0f + player_->arcBonus();
    pts[1] = {pts[0].x + (pts[1].x - pts[0].x) * arc, pts[0].y + (pts[1].y - pts[0].y) * arc,
              pts[0].z + (pts[1].z - pts[0].z) * arc};
    bladeNow_ = {pts[0], pts[1], 0.0f};
    bladeValid_ = true;
    if (!had || deltaTime <= 0.0f) return;
    Vector3 vel = {(bladeNow_.tip.x - bladeWas_.tip.x) / deltaTime, (bladeNow_.tip.y - bladeWas_.tip.y) / deltaTime,
                   (bladeNow_.tip.z - bladeWas_.tip.z) / deltaTime};
    float jump = (bladeNow_.base.x - bladeWas_.base.x) * (bladeNow_.base.x - bladeWas_.base.x) +
                 (bladeNow_.base.z - bladeWas_.base.z) * (bladeNow_.base.z - bladeWas_.base.z);
    if (jump > 25.0f) return;   // a teleport, not a sweep
    bladeVelocity_ = vel;
    // Only the fast part of a swing, not the wind-up.
    if (currentMove_ >= 0 && !st.oneShot.empty() && gsTrailOn() && vel.x * vel.x + vel.y * vel.y + vel.z * vel.z > 16.0f)
        strikeAlongBlade(bladeWas_, bladeNow_);
}

// The left hand's blade (twin blades): the same trace from LeftHand.
void Simulation::traceBladeLeft(float deltaTime) {
    bladeWasL_ = bladeNowL_;
    bool had = bladeValidL_;
    bladeValidL_ = false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    WeaponType held = heldWeaponType();
    float reach = leftBladeLength();
    if (!skel || !player_ || creatorMode_ || story_.unarmed() || reach <= 0.0f ||
        (held != WeaponType::ONE_HANDED && held != WeaponType::TWO_HANDED)) return;
    if (styled() && (gsSheathed_ || gsDropped_)) return;
    const CharacterAnimState& st = playerAnim_;
    const std::string& clip = st.oneShot.empty() ? st.clip : st.oneShot;
    float time = poseTimeOf(skel, st);
    float fadeWeight = fadeWeightOf(st);
    static thread_local std::vector<float> skin, joints;
    skel->poseSkinMatrices(clip, time, st.fadeClip, st.fadeTime, fadeWeight, skin, nullptr, &joints);
    float m[16];
    if (!heldMatrix(*skel, joints, &st, "LeftHand", m)) return;
    const Appearance& look = player_->getAppearance();
    float bodyScale = playerBodyScale();
    float mm[16];
    Utility::buildModelMatrix(mm, playerGroundedPos_, {0, playerYawDeg_, 0},
                              {bodyScale * look.build, bodyScale * look.height, bodyScale * look.build});
    Vector3 o = skel->normOrigin();
    float s = skel->normScale();
    Vector3 pts[2];
    for (int k = 0; k < 2; k++) {
        float y = reach * (k ? 1.0f : 0.25f);
        Vector3 raw = {m[4] * y + m[12], m[5] * y + m[13], m[6] * y + m[14]};
        Vector3 p = {(raw.x - o.x) * s, (raw.y - o.y) * s, (raw.z - o.z) * s};
        pts[k] = {mm[0] * p.x + mm[4] * p.y + mm[8] * p.z + mm[12],
                  mm[1] * p.x + mm[5] * p.y + mm[9] * p.z + mm[13],
                  mm[2] * p.x + mm[6] * p.y + mm[10] * p.z + mm[14]};
    }
    // The arc reaches further than the blade with Strength and Dexterity.
    float arc = 1.0f + player_->arcBonus();
    pts[1] = {pts[0].x + (pts[1].x - pts[0].x) * arc, pts[0].y + (pts[1].y - pts[0].y) * arc,
              pts[0].z + (pts[1].z - pts[0].z) * arc};
    bladeNowL_ = {pts[0], pts[1], 0.0f};
    bladeValidL_ = true;
    if (!had || deltaTime <= 0.0f) return;
    Vector3 vel = {(bladeNowL_.tip.x - bladeWasL_.tip.x) / deltaTime, (bladeNowL_.tip.y - bladeWasL_.tip.y) / deltaTime,
                   (bladeNowL_.tip.z - bladeWasL_.tip.z) / deltaTime};
    float jump = (bladeNowL_.base.x - bladeWasL_.base.x) * (bladeNowL_.base.x - bladeWasL_.base.x) +
                 (bladeNowL_.base.z - bladeWasL_.base.z) * (bladeNowL_.base.z - bladeWasL_.base.z);
    if (jump > 25.0f) return;   // a teleport, not a sweep
        // Only the fast part of a swing, not the wind-up.
    if (currentMove_ >= 0 && !st.oneShot.empty() && gsTrailOn() && vel.x * vel.x + vel.y * vel.y + vel.z * vel.z > 16.0f)
        strikeAlongBlade(bladeWasL_, bladeNowL_);
}

// --- Mining -------------------------------------------------------------
// A vein takes kVeinHits swings of the pick (ax_beard_chop: the blow lands
// about halfway through); the last one brings the ore out. Mining trains the
// Mining chain, which opens the harder seams and brings more out of each.
namespace {
    constexpr float kMineReach = 2.6f;       // metres from the vein's centre
    constexpr float kHerbReach = 2.2f;       // metres from a herb patch
    constexpr float kMineSwingTime = 1.10f;  // ax_beard_chop's length
    constexpr float kMineStrikeAt = 0.50f;   // the pick's head in the rock
    constexpr const char* kMineClip = "ax_beard_chop";
}

int Simulation::weaponSoundClass() const {
    if (axArmed()) return 3;
    if (mhArmed() || stfArmed()) return 2;
    if (dgArmed() || fstArmed() || chkArmed()) return 1;
    if (bowArmed()) return 4;
    return 0;
}

int Simulation::raceCry(MonsterRace race, bool dying) const {
    switch (race) {
        case MonsterRace::WOLF: case MonsterRace::WEREWOLF: return dying ? SFX_WOLF_YELP : SFX_WOLF_GROWL;
        case MonsterRace::KOBOLD: return SFX_KOBOLD;
        case MonsterRace::LIZARD_MEN: case MonsterRace::BOG_LIZARD: return SFX_LIZARD;
        case MonsterRace::ORC: case MonsterRace::FROST_TROLL: case MonsterRace::BOUDA: return SFX_ORC;
        case MonsterRace::BEAST_MEN: return dying ? SFX_ORC : SFX_BEAST;
        default: return dying ? -1 : SFX_ORC;
    }
}

// What the ground under a point sounds like: the gantry and the silo floors are
// metal, the depot's platform and the post's boards wood, dungeon halls and the
// silo room stone, the farm's paddocks stubble, the steppe grass, ravines dirt.
int Simulation::surfaceAt(float x, float z) const {
    if (inHall_) return SFX_STEP_STONE;
    int zone = storyBoundTo_ ? story_.zone() : -1;
    if (zone == StoryData::kSiloLine) {
        if (fabsf(x - Settlement::kSiloInside.x) < 14.0f && fabsf(z - Settlement::kSiloInside.z) < 14.0f) return SFX_STEP_METAL;
        if (playerPos_.y > groundHeight(x, z) + 1.2f) return SFX_STEP_METAL;   // up on the gantry
        if (fabsf(x + 38.0f) < 4.5f && fabsf(z + 1.0f) < 4.5f) return SFX_STEP_WOOD;   // the depot
        if (z < -16.0f && z > -26.0f && x > -24.0f && x < 40.0f) return SFX_STEP_DIRT;   // the silo row's track
        return SFX_STEP_STUBBLE;
    }
    if (Terrain::ravine(x, z) > 0.05f) return SFX_STEP_DIRT;
    return SFX_STEP_GRASS;
}

void Simulation::flashNotice(const std::string& line) {
    playSfx(SFX_ERROR);
    { std::lock_guard<std::mutex> l(mineNoticeMutex_); mineNotice_ = line; }
    hudFlash_.store(6);
    hudFlashTimer_.store(3.0f);
    aout << "NOTICE: " << line << std::endl;
}

void Simulation::updateMining(float deltaTime) {
    int zone = inHall_ ? StoryData::kDungeonHall : storyBoundTo_ ? story_.zone() : -1;
    const auto& vs = StoryData::veins(zone);
    // Strong Back (Novice 5): a vein takes one swing fewer.
    int hits = kVeinHits - (player_ && player_->miningPerk(0, 5) ? 1 : 0);
    if (veinsZone_ != zone || veins_.size() != vs.size()) {
        veins_.assign(vs.size(), VeinState{hits, 0.0f});
        veinsZone_ = zone;
        mining_ = -1;
    }
    for (auto& v : veins_) {
        if (v.hits <= 0 && (v.regrow -= deltaTime) <= 0.0f) v.hits = hits;
        if (v.hits > hits) v.hits = hits;   // the perk came while the vein was whole
    }

    // Something about to come at you: no digging.
    float ex = enemyPos_.x - playerPos_.x, ez = enemyPos_.z - playerPos_.z;
    bool threat = state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_ && ex * ex + ez * ez < 12.0f * 12.0f;
    bool busy = threat || playerDying_ || story_.inEncounter();
    int near = -1;
    float best = kMineReach * kMineReach;
    for (int i = 0; i < (int) vs.size(); i++) {
        if (veins_[i].hits <= 0) continue;
        float dx = vs[i].x - playerPos_.x, dz = vs[i].z - playerPos_.z;
        float d = dx * dx + dz * dz;
        if (d < best) { best = d; near = i; }
    }
    nearVein_.store(busy || mining_ >= 0 ? -1 : near);
    if (mineRequest_.exchange(false) && !busy && near >= 0 && mining_ < 0) startMining(near);
    if (mining_ < 0) return;

    // Walking off, a fight, or another move ends it.
    float mx = moveInputX_.load(), my = moveInputY_.load();
    bool moved = mx * mx + my * my > 0.09f;
    // (Between swings nothing plays; only a different move counts.)
    bool other = !playerAnim_.oneShot.empty() && playerAnim_.oneShot != kMineClip;
    if (busy || moved || other || mining_ >= (int) vs.size()) { mining_ = -1; return; }

    const OreVein& v = vs[mining_];
    playerYawDeg_ = turnToward(playerYawDeg_, yawDegFromDirection(v.x - playerPos_.x, v.z - playerPos_.z), 360.0f * deltaTime);
    mineSwing_ += deltaTime;
    if (!mineStruck_ && mineSwing_ >= kMineStrikeAt) { mineStruck_ = true; mineStrike(); }
    if (mineSwing_ >= kMineSwingTime) {
        if (mining_ >= 0 && veins_[mining_].hits > 0) {
            triggerOneShot(playerAnim_, currentPlayerSkeletal(), kMineClip);
            mineSwing_ = 0.0f;
            mineStruck_ = false;
        } else mining_ = -1;
    }
}

// Herb patches (StoryData::herbs): the nearest ready one in reach offers HARVEST; a gathered one grows back.
void Simulation::updateHerbs(float deltaTime) {
    int zone = inHall_ ? -1 : storyBoundTo_ ? story_.zone() : -1;
    const auto& hs = StoryData::herbs(zone);
    if (herbsZone_ != zone || herbs_.size() != hs.size()) { herbs_.assign(hs.size(), HerbState{}); herbsZone_ = zone; }
    for (int i = 0; i < (int) herbs_.size(); i++) {
        auto& h = herbs_[i];
        if (herbFromEarth(hs[i].kind)) { h.ready = !story_.hasFlag("herb:" + std::to_string(zone) + ":" + std::to_string(i)); continue; }   // once only
        if (!h.ready && (h.regrow -= deltaTime) <= 0.0f) h.ready = true;
    }
    float ex = enemyPos_.x - playerPos_.x, ez = enemyPos_.z - playerPos_.z;
    bool threat = state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_ && ex * ex + ez * ez < 12.0f * 12.0f;
    bool busy = threat || playerDying_ || story_.inEncounter() || mining_ >= 0;
    int near = -1;
    float best = kHerbReach * kHerbReach;
    for (int i = 0; i < (int) hs.size(); i++) {
        if (!herbs_[i].ready) continue;
        float dx = hs[i].x - playerPos_.x, dz = hs[i].z - playerPos_.z, d = dx * dx + dz * dz;
        if (d < best) { best = d; near = i; }
    }
    nearHerb_.store(busy ? -1 : near);
    int want = gatherRequest_.exchange(-1);
    if (want >= 0 && !busy && want == near) gatherHerb(want);
}

void Simulation::gatherHerb(int patch) {
    const auto& hs = StoryData::herbs(herbsZone_);
    if (!player_ || patch < 0 || patch >= (int) hs.size() || !herbs_[patch].ready) return;
    const HerbPatch& p = hs[patch];
    int need = herbNeeded(p.kind);
    if (player_->herbalismLevel() < need) {
        flashNotice("You don't know how to take " + std::string(herbName(p.kind)) + " cleanly yet: it needs Herbalism " + std::to_string(need));
        return;
    }
    using namespace UtilityPerks;
    const Set& pk = player_->perks();
    int levelBefore = player_->herbalismLevel();
    player_->practise(HERBALISM, 120.0f * (1.0f + 0.5f * (float) need));   // a sweep of the Den's sage and bloodroot: about Herbalism 3
    int lv = player_->herbalismLevel();
    const bool earth = herbFromEarth(p.kind);
    int count = earth ? 3 : 2 + lv / 5 + pk.herbExtra();   // Earth's: three, once (Gran's cauldron)
    player_->addHerb((int) p.kind, count);
    std::string got = "+" + std::to_string(count) + " " + herbName(p.kind);
    // Rare Find: now and then a herb of the next kind up.
    if (!earth && pk.has(HRB_RARE_FIND) && p.kind != HerbKind::HEARTGLOW && rand() % 8 == 0) {
        HerbKind up = (HerbKind) ((int) p.kind + 1);
        player_->addHerb((int) up, 1);
        got += ", 1 " + std::string(herbName(up));
    }
    herbs_[patch].ready = false;
    herbs_[patch].regrow = kHerbRegrow * pk.herbRegrow();
    if (earth) story_.setFlag("herb:" + std::to_string(herbsZone_) + ":" + std::to_string(patch));
    player_->addOverallExperience(6.0f + 4.0f * (float) need);
    if (lv > levelBefore) {
        got += "  \xC2\xB7  Herbalism " + std::to_string(lv);
        for (HerbKind k : {HerbKind::IRONBARK, HerbKind::WINDWHISTLE, HerbKind::HEARTGLOW})
            if (levelBefore < herbNeeded(k) && lv >= herbNeeded(k)) got += std::string(": you can take ") + herbName(k);
    }
    float y = groundHeight(p.x, p.z);
    for (int i = 0; i < 6; i++)
        fx({FxEvent::DUST, {p.x, y + 0.3f, p.z}, {(rand() % 100 - 50) / 50.0f, 1.0f + (rand() % 100) / 60.0f, (rand() % 100 - 50) / 50.0f}});
    playSfxAt(SFX_HARVEST, {p.x, 0.0f, p.z});
    flashNotice(got);
    story_.onGather(kHerbQuestBase + (int) p.kind, count);
    requestAutosave();
    aout << "HERB: " << got << " (Herbalism " << lv << ")" << std::endl;
}

void Simulation::startMining(int vein) {
    const auto& vs = StoryData::veins(veinsZone_);
    if (vein < 0 || vein >= (int) vs.size() || !player_) return;
    OreKind kind = vs[vein].kind;
    if (storyBoundTo_ && !debugPick_ && !story_.questTaken("s_ore")) {
        flashNotice("You need a pick. The Collar-Smith has one");
        return;
    }
    int need = oreMiningNeeded(kind);
    if (player_->miningLevel() < need) {
        flashNotice("Too hard for you yet: " + std::string(oreName(kind)) + " needs Mining " + std::to_string(need));
        return;
    }
    mining_ = vein;
    mineSwing_ = 0.0f;
    mineStruck_ = false;
    triggerOneShot(playerAnim_, currentPlayerSkeletal(), kMineClip);
    aout << "MINE: start vein " << vein << " (" << oreName(kind) << ")" << std::endl;
}

void Simulation::mineStrike() {
    const auto& vs = StoryData::veins(veinsZone_);
    if (mining_ < 0 || mining_ >= (int) vs.size()) return;
    const OreVein& v = vs[mining_];
    VeinState& st = veins_[mining_];
    if (st.hits <= 0) return;
    st.hits--;
    // Chips and dust off the face toward you.
    float y = groundHeight(v.x, v.z);
    float dx = playerPos_.x - v.x, dz = playerPos_.z - v.z, d = std::max(0.01f, sqrtf(dx * dx + dz * dz));
    Vector3 face = {v.x + dx / d * 0.7f, y + 0.6f, v.z + dz / d * 0.7f};
    for (int i = 0; i < 6; i++)
        fx({FxEvent::DUST, face, {dx / d * 1.5f + (rand() % 100 - 50) / 40.0f, 1.0f + (rand() % 100) / 50.0f,
                                  dz / d * 1.5f + (rand() % 100 - 50) / 40.0f}});
    playSfxAt(SFX_PICK, {v.x, 0.0f, v.z});
    int levelBefore = player_->miningLevel();
    player_->addSkillExperience("Mining", 40.0f * (player_->perks().has(UtilityPerks::MINE_SURE_FOOTING) ? 1.2f : 1.0f));
    if (st.hits > 0) return;
    using namespace UtilityPerks;
    const Set& mp = player_->perks();

    // Worked out: what it gives grows with the skill, and the rank's perks add to it
    // (docs/UTILITY_SKILLS.md): Quick Hands (Journeyman 10) brings it back a third sooner,
    // Clean Cut (Apprentice 10) +1 ore, Deep Seam (Master 5) +2 more.
    // The later ranks (UtilityPerks.h): Tireless and Endless Seam bring it back sooner still,
    // Rich Seam and Pure Ore add ore, Mother Lode doubles 1 in 20, Gem Eye lifts stones a grade.
    st.regrow = kVeinRegrow * (player_->miningPerk(2, 10) ? 0.67f : 1.0f) * mp.mineRegrow();
    int lv = player_->miningLevel();
    int extra = (player_->miningPerk(1, 10) ? 1 : 0) + (player_->miningPerk(3, 5) ? 2 : 0) + mp.mineExtraOre();
    bool lode = mp.has(MINE_MOTHER_LODE) && rand() % 20 == 0;
    auto gem = [&](ManaStoneRank r) { return mp.has(MINE_GEM_EYE) && r < ManaStoneRank::LEGENDARY ? (ManaStoneRank) ((int) r + 1) : r; };
    player_->boardEvent(Board::Task::ORE);
    float roll = (rand() % 1000) / 1000.0f;
    int count = 0;
    std::string got;
    switch (v.kind) {
        case OreKind::IRON:
            count = (2 + lv / 4 + extra) * (lode ? 2 : 1);
            player_->addMetal(MetalType::IRON, count);
            got = "+" + std::to_string(count) + " iron ore";
            // Eye for Coal (Apprentice 5): iron veins give coal too.
            if (player_->miningPerk(1, 5)) { int coal = 2 + lv / 10; player_->addMetal(MetalType::COAL, coal); got += ", +" + std::to_string(coal) + " coal"; }
            break;
        case OreKind::STEEL:
            count = (1 + lv / 6 + extra) * (lode ? 2 : 1);
            player_->addMetal(MetalType::STEEL, count);
            got = "+" + std::to_string(count) + " steel ore";
            break;
        case OreKind::MANA: {
            count = (1 + (roll < 0.04f * lv ? 1 : 0)) * (lode ? 2 : 1);
            bool fine = (rand() % 1000) / 1000.0f < std::min(0.5f, 0.05f * lv);
            ManaStoneRank r = gem(fine ? ManaStoneRank::UNCOMMON : ManaStoneRank::COMMON);
            player_->grantManaStone(r, count);
            got = "+" + std::to_string(count) + (r == ManaStoneRank::COMMON ? " common" : r == ManaStoneRank::UNCOMMON ? " uncommon" : " rare") + (count > 1 ? " mana stones" : " mana stone");
            break;
        }
        default: break;
    }
    // A stone in the ore now and then, more often for a practised eye; Lucky Strike (Journeyman 15) adds 1 in 10.
    // Legend of the Deep: every vein.
    if (v.kind != OreKind::MANA && (mp.has(MINE_LEGEND) || roll < std::min(0.3f, 0.03f * lv) + (player_->miningPerk(2, 15) ? 0.1f : 0.0f))) {
        player_->grantManaStone(gem(ManaStoneRank::COMMON), 1);
        got += ", a mana stone";
    }
    if (mp.has(MINE_HEARTSTONE) && rand() % 50 == 0) { player_->grantManaStone(ManaStoneRank::LEGENDARY, 1); got += ", a Legendary stone!"; }
    if (lode) got += "  ·  Mother lode!";
    // Second Seam: 1 in 5 veins can be worked again straight away.
    if (mp.has(MINE_SECOND_SEAM) && rand() % 5 == 0) { st.hits = kVeinHits; st.regrow = 0.0f; got += "  ·  The seam runs on"; }
    player_->addOverallExperience(8.0f);
    if (lv > levelBefore) {
        got += "  ·  Mining " + std::to_string(lv);
        for (OreKind k : {OreKind::STEEL, OreKind::MANA})
            if (levelBefore < oreMiningNeeded(k) && lv >= oreMiningNeeded(k)) got += std::string(": you can work ") + oreName(k);
    }
    fx({FxEvent::LOOT_STONE, {v.x, y + 1.0f, v.z}, {0.0f, 2.5f, 0.0f}});
    playSfx(SFX_COIN);
    flashNotice(got);
    story_.onGather((int) v.kind, count);
    requestAutosave();
    aout << "MINE: " << got << " (Mining " << lv << ")" << std::endl;
}
