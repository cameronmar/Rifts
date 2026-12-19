#ifndef RIFTS_SETTLEMENT_H
#define RIFTS_SETTLEMENT_H

// Settlements: the camps, towns and dens of each story zone, as data. Which
// ground a zone stands on (Terrain's world), where its hub, start, dungeon
// and raid are, and every building and prop placed in its settlements.
// No drawing and no GL: Props loads each piece's model and draws what's
// listed here; Terrain flattens and tramples the ground under each place.
//
// Places come from Story Bible v2 and docs/Atlas (the Open Steppe, the
// Horizon Heart carried on a great wagon ringed by werewolves). Coordinates
// are metres; north is -z; a piece's yaw turns its front (+z) to face
// (sin yaw, cos yaw).

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include "TownSystem.h"
#include "SlaverCamps.h"

namespace Settlement {

enum class World { WILDS, STEPPE, FARM };

enum Piece {
    HEART_WAGON, YURT, HIDE_TENT, WAR_TENT, CAGE_WAGON, SUPPLY_CART, PALISADE, PALISADE_GATE,
    PEN_FENCE, FIREPIT, HIDE_RACK, WAR_TOTEM, CRATES, WATCHTOWER, TALLY_TABLE, SACKS,
    SILO, DEPOT, LEVY_POST, HEADER,
    BEAST_WOLF, BEAST_LION, BEAST_ELEPHANT, BEAST_BEAR,   // the Regal Beasts in scenes (models/game/, not settlements/)
    // Free Ground's own buildings (stone cottage style; tools/settlements pieces.json town_*)
    TOWN_HALL, TOWN_HOUSE, TOWN_FARM, TOWN_WHEAT, TOWN_MINE, TOWN_SMITHY, TOWN_TRADER, TOWN_STORE,
    TOWN_HEALER, TOWN_WAR_ROOM, TOWN_YARD, TOWN_RESEARCH, TOWN_PLOT,
    // The Canterbury farm (GAMEPLAY_UPGRADE_1 step 4; tools/settlements pieces.json farm_*)
    FARM_FLOODLIGHT, FARM_FENCE, FARM_GATE, FARM_EWE, FARM_HOUSE, FARM_BARN, FARM_KENNEL, FARM_TANK,
    FARM_WINDMILL, FARM_SHELTERBELT, FARM_IRRIGATOR, FARM_GRAIN_TRUCK, FARM_WEIGHBRIDGE, FARM_AUGER,
    FARM_UTE, FARM_AMMO_LOCKER, FARM_NOTICE_BOARD, FARM_TOOLBOX, FARM_RAIL, FARM_PLATFORM,
    CHEST, CHEST_OPEN,
    PIECE_COUNT
};

struct PieceSpec {
    const char* file;   // models/game/settlements/<file>.glb (tools/settlements/build.sh)
    float height;       // metres at scale 1
};
inline const PieceSpec& spec(int p) {
    // Height sets the size; width follows the model (Props keeps its
    // proportions). Each model's length runs along x and its front faces +z.
    // At these heights a palisade section is ~8.4 m long, a pen fence 3.5 m,
    // a cage wagon 4.8 m, the Heart's wagon ~17 m by 10.
    static const PieceSpec k[PIECE_COUNT] = {
        {"heart_wagon", 12.0f}, {"yurt", 4.0f}, {"hide_tent", 3.0f}, {"war_tent", 6.0f},
        {"cage_wagon", 3.0f}, {"supply_cart", 2.2f}, {"palisade", 3.5f}, {"palisade_gate", 6.5f},
        {"pen_fence", 1.8f}, {"firepit", 1.6f}, {"hide_rack", 2.4f}, {"war_totem", 5.5f},
        {"crates", 1.6f}, {"watchtower", 8.0f}, {"tally_table", 1.4f}, {"sacks", 1.0f},
        {"silo", 17.0f}, {"depot", 5.5f}, {"levy_post", 3.2f}, {"header", 4.2f},
        {"@haska", 1.75f}, {"@ardan", 2.4f}, {"@vell", 5.2f}, {"@bear", 2.5f},   // '@': models/game/<name>.glb
        // TOWN_HEIGHTS (set from each model's bounds for its footprint on the grid; tools/settlements/town_heights.py)
        {"town_hall", 7.57f}, {"town_house", 4.48f}, {"town_farm", 4.76f}, {"town_wheat_field", 1.72f}, {"town_mine", 4.69f},
        {"town_smithy", 8.26f}, {"town_trader", 8.21f}, {"town_storehouse", 9.07f}, {"town_healer", 8.02f}, {"town_war_room", 8.74f},
        {"town_training_yard", 3.42f}, {"town_research_hall", 9.24f}, {"town_plot", 1.85f},
        // END_TOWN_HEIGHTS
        {"farm_floodlight", 9.0f}, {"farm_fence", 1.3f}, {"farm_gate", 1.8f}, {"farm_ewe", 1.0f}, {"farm_house", 6.0f},
        {"farm_barn", 7.0f}, {"farm_kennel", 1.6f}, {"farm_tank", 4.0f}, {"farm_windmill", 10.0f}, {"farm_shelterbelt", 12.0f},
        {"farm_irrigator", 7.0f}, {"farm_grain_truck", 4.2f}, {"farm_weighbridge", 3.0f}, {"farm_auger", 6.0f}, {"farm_ute", 2.4f},
        {"farm_ammo_locker", 1.8f}, {"farm_notice_board", 2.2f}, {"farm_toolbox", 0.4f}, {"farm_rail", 0.6f}, {"farm_platform", 2.2f},
        {"chest", 0.9f}, {"chest_open", 1.3f},
    };
    return k[p];
}

struct Placed {
    int piece;
    float x, z, yaw, scale = 1.0f;
    std::string goneAfter;   // quest id: the piece is gone once it's complete (the broken east wall)
    float lift = 0.0f;       // metres above the ground (sacks on a wagon bed)
    std::string shownAfter;  // quest id: only there once it's complete (the beasts in the raid)
    // A building going up ("town:R:<building>:<level>"): there only while that level is
    // being built, drawn from the ground up to the build's progress (Props::refreshRise).
    std::string rising;
};

struct Spot { float x, z; };

// Inside silo seven (tools/settlements/silo_inside.py): a room in the silo
// line's empty south-west corner, only drawn while you're in it.
inline constexpr Spot kSiloInside = {-44.0f, 44.0f};

// Someone posed in a place: the den's freed captives round their fires,
// the prisoners in the cage line. Yaw turns them to face (sin yaw, cos yaw).
struct Figure {
    float x, z, yaw;
    bool female;
    int head;                     // models/heads.json index
    float lift = 0.0f;            // metres above the ground (standing in a cage)
    std::string goneAfter;        // quest id: gone once it's complete
    const char* gear = "under";   // worn set (Renderer::gearSetOf names)
    const char* name = nullptr;   // who, for one who speaks in a scene: the cutscene camera frames them (Renderer::cineAnchor)
    const char* shownFrom = "";   // an encounter's id: only there once that fight has begun
    float scale = 1.0f;           // a child is smaller
};

// Where a story person stands in the hub (by name), and what they face.
struct Stand { std::string name; float x, z, faceX, faceZ; };

// A ravine cut into the ground along a path (head first), its floor
// stepping down from the head with a stream along one side of it. Lateral
// offsets are measured to the path's left, (-dz, dx) of its direction.
struct Ravine {
    std::vector<Spot> path;
    float floorHalf = 8.0f;      // flat floor out to here either side
    float wallTo = 15.0f;        // the walls climb from floorHalf to here
    float depth = 6.0f;          // floor below the land at the head
    float streamOffset = 4.5f;   // the stream's line, off the path's centre
    float streamHalf = 1.2f;     // its half width
};

struct Place {
    std::string name, kind;   // "Horizon Camp", "Camp"
    float x, z;               // centre
    float flatRadius;         // ground levelled out to here
    float trampled;           // 0..1, how worn the ground is inside
    std::vector<Placed> pieces;
    std::vector<Spot> fires;  // lit fire pits (the renderer adds the flames)
    std::vector<Spot> lanes;  // trodden paths: pairs of end points
    std::vector<Figure> people;   // who sits about the place (posed, not spoken to)
    // How much of flatRadius is dead level (the rest eases back into the land).
    // A town that builds out to its edge wants most of it; a camp can sit in a dip.
    float flatCore = 0.55f;
};

// One zone's ground and the places on it.
struct ZoneWorld {
    World world;
    float playHalfExtent;     // the player stays inside +-this
    Spot hub;                 // the camp fire where the zone's people stand
    Spot start;               // where you are when the zone opens...
    std::string startUntil;   // ...until this quest completes; then the hub
    Spot dungeon, raid;       // entrance beacons
    std::vector<Place> places;
    Spot wake;                // where you come to in the hub (after the opening, a death)
    std::vector<Ravine> ravines;
    std::vector<Stand> stands;    // story people placed by name; the rest ring the hub fire
    // Extra play area west of -playHalfExtent (the steppe's settlement ground):
    // the play area is x in [-(half + westExtra), half], z in [-half, half].
    float westExtra = 0.0f;
    // A play box of its own (min x, max x, min z, max z), inside the half extent:
    // the prologue's is shrunk to the story (docs/PROLOGUE_LAYOUT.md section 1). All zero: none.
    float box[4] = {0, 0, 0, 0};
    // Lights standing in the world: floodlights on the silo line, a porch lamp (x, height, z, radius, r, g, b).
    struct Lamp { float x, y, z, radius, r, g, b; bool pool; };
    std::vector<Lamp> lamps;
};

namespace detail {
    inline uint32_t hash(int a, int b) {
        uint32_t h = (uint32_t) a * 374761393u + (uint32_t) b * 668265263u + 0x9e3779b9u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }
    inline float rnd(int a, int b) { return (hash(a, b) & 0xffffff) / 16777215.0f; }
    constexpr float kPi = 3.14159265f;
    // Angle a's distance from b, wrapped to 0..pi.
    inline float angleGap(float a, float b) {
        float d = fmodf(fabsf(a - b), 2 * kPi);
        return d > kPi ? 2 * kPi - d : d;
    }

