// Unit tests for the live systems' rules headers (docs/TERRITORY_BRIEF.md).
// Build and run on the phone with tools/tests/run.sh. Prints PASS/FAIL lines
// and exits non-zero on any failure.

#include <cstdio>
#include <string>
#include "Authority.h"
#include "Account.h"
#include "GameConfig.h"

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

    std::printf(failures ? "FAILED %d\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
