#ifndef RIFTS_SPELLSYSTEM_H
#define RIFTS_SPELLSYSTEM_H

#include <string>
#include <vector>
#include "MagicSystem.h"

enum class SpellTier {
    BULLET,
    BOLT,
    SPIKES,
    SPEARS,
    WAVE,
    NOVA,
    ULTIMATE,
    WARD
};

struct Spell {
    std::string name;
    Element element;
    SpellTier tier;
    int level = 1; // Max 10
    // Wards raise Character::isWardActive_ instead of dealing damage - see
    // Renderer::handleSpell(). Kept as an explicit flag rather than inferring
    // from tier==WARD so any future non-elemental defensive spell can reuse
    // the same cast path.
    bool isWard = false;

    float getManaCost() const {
        switch (tier) {
            case SpellTier::BULLET: return 0.1f; // 10 bullets per mana
            case SpellTier::BOLT: return 0.2f;   // 5 bolts per mana
            case SpellTier::SPIKES: return 4.0f;
            case SpellTier::SPEARS: return 4.0f;
            case SpellTier::WAVE: return 10.0f;
            case SpellTier::NOVA: return 10.0f;
            case SpellTier::ULTIMATE: return 50.0f; // High cost for once-per-battle
            case SpellTier::WARD: return 5.0f;
            default: return 0;
        }
    }

    float getBaseDamage() const {
        float lvl = (float)level;
        switch (tier) {
            case SpellTier::BULLET: return 1.0f * lvl;
            case SpellTier::BOLT: return 20.0f + (2.0f * (lvl - 1)); // Scales 20 to 40
            case SpellTier::SPIKES: return 80.0f + (8.0f * (lvl - 1)); // Scales 80 to 160
            case SpellTier::SPEARS: return 80.0f + (8.0f * (lvl - 1));
            case SpellTier::WAVE: return 100.0f;
            case SpellTier::NOVA: return 100.0f;
            case SpellTier::ULTIMATE: return 300.0f;
            case SpellTier::WARD: return 0.0f; // Defensive - no damage
            default: return 0;
        }
    }

    float getDuration() const {
        if (tier != SpellTier::ULTIMATE) return 0;
        return 10.0f + (2.0f * (float)(level - 1));
    }
};

#endif //RIFTS_SPELLSYSTEM_H
