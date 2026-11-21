#ifndef RIFTS_MATERIALS_H
#define RIFTS_MATERIALS_H

#include <string>
#include "GameEnums.h"

struct MetalProperties {
    std::string name;
    float baseDefense;
    float baseDamage;
    float uniquenessBonus;
};

class Materials {
public:
    static MetalProperties getProperties(MetalType type) {
        switch (type) {
            case MetalType::IRON:       return {"Iron", 10.0f, 10.0f, 0.05f};
            case MetalType::STEEL:      return {"Steel", 25.0f, 25.0f, 0.10f};
            case MetalType::ORICHALCUM: return {"Orichalcum", 60.0f, 60.0f, 0.30f};
            case MetalType::TITANIUM:   return {"Titanium", 150.0f, 150.0f, 0.50f};
            case MetalType::ADAMANTIUM: return {"Adamantium", 400.0f, 400.0f, 0.80f};
            case MetalType::MITHRIL:    return {"Mithril", 1000.0f, 1000.0f, 0.95f};   // placeholder numbers
            default:                    return {"None", 0, 0, 0};
        }
    }
};

#endif //RIFTS_MATERIALS_H
