#ifndef RIFTS_GUILDSYSTEM_H
#define RIFTS_GUILDSYSTEM_H

#include <string>
#include <vector>
#include <map>
#include "Skill.h"

enum class GuildTitle {
    NONE, LEADER, VICE, RECRUITER, WARRIOR, ADMINISTRATOR
};

struct GuildTechNode {
    std::string name;
    int level = 0;
    int maxLevel = 10;
    int goldCostPerLevel = 1000;
};

class Guild {
public:
    std::string name;
    int level = 1;
    int experience = 0;
    int guildSizeLimit = 50;
    float weeklyRankBonus = 1.0f; // Boost from Battle Royale

    std::map<std::string, GuildTechNode> technology;
    std::map<std::string, GuildTechNode> managementTech;

    Guild(std::string guildName) : name(guildName) {
        initTech();
    }

    void initTech() {
        // Mirror skill tree techs
        technology["Offensive Magic"] = {"Offensive Magic Tech", 0, 10, 5000};
        technology["Defensive Magic"] = {"Defensive Magic Tech", 0, 10, 5000};
        technology["One-Handed"] = {"One-Handed Tech", 0, 10, 5000};
        // ... more techs ...

        // Management techs
        managementTech["Guild Capacity"] = {"Guild Size Expansion", 1, 20, 10000};
        managementTech["Passive Efficiency"] = {"Passive Income Optimization", 0, 10, 15000};
    }

    float getTechStatBonus(const std::string& techName) {
        if (technology.count(techName)) return technology[techName].level * 0.01f; // 1% per level
        return 0.0f;
    }

    float getPassiveIncomeMultiplier() {
        return 1.0f + (managementTech["Passive Efficiency"].level * 0.05f);
    }

    bool researchTech(const std::string& techName, int& playerGold) {
        if (technology.count(techName)) {
            auto& node = technology[techName];
            if (node.level < node.maxLevel && playerGold >= node.goldCostPerLevel) {
                playerGold -= node.goldCostPerLevel;
                node.level++;
                return true;
            }
        } else if (managementTech.count(techName)) {
            auto& node = managementTech[techName];
            if (node.level < node.maxLevel && playerGold >= node.goldCostPerLevel) {
                playerGold -= node.goldCostPerLevel;
                node.level++;
                return true;
            }
        }
        return false;
    }
};

struct GuildBuffs {
    float atkMult = 1.0f;
    float defMult = 1.0f;
    float intMult = 1.0f;
    float conMult = 1.0f;
    float passiveMult = 1.0f;
};

class GuildSystem {
public:
    static GuildBuffs getTitleBuffs(GuildTitle title) {
        GuildBuffs b;
        switch (title) {
            case GuildTitle::LEADER:
                b.atkMult = 1.05f; b.defMult = 1.05f; b.intMult = 1.05f; b.conMult = 1.05f;
                break;
            case GuildTitle::VICE:
                b.atkMult = 1.02f; b.defMult = 1.02f; b.intMult = 1.02f; b.conMult = 1.02f;
                break;
            case GuildTitle::WARRIOR:
                b.atkMult = 1.03f; b.defMult = 1.03f;
                break;
            case GuildTitle::RECRUITER:
                b.conMult = 1.03f; b.intMult = 1.03f;
                break;
            case GuildTitle::ADMINISTRATOR:
                b.passiveMult = 1.20f;
                break;
            default: break;
        }
        return b;
    }
};

#endif //RIFTS_GUILDSYSTEM_H
