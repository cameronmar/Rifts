// The Collar Room's rules (FateSystem.h): collared bosses count as main or medium, the room holds so many of each
// by the Hall's level, and each gives a small damage boost. Build: g++ -std=c++17 -I host -I ../../app/src/main/cpp collar_test.cpp
#include <cstdio>
#include <cmath>
#include "FateSystem.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
    GameConfig c;
    Fate::Book b;
    // The Collar-Master, a dungeon boss: medium. Room at Hall 0: 1 main, 2 medium.
    b.await("boss_arms_wagons", "The Collar-Master", -1, false);
    auto o = b.choose(Fate::Choice::COLLAR, 0, c, Order::WARDEN, false, false, false, 0);
    CHECK(o.ok); CHECK(b.generals.size() == 1); CHECK(b.generalsOf(false) == 1);
    CHECK(std::fabs(b.collarDamageMult() - 1.01f) < 1e-4);
    b.await("boss_x", "Second", -1, false); CHECK(b.choose(Fate::Choice::COLLAR, 0, c, Order::WARDEN, false, false, false, 0).ok);
    b.await("boss_y", "Third", -1, false);
    o = b.choose(Fate::Choice::COLLAR, 0, c, Order::WARDEN, false, false, false, 0);
    CHECK(!o.ok); CHECK(b.pending.active);             // full: refused, still waiting
    CHECK(b.choose(Fate::Choice::COLLAR, 0, c, Order::WARDEN, false, false, false, 1).ok);   // Hall 1: room for a third
    // A raid boss: main.
    b.await("boss_the_pens", "Skarn Grey-Hide", -1, true);
    CHECK(b.choose(Fate::Choice::COLLAR, 0, c, Order::WARDEN, false, false, false, 0).ok);
    CHECK(b.generalsOf(true) == 1);
    CHECK(std::fabs(b.collarDamageMult() - 1.05f) < 1e-4);
    // Territory collars aren't generals and aren't limited.
    for (int i = 0; i < 5; i++) { b.await("territory_" + std::to_string(i), "Warlord", i); CHECK(b.choose(Fate::Choice::COLLAR, 0, c, Order::WARDEN, false, false, false, 0).ok); }
    CHECK(b.generals.size() == 4); CHECK(b.collarWall.size() == 9);
    // Freeing and killing make room.
    CHECK(!b.letGo("Second", false).empty()); CHECK(b.generals.size() == 3);
    int feared = b.feared; CHECK(!b.letGo("Third", true).empty()); CHECK(b.feared == feared + 1);
    // Saved and loaded.
    Fate::Book r; r.deserialize(b.serialize());
    CHECK(r.generals == b.generals); CHECK(r.collarWall == b.collarWall);
    Fate::Book old; old.deserialize("1,0,1,1,0,0;A;;x@y@-1@1");   // a save from before generals
    CHECK(old.generals.empty()); CHECK(old.pending.active); CHECK(!old.pending.main);
    std::printf(fails ? "FAILED %d\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
