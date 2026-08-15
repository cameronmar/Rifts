#ifndef RIFTS_PERSONALITYSYSTEM_H
#define RIFTS_PERSONALITYSYSTEM_H

#include <string>
#include <map>

enum class ResponseType {
    FRIENDLY,
    AGGRESSIVE,
    APATHETIC,
    COMMANDING,
    NONE
};

struct PersonalityStats {
    int friendlyPoints = 0;
    int aggressivePoints = 0;
    int apatheticPoints = 0;
    int commandingPoints = 0;

    void addPoint(ResponseType type) {
        if (type == ResponseType::FRIENDLY) friendlyPoints++;
        else if (type == ResponseType::AGGRESSIVE) aggressivePoints++;
        else if (type == ResponseType::APATHETIC) apatheticPoints++;
        else if (type == ResponseType::COMMANDING) commandingPoints++;
    }
};

class ReputationManager {
public:
    ReputationManager() : globalReputation_(0) {}

    void addReputation(int amount) {
        globalReputation_ += amount;
    }

    int getReputation() const { return globalReputation_; }

    bool canUseCommanding() const {
        // Unlocked at 100 reputation
        return globalReputation_ >= 100;
    }

    std::string getStanding() const {
        if (globalReputation_ >= 1000) return "Hero of the Rifts";
        if (globalReputation_ >= 500) return "Renowned";
        if (globalReputation_ >= 100) return "Respected";
        if (globalReputation_ < 0) return "Infamous";
        return "Unknown";
    }

private:
    int globalReputation_;
};

#endif //RIFTS_PERSONALITYSYSTEM_H
