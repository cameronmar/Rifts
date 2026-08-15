#ifndef RIFTS_SKILL_H
#define RIFTS_SKILL_H

#include <string>
#include <cmath>
#include "AndroidOut.h"

class Skill {
public:
    Skill(std::string name, int masteryLimit = 10)
        : name_(std::move(name)), level_(1), experience_(0.0f), points_(0), masteryLimit_(masteryLimit) {}

    void addExperience(float amount) {
        experience_ += amount;
        float xpToNextLevel = getXPToNextLevel();

        while (experience_ >= xpToNextLevel) {
            experience_ -= xpToNextLevel;
            level_++;
            xpToNextLevel = getXPToNextLevel();
        }
    }

    // Manual point investment
    bool spendPoint() {
        if (points_ < masteryLimit_) {
            points_++;
            return true;
        }
        return false;
    }

    bool isMastered() const {
        return points_ >= masteryLimit_;
    }

    float getXPToNextLevel() const {
        return 100.0f * std::pow(1.2f, (float)(level_ - 1));
    }

    const std::string& getName() const { return name_; }
    int getLevel() const { return level_; }
    int getPoints() const { return points_; }
    int getMasteryLimit() const { return masteryLimit_; }

private:
    std::string name_;
    int level_;
    float experience_;
    int points_;
    int masteryLimit_;
};

#endif //RIFTS_SKILL_H
