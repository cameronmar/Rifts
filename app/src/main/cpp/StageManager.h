#ifndef RIFTS_STAGEMANAGER_H
#define RIFTS_STAGEMANAGER_H

#include <string>
#include <vector>
#include "Monster.h"

enum class StageType {
    ORC_FOREST,
    ELF_CITADEL,
    DEMON_CAVE,
    RIFT_EDGE
};

struct Stage {
    std::string name;
    StageType type;
    int baseWaveDifficulty;
};

class StageManager {
public:
    static Stage getStage(int stageIndex) {
        switch (stageIndex) {
            case 1: return {"Orc Forest", StageType::ORC_FOREST, 1};
            case 2: return {"Elf Citadel", StageType::ELF_CITADEL, 5};
            case 3: return {"Demon Cave", StageType::DEMON_CAVE, 10};
            case 4: return {"The Rift Edge", StageType::RIFT_EDGE, 20};
            default: return {"Unknown Stage", StageType::ORC_FOREST, 0};
        }
    }
};

#endif //RIFTS_STAGEMANAGER_H