    // The Horizon Camp: Sahariel's host in rings round the Horizon Heart,
    // which rides on its log-and-iron wagon. Werewolf tents ring the wagon;
    // yurts and hide tents ring them, cut by four lanes; a stake palisade
    // round the lot with the gate to the north (the way the host marches).
    // East, inside the wall: the cage line and the broker's table. South-east:
    // the Pens, a stockade full of cages (the Act 1 raid).
    inline Place horizonCamp(float cx, float cz) {
        Place p{"Horizon Camp", "Camp", cx, cz, 52.0f, 0.75f, {}, {}, {}};
        auto put = [&](int piece, float lx, float lz, float yaw, float s = 1.0f, const char* gone = "") {
            p.pieces.push_back({piece, cx + lx, cz + lz, yaw, s, gone});
        };
        // Polar placement: angle 0 is south (+z), pi/2 east, pi north.
        auto polar = [&](int piece, float r, float a, float yawExtra = kPi, float s = 1.0f, const char* gone = "") {
            put(piece, r * sinf(a), r * cosf(a), a + yawExtra, s, gone);
        };
        const float kEast = kPi / 2, kPensAngle = 0.72f;
        auto inLane = [&](float r, float a, float halfWidth) {
            for (int k = 0; k < 4; k++)
                if (angleGap(a, k * kPi / 2) * r < halfWidth) return true;
            return false;
        };

        // The Heart's wagon, its length along the march (north-south).
        put(HEART_WAGON, 0, 0, kPi / 2);
        // Werewolves ring the Heart: their tents, and totems between.
        // Two tents in each quarter, the four lanes left clear.
        for (int k = 0; k < 8; k++) polar(HIDE_TENT, 13.5f, (k / 2) * kPi / 2 + kPi / 4 + (k % 2 ? 1 : -1) * kPi / 10, kPi, 1.05f);
        for (int k = 0; k < 4; k++) polar(WAR_TOTEM, 10.0f, kPi / 4 + k * kPi / 2, kPi);
        // Fires between the rings.
        for (int k = 0; k < 8; k++) {
            float a = kPi / 8 + k * kPi / 4;
            if (angleGap(a, kEast) < 0.5f) continue;
            p.fires.push_back({cx + 17.5f * sinf(a), cz + 17.5f * cosf(a)});
            polar(FIREPIT, 17.5f, a, 0.0f);
        }
        // Inner ring of yurts, facing the Heart.
        for (int k = 0; k < 14; k++) {
            float a = (k + 0.5f) * 2 * kPi / 14;
            if (inLane(22.0f, a, 6.5f) || angleGap(a, kEast) < 0.75f || angleGap(a, kPensAngle) < 0.4f) continue;
            polar(YURT, 22.0f + (rnd(k, 1) - 0.5f) * 2.0f, a, kPi + (rnd(k, 2) - 0.5f) * 0.5f, 0.9f + 0.25f * rnd(k, 3));
        }
        // East of the Heart, from the broker's corner down past the cage line,
        // is kept clear of tents (angles from south, as polar's).
        auto eastYard = [&](float a, float lo, float hi) {
            float w = fmodf(a + 2 * kPi, 2 * kPi);
            return w > lo && w < hi;
        };
        const float kTowers[4] = {kPi / 4, 3 * kPi / 4, 5 * kPi / 4, 7 * kPi / 4};
        auto nearTower = [&](float a) {
            for (float t : kTowers) if (angleGap(a, t) < 0.13f) return true;
            return false;
        };
        // Middle ring: yurts and hide tents.
        for (int k = 0; k < 22; k++) {
            float a = (k + 0.5f) * 2 * kPi / 22;
            if (inLane(30.5f, a, 5.5f) || eastYard(a, 0.9f, 2.55f) || angleGap(a, kPensAngle) < 0.42f) continue;
            float r = 30.5f + (rnd(k, 4) - 0.5f) * 2.5f;
            polar(rnd(k, 5) < 0.45f ? HIDE_TENT : YURT, r, a, kPi + (rnd(k, 6) - 0.5f) * 0.8f, 0.85f + 0.3f * rnd(k, 7));
        }
        // Outer ring under the wall: hide tents, with racks, carts and sacks between.
        for (int k = 0; k < 40; k++) {
            float a = (k + 0.5f) * 2 * kPi / 40 + 0.04f;
            if (inLane(39.5f, a, 4.5f) || eastYard(a, 0.95f, 2.45f) || angleGap(a, kPensAngle) < 0.55f || nearTower(a)) continue;
            float r = 39.5f + (rnd(k, 11) - 0.5f) * 1.5f, what = rnd(k, 12);
            if (what < 0.68f) polar(HIDE_TENT, r, a, kPi + (rnd(k, 13) - 0.5f) * 0.9f, 0.8f + 0.3f * rnd(k, 14));
            else if (what < 0.82f) polar(HIDE_RACK, r, a, kPi / 2);
            else if (what < 0.93f) polar(SUPPLY_CART, r, a, kPi / 2 + (rnd(k, 15) - 0.5f));
            else polar(SACKS, r, a, rnd(k, 16) * 6.28f);
        }
        // More fires out in the rings.
        for (int k = 0; k < 6; k++) {
            float a = kPi / 6 + k * kPi / 3 + 0.2f;
            if (eastYard(a, 0.85f, 2.6f) || angleGap(a, kPensAngle) < 0.5f) continue;
            p.fires.push_back({cx + 35.0f * sinf(a), cz + 35.0f * cosf(a)});
            polar(FIREPIT, 35.0f, a, 0.0f);
        }
        // The palisade: 4 m stake sections round the camp. The gate faces
        // north; the east wall comes down when the Regal Beasts raid.
        const float kWall = 46.0f;
        const int kSections = 36;                   // ~8 m apart, overlapping a little
        for (int k = 0; k < kSections; k++) {
            float a = k * 2 * kPi / kSections;
            if (angleGap(a, kPi) < 0.1f) continue;   // the gate's gap
            bool east = angleGap(a, kEast) < 0.30f;
            polar(PALISADE, kWall, a, 0.0f, 1.0f, east ? "a1_wake" : "");   // along the wall, facing out
        }
        polar(PALISADE_GATE, kWall, kPi, 0.0f);
        for (int k = 0; k < 4; k++) polar(WATCHTOWER, kWall - 3.5f, kPi / 4 + k * kPi / 2, kPi);

        // The cage line, east: wagon cages side by side, lengths east-west.
        // The third from the north is yours; then Hale's, propped on grain
        // sacks (the broker has it rolled away), the Sister's, and the last
        // is Ennis's (Story Bible v2, The Collar). Strangers in the first
        // two. All of them are out after the raid.
        // (Yours, the third, has its door torn off by the bear in the raid: gone once you're out.)
        for (int k = 0; k < 6; k++) put(CAGE_WAGON, 36.0f, -11.0f + k * 4.4f, 0.0f, 1.0f, k == 3 ? "a1_wake" : k == 2 ? "a1_raid" : "");
        {
            // Each cage sits on the back of its wagon: its middle is 0.8 m
            // east of the wagon's, its straw floor 1.15 m up with 1.7 m of
            // headroom, so people stand a little sunk into the bed.
            const float cageX = 36.8f, floorLift = 0.95f, faceWest = -kPi / 2;
            auto inCage = [&](int k, float dx, float dz, float yaw, bool female, int head, const char* gone, const char* name = nullptr) {
                p.people.push_back({cx + cageX + dx, cz - 11.0f + k * 4.4f + dz, yaw, female, head, floorLift, gone, "under", name});
            };
            inCage(0, 0.3f, 0.2f, faceWest + 0.5f, false, 3, "a1_raid");
            inCage(1, -0.2f, -0.3f, faceWest - 0.3f, true, 2, "a1_raid");
            inCage(3, -0.3f, 0.3f, faceWest - 0.4f, false, 1, "a1_wake", "Pvt. Hale");
            p.pieces.push_back({SACKS, cx + cageX + 0.7f, cz - 11.0f + 3 * 4.4f - 0.2f, 1.2f, 0.7f, "a1_wake", 1.15f});
            inCage(4, -0.6f, 0.0f, faceWest, true, 3, "a1_raid");              // Sister Mary, very straight, at the bars
            inCage(5, 0.4f, -0.2f, faceWest + 0.25f, false, 2, "a1_raid");     // Ennis Marlow
            // The broker at his tally table, facing the cages.
            p.people.push_back({cx + 29.6f, cz - 15.5f, kPi / 2, false, 2, 0.0f, "a1_raid", "sentinel", "The Broker"});
        }
        put(SACKS, 36.5f, 15.5f, 0.4f);                // grain stamped with the Canterbury co-op's sheaf
        put(SACKS, 33.5f, 14.0f, 2.1f, 0.9f);
        // The broker's corner, north of the cages: his tent, his table, the collar crates.
        put(WAR_TENT, 27.0f, -23.0f, 0.5f);
        put(TALLY_TABLE, 31.0f, -15.5f, kPi / 2);     // facing the cages
        put(CRATES, 26.0f, -15.0f, 0.3f);
        put(CRATES, 24.5f, -17.5f, 1.4f, 0.9f);
        put(SUPPLY_CART, 23.0f, -10.0f, 1.2f);
        p.fires.push_back({cx + 29.0f, cz - 4.0f});
        put(FIREPIT, 29.0f, -4.0f, 0.0f);

        // The raid (a1_raid): the Regal Beasts through the broken east wall.
        // The grey wolf on your cage's roof, the lion in the gap, the bear at
        // the cage line pulling a door off, the elephant out past the wall.
        auto raider = [&](int piece, float lx, float lz, float yaw, float lift = 0.0f) {
            Placed b{piece, cx + lx, cz + lz, yaw, 1.0f, "a1_raid", lift};
            b.shownAfter = "a1_wake";
            p.pieces.push_back(b);
        };
        raider(BEAST_WOLF, 36.6f, -2.2f, -kPi / 2, 2.75f);   // on the roof of your cage (the third)
        raider(BEAST_LION, 45.5f, 1.0f, -kPi / 2 - 0.3f);
        raider(BEAST_BEAR, 39.8f, -0.4f, -kPi / 2 - 0.2f);   // at your cage, the door in its paws
        raider(BEAST_ELEPHANT, 54.0f, -3.0f, -kPi / 2 + 0.2f);

        // The Pens: a stockade of 3 m fence sections, its gate on the north side.
        const float px = 30.0f * sinf(kPensAngle), pz = 30.0f * cosf(kPensAngle);   // ~(19.8, 22.5)
        const int kAlongX = 5, kAlongZ = 4;
        const float hx = kAlongX * 3.0f / 2, hz = kAlongZ * 3.0f / 2;
        for (int i = 0; i < kAlongX; i++) {
            float x = px - hx + 1.5f + i * 3.0f;
            if (i != kAlongX / 2) put(PEN_FENCE, x, pz - hz, kPi);   // north side, the gate in the middle
            put(PEN_FENCE, x, pz + hz, 0.0f);
        }
        for (int i = 0; i < kAlongZ; i++) {
            float z = pz - hz + 1.5f + i * 3.0f;
            put(PEN_FENCE, px - hx, z, -kPi / 2);
            put(PEN_FENCE, px + hx, z, kPi / 2);
        }
        put(CAGE_WAGON, px - 3.2f, pz + 1.5f, 0.0f);
        put(CAGE_WAGON, px + 3.4f, pz + 2.0f, 0.15f);
        put(HIDE_RACK, px + 4.5f, pz - 4.0f, kPi);
        put(WAR_TOTEM, px - 5.5f, pz - 4.5f, kPi, 0.8f);   // Skarn's mark at the gate

        // Lanes: the four spokes and the road round the inner ring, worn to dirt.
        for (int k = 0; k < 4; k++) {
            float a = k * kPi / 2;
            p.lanes.push_back({cx + 8.0f * sinf(a), cz + 8.0f * cosf(a)});
            p.lanes.push_back({cx + kWall * sinf(a), cz + kWall * cosf(a)});
        }
        p.lanes.push_back({cx + 29.0f, cz - 14.0f});   // the cage line
        p.lanes.push_back({cx + 29.0f, cz + 14.0f});
        p.lanes.push_back({cx + px, cz + pz - hz - 6.0f});   // to the pens' gate
        p.lanes.push_back({cx + px, cz + pz});
        return p;
    }

