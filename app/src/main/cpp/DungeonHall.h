#ifndef RIFTS_DUNGEONHALL_H
#define RIFTS_DUNGEONHALL_H

// The dungeons' halls (docs/DUNGEON_HALLS.md, Cameron 22 Nov 2026: "ensure the dungeons are actually in a
// dungeon"). Every dungeon stage is fought underground: an entry room, three more rooms, then the boss's
// arena, joined by corridors, with ore in side alcoves. One layout; each dungeon has its own model
// (tools/dungeons/build_hall.py writes them from the same numbers - keep the two in step).
//
// Game metres relative to the hall's origin: x east, z south (the entrance is at the south end, the
// arena at the north). The floor is flat; while inside, the ground is the floor (Renderer::groundHeight).

#include <algorithm>
#include <cmath>
#include "StoryData.h"

namespace DungeonHall {

struct Rect { float x0, z0, x1, z1; };

// The walkable floor: rooms, corridors and the ore alcoves.
inline const Rect kFloor[] = {
    {-7.0f, 37.0f, 7.0f, 51.0f},     // R0, the way in
    {-2.0f, 29.0f, 2.0f, 37.0f},
    {-7.0f, 15.0f, 7.0f, 29.0f},     // R1
    {7.0f, 19.0f, 10.0f, 25.0f},     //   its ore alcove (east)
    {-2.0f, 7.0f, 2.0f, 15.0f},
    {-7.0f, -7.0f, 7.0f, 7.0f},      // R2
    {7.0f, -3.0f, 10.0f, 3.0f},      //   its ore alcove (east)
    {-2.0f, -15.0f, 2.0f, -7.0f},
    {-7.0f, -29.0f, 7.0f, -15.0f},   // R3
    {-10.0f, -25.0f, -7.0f, -19.0f}, //   its ore alcove (west)
    {-2.5f, -35.0f, 2.5f, -29.0f},
    {-11.0f, -57.0f, 11.0f, -35.0f}, // the boss's arena
};
constexpr int kFloorCount = sizeof(kFloor) / sizeof(kFloor[0]);

// How each piece opens into the rooms beside it: along z (a corridor, at both ends), or on its west or
// east side (an alcove). There it reaches on into the room for walking (collide), so no wall stands in
// the doorway.
enum class Opens { NONE, ENDS, WEST, EAST };
inline const Opens kOpens[] = {Opens::NONE, Opens::ENDS, Opens::NONE, Opens::WEST, Opens::ENDS, Opens::NONE,
                               Opens::WEST, Opens::ENDS, Opens::NONE, Opens::EAST, Opens::ENDS, Opens::NONE};
static_assert(sizeof(kOpens) / sizeof(kOpens[0]) == sizeof(kFloor) / sizeof(kFloor[0]), "one for each piece of floor");
constexpr float kOpenReach = 2.5f;   // more than any two bodies' widths, less than any room's depth

// Where each pull waits: pull 0 at the far end of the way in, then a room each. The boss in the arena.
inline const Vector3 kPullAt[] = {{0.0f, 0.0f, 40.0f}, {0.0f, 0.0f, 21.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -23.0f}};
constexpr int kPullRooms = 4;
inline const Vector3 kBossAt{0.0f, 0.0f, -48.0f};
inline const Vector3 kStart{0.0f, 0.0f, 48.5f};   // just inside the door, facing north

// The ore in the alcoves: StoryData::veins(StoryData::kDungeonHall) (hall origin 0,0).

// Keeps a body of radius r on the floor: inside one of the rects (shrunk by r where there are walls), else
// pushed to the nearest point of the nearest one. (29 Nov 2026: every side used to be shrunk, doorways
// too, which left a strip 2r wide across each that nobody could walk over: no one got past the first
// room. tools/tests/live_rules_test.cpp walks the whole hall.)
inline void collide(Vector3& p, float r, float ox, float oz) {
    float x = p.x - ox, z = p.z - oz;
    float bestD = 1e9f, bx = x, bz = z;
    for (int i = 0; i < kFloorCount; i++) {
        Rect f = kFloor[i];
        if (kOpens[i] == Opens::ENDS) { f.z0 -= kOpenReach; f.z1 += kOpenReach; }
        else if (kOpens[i] == Opens::WEST) f.x0 -= kOpenReach;
        else if (kOpens[i] == Opens::EAST) f.x1 += kOpenReach;
        float x0 = f.x0 + r, x1 = f.x1 - r, z0 = f.z0 + r, z1 = f.z1 - r;
        if (x0 > x1) x0 = x1 = (f.x0 + f.x1) * 0.5f;
        if (z0 > z1) z0 = z1 = (f.z0 + f.z1) * 0.5f;
        float cx = std::clamp(x, x0, x1), cz = std::clamp(z, z0, z1);
        float d = (cx - x) * (cx - x) + (cz - z) * (cz - z);
        if (d < 1e-8f) return;                    // already on the floor
        if (d < bestD) { bestD = d; bx = cx; bz = cz; }
    }
    p.x = bx + ox;
    p.z = bz + oz;
}

// Which part of the hall a point is in, for the HUD's "next" arrow: 0..3 rooms, 4 the arena, -1 elsewhere.
inline int roomAt(float x, float z, float ox, float oz) {
    static const int kRoomRect[] = {0, 2, 5, 8, 11};
    for (int i = 0; i < 5; i++) {
        const Rect& f = kFloor[kRoomRect[i]];
        if (x - ox >= f.x0 && x - ox <= f.x1 && z - oz >= f.z0 && z - oz <= f.z1) return i;
    }
    return -1;
}

}  // namespace DungeonHall

#endif
