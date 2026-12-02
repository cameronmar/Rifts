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
    void setZone(int zone, float halfExtent, float centreX = 0.0f) {
        std::lock_guard<std::mutex> l(mutex_);
        zone_ = zone;
        half_[zone] = halfExtent;
        centre_[zone] = centreX;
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

    // radiusMult: Cartographer's Surveyor and Long Sight. Returns the cells newly seen (Cartographer's practice).
    int updateFog(Vector3 playerPos, float radiusMult = 1.0f) {
        std::lock_guard<std::mutex> l(mutex_);
        float h = halfLocked();
        if (h <= 0.0f) return 0;
        auto& g = grid(zone_);
        float cell = 2.0f * h / GRID_SIZE;
        int cx = (int) ((playerPos.x - centreLocked() + h) / cell), cz = (int) ((playerPos.z + h) / cell);
        float reach = kRevealRadius * radiusMult;
        int r = (int) (reach / cell) + 1;
        float r2 = (reach / cell) * (reach / cell);
        int fresh = 0;
        for (int x = cx - r; x <= cx + r; ++x)
            for (int z = cz - r; z <= cz + r; ++z)
                if (x >= 0 && x < GRID_SIZE && z >= 0 && z < GRID_SIZE &&
                    (float) ((x - cx) * (x - cx) + (z - cz) * (z - cz)) <= r2 && !g[x * GRID_SIZE + z]) {
                    g[x * GRID_SIZE + z] = 1;
                    fresh++;
                }
        return fresh;
    }

    bool isExplored(float x, float z) {
        std::lock_guard<std::mutex> l(mutex_);
        float h = halfLocked();
        if (h <= 0.0f) return false;
        float cell = 2.0f * h / GRID_SIZE;
        int gx = (int) ((x - centreLocked() + h) / cell), gz = (int) ((z + h) / cell);
        if (gx < 0 || gx >= GRID_SIZE || gz < 0 || gz >= GRID_SIZE) return false;
        return grid(zone_)[gx * GRID_SIZE + gz] != 0;
    }

    // The zone you're in: index x * GRID_SIZE + z, 1 = seen.
    std::vector<uint8_t> currentFog() {
        std::lock_guard<std::mutex> l(mutex_);
        return grid(zone_);
    }

    // Save: "zone:hex;zone:hex" (each grid packed 8 cells to a byte).
    std::string serialize() {
        std::lock_guard<std::mutex> l(mutex_);
        static const char* hx = "0123456789abcdef";
        std::string out;
        for (auto& [zone, g] : fog_) {
            if (std::none_of(g.begin(), g.end(), [](uint8_t c) { return c != 0; })) continue;
            if (!out.empty()) out += ";";
            out += std::to_string(zone) + ":";
            for (size_t i = 0; i < g.size(); i += 8) {
                int b = 0;
                for (int k = 0; k < 8 && i + k < g.size(); k++) if (g[i + k]) b |= 1 << k;
                out += hx[b >> 4]; out += hx[b & 15];
            }
        }
        return out;
    }
    void deserialize(const std::string& s) {
        std::lock_guard<std::mutex> l(mutex_);
        size_t at = 0;
        while (at < s.size()) {
            size_t end = s.find(';', at); if (end == std::string::npos) end = s.size();
            std::string part = s.substr(at, end - at);
            size_t colon = part.find(':');
            if (colon != std::string::npos) {
                int zone = std::atoi(part.c_str());
                auto& g = grid(zone);
                std::string hexs = part.substr(colon + 1);
                for (size_t j = 0; j + 1 < hexs.size() && j / 2 * 8 < g.size(); j += 2) {
                    int b = std::stoi(hexs.substr(j, 2), nullptr, 16);
                    for (int k = 0; k < 8 && j / 2 * 8 + k < g.size(); k++) g[j / 2 * 8 + k] = (b >> k) & 1;
                }
            }
            at = end + 1;
        }
    }

private:
    std::vector<uint8_t>& grid(int zone) {
        auto& g = fog_[zone];
        if (g.empty()) g.assign(GRID_SIZE * GRID_SIZE, 0);
        return g;
    }
    float centreLocked() const { auto it = centre_.find(zone_); return it == centre_.end() ? 0.0f : it->second; }
    float halfLocked() const { auto it = half_.find(zone_); return it == half_.end() ? 0.0f : it->second; }

    inline static std::mutex mutex_;   // static: a Character (holding this) stays copyable
    int zone_ = 0;
    std::map<int, std::vector<uint8_t>> fog_;
    std::map<int, float> half_, centre_;
};

#endif //RIFTS_MAPSYSTEM_H
