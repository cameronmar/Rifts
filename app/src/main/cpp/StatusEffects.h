#ifndef RIFTS_STATUSEFFECTS_H
#define RIFTS_STATUSEFFECTS_H

#include <vector>
#include <string>

enum class EffectType {
    BLEED,
    BURN,
    WARD,
    NONE
};

struct StatusEffect {
    EffectType type;
    float duration;
    float damagePerSecond;
    std::string name;
};

class StatusEffectManager {
public:
    void addEffect(EffectType type, float duration, float dps, std::string name) {
        effects_.push_back({type, duration, dps, name});
    }

    void update(float deltaTime) {
        for (auto it = effects_.begin(); it != effects_.end(); ) {
            it->duration -= deltaTime;
            if (it->duration <= 0) {
                it = effects_.erase(it);
            } else {
                ++it;
            }
        }
    }

    float getTotalDPS() const {
        float total = 0;
        for (const auto& e : effects_) total += e.damagePerSecond;
        return total;
    }

    void clear() { effects_.clear(); }   // Support's Cleanse

    bool hasEffect(EffectType type) const {
        for (const auto& e : effects_) if (e.type == type) return true;
        return false;
    }

private:
    std::vector<StatusEffect> effects_;
};

#endif //RIFTS_STATUSEFFECTS_H
