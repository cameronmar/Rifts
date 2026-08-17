#ifndef RIFTS_MANAGEMENTSYSTEM_H
#define RIFTS_MANAGEMENTSYSTEM_H

#include <map>
#include <string>
#include <vector>
#include "GameEnums.h"

enum class MilitaryRank {
    CORPORAL, SERGEANT, LIEUTENANT, CAPTAIN, MAJOR, COLONEL, GENERAL
};

struct Mission {
    std::string name;
    int durationHours;
    int requiredRank;
    float successChance;
    int componentReward;
};

struct NPCUnit {
    std::string name;
    int level;
    float power;
};

class ManagementSystem {
public:
    struct Mine {
        bool liberated = false;
        int activeMiners = 0;
        float productionRate = 1.0f; // Units per hour per miner
    };

    static std::string getRankName(MilitaryRank rank) {
        switch (rank) {
            case MilitaryRank::CORPORAL: return "Corporal";
            case MilitaryRank::SERGEANT: return "Sergeant";
            case MilitaryRank::LIEUTENANT: return "Lieutenant";
            case MilitaryRank::CAPTAIN: return "Captain";
            case MilitaryRank::MAJOR: return "Major";
            case MilitaryRank::COLONEL: return "Colonel";
            case MilitaryRank::GENERAL: return "General";
            default: return "Recruit";
        }
    }

    static std::vector<Mission> getAvailableMissions() {
        return {
            {"Clear Goblin Outpost", 1, 0, 0.9f, 5},
            {"Scout Dragon Rift", 4, 2, 0.75f, 20},
            {"Assault Demon Spire", 12, 5, 0.5f, 100}
        };
    }

    static float getSalary(MilitaryRank rank) {
        return (1 + (int)rank) * 100.0f; // Gold per hour
    }

    static float getShopDiscount(MilitaryRank rank) {
        return (int)rank * 0.05f; // 5% per rank, up to 30% for General
    }
};

#endif //RIFTS_MANAGEMENTSYSTEM_H
