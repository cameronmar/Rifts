// Unit tests for the live systems' rules headers (docs/TERRITORY_BRIEF.md).
// Build and run on the phone with tools/tests/run.sh. Prints PASS/FAIL lines
// and exits non-zero on any failure.

#include <cstdio>
#include <string>
#include "Authority.h"
#include "Account.h"
#include "GameConfig.h"
#include "TerritorySystem.h"

static int failures = 0;
#define CHECK(cond) do { if (cond) std::printf("PASS %s\n", #cond); else { std::printf("FAIL %s (line %d)\n", #cond, __LINE__); failures++; } } while (0)

int main() {
    LocalAuthority& a = localAuthority();
    long long wall = 1795000000;   // a fixed clock
    a.wallClock = [&] { return wall; };
    a.reset();

    // Config: defaults hold the (C) values; a partial json changes only its keys.
    GameConfig c;
    CHECK(c.rosterCap == 8 && c.craftDailyCap == 50 && c.listingsPerHour == 4 && c.marshalShare == 0.80f);
    CHECK(c.load(R"({"territory":{"shoreUpHours":10},"villain":{"moveWeights":{"fork":3}}})"));
    CHECK(c.shoreUpHours == 10 && c.wFork == 3 && c.wCharge == 15 && c.craftDailyCap == 50);
    CHECK(!GameConfig().load("not json"));

    // Grants and spends are logged; negatives are refused.
    RewardRequest r; r.gold = 50; r.reason = "loot";
    CHECK(a.grantReward(r));
    RewardRequest bad; bad.gold = -5; bad.reason = "cheat";
    CHECK(!a.grantReward(bad));
    CHECK(a.spendCurrency(Currency::GOLD, 20, "shop"));
    CHECK(!a.spendCurrency(Currency::GOLD, -1, "shop"));
    CHECK(a.auditCount() == 4);

    // Craft cap: 50 a local day, then refused, then open again the next day.
    CHECK(a.requestCraft(49));
    CHECK(a.requestCraft(1));
    CHECK(!a.requestCraft(1));
    CHECK(a.craftedToday() == 50);
    a.debugAdvance(86400);
    CHECK(a.craftedToday() == 0);
    CHECK(a.requestCraft(1));

    // Market: 4 listings in a rolling hour.
    for (int i = 0; i < 4; ++i) { CHECK(a.requestMarketListing()); wall += 60; }
    CHECK(!a.requestMarketListing());
    wall += 3600 - 4 * 60 + 1;   // the first listing is now an hour old
    CHECK(a.requestMarketListing());

    // Purchase-rate flag: past 100 in a minute is logged, never refused.
    bool allOk = true;
    for (int i = 0; i < 105; ++i) allOk &= a.spendCurrency(Currency::GOLD, 1, "spam");
    CHECK(allOk);
    CHECK(a.purchaseFlags() == 5);

    // nowSeconds = wall clock + fast-forward.
    CHECK(a.nowSeconds() == wall + 86400);

    // The account round-trips, the authority's state inside it.
    account().shards = 30; account().forgeLevel = 4; account().titles = {"against_all_odds"}; account().slot3Unlocked = true;
    long long seq = a.auditCount(), off = a.debugOffset();
    int crafted = a.craftedToday();
    std::string saved = account().serialize();
    account().deserialize("");
    CHECK(account().shards == 0 && a.auditCount() == 0 && a.debugOffset() == 0);
    account().deserialize(saved);
    CHECK(account().shards == 30 && account().forgeLevel == 4 && account().titles.count("against_all_odds") && account().slot3Unlocked);
    CHECK(a.auditCount() == seq && a.debugOffset() == off);
    CHECK(a.recent(1).size() == 1 && a.recent(1)[0].seq == seq);
    CHECK(a.craftedToday() == crafted);

    // Reasons can't break the save's separators.
    RewardRequest odd; odd.gold = 1; odd.reason = "a|b;c^d";
    a.grantReward(odd);
    std::string s2 = account().serialize();
    account().deserialize(s2);
    CHECK(a.recent(1)[0].what == "grant 1g (abcd)");


    // --- Territories (TerritorySystem.h) ---
    {
        using namespace Territory;
        GameConfig g;
        long long t0 = 1795000000;
        System sys; sys.reset(t0, g);
        CHECK(count() == 22);
        int marches = indexOf("holding_marches"), millbrook = indexOf("millbrook"), havenmere = indexOf("havenmere_exchange");
        CHECK(sys.run(marches).state == State::INTEL && sys.run(millbrook).state == State::UNSCOUTED);
        // Every road goes both ways; the five region links exist.
        bool symmetric = true;
        for (const auto& d : all()) for (const auto& a : d.adjacent) {
            const auto& o = all()[indexOf(a)].adjacent;
            if (std::find(o.begin(), o.end(), d.id) == o.end()) symmetric = false;
        }
        CHECK(symmetric);
        CHECK(!sys.openRoute(havenmere, t0, g).ok);   // too far
        std::set<std::string> flags;
        // Reports every 6 h: 3 by 18 h, then the post.
        CHECK(!sys.buildPost(marches, g).ok);
        sys.update(t0 + 18 * 3600, g, flags);
        CHECK(sys.run(marches).reports == 3);
        CHECK(sys.buildPost(marches, g).ok && sys.run(marches).state == State::SCOUTED);
        CHECK(sys.openRoute(millbrook, t0, g).ok);   // next to the post now
        auto o = sys.startUnseating(marches);
        CHECK(o.ok && o.startQuests.size() == 2 && sys.run(marches).state == State::UNSEATING);
        flags.insert(o.startQuests[0]);
        sys.update(t0 + 19 * 3600, g, flags);
        CHECK(sys.run(marches).state == State::UNSEATING);
        flags.insert(o.startQuests[1]);
        sys.update(t0 + 19 * 3600, g, flags);
        CHECK(sys.run(marches).state == State::BATTLE_READY && sys.takeIt(marches).battle == 1);
        sys.hire(20, 0);   // the start force alone (12 + a mage) is under the threshold
        int brokerBefore = sys.brokerWorld().bodies();
        sys.battleResult(marches, true, false, t0 + 20 * 3600, g);
        CHECK(sys.run(marches).state == State::HELD && sys.heldCount() == 1);
        CHECK(sys.brokerWorld().bodies() < brokerBefore);
        CHECK(sys.localEffective(marches, g) >= all()[marches].threshold);
        // Shore-up blocks the counter for 72 h, then it comes.
        CHECK(!sys.announceCounter(marches, t0 + 21 * 3600, g).ok);
        CHECK(sys.announceCounter(marches, t0 + 93 * 3600, g).ok && sys.run(marches).state == State::UNDER_COUNTER);
        CHECK(sys.contested(marches));
        CHECK(!sys.defend(marches, t0 + 93 * 3600).ok);   // not landed yet
        CHECK(sys.defend(marches, t0 + 106 * 3600).battle == 2);
        sys.battleResult(marches, true, true, t0 + 106 * 3600, g);
        CHECK(sys.run(marches).state == State::HELD && !sys.contested(marches));
        // Save and reload keep every state and timer.
        std::string saved = sys.serialize();
        System back; back.deserialize(saved, t0, g);
        CHECK(back.serialize() == saved);
        // A counter that's lost, with the garrison thinned under the threshold, flips it.
        sys.announceCounter(marches, t0 + 200 * 3600, g);
        sys.station(marches, -1000, -1000, g);   // strip it
        CHECK(sys.run(marches).state == State::ENEMY);
        CHECK(sys.reenter(marches, t0 + 201 * 3600, g).ok && sys.run(marches).state == State::SCOUTED);   // the post stands
        // Unanswered counters are decided by strength after the grace.
        int north = indexOf("north_downs");
        sys.editRun(north).state = State::HELD; sys.editRun(north).player = {200, 10};
        sys.announceCounter(north, t0, g, true);
        sys.update(t0 + (long long) ((g.counterWarningHours + g.counterAutoResolveHours) * 3600) + 1, g, flags);
        CHECK(sys.run(north).state == State::HELD);
        // Pledges count once.
        std::set<std::string> f2 = {"a1_pens"};
        int before = sys.playerWorld(g).soldiers;
        CHECK(sys.notePledges(f2, g) && !sys.notePledges(f2, g));
        CHECK(sys.playerWorld(g).soldiers == before + g.pensFreedSoldiers);
        // A save from before territories: a new campaign, the steppe in intel.
        System fresh; fresh.deserialize("", t0, g);
        CHECK(fresh.run(marches).state == State::INTEL && fresh.heldCount() == 0);
        // Unseating quests: two per territory, unique ids.
        auto qs = unseatQuests();
        std::set<std::string> ids; for (auto& q : qs) ids.insert(q.id);
        CHECK(qs.size() == 44 && ids.size() == 44);
    }

    std::printf(failures ? "FAILED %d\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