    // A point on a path: s metres along it, offset `lateral` to its left.
    inline Spot along(const std::vector<Spot>& path, float s, float lateral) {
        for (size_t i = 0; i + 1 < path.size(); i++) {
            float dx = path[i + 1].x - path[i].x, dz = path[i + 1].z - path[i].z, len = sqrtf(dx * dx + dz * dz);
            if (s > len && i + 2 < path.size()) { s -= len; continue; }
            dx /= len; dz /= len;
            return {path[i].x + dx * s - dz * lateral, path[i].z + dz * s + dx * lateral};
        }
        return path.empty() ? Spot{0, 0} : path.back();
    }

    // The den (Story Bible v2, The Deliberation): a long ravine with a
    // stream at the bottom, out on the steppe west of the host. The freed
    // captives sit in groups along the bank round small fires, with what
    // the beasts could carry; Mother Vell lies at the head, some 40 m out
    // from the host's wall. Its mouth runs out south through the downs. The
    // stream keeps to the west wall; the dry floor (negative lateral) is
    // where people sit.
    struct Den { Ravine ravine; Place place; Spot hub, wake; std::vector<Stand> stands; };
    inline Den den() {
        Den d;
        d.ravine.path = {{-50, 20}, {-58, 32}, {-64, 45}, {-72, 58}, {-78, 72}, {-84, 86}, {-96, 130}};
        const auto& P = d.ravine.path;
        auto at = [&](float s, float lat) { return along(P, s, lat); };
        d.hub = at(30.0f, -2.5f);
        d.wake = at(35.5f, -4.0f);
        d.place = {"The Den", "Den", d.hub.x, d.hub.z, 0.0f, 0.35f, {}, {}, {}};
        Place& p = d.place;
        auto put = [&](int piece, float s, float lat, float yaw, float sc = 1.0f) {
            Spot q = at(s, lat);
            p.pieces.push_back({piece, q.x, q.z, yaw, sc, ""});
        };
        put(FIREPIT, 30.0f, -2.5f, 0.0f);   // the hub's own fire (the renderer lights it)
        // The captives' fires, and people round them facing in.
        struct Group { float s, lat; int n; bool mary; };
        const Group groups[] = {{13.0f, -3.5f, 2, false}, {45.0f, -3.0f, 4, true},
                                {61.0f, -3.5f, 3, false}, {76.0f, -2.5f, 3, false}};
        int who = 0;
        for (const auto& g : groups) {
            Spot f = at(g.s, g.lat);
            put(FIREPIT, g.s, g.lat, g.s);
            p.fires.push_back(f);
            for (int k = g.mary ? 1 : 0; k < g.n; k++) {   // Sister Mary takes the first place here
                float a = rnd(who, 7) * 0.5f + k * 2 * kPi / g.n;
                float x = f.x + 1.9f * sinf(a), z = f.z + 1.9f * cosf(a);
                p.people.push_back({x, z, a + kPi, who % 2 == 1, 1 + who % 3});
                who++;
            }
        }
        // What the beasts could carry: sacks and crates against the east
        // wall, a hide rack, bundles by the fires.
        put(SACKS, 33.0f, -7.0f, 0.4f);
        put(SACKS, 34.4f, -7.2f, 2.1f, 0.85f);
        put(CRATES, 37.0f, -7.0f, 1.1f, 0.9f);
        put(HIDE_RACK, 50.0f, -7.0f, 0.5f);
        put(SACKS, 47.5f, -5.6f, 2.8f, 0.8f);
        put(SACKS, 63.5f, -6.4f, 1.3f);
        put(CRATES, 79.0f, -6.6f, 0.2f, 0.8f);
        put(SACKS, 15.5f, -6.0f, 0.9f, 0.8f);
        // Freed from the slaver camps with no settlement to go to yet (SlaverCamps.h): they wait
        // here, round two more fires further down, one figure per person up to twelve
        // ("camp:den:<k>": there while more than k are waiting).
        {
            const struct { float s, lat; } waitFires[] = {{68.5f, -5.0f}, {84.0f, -4.0f}};
            int k = 0;
            for (const auto& g : waitFires) {
                Spot f = at(g.s, g.lat);
                put(FIREPIT, g.s, g.lat, g.s);
                p.fires.push_back(f);
                for (int j = 0; j < 6; j++, k++) {
                    float a = 0.3f + j * 2 * kPi / 6;
                    Figure w{f.x + 2.0f * sinf(a), f.z + 2.0f * cosf(a), a + kPi, k % 2 == 0, (k + 2) % 4, 0.0f,
                             "camp:den:" + std::to_string(k)};
                    p.people.push_back(w);
                }
            }
        }
        // The story's people.
        auto stand = [&](const char* name, Spot q, Spot face) { d.stands.push_back({name, q.x, q.z, face.x, face.z}); };
        Spot maryFire = at(45.0f, -3.0f);
        float ma = rnd(1000, 7) * 0.5f;
        stand("Mother Vell", at(4.0f, -1.0f), at(22.0f, -2.0f));   // at the head; the others go quiet
        stand("Haska", at(24.5f, -5.5f), d.hub);
        stand("Ardan", at(23.0f, 1.0f), d.hub);
        stand("The Collar-Smith", at(38.5f, -6.5f), d.hub);
        stand("Sister Mary", {maryFire.x + 1.9f * sinf(ma), maryFire.z + 1.9f * cosf(ma)}, maryFire);   // mending, by the fire
        stand("Ennis Marlow", at(53.0f, 1.2f), at(53.0f, 4.5f));  // down the bank, turned to the water
        stand("Tamsin", at(33.5f, -6.0f), d.hub);                 // a freed drover, by the fire
        // The bear who pulled your cage door off, keeping watch by the mouth.
        {
            Spot b = at(30.5f, 4.5f), f = d.hub;
            Placed bear{BEAST_BEAR, b.x, b.z, atan2f(f.x - b.x, f.z - b.z), 1.0f};
            bear.shownAfter = "a1_raid";
            d.place.pieces.push_back(bear);
        }
        return d;
    }

