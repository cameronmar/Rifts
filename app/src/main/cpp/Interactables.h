#ifndef RIFTS_INTERACTABLES_H
#define RIFTS_INTERACTABLES_H

// Things in the world you use with the one action button (docs/PROLOGUE_LAYOUT.md
// section 4, GAMEPLAY_UPGRADE_1 step 6): chests and containers, sacks and crates to
// search, doors, gates, a toolbox, notices to read. One list per story zone; the
// Renderer feeds them to Interact::pick, runs them (Renderer::useObject) and keeps
// their state as story flags, so it saves with the quests:
//   once:   "obj:<id>"          (story things: never again)
//   daily:  "obj:<id>@<day>"    (common containers: back the next day)
//   toggle: "obj:<id>"          set and cleared (the gate: open or shut)
// A piece can follow that state: a Placed piece's goneAfter / shownAfter of
// "flag:obj:<id>" hides it once used, or shows it (the chest's open lid).
// Lines marked DRAFT wait for Cameron's pass.

#include <string>
#include <vector>
#include "Interact.h"
#include "StoryData.h"

namespace Interactables {

enum class Respawn { ONCE, DAILY, TOGGLE, ALWAYS };

struct Object {
    std::string id;
    Interact::Kind kind;
    float x, z, reach;
    std::string name;
    Respawn respawn;
    int gold = 0, xp = 0, stones = 0, components = 0;   // what it gives (a random part on top for daily ones)
    std::string text;           // what you find or read
    std::string usedText;       // once it's done (empty: it isn't offered again)
    std::string lore;           // a ledger entry's title (Mary's ledger): adds "lore:<id>"
    std::string needs;          // story flags (comma-separated) it waits on: not there till all are set (a secret's cache)
};

// Secrets (claude/gathering-brewing.md, "Secrets on every map") [placeholder words and places]: each map has a secret
// chest and a set of notes. Gran's three pages (the prologue) give the hidden cauldron's recipe; the escapee's three
// (the steppe) lead to a cache. The Wanderer's Road (StoryData "secret_wanderer") runs through them all: each map's
// secret holds a piece of the Wanderer's legendary set (LegendaryItems::wanderer).
inline bool isSecret(const std::string& id) { return id.rfind("secret_", 0) == 0 || id.rfind("gran_note", 0) == 0 || id.rfind("esc_", 0) == 0; }

inline const std::vector<Object>& forZone(int zone) {
    using K = Interact::Kind;
    static const std::vector<Object> kNone;
    static const std::vector<Object> kSiloLine = {
        {"ammo_locker", K::OPEN, -21.5f, 16.2f, 1.8f, "Ammo locker", Respawn::ONCE, 15, 10, 0, 0,
         // DRAFT
         "Ordinary rounds for the levy rifles, a box of them. In the foam beside it, six empty slots where the charged rounds sat. They're signed out to you.",
         "", ""},
        {"header_toolbox", K::USE, 42.2f, 31.0f, 2.2f, "Toolbox", Respawn::ONCE, 10, 25, 0, 0,
         // DRAFT: the reel bearing from the opening ("Reel bearing's on its way out")
         "There's a spare bearing in the Petersens' toolbox. You swap it onto the reel by feel in the dark. The header will never know who did it.",
         "", ""},
        {"paddock_gate", K::USE, 22.0f, 11.4f, 2.2f, "Paddock gate", Respawn::TOGGLE, 0, 0, 0, 0, "", "", ""},
        {"depot_door", K::OPEN, -36.8f, 0.8f, 2.0f, "Depot door", Respawn::ALWAYS, 0, 0, 0, 0,
         // DRAFT
         "The depot door sticks, then gives. Ledgers stacked to the rafters, the smell of old grain, and a kettle still warm on the ring.",
         "", "The Vigil depot"},
        {"coop_notice", K::READ, 41.0f, 1.0f, 1.8f, "Co-op notice board", Respawn::ALWAYS, 0, 0, 0, 0,
         // DRAFT
         "CANTERBURY GRAIN CO-OP. Harvest intake, silos one to seven, open till midnight. Trucks queue on the east road. "
         "Levy post on the west road: report anything that isn't a truck.",
         "", "The harvest intake"},
        // Secrets of the silo line.
        {"gran_note_1", K::READ, 20.0f, -26.0f, 1.8f, "A torn page", Respawn::ONCE, 0, 15, 0, 0,
         "Caught in the shelterbelt's roots: a page torn from a handwritten book. \"For the shakes and the fevers. Kawakawa, "
         "the leaf with the holes in it. The bugs know the good ones...\" The rest is torn away.", "", "Gran's cure (one of three pages)"},
        {"gran_note_2", K::READ, -20.0f, 52.0f, 1.8f, "A torn page", Respawn::ONCE, 0, 15, 0, 0,
         "Weighted under a stone by the south trees, the same hand: \"...and manuka flower when it's out, white, the bees all "
         "over it. Pick it in the morning...\"", "", "Gran's cure (two of three pages)"},
        {"gran_note_3", K::READ, 55.0f, 45.0f, 1.8f, "A torn page", Respawn::ONCE, 0, 15, 0, 0,
         "Wedged in the irrigator's wheel: \"...and a pinch of horopito, the pepper that bites back. Never yarrow with it, "
         "never thyme: they fight. Boil it at the old swaggers' camp in the trees, out west.\"", "", "Gran's cure (three of three pages)"},
        {"secret_chest_silo", K::OPEN, 55.0f, -12.0f, 2.2f, "Tin trunk", Respawn::ONCE, 60, 40, 2, 6,
         "Under a sheet of roofing iron behind the irrigator: a tin trunk, the padlock rusted through. Inside, wrapped in "
         "oilskin, a pair of boots of a make you've never seen, and a page in a hand you don't know: \"Whoever finds these, "
         "the road goes on. I left the rest along it.\"", "", "The Wanderer's boots"},
        {"sacks_east", K::SEARCH, 24.0f, -15.0f, 2.6f, "Grain sacks", Respawn::DAILY, 4, 2, 0, 0,
         "Mostly grain. Down between two sacks, a few coins someone dropped.", "Just grain now.", ""},
        {"sacks_west", K::SEARCH, -10.0f, -15.5f, 2.6f, "Grain sacks", Respawn::DAILY, 3, 2, 0, 0,
         "A truckie's lunch tin, empty, and some loose change under it.", "Just grain now.", ""},
        {"crates_seven", K::SEARCH, 41.5f, -14.0f, 2.8f, "Crates", Respawn::DAILY, 5, 2, 0, 1,
         "Spare auger flights, a coil of wire, a handful of bolts worth keeping.", "Nothing more of use.", ""},
        {"crates_post", K::SEARCH, -21.0f, 13.5f, 2.8f, "Crates", Respawn::DAILY, 3, 2, 0, 1,
         "Ration packs and a box of fuses. You pocket the fuses.", "Nothing more of use.", ""},
        {"sacks_depot", K::SEARCH, -34.0f, 1.0f, 2.6f, "Grain sacks", Respawn::DAILY, 2, 2, 0, 0,
         "Seed wheat, tagged for the Petersens. Under the tag, a coin.", "Just seed wheat now.", ""},
    };
    static const std::vector<Object> kSteppe = {
        {"chest_downs", K::OPEN, -10.0f, 72.0f, 2.3f, "Chest", Respawn::DAILY, 30, 10, 1, 2,
         "A raider's stash: coin, a mana stone, a few fittings.", "", ""},
        {"chest_road", K::OPEN, -40.0f, -70.0f, 2.3f, "Chest", Respawn::DAILY, 25, 10, 1, 2,
         "Fallen off the arms wagons: coin and a mana stone.", "", ""},
        {"chest_ravine", K::OPEN, -70.0f, 75.0f, 2.3f, "Chest", Respawn::DAILY, 20, 10, 1, 3,
         "Someone hid this in the den's ravine before the collars.", "", ""},
        {"chest_east", K::OPEN, 75.0f, 30.0f, 2.3f, "Chest", Respawn::DAILY, 35, 12, 1, 2,
         "Tribute the host never collected.", "", ""},
        // Secrets of the steppe.
        {"secret_chest_steppe", K::OPEN, -92.0f, 92.0f, 2.3f, "Buried chest", Respawn::ONCE, 90, 50, 3, 8,
         "Where the downs fall away to nothing, a chest half buried under a fallen cairn. Someone put it here with care: "
         "coin, good fittings, mana stones wrapped in felt, and one that glows deeper than the rest.", "", ""},
        {"esc_note_1", K::READ, 88.0f, 60.0f, 1.8f, "A scrap of hide", Respawn::ONCE, 0, 20, 0, 0,
         "Scratched into hide with a nail: \"Third night out of the Pens. A man found me in the grass. He walked like he'd "
         "been walking for years. The Wanderer, he said, when I asked.\"", "", "The escapee's scraps (one of three)"},
        {"esc_note_2", K::READ, -60.0f, -92.0f, 1.8f, "A scrap of hide", Respawn::ONCE, 0, 20, 0, 0,
         "The same scratching: \"He said he'd left something for whoever comes after. Not for the Bouda. For us. For the "
         "ones with the collars.\"", "", "The escapee's scraps (two of three)"},
        {"esc_note_3", K::READ, 10.0f, -95.0f, 1.8f, "A scrap of hide", Respawn::ONCE, 0, 20, 0, 0,
         "\"The far corner, where the downs drop away, south and east. Under the flat stone. My leg won't take me. You go.\"",
         "", "The escapee's scraps (three of three)"},
        {"esc_cache", K::OPEN, 95.0f, 95.0f, 2.3f, "Under the flat stone", Respawn::ONCE, 80, 60, 3, 8,
         "Under the flat stone, a hollow lined with dry grass. A grey cloak, light as nothing and warm as a fire, and a page: "
         "\"The road goes on. East of the steppe there's more.\"", "", "The Wanderer's cloak", "obj:esc_note_1,obj:esc_note_2,obj:esc_note_3"},
    };
    if (zone == StoryData::kSiloLine) return kSiloLine;
    if (zone == StoryData::kSteppe) return kSteppe;
    return kNone;
}

// Days since the epoch (local wall clock): daily containers come back the next day.
// Locks (Lock picking, UtilityPerks.h): 0 none, 1 simple, 2 sturdy, 3 iron, 4 guarded,
// 5 warded, 6 Heart-sealed. A lock up to the skill's tier opens; one tier above is a
// try that can jam it till tomorrow; past that it needs the rank.
inline int lockOf(const Object& o) {
    if (o.id == "chest_downs" || o.id == "chest_road") return 1;
    if (o.id == "chest_ravine") return 2;
    if (o.id == "chest_east") return 3;
    return 0;
}
inline const char* lockName(int tier) {
    static const char* k[] = {"", "simple", "sturdy", "iron", "guarded", "warded", "Heart-sealed"};
    return k[tier < 0 ? 0 : tier > 6 ? 6 : tier];
}
constexpr int kLockTryChance = 35;   // percent, a lock one tier past you

inline long dayNumber(long long unixSeconds) { return (long) (unixSeconds / 86400); }

inline std::string stateFlag(const Object& o, long day) {
    return o.respawn == Respawn::DAILY ? "obj:" + o.id + "@" + std::to_string(day) : "obj:" + o.id;
}

}  // namespace Interactables

#endif  // RIFTS_INTERACTABLES_H
