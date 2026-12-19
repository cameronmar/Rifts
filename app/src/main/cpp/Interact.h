#ifndef RIFTS_INTERACT_H
#define RIFTS_INTERACT_H

// One button (docs/PROLOGUE_LAYOUT.md section 3, GAMEPLAY_UPGRADE_1 step 1):
// the attack button is Attack whenever a hostile is close or a fight is on;
// otherwise the closest thing in reach in front of the player turns it into
// Talk / Open / Mine / Harvest / Use / Build. Everything that can be used
// feeds a Candidate into pick(); the Renderer gathers them each frame
// (Renderer::updateInteract) and the HUD reads the winner.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace Interact {

// The order is the JNI contract with MainActivity.kt (ActionKind there).
enum class Kind : int { NONE = 0, TALK, OPEN, MINE, HARVEST, USE, BUILD, SEARCH, READ, LOOT };

inline const char* label(Kind k) {
    switch (k) {
        case Kind::TALK: return "TALK";
        case Kind::OPEN: return "OPEN";
        case Kind::MINE: return "MINE";
        case Kind::HARVEST: return "HARVEST";
        case Kind::USE: return "USE";
        case Kind::BUILD: return "BUILD";
        case Kind::SEARCH: return "SEARCH";
        case Kind::READ: return "READ";
        case Kind::LOOT: return "LOOT";
        default: return "ATK";
    }
}

// Where the sources come from (the id's meaning): an NPC (campNearbyNpc's
// numbering), a vein (StoryData::veins index), a town plot (BuildingType), a
// world object (Interactables.h index).
enum class Source : int { NONE = 0, NPC, VEIN, PLOT, OBJECT, PILE, HERB, BREW, CAULDRON };   // PILE: an ash pile's serial; HERB: a herb patch

struct Candidate {
    Kind kind = Kind::NONE;
    Source source = Source::NONE;
    int id = -1;
    float x = 0, z = 0;
    float reach = 2.5f;      // metres from its centre (a body's radius is in it)
    bool area = false;       // a place you stand in (a town plot): no cone, lowest priority
    std::string name;        // shown above it ("Sgt. Rewi", "Ammo locker")
    bool wanted = false;     // someone with a mark over their head: before anything else in reach, whichever way you face
};

struct Target {
    Kind kind = Kind::NONE;
    Source source = Source::NONE;
    int id = -1;
    float x = 0, z = 0;
    std::string name;
    bool operator==(const Target& o) const { return kind == o.kind && source == o.source && id == o.id; }
};

constexpr float kHostileRange = 8.0f;     // a living enemy this close: the button is Attack
constexpr float kConeHalfDeg = 30.0f;     // the ~60 degree cone in front
constexpr float kAnyAngleRange = 0.9f;    // right up against it, facing doesn't matter

// The closest candidate in reach inside the cone in front of the player
// (yawDeg: atan2(dx, dz) in degrees, SimShared's convention). The current
// target is kept a little past its reach and cone, so the button doesn't
// flicker on the edge. Area candidates only win when nothing else is in reach.
inline Target pick(const std::vector<Candidate>& cands, float px, float pz, float yawDeg, const Target& current) {
    const float yaw = yawDeg * 3.14159265f / 180.0f;
    const float fx = sinf(yaw), fz = cosf(yaw);
    const Candidate* best = nullptr;
    float bestD = 1e9f;
    const Candidate* bestArea = nullptr;
    float bestAreaD = 1e9f;
    for (const Candidate& c : cands) {
        float dx = c.x - px, dz = c.z - pz;
        float d = sqrtf(dx * dx + dz * dz);
        bool held = current.source == c.source && current.id == c.id && current.kind == c.kind;
        float reach = c.reach + (held ? 0.4f : 0.0f);
        if (d > reach) continue;
        if (c.area) {
            if (d < bestAreaD) { bestAreaD = d; bestArea = &c; }
            continue;
        }
        // Right up against it (within most of its reach), facing doesn't matter.
        if (!c.wanted && d > std::max(kAnyAngleRange, c.reach * 0.75f)) {
            float cosA = (dx * fx + dz * fz) / d;
            float half = (kConeHalfDeg + (held ? 12.0f : 0.0f)) * 3.14159265f / 180.0f;
            if (cosA < cosf(half)) continue;
        }
        float score = d - (held ? 0.3f : 0.0f) - (c.wanted ? 10.0f : 0.0f);   // the current one wins a near tie
        if (score < bestD) { bestD = score; best = &c; }
    }
    if (!best) best = bestArea;
    Target t;
    if (!best) return t;
    t.kind = best->kind;
    t.source = best->source;
    t.id = best->id;
    t.x = best->x;
    t.z = best->z;
    t.name = best->name;
    return t;
}

}  // namespace Interact

#endif  // RIFTS_INTERACT_H