    // Free Ground: the player's own settlement (TownSystem.h), on the downs
    // above the den's head, laid out on the town's grid (Town::plot / plotOf).
    // Every plot shows its marker (raked earth in a ring of stones) so the
    // player can see where to build; the Hall's shows before the town is
    // founded. Pieces are hidden until the town says otherwise: their gates
    // are "town:" ids the Renderer answers from the character's Town.
    //   town:founded      the settlement exists
    //   town:L:<b>:<n>    building b is at level n or more
    //   town:B:<b>        building b has a level under way
    //   town:R:<b>:<n>    building b is going up to level n (a rising piece: Placed::rising)
    inline Place freeGround() {
        const float cx = Town::kCentreX, cz = Town::kCentreZ;
        // Level out to about 80 m: the grid's plots run to 78 m.
        Place p{"", "Settlement", cx, cz, 92.0f, 0.3f, {}, {}, {}};
        p.flatCore = 0.88f;
        auto add = [&](int piece, float x, float z, float yaw, float scale, const std::string& shown, const std::string& gone) {
            Placed q{piece, x, z, yaw, scale, gone};
            q.shownAfter = shown;
            // The plot, the fields and the yard stand on a slab of earth
            // (the Meshy base): sunk to its top so they lie flat on the ground.
            float slab = piece == TOWN_PLOT ? 0.45f : piece == TOWN_WHEAT ? 0.6f : piece == TOWN_YARD ? 0.65f : 0.0f;
            q.lift = -slab * scale;
            p.pieces.push_back(q);
        };
        // The same piece rising out of the ground while its first level (or, for
        // cottages and fields, the n-th) is built: more of it shows as the build goes on.
        auto rise = [&](int piece, float x, float z, float yaw, float scale, int b, int n) {
            add(piece, x, z, yaw, scale, "", "");
            p.pieces.back().rising = "town:R:" + std::to_string(b) + ":" + std::to_string(n);
        };
        // Facing the Hall, but square to the grid (a quarter turn at a time),
        // so a building on a corner plot keeps inside it.
        auto square = [](float yaw) { const float q = 1.5707963f; return roundf(yaw / q) * q; };
        // The plot markers.
        for (auto c : Town::plots()) {
            TownPlot o = Town::cellAt(c);
            add(TOWN_PLOT, o.x, o.z, 0.0f, 1.0f, c.x == 0 && c.z == 0 ? "" : "town:founded", "");
        }
        static const int kLook[Town::kBuildingCount] = {
            TOWN_HALL, TOWN_HOUSE, TOWN_FARM, TOWN_MINE, TOWN_SMITHY, TOWN_TRADER, TOWN_STORE,
            TOWN_HEALER, TOWN_WAR_ROOM, TOWN_YARD,
            -1,             // the Collar Room: a wing of the Hall, nothing of its own
            TOWN_RESEARCH,
        };
        static const float kLevelScale[3] = {0.9f, 1.0f, 1.1f};   // levels 1-2, 3-4, 5 (the plots are 12 m)
        for (int b = 0; b < Town::kBuildingCount; b++) {
            TownPlot o = Town::plot((BuildingType) b);
            // Each faces the Hall (the Hall faces south, down to the trader and the road).
            float yaw = b == 0 ? 3.14159265f : square(atan2f(cx - o.x, cz - o.z));
            std::string id = std::to_string(b), level = "town:L:" + id + ":";
            // The pile of stores while a level is being built.
            add(CRATES, o.x + 3.0f * cosf(yaw), o.z - 3.0f * sinf(yaw), yaw + 0.4f, 0.8f, "town:B:" + id, "");
            add(SACKS, o.x - 3.0f * cosf(yaw), o.z + 3.0f * sinf(yaw), yaw + 1.9f, 0.8f, "town:B:" + id, "");
            if (kLook[b] < 0) continue;
            if (b == (int) BuildingType::HOUSES) {
                // A cottage for each one built, two to a plot, facing the Hall.
                for (int n = 0; n < Town::kMaxCounted; n++) {
                    TownPlot q = Town::plotOf((BuildingType) b, n);
                    add(TOWN_HOUSE, q.x, q.z, square(atan2f(cx - q.x, cz - q.z)), 1.0f, level + std::to_string(n + 1), "");
                    rise(TOWN_HOUSE, q.x, q.z, square(atan2f(cx - q.x, cz - q.z)), 1.0f, b, n + 1);
                }
                continue;
            }
            if (b == (int) BuildingType::FARM) {
                // The barn with the first farm, and a wheat field for every farm.
                add(TOWN_FARM, o.x, o.z, yaw, 1.0f, level + "1", "");
                rise(TOWN_FARM, o.x, o.z, yaw, 1.0f, b, 1);
                for (int n = 0; n < Town::kMaxCounted; n++) {
                    TownPlot q = Town::plotOf((BuildingType) b, n);
                    add(TOWN_WHEAT, q.x, q.z, 0.0f, 1.0f, level + std::to_string(n + 1), "");
                    if (n > 0) rise(TOWN_WHEAT, q.x, q.z, 0.0f, 1.0f, b, n + 1);   // (the first comes with the barn)
                }
                continue;
            }
            add(kLook[b], o.x, o.z, yaw, kLevelScale[0], level + "1", level + "3");
            if (b != 0) rise(kLook[b], o.x, o.z, yaw, kLevelScale[0], b, 1);   // (founding raises the Hall at once)
            add(kLook[b], o.x, o.z, yaw, kLevelScale[1], level + "3", level + "5");
            add(kLook[b], o.x, o.z, yaw, kLevelScale[2], level + "5", "");
        }
        return p;
    }

