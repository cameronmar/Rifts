#ifndef RIFTS_MAPSYSTEM_H
#define RIFTS_MAPSYSTEM_H

#include <vector>
#include <string>
#include "Transform.h"

enum class MapPointType { PLAYER, ENEMY, ALLY, BOSS, SECRET, PORTAL };

struct MapPoint {
    Vector3 pos;
    MapPointType type;
    bool discovered = false;
};

class MapSystem {
public:
    static const int GRID_SIZE = 50;
    bool fogOfWar[GRID_SIZE][GRID_SIZE]; // false = hidden, true = explored

    MapSystem() {
        resetFog();
    }

    void resetFog() {
        for (int i = 0; i < GRID_SIZE; ++i)
            for (int j = 0; j < GRID_SIZE; ++j)
                fogOfWar[i][j] = false;
    }

    void revealAll() {
        for (int i = 0; i < GRID_SIZE; ++i)
            for (int j = 0; j < GRID_SIZE; ++j)
                fogOfWar[i][j] = true;
    }

    void updateFog(Vector3 playerPos) {
        // Map world coordinates to grid coordinates
        int gx = (int)((playerPos.x + 25.0f));
        int gz = (int)((playerPos.z + 25.0f));

        for (int x = gx - 3; x <= gx + 3; ++x) {
            for (int z = gz - 3; z <= gz + 3; ++z) {
                if (x >= 0 && x < GRID_SIZE && z >= 0 && z < GRID_SIZE) {
                    fogOfWar[x][z] = true;
                }
            }
        }
    }

    bool isExplored(float x, float z) {
        int gx = (int)(x + 25.0f);
        int gz = (int)(z + 25.0f);
        if (gx >= 0 && gx < GRID_SIZE && gz >= 0 && gz < GRID_SIZE) {
            return fogOfWar[gx][gz];
        }
        return false;
    }
};

#endif //RIFTS_MAPSYSTEM_H
