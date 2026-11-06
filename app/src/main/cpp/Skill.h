#ifndef RIFTS_SKILL_H
#define RIFTS_SKILL_H

#include <string>
#include <algorithm>
#include "AndroidOut.h"

// A single skill's progress. level_ is the one source of truth for "how far
// invested is this skill" - there used to be a second, separate points_
// counter driven by manual investment (spendPoint()) while level_/experience_
// auto-advanced from usage XP on their own, which meant a skill's usage XP
// and its actual game-effect strength (Shield block, Appraisal, etc., which
// read getPoints()) could silently drift apart. Collapsed to one counter:
// experience_ still accumulates from usage (addExperience()), but only
// levelUp() (a spent skill point) actually advances level_ - and it never
// touches experience_, so the XP bar keeps tracking real progress across a
// level-up instead of resetting.
class Skill {
public:
    Skill(std::string name, int masteryLimit = 10)
        : name_(std::move(name)), level_(1), experience_(0.0f), masteryLimit_(masteryLimit) {}

    // Usage XP: a full bar levels the skill and the rest carries on. Once the
    // skill is mastered nothing more fits - what's left is returned, and the
    // character banks it as free XP for other skills.
    float addExperience(float amount) {
        if (amount <= 0.0f) return 0.0f;
        if (level_ >= masteryLimit_) return amount;
        experience_ += amount;
        while (level_ < masteryLimit_ && experience_ >= getXPToNextLevel()) {
            experience_ -= getXPToNextLevel();
            level_++;
        }
        if (level_ >= masteryLimit_) { float rest = experience_; experience_ = 0.0f; return rest; }
        return 0.0f;
    }
    void setExperience(float e) { experience_ = std::max(0.0f, e); }

    // Advances level_ by one, from a spent skill point. Caller is responsible
    // for any prerequisite check (see SkillTreeData.h) - a bare Skill has no
    // knowledge of sibling skills to check that itself.
    bool levelUp() {
        if (level_ < masteryLimit_) {
            level_++;
            return true;
        }
        return false;
    }

    bool isMastered() const { return level_ >= masteryLimit_; }

    // Tiered XP curve: the cost per level rises in five 20-level bands
    // (Novice/Apprentice/Adept/Master/Grandmaster), extending the original
    // "x5 to level 5, x10 to level 10, x20 to level 20" 3-band/20-level-cap
    // idea out to the current 100-level tier system. Retune kBaseXP or the
    // band multipliers here if the curve feels off in practice.
    float getXPToNextLevel() const {
        constexpr float kBaseXP = 100.0f;
        float tierMultiplier;
        if (level_ < 20) tierMultiplier = 5.0f;
        else if (level_ < 40) tierMultiplier = 10.0f;
        else if (level_ < 60) tierMultiplier = 15.0f;
        else if (level_ < 80) tierMultiplier = 20.0f;
        else tierMultiplier = 25.0f;
        return kBaseXP * tierMultiplier;
    }

    // 0-1 fill fraction for a UI progress bar.
    float getXPProgress() const {
        if (isMastered()) return 1.0f;
        float need = getXPToNextLevel();
        return need > 0.0f ? std::min(1.0f, experience_ / need) : 1.0f;
    }

    const std::string& getName() const { return name_; }
    int getLevel() const { return level_; }
    int getMasteryLimit() const { return masteryLimit_; }
    float getExperience() const { return experience_; }

    // Directly sets level_ (bypassing levelUp()'s per-call increment) without
    // touching experience_ - used for save/load restore and for granting a
    // combination-element skill's initial head-start level on unlock (see
    // SkillTreeData.h). Clamped to the mastery cap like levelUp().
    void setLevel(int level) { level_ = std::max(1, std::min(level, masteryLimit_)); }

private:
    std::string name_;
    int level_;
    float experience_;
    int masteryLimit_;
};

#endif //RIFTS_SKILL_H