    // The Arms Wagons: the host's arms-tribute wagons, drawn up in a ring
    // for the night on the road west (the Act 1 dungeon).
    inline Place armsWagons(float cx, float cz) {
        Place p{"The Arms Wagons", "Camp", cx, cz, 14.0f, 0.55f, {}, {}, {}};
        for (int k = 0; k < 6; k++) {
            float a = k * kPi / 3 + 0.3f;
            p.pieces.push_back({SUPPLY_CART, cx + 8.0f * sinf(a), cz + 8.0f * cosf(a), a + kPi / 2, 1.0f, ""});
        }
        p.pieces.push_back({CRATES, cx + 2.5f, cz - 1.5f, 0.4f, 1.0f, ""});
        p.pieces.push_back({CRATES, cx - 2.0f, cz + 2.5f, 2.0f, 0.9f, ""});
        p.pieces.push_back({FIREPIT, cx - 3.0f, cz - 2.5f, 0.0f, 1.0f, ""});
        p.fires.push_back({cx - 3.0f, cz - 2.5f});
        p.lanes.push_back({cx - 40.0f, cz + 10.0f});   // the road through it
        p.lanes.push_back({cx + 40.0f, cz - 10.0f});
        return p;
    }
}

namespace detail {
    // A slaver camp (SlaverCamps.h, BUILD_ORDER step 9): two cage wagons back to back by a fire,
    // the slavers' tents and their totem, a short stake windbreak on the weather side. The caged
    // are posed in the wagons, each behind a "camp:<i>:<k>" gate (gone while the camp is free,
    // or when fewer are held there this time).
    inline Place slaverCamp(int i) {
        const Slavers::Site& site = Slavers::sites()[i];
        const float cx = site.x, cz = site.z, c = cosf(site.yaw), sn = sinf(site.yaw);
        Place p{site.name, "Camp", cx, cz, 15.0f, 0.5f, {}, {}, {}};
        auto at = [&](float lx, float lz, float& x, float& z) { x = cx + c * lx + sn * lz; z = cz - sn * lx + c * lz; };
        auto put = [&](int piece, float lx, float lz, float yaw, float scale = 1.0f) {
            float x, z; at(lx, lz, x, z);
            p.pieces.push_back({piece, x, z, yaw + site.yaw, scale, ""});
        };
        put(CAGE_WAGON, -1.0f, -2.3f, 0.0f);
        put(CAGE_WAGON, -1.0f, 2.3f, kPi);
        put(FIREPIT, 4.5f, 0.0f, 0.0f);
        { float x, z; at(4.5f, 0.0f, x, z); p.fires.push_back({x, z}); }
        put(HIDE_TENT, 7.5f, -6.0f, kPi + 0.4f);
        put(HIDE_TENT, 8.5f, 4.5f, kPi - 0.5f, 0.9f);
        put(WAR_TOTEM, 1.0f, 7.5f, kPi / 2, 0.7f);
        put(CRATES, -6.0f, 4.5f, 0.6f);
        put(SACKS, -5.5f, -5.0f, 1.9f, 0.9f);
        put(SUPPLY_CART, 9.0f, -1.0f, kPi / 2 + 0.3f);
        put(HIDE_RACK, 3.0f, -7.0f, 0.2f);
        for (int k = 0; k < 3; k++) put(PALISADE, -9.5f, -7.5f + k * 7.5f, kPi / 2, 0.8f);   // the windbreak
        // The caged: three to a wagon, standing on its bed and facing out through the bars.
        const float floorLift = 0.95f;
        for (int k = 0; k < 6; k++) {
            int w = k / 3, j = k % 3;
            float side = w == 0 ? -1.0f : 1.0f;
            float lx = -1.0f - 0.8f * side + (j - 1) * 0.8f, lz = side * 2.3f + (j == 1 ? 0.25f : -0.2f) * side;
            float x, z; at(lx, lz, x, z);
            float yaw = kPi / 2 + site.yaw + (j - 1) * 0.4f;   // towards the fire
            Figure f{x, z, yaw, (k % 2) == 1, (k + i) % 4, floorLift, "camp:" + std::to_string(i) + ":" + std::to_string(k)};
            p.people.push_back(f);
        }
        return p;
    }
}

// The world for a story zone (StoryData's zone index).
inline const ZoneWorld& forZone(int zone) {
    // Prologue: the old forest world and its clearings (the silo line comes later).
    // The prologue: the Canterbury silo line at midnight in harvest week. A
    // row of seven co-op silos on flat stubble, the levy post (the hub) at
    // the west end, the Vigil depot at the end of the row where Mary waits,
    // the Petersens' header still out in the last of the wheat.
    static const ZoneWorld kSiloLine = [] {
        // hub, start, dungeon (silo seven's door), raid (unused)
        ZoneWorld w{World::FARM, 60.0f, {-25.0f, 10.0f}, {-23.5f, 4.5f}, "",
                    {33.0f, -10.0f}, {60.0f, 60.0f}, {}};
        Place line{"The Silo Line", "Farm", 4.0f, -18.0f, 40.0f, 0.35f, {}, {}, {}};
        for (int i = 0; i < 7; i++)   // silo one at the west end, seven at the east
            line.pieces.push_back({SILO, -18.0f + i * 8.5f, -21.0f, 0.0f, 1.0f});
        line.pieces.push_back({CRATES, 41.5f, -14.0f, 0.4f});   // by seven, clear of its door
        line.pieces.push_back({SACKS, 24.0f, -15.0f, 1.1f});
        line.pieces.push_back({SACKS, -10.0f, -15.5f, 0.3f});
        line.lanes = {{-30.0f, 8.0f}, {33.0f, -14.0f}};   // the track along the row
        w.places.push_back(line);
        Place post{"The Levy Post", "Post", -25.0f, 10.0f, 12.0f, 0.5f, {}, {}, {}};
        post.pieces.push_back({LEVY_POST, -27.5f, 14.5f, 2.6f});
        post.pieces.push_back({CRATES, -21.0f, 13.5f, 0.8f});
        post.pieces.push_back({FIREPIT, -25.0f, 10.0f, 0.0f});
        w.places.push_back(post);
        Place depot{"The Vigil Depot", "Depot", -38.0f, 0.0f, 9.0f, 0.4f, {}, {}, {}};
        depot.pieces.push_back({DEPOT, -38.0f, -2.5f, 0.35f});
        depot.pieces.push_back({SACKS, -34.0f, 1.0f, 0.2f});
        w.places.push_back(depot);
        Place field{"The Petersens' Paddock", "Field", 40.0f, 32.0f, 0.0f, 0.0f, {}, {}, {}};
        field.pieces.push_back({HEADER, 40.0f, 32.0f, -0.9f});
        w.places.push_back(field);
        // Level, clear ground under the silo seven room (no name: not on the map).
        w.places.push_back(Place{"", "Inside", kSiloInside.x, kSiloInside.z, 27.0f, 0.0f, {}, {}, {}});

        // --- GAMEPLAY_UPGRADE_1 step 4 (docs/PROLOGUE_LAYOUT.md sections 1-2) ---
        // The play box: the story's ground and no rim (every cutscene camera is inside it).
        w.box[0] = -46.0f; w.box[1] = 56.0f; w.box[2] = -28.0f; w.box[3] = 54.0f;
        const float kPi = 3.14159265f;
        // Floodlights along the silo row (on the yard side of the silos, between them):
        // pools of light with dark between.
        Place lights{"", "Lights", 4.0f, -16.0f, 0.0f, 0.0f, {}, {}, {}};
        for (int i = 0; i < 7; i++) {
            float x = -22.0f + i * 8.5f;
            lights.pieces.push_back({FARM_FLOODLIGHT, x, -15.8f, kPi, 1.0f});
            w.lamps.push_back({x, 8.6f, -14.5f, 15.0f, 0.95f, 0.92f, 0.80f, true});
        }
        w.places.push_back(lights);
        // The levy post: the ute, the ammo locker, a floodlight on a pole.
        Place postKit{"", "Post", -25.0f, 10.0f, 0.0f, 0.0f, {}, {}, {}};
        postKit.pieces.push_back({FARM_UTE, -32.0f, 12.5f, 0.35f});
        postKit.pieces.push_back({FARM_AMMO_LOCKER, -21.5f, 16.2f, kPi});
        postKit.pieces.push_back({FARM_FLOODLIGHT, -29.5f, 5.0f, 0.6f});
        w.lamps.push_back({-29.0f, 8.6f, 6.0f, 13.0f, 0.95f, 0.92f, 0.80f, true});
        w.places.push_back(postKit);
        // The silo line's traffic: two grain trucks queued with their parking lights on,
        // the weighbridge and the co-op notice board, an auger into silo three.
        Place yard{"", "Yard", 40.0f, -8.0f, 0.0f, 0.0f, {}, {}, {}};
        yard.pieces.push_back({FARM_GRAIN_TRUCK, 45.5f, -14.5f, -kPi * 0.5f});
        yard.pieces.push_back({FARM_GRAIN_TRUCK, 52.5f, -6.0f, -kPi * 0.5f - 0.25f});
        yard.pieces.push_back({FARM_WEIGHBRIDGE, 46.0f, -2.0f, -kPi * 0.5f});
        yard.pieces.push_back({FARM_NOTICE_BOARD, 41.0f, 1.0f, -kPi * 0.75f});
        yard.pieces.push_back({FARM_AUGER, -1.5f, -15.0f, 0.15f});
        yard.pieces.push_back({FARM_AUGER, 24.0f, -15.5f, -0.2f});
        w.lamps.push_back({46.0f, 2.6f, -0.5f, 7.0f, 0.95f, 0.85f, 0.60f, true});   // the weighbridge hut's lamp
        w.places.push_back(yard);
        // The depot's siding: the rail on its embankment past the depot (the west edge)
        // and the empty platform where Mary's train is late.
        Place rail{"", "Rail", -44.5f, 13.0f, 0.0f, 0.0f, {}, {}, {}};
        for (float z = -15.0f; z < 66.0f; z += 26.5f) rail.pieces.push_back({FARM_RAIL, -44.8f, z, kPi * 0.5f});
        rail.pieces.push_back({FARM_PLATFORM, -41.6f, 0.0f, kPi * 0.5f});
        w.places.push_back(rail);
        // The Petersens' land. The boundary fence along x = 22 from z 10 to 54, the
        // paddock gate at its north end (docs: about (8, 14); moved to the fence line,
        // where the gate belongs).
        Place land{"", "Paddock", 38.0f, 34.0f, 0.0f, 0.0f, {}, {}, {}};
        // The gate: shut, or swung open on its hinge (the action button; Interactables.h paddock_gate).
        land.pieces.push_back({FARM_GATE, 22.0f, 11.4f, kPi * 0.5f, 1.0f, "flag:obj:paddock_gate", 0.0f, ""});
        land.pieces.push_back({FARM_GATE, 23.3f, 10.1f, 0.0f, 1.0f, "", 0.0f, "flag:obj:paddock_gate"});
        for (float z = 13.9f; z < 54.0f; z += 2.2f) land.pieces.push_back({FARM_FENCE, 22.0f, z, kPi * 0.5f});
        // The ewes behind the fence.
        const float ewes[][3] = {{25.5f, 21.0f, 0.4f}, {27.0f, 23.5f, 2.2f}, {26.0f, 26.5f, -0.9f}, {28.8f, 20.2f, 1.1f},
                                 {29.5f, 25.0f, -2.4f}, {25.2f, 29.5f, 0.2f}, {27.6f, 31.0f, 2.8f}, {30.4f, 28.4f, -1.5f}};
        for (const auto& e : ewes) land.pieces.push_back({FARM_EWE, e[0], e[1], e[2], 1.0f, "", 0.0f, ""});
        // The farmstead round (48, 44): house and porch light, barn, kennels (the dogs that
        // go spare), the tank and the old windmill pump; the cottage's one lit window past it.
        land.pieces.push_back({FARM_HOUSE, 49.0f, 44.0f, -kPi * 0.5f});
        land.pieces.push_back({FARM_BARN, 39.0f, 48.5f, 0.0f});
        land.pieces.push_back({FARM_KENNEL, 50.5f, 37.5f, -kPi * 0.5f});
        land.pieces.push_back({FARM_TANK, 44.5f, 38.5f, 0.0f});
        land.pieces.push_back({FARM_WINDMILL, 54.0f, 32.0f, 0.0f});
        land.pieces.push_back({FARM_HOUSE, 44.0f, 53.0f, kPi, 0.75f});   // the cottage
        land.pieces.push_back({FARM_TOOLBOX, 42.2f, 31.0f, 0.8f});       // by the header (the reel bearing)
        w.lamps.push_back({45.0f, 2.3f, 44.0f, 9.0f, 1.0f, 0.78f, 0.45f, true});     // the porch light
        w.lamps.push_back({44.0f, 2.0f, 50.5f, 6.0f, 1.0f, 0.75f, 0.40f, false});    // the cottage window
        w.places.push_back(land);
        // The edges: a macrocarpa shelterbelt north and south, the irrigator across the east paddock.
        Place edges{"", "Edges", 5.0f, 13.0f, 0.0f, 0.0f, {}, {}, {}};
        for (float x = -32.0f; x < 60.0f; x += 29.0f) edges.pieces.push_back({FARM_SHELTERBELT, x, -31.0f, 0.0f});
        for (float x = -33.0f; x < 20.0f; x += 29.0f) edges.pieces.push_back({FARM_SHELTERBELT, x, 57.5f, kPi});
        for (float z = -8.0f; z < 56.0f; z += 13.2f) edges.pieces.push_back({FARM_IRRIGATOR, 59.0f, z, kPi * 0.5f});
        w.places.push_back(edges);
        // Secrets (Interactables.h) [placeholder places]: the tin trunk behind the irrigator, and the old swaggers'
        // camp in the western trees where Gran's cauldron hangs (Renderer::cauldronNear).
        Place secrets{"", "", 0.0f, 0.0f, 0.0f, 0.0f, {}, {}, {}};
        secrets.pieces.push_back({CHEST, 55.0f, -12.0f, 1.2f, 1.0f, "flag:obj:secret_chest_silo", 0.0f, ""});
        secrets.pieces.push_back({CHEST_OPEN, 55.0f, -12.0f, 1.2f, 1.0f, "", 0.0f, "flag:obj:secret_chest_silo"});
        secrets.pieces.push_back({FIREPIT, -44.0f, 18.0f, 0.0f, 0.8f});
        secrets.pieces.push_back({SACKS, -45.6f, 19.6f, 0.7f, 0.8f});
        secrets.pieces.push_back({CRATES, -42.2f, 20.2f, 2.1f, 0.6f});
        w.places.push_back(secrets);
        // The family off the back block, running for the levy post (StoryData, back_block): only once
        // the loyalists catch up with them, and into the post after it.
        Place family{"", "Family", -5.0f, 17.0f, 0.0f, 0.0f, {}, {}, {}};
        family.people = {
            {-5.2f, 16.4f, 1.9f, false, 2, 0.0f, "p_back_block", "under", "The Father", "back_block"},
            {-6.4f, 17.6f, 1.9f, true, 1, 0.0f, "p_back_block", "under", "The Mother", "back_block"},
            {-7.0f, 16.5f, 1.8f, false, 1, 0.0f, "p_back_block", "under", "The Boy", "back_block", 0.84f},
            {-7.6f, 18.0f, 1.8f, true, 2, 0.0f, "p_back_block", "under", "The Girl", "back_block", 0.72f}};
        // The Proctor's truck, down the paddock track from when the wolves are done till he is; and the boy beside it, if you
        // gave him up and won him back (Renderer's placeFiguresGone_).
        land = Place{"", "Proctor", 12.0f, 29.0f, 0.0f, 0.0f, {}, {}, {}};
        land.pieces.push_back({FARM_GRAIN_TRUCK, 13.0f, 30.0f, -2.2f, 1.0f, "p_proctor", 0.0f, "p_wolves"});
        land.people = {{9.4f, 26.6f, -2.65f, false, 1, 0.0f, "p_proctor", "under", "The Boy", "proctor", 0.84f}};
        w.places.push_back(land);
        w.places.push_back(family);
        w.stands = {{"Sister Mary", -36.5f, 2.5f, -25.0f, 10.0f}};   // under the depot lamp
        w.wake = {w.hub.x + 1.5f, w.hub.z - 5.5f};
        return w;
    }();
    static const ZoneWorld kWilds = [] {
        ZoneWorld w{World::WILDS, 40.0f, {-25.0f, 10.0f}, {-23.5f, 4.5f}, "",
                    {-22.0f, -25.0f}, {22.0f, 25.0f}, {}};
        w.wake = {w.hub.x + 1.5f, w.hub.z - 5.5f};
        return w;
    }();
    // Act 1: the Horizon Steppe. The host's camp east of centre, the den's
    // ravine to the west, the arms road north-west.
    static const ZoneWorld kSteppe = [] {
        const float cx = 30.0f, cz = -10.0f;
        detail::Den den = detail::den();
        // You come to beside Hale's cage: the camera takes in his, the Sister's
        // and Ennis's while they talk (yours, the third, is just north).
        ZoneWorld w{World::STEPPE, 100.0f, den.hub, {cx + 31.5f, cz + 6.5f}, "a1_raid",
                    {-48.0f, -58.0f}, {}, {}};
        w.westExtra = 125.0f;   // the settlement's ground (Town::kCentreX): west to -225
        w.places.push_back(detail::horizonCamp(cx, cz));
        w.places.push_back(detail::armsWagons(-48.0f, -58.0f));
        // The Pens' gate (horizonCamp's pens, north side).
        w.raid = {cx + 30.0f * sinf(0.72f), cz + 30.0f * cosf(0.72f) - 8.0f};
        w.places.push_back(den.place);
        w.places.push_back(detail::freeGround());
        for (int i = 0; i < Slavers::count(); ++i) w.places.push_back(detail::slaverCamp(i));
        // Chests out on the steppe (Interactables.h): shut, or open once looted today.
        Place chests{"", "Chests", 0.0f, 0.0f, 0.0f, 0.0f, {}, {}, {}};
        const struct { const char* id; float x, z, yaw; } kChests[] = {
            {"chest_downs", -10.0f, 72.0f, 0.6f}, {"chest_road", -40.0f, -70.0f, 2.0f},
            {"chest_ravine", -70.0f, 75.0f, -1.0f}, {"chest_east", 75.0f, 30.0f, 3.0f},
            {"secret_chest_steppe", -92.0f, 92.0f, 0.4f}};
        for (const auto& c : kChests) {
            std::string gate = std::string("flag:obj:") + c.id;
            chests.pieces.push_back({CHEST, c.x, c.z, c.yaw, 1.0f, gate, 0.0f, ""});
            chests.pieces.push_back({CHEST_OPEN, c.x, c.z, c.yaw, 1.0f, "", 0.0f, gate});
        }
        // The escapee's cache (Interactables.h): there once the three scraps are read (the "esc_notes" flag).
        chests.pieces.push_back({CHEST, 95.0f, 95.0f, -0.8f, 1.0f, "flag:obj:esc_cache", 0.0f, "flag:esc_notes"});
        chests.pieces.push_back({CHEST_OPEN, 95.0f, 95.0f, -0.8f, 1.0f, "", 0.0f, "flag:obj:esc_cache"});
        w.places.push_back(chests);
        w.wake = den.wake;
        w.ravines.push_back(den.ravine);
        w.stands = den.stands;
        return w;
    }();
    // Zones outside the story (horde mode, rank trials) use the wilds.
    return zone == 0 ? kSiloLine : zone == 1 ? kSteppe : kWilds;
}

}  // namespace Settlement

#endif //RIFTS_SETTLEMENT_H
