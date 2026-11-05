#ifndef RIFTS_MAPSYSTEM_H
#define RIFTS_MAPSYSTEM_H

#include <algorithm>
#include <cstdint>
#include <map>
#include <mutex>
#include <vector>
#include <string>
#include "Transform.h"

enum class MapPointType { PLAYER, ENEMY, ALLY, BOSS, SECRET, PORTAL };

struct MapPoint {
    Vector3 pos;
    MapPointType type;
    bool discovered = false;
};

// What you've seen of each zone: a GRID_SIZE^2 grid over the zone's whole
// map (+-halfExtent, the minimap's ground), cleared in a circle round you as
// you walk. Each zone keeps its own. Written on the render thread, read by
// the minimap (UI thread), so every call locks.
class MapSystem {
public:
    static const int GRID_SIZE = 64;
    static constexpr float kRevealRadius = 28.0f;   // metres seen round you

    // The zone you're in and its map's half extent (Terrain::meshHalfExtent()).
    void setZone(int zone, float halfExtent) {
        std::lock_guard<std::mutex> l(mutex_);
        zone_ = zone;
        half_[zone] = halfExtent;
        grid(zone);
    }

    void resetFog() {
        std::lock_guard<std::mutex> l(mutex_);
        fog_.clear();
    }

    // A bought map: the whole of the zone you're in.
    void revealAll() {
        std::lock_guard<std::mutex> l(mutex_);
        auto& g = grid(zone_);
        std::fill(g.begin(), g.end(), (uint8_t) 1);
    }

    void updateFog(Vector3 playerPos) {
        std::lock_guard<std::mutex> l(mutex_);
        float h = halfLocked();
        if (h <= 0.0f) return;
        auto& g = grid(zone_);
        float cell = 2.0f * h / GRID_SIZE;
        int cx = (int) ((playerPos.x + h) / cell), cz = (int) ((playerPos.z + h) / cell);
        int r = (int) (kRevealRadius / cell) + 1;
        float r2 = (kRevealRadius / cell) * (kRevealRadius / cell);
        for (int x = cx - r; x <= cx + r; ++x)
            for (int z = cz - r; z <= cz + r; ++z)
                if (x >= 0 && x < GRID_SIZE && z >= 0 && z < GRID_SIZE &&
                    (float) ((x - cx) * (x - cx) + (z - cz) * (z - cz)) <= r2)
                    g[x * GRID_SIZE + z] = 1;
    }

    bool isExplored(float x, float z) {
        std::lock_guard<std::mutex> l(mutex_);
        float h = halfLocked();
        if (h <= 0.0f) return false;
        float cell = 2.0f * h / GRID_SIZE;
        int gx = (int) ((x + h) / cell), gz = (int) ((z + h) / cell);
        if (gx < 0 || gx >= GRID_SIZE || gz < 0 || gz >= GRID_SIZE) return false;
        return grid(zone_)[gx * GRID_SIZE + gz] != 0;
    }

    // The zone you're in: index x * GRID_SIZE + z, 1 = seen.
    std::vector<uint8_t> currentFog() {
        std::lock_guard<std::mutex> l(mutex_);
        return grid(zone_);
    }

private:
    std::vector<uint8_t>& grid(int zone) {
        auto& g = fog_[zone];
        if (g.empty()) g.assign(GRID_SIZE * GRID_SIZE, 0);
        return g;
    }
    float halfLocked() const { auto it = half_.find(zone_); return it == half_.end() ? 0.0f : it->second; }

    inline static std::mutex mutex_;   // static: a Character (holding this) stays copyable
    int zone_ = 0;
    std::map<int, std::vector<uint8_t>> fog_;
    std::map<int, float> half_;
};

#endif //RIFTS_MAPSYSTEM_H
