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
    int respect = 0; // Paragon
    int fear = 0;    // Renegade
    int apatheticPoints = 0;

    void addChoice(ResponseType type) {
        if (type == ResponseType::FRIENDLY) {
            respect += 10;
            fear = std::max(0, fear - 5);
        } else if (type == ResponseType::AGGRESSIVE) {
            fear += 10;
            respect = std::max(0, respect - 5);
        } else if (type == ResponseType::APATHETIC) {
            apatheticPoints += 5;
        } else if (type == ResponseType::COMMANDING) {
            respect += 5;
            fear += 5;
        }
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
