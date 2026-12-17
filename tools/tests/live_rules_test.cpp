// Unit tests for the live systems' rules headers (docs/TERRITORY_BRIEF.md).
// Build and run on the phone with tools/tests/run.sh. Prints PASS/FAIL lines
// and exits non-zero on any failure.

#include <cmath>
#include <cstdio>
#include <string>
#include "Authority.h"
#include "Account.h"
#include "GameConfig.h"
#include "TerritorySystem.h"
#include "VillainDirector.h"
#include "FateSystem.h"
#include "ResearchSystem.h"
#include "Services.h"
#include "Alts.h"
#include "Interact.h"
#include "Standing.h"
#include "SlaverCamps.h"
#include "LegendaryItems.h"
#include "RiftRuns.h"
#include "ForgeCraft.h"
#include "Tutorial.h"
#include "UltCharge.h"
#include "MagicSystem.h"
#include "UtilityPerks.h"
#include "TitleTree.h"
#include "HiddenMagic.h"
#include "EnemySkills.h"
#include "TownSystem.h"
// The game's Vector3 (Model.h, which needs Android's textures): the hall only needs these.
struct Vector3 { float x = 0.0f, y = 0.0f, z = 0.0f; };
#include "DungeonHall.h"
#include "DungeonStages.h"

static int failures = 0;
#define CHECK(cond) do { if (cond) std::printf("PASS %s\n", #cond); else { std::printf("FAIL %s (line %d)\n", #cond, __LINE__); failures++; } } while (0)

// Walks straight from one spot to the next at `speed`, a frame at a time, kept on the floor as the game
// keeps a body. True if it gets there; `off` counts frames whose body crossed a wall.
static bool walkHall(const std::vector<Vector3>& way, float r, float speed, float fps, int& off) {
    Vector3 p = way[0];
    for (size_t k = 1; k < way.size(); ++k) {
        bool there = false;
        for (int f = 0; f < (int) (60 * fps) && !there; ++f) {
            float dx = way[k].x - p.x, dz = way[k].z - p.z, d = std::sqrt(dx * dx + dz * dz), step = speed / fps;
            if (d < 0.3f) { there = true; break; }
            p.x += dx / d * std::min(step, d);
            p.z += dz / d * std::min(step, d);
            DungeonHall::collide(p, r, 0.0f, 0.0f);
            bool on = false;   // the body's middle is always on the floor itself
            for (const auto& q : DungeonHall::kFloor) on = on || (p.x >= q.x0 - 1e-3f && p.x <= q.x1 + 1e-3f && p.z >= q.z0 - 1e-3f && p.z <= q.z1 + 1e-3f);
            if (!on) off++;
        }
        if (!there) { std::printf("  stuck at %.2f, %.2f on the way to %.1f, %.1f (radius %.1f, %.1f m/s, %.0f fps)\n", p.x, p.z, way[k].x, way[k].z, r, speed, fps); return false; }
    }
    return true;
}

static void testHall() {
    using namespace DungeonHall;
    // Every spot a stage needs: the door, each room's pull, the ore, the boss; then all the way back.
    std::vector<Vector3> way = {kStart};
    const float oreX[kPullRooms] = {0.0f, 8.5f, 8.5f, -8.5f};
    for (int i = 0; i < kPullRooms; ++i) {
        way.push_back(kPullAt[i]);
        if (oreX[i] != 0.0f) { way.push_back({oreX[i], 0.0f, kPullAt[i].z}); way.push_back(kPullAt[i]); }
        way.push_back({0.0f, 0.0f, kPullAt[i].z});
    }
    way.push_back(kBossAt);
    for (int i = kPullRooms - 1; i >= 0; --i) way.push_back(kPullAt[i]);
    way.push_back(kStart);
    int off = 0, stuck = 0, walks = 0;
    for (float r : {0.1f, 0.4f, 0.6f, 1.0f})
        for (float speed : {1.2f, 4.0f, 7.0f, 14.0f})
            for (float fps : {20.0f, 30.0f, 60.0f, 120.0f}) { walks++; if (!walkHall(way, r, speed, fps, off)) stuck++; }
    std::printf("hall: %d walks there and back, %d stuck, %d frames off the floor\n", walks, stuck, off);
    CHECK(stuck == 0);
    CHECK(off == 0);
    // The walls still hold: pushed at from anywhere inside, a body never leaves the floor, nor comes
    // nearer a wall than its radius (a doorway's jambs apart).
    int through = 0, close = 0;
    for (float x = -13.0f; x <= 13.0f; x += 0.25f)
        for (float z = -60.0f; z <= 54.0f; z += 0.25f) {
            Vector3 p{x, 0.0f, z};
            collide(p, 0.4f, 0.0f, 0.0f);
            bool on = false;
            for (const auto& q : kFloor) on = on || (p.x >= q.x0 - 1e-3f && p.x <= q.x1 + 1e-3f && p.z >= q.z0 - 1e-3f && p.z <= q.z1 + 1e-3f);
            if (!on) through++;
            if (p.z < -57.0f + 0.399f || p.z > 51.0f - 0.399f || p.x < -11.0f + 0.399f || p.x > 11.0f - 0.399f) close++;
        }
    CHECK(through == 0);
    CHECK(close == 0);
    // Every stage of every dungeon, both difficulties, alone and in a band, and the rank trial's chain past
    // stage 10: pulls that fit the hall's rooms, none empty, the boss alone at the end. Rift runs too.
    int stages = 0, bad = 0;
    auto fits = [&](const std::vector<std::vector<EncounterWave>>& pulls) {
        bool ok = pulls.size() >= 2 && (int) pulls.size() <= kPullRooms + 1 && pulls.back().size() == 1 && pulls.back()[0].count == 1;
        for (const auto& g : pulls) {
            int n = 0;
            for (const auto& w : g) { n += w.count; ok = ok && w.count > 0 && !w.name.empty(); }
            ok = ok && n > 0;
        }
        return ok;
    };
    for (int d = 0; d < Dungeons::count(); ++d)
        for (int n = 1; n <= Dungeons::kStages; ++n)
            for (int tier = 0; tier < Dungeons::kTiers; ++tier)
                for (int band = 0; band < 2; ++band)
                    for (int extra = 0; extra < (n == Dungeons::kStages ? 6 : 1); ++extra) {
                        stages++;
                        auto s = Dungeons::stage(d, n, tier, band != 0, extra);
                        if (!s.bossPull || !fits(s.pulls)) { bad++; std::printf("  dungeon %d stage %d tier %d band %d\n", d, n, tier, band); }
                    }
    int halls[2] = {0, 0};
    for (int level = 1; level <= 30; ++level)
        for (uint32_t seed = 1; seed < 400; seed += 37) {
            stages++;
            auto run = Rifts::plan(level, seed);
            halls[run.hall & 1]++;
            if (!fits(run.stage.pulls)) { bad++; std::printf("  rift %d seed %u\n", level, seed); }
        }
    std::printf("hall: %d stages checked, %d wrong; rifts in hall 0: %d, hall 1: %d\n", stages, bad, halls[0], halls[1]);
    CHECK(bad == 0);
    CHECK(halls[0] > 0 && halls[1] > 0);
}

// The first fight's lessons, what the HUD may show, and the ultimates' charge.
static void testLessonsAndCharge() {
    {   // Done properly, in order, and only by the lesson's own action.
        Tutorial t;
        CHECK(!t.on() && !t.learning() && t.lessonsDone() == 0);
        t.begin();
        CHECK(!t.parried(false) && !t.cast(false) && !t.dodged(false) && !t.rolled(false) && t.step == Tutorial::ATTACK);
        CHECK(!t.landed(false) && !t.landed(false) && t.landed(false) && t.step == Tutorial::PARRY && t.lessonsDone() == 1);
        CHECK(!t.landed(false) && t.parried(false) && t.step == Tutorial::WAKE);
        for (int i = 0; i < 60 * 300; ++i) t.update(1 / 60.0f, false);   // the question waits as long as it's read
        CHECK(t.step == Tutorial::WAKE && t.learning());
        CHECK(t.woke() && t.step == Tutorial::MAGIC && t.cast(true) && t.dodged(true) && t.step == Tutorial::ROLL);
        CHECK(t.rolled(true) && t.step == Tutorial::FINISH && !t.learning() && t.on() && t.lessonsDone() == 5 && t.managed);
        for (int i = 0; i < 60 * 600; ++i) t.update(1 / 60.0f, true);
        CHECK(t.step == Tutorial::FINISH);
    }
    {   // Doing nothing, it moves on by itself to the question, then to the end.
        Tutorial t;
        t.begin();
        float secs = 0.0f;
        while (t.step != Tutorial::WAKE && secs < 300.0f) { t.update(1 / 60.0f, false); secs += 1 / 60.0f; }
        CHECK(t.step == Tutorial::WAKE && !t.managed && secs > 100.0f && secs < 115.0f);
        t.woke();
        while (t.step != Tutorial::FINISH && secs < 400.0f) { t.update(1 / 60.0f, true); secs += 1 / 60.0f; }
        CHECK(t.step == Tutorial::FINISH && secs < 225.0f);
        // A second try, the magic already awake: no second question.
        t.begin();
        t.landed(true); t.landed(true); t.landed(true);
        CHECK(t.parried(true) && t.step == Tutorial::MAGIC);
    }
    {   // The controls come one at a time, and none is ever taken away as the story goes on.
        using namespace HudUnlock;
        Progress p;
        p.earth = true;
        CHECK(mask(p) == 0);
        uint32_t had = 0;
        bool kept = true;
        auto next = [&] { uint32_t m = mask(p); kept = kept && (had & ~m) == 0; had = m; return m; };
        p.step = Tutorial::ATTACK; CHECK(next() == 0);
        p.step = Tutorial::PARRY; CHECK(next() == 0);
        p.step = Tutorial::WAKE; CHECK(next() == 0);
        p.step = Tutorial::MAGIC; CHECK(next() == MAGIC);
        p.step = Tutorial::DODGE; CHECK(next() == (MAGIC | DODGE));
        p.step = Tutorial::ROLL; CHECK(next() == (MAGIC | DODGE | ROLL));
        p.step = Tutorial::FINISH; CHECK(next() == (MAGIC | DODGE | ROLL));
        p.awake = p.dodge = p.roll = true;   // given, then the fight was left: they stay
        p.step = Tutorial::OFF; CHECK(next() == (MAGIC | DODGE | ROLL) && kept);
        p.step = Tutorial::OFF; p.taught = true; CHECK(next() == (MAGIC | DODGE | ROLL | QUESTS));
        p.wolvesGiven = true; CHECK(next() & TARGET);
        p.wolvesDone = true; CHECK((next() & MENU) && !(had & DUNGEONS));
        p.siloDone = true; CHECK(next() & DUNGEONS);
        p.earth = false; CHECK(!(next() & (FORGE | ULTIMATE | SETTLEMENT | COMMAND)));
        p.raidDone = true; CHECK((next() & FORGE) && !(had & ULTIMATE));
        p.collarBroken = true; CHECK((next() & ULTIMATE) && (had & SETTLEMENT) && !(had & COMMAND));
        p.freePlay = true; CHECK(next() == ALL && kept);
    }
    {   // One at a time, ten ordinary kills; in a streak fewer; and it waits, full, for as long as you like.
        UltCharge slow;
        int n = 0;
        while (!slow.ready() && n < 99) { slow.kill(0); ++n; for (int i = 0; i < 600; ++i) slow.update(1 / 60.0f); }
        CHECK(n == 10 && slow.streak == 0);
        for (int i = 0; i < 60 * 600; ++i) slow.update(1 / 60.0f);
        CHECK(slow.ready());
        UltCharge fast;
        n = 0;
        while (!fast.ready() && n < 99) { fast.kill(0); ++n; fast.update(1.0f); }
        CHECK(n >= 5 && n <= 7 && fast.streak == n);
        UltCharge elite, plain;
        elite.kill(1); plain.kill(0);
        CHECK(elite.charge > plain.charge * 2.0f);
        // Spent: empty, its own kills don't count, then they do again. Not charged, it can't be spent.
        CHECK(!plain.spend() && plain.charge > 0.0f);
        CHECK(fast.spend() && fast.charge == 0.0f && !fast.ready() && !fast.spend());
        for (int i = 0; i < 12; ++i) fast.kill(0);
        CHECK(fast.charge == 0.0f);
        fast.update(UltCharge::kSpentFor + 0.1f);
        fast.kill(0);
        CHECK(fast.charge > 0.09f && fast.streak == 1);
        fast.refund();
        CHECK(fast.ready());
    }
}

// The enemies' wits and skills (docs/ENEMY_SKILLS.md).
static void testEnemySkills() {
    using namespace EnemySkills;
    CHECK(knows(2, 4, 3) == 0.0f && knows(3, 0, 0) == 0.2f && knows(60, 0, 0) == 0.75f && knows(3, 1, 0) == 1.0f && knows(5, 0, 1) == 1.0f);
    CHECK(iq(1, 0, 0, 0.0f) == 0.0f && iq(31, 0, 0, 0.0f) == 0.5f && iq(60, 4, 4, 0.3f) == 1.0f);
    bool up = true;
    for (int cls = 0; cls < 5; cls++)
        for (int l = 1; l < 60; l++) {
            up = up && iq(l + 1, cls, 0, 0) >= iq(l, cls, 0, 0) && rating(l + 1, cls, 0) > rating(l, cls, 0);
            if (cls) up = up && iq(l, cls, 0, 0) > iq(l, cls - 1, 0, 0) && rating(l, cls, 0) > rating(l, cls - 1, 0);
        }
    CHECK(up);
    CHECK(forRace(MonsterRace::WOLF) == REND && forRace(MonsterRace::FROST_TROLL) == FROSTBITE && forRace(MonsterRace::FALLEN) == FIREBRAND);
    bool sane = true;
    for (int r = 0; r <= (int) MonsterRace::WOLF; r++) {
        const Skill& s = def(forRace((MonsterRace) r));
        sane = sane && s.name[0] && s.does[0] && s.seconds > 0 && s.share <= 0.1f && s.effect != EffectType::NONE;
    }
    CHECK(sane);
    // The same thing twice starts over; two different things add up.
    StatusEffectManager m;
    float left, dps;
    m.renew(EffectType::BLEED, 6, 4, "Bleeding"); m.update(3);
    m.renew(EffectType::BLEED, 6, 3, "Bleeding");
    CHECK(m.sum(EffectType::BLEED, left, dps) && left == 6 && dps == 4);
    m.renew(EffectType::POISON, 10, 2, "Poisoned"); m.renew(EffectType::SLOW, 4, 0, "Slowed");
    CHECK(m.getTotalDPS() == 6 && m.hasEffect(EffectType::SLOW));
    m.update(5); CHECK(!m.hasEffect(EffectType::SLOW) && m.hasEffect(EffectType::POISON));
    m.clear(); CHECK(m.getTotalDPS() == 0);
}

int main() {
    testLessonsAndCharge();
    testEnemySkills();
    testHall();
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
        CHECK(qs.size() == 22 * 5 && ids.size() == 22 * 5);
    }


    // --- The Broker's moves (VillainDirector.h) ---
    {
        using namespace Territory;
        using Villain::Move;
        GameConfig g;
        long long t0 = 1795000000;
        auto setup = [&](System& sys) {
            sys.reset(t0, g);
            sys.hire(60, 4);
            int m = indexOf("holding_marches");
            sys.editRun(m).state = State::BATTLE_READY;
            sys.battleResult(m, true, false, t0, g);   // held, garrisoned
            sys.editRun(indexOf("drover_tracks")).post = true;
            sys.editRun(indexOf("drover_tracks")).state = State::SCOUTED;
        };
        std::set<std::string> flags;
        Titles::revoke("fast_intel"); Titles::revoke("against_all_odds");

        // True lead: a card, struck fast and won: taken, and the fast-intel title.
        System sys; setup(sys);
        Villain::Director vd; vd.reset(t0, g);
        auto a = vd.fire(Move::TRUE_LEAD, t0, sys, g, flags);
        CHECK(a.ok && vd.leads().size() == 1 && vd.leads()[0].real == vd.leads()[0].reported);
        int lead = vd.leads()[0].id, target = vd.leads()[0].target;
        CHECK(sys.reachable(target) && sys.run(target).state != State::HELD);
        auto s = vd.act(lead, 0, t0 + 3600, sys, g);
        CHECK(s.ok && s.battle == target && vd.striking() == lead);
        CHECK(!vd.act(lead, 0, t0 + 3600, sys, g).ok);   // one battle at a time
        auto r = vd.strikeResult(true, t0 + 3600, sys, g, 1000.0f);
        CHECK(sys.run(target).state == State::HELD);
        CHECK(std::find(r.titles.begin(), r.titles.end(), "fast_intel") != r.titles.end());

        // False lead: the real garrison is reported x 1.8. Lost: troops lost.
        System s2; setup(s2);
        Villain::Director v2; v2.reset(t0, g);
        CHECK(v2.fire(Move::FALSE_LEAD, t0, s2, g, flags).ok);
        const auto& fl = v2.leads()[0];
        CHECK(fl.real == (int) (fl.reported * g.falseLeadMultiplier));
        int before = s2.playerWorld(g).bodies();
        CHECK(v2.act(fl.id, 0, t0, s2, g).ok);
        v2.strikeResult(false, t0, s2, g, 10.0f);
        CHECK(s2.playerWorld(g).bodies() < before);
        // Won against more than you had: Against All Odds.
        System s3; setup(s3);
        Villain::Director v3; v3.reset(t0, g);
        v3.fire(Move::FALSE_LEAD, t0, s3, g, flags);
        v3.act(v3.leads()[0].id, 0, t0 + 20 * 3600, s3, g);
        auto r3 = v3.strikeResult(true, t0 + 20 * 3600, s3, g, 1.0f);
        CHECK(std::find(r3.titles.begin(), r3.titles.end(), "against_all_odds") != r3.titles.end());
        CHECK(std::find(r3.titles.begin(), r3.titles.end(), "fast_intel") == r3.titles.end());   // false lead, and slow

        // Bandits: a route cut, a quest asked for; the quest done reopens it.
        System s4; setup(s4);
        Villain::Director v4; v4.reset(t0, g);
        auto b = v4.fire(Move::BANDITS, t0, s4, g, flags);
        CHECK(b.ok && b.startQuests.size() == 1);
        int cut = v4.leads()[0].target;
        CHECK(!s4.run(cut).route);
        flags.insert(b.startQuests[0]);
        v4.update(t0 + 60, s4, g, flags);
        CHECK(s4.run(cut).route && !v4.leads()[0].open);
        flags.clear();

        // Sacrifice: the weak target, and a foothold two or more roads away once struck.
        System s5; setup(s5);
        Villain::Director v5; v5.reset(t0, g);
        CHECK(v5.fire(Move::SACRIFICE, t0, s5, g, flags).ok);
        const auto sl = v5.leads()[0];
        CHECK(sl.other >= 0 && System::steps(sl.target, sl.other) >= 2);
        int footBefore = s5.run(sl.other).broker.bodies();
        v5.act(sl.id, 0, t0, s5, g);
        auto r5 = v5.strikeResult(true, t0, s5, g, 1000.0f);
        CHECK(s5.run(sl.target).state == State::HELD && s5.run(sl.other).broker.bodies() > footBefore);

        // Fork: attack A and C is attacked at once; reinforce C and A's window closes.
        System s6; setup(s6);
        Villain::Director v6; v6.reset(t0, g);
        CHECK(v6.fire(Move::FORK, t0, s6, g, flags).ok);
        const auto fk = v6.leads()[0];
        CHECK(fk.other == indexOf("holding_marches") && fk.via >= 0);
        v6.act(fk.id, 0, t0, s6, g);
        CHECK(s6.run(fk.other).state == State::UNDER_COUNTER || s6.run(fk.other).state == State::ENEMY);
        System s7; setup(s7);
        Villain::Director v7; v7.reset(t0, g);
        v7.fire(Move::FORK, t0, s7, g, flags);
        int walls = s7.run(v7.leads()[0].other).fortify;
        CHECK(v7.act(v7.leads()[0].id, 1, t0, s7, g).ok && s7.run(v7.leads()[0].other).fortify == walls + 2 && !v7.leads()[0].open);

        // Charge: not during shore-up; after it, a straight counterattack.
        System s8; setup(s8);
        Villain::Director v8; v8.reset(t0, g);
        auto ch = v8.fire(Move::CHARGE, t0, s8, g, flags);
        CHECK(ch.ok && s8.run(indexOf("holding_marches")).state == State::HELD);   // fell back to a lead
        CHECK(v8.fire(Move::CHARGE, t0 + 80 * 3600, s8, g, flags).ok && s8.run(indexOf("holding_marches")).state == State::UNDER_COUNTER);

        // The schedule: every 48 h, at most three caught up after a long gap; saved and restored.
        System s9; setup(s9);
        Villain::Director v9; v9.reset(t0, g);
        v9.update(t0 + 47 * 3600, s9, g, flags);
        CHECK(v9.leads().empty());
        v9.update(t0 + 30 * 86400, s9, g, flags);
        CHECK(v9.movesMade() == 3);
        CHECK(v9.nextMoveAt() > t0 + 30 * 86400);
        std::string vs = v9.serialize();
        Villain::Director back; back.deserialize(vs, t0, g);
        CHECK(back.serialize() == vs);

        // Tobin: after the reveal, a false lead never says "our man inside".
        std::set<std::string> revealed = {"tobin_revealed"};
        bool labelled = false;
        for (int k = 0; k < 20; ++k) {
            System sx; setup(sx);
            Villain::Director vx; vx.reset(t0 + k * 977, g);
            vx.fire(Move::FALSE_LEAD, t0, sx, g, revealed);
            if (!vx.leads().empty() && vx.leads()[0].inside) labelled = true;
        }
        CHECK(!labelled);
        Titles::revoke("fast_intel"); Titles::revoke("against_all_odds");
    }


    // --- Kill, trial or collar (FateSystem.h) ---
    {
        GameConfig g;
        long long t0 = 1795000000;
        Fate::Book b;
        CHECK(b.options(false, false, false).size() == 3);
        CHECK(b.options(true, true, false).size() == 5);
        CHECK(!b.choose(Fate::Choice::KILL, t0, g, Order::WARDEN, false, true, false).ok);   // nobody waiting
        b.await("a", "Osric Dell", 0);
        CHECK(!b.choose(Fate::Choice::GUARD, t0, g, Order::WARDEN, false, true, false).ok);  // not a Templar
        auto k = b.choose(Fate::Choice::KILL, t0, g, Order::WARDEN, false, true, false);
        CHECK(k.ok && b.feared == 1 && !b.pending.active);
        CHECK(b.bribeResist(g) > 0.09f && b.pledgeMult(g, false) < 0.91f);
        CHECK(b.pledgeMult(g, true) > b.pledgeMult(g, false));   // a Templar's kill costs fewer pledges
        // Trial: Sentinel halves the cost and the time.
        CHECK(Fate::Book::trialGold(g, false) == 500 && Fate::Book::trialGold(g, true) == 250);
        b.await("b", "Bennet Crale", 1);
        auto tr = b.choose(Fate::Choice::TRIAL, t0, g, Order::SENTINEL, false, false, true);
        CHECK(tr.ok && tr.goldCost == 250 && b.just == 1 && b.trust == 1 && b.trials.size() == 1);
        CHECK(b.resolveTrials(t0 + 11 * 3600).empty());
        CHECK(b.resolveTrials(t0 + 12 * 3600).size() == 1 && b.trials.empty());
        // Collar: the wall, the count, the soldiers; never softened.
        b.await("c", "Jory Kell", 5);
        auto co = b.choose(Fate::Choice::COLLAR, t0, g, Order::TEMPLAR, true, true, true);
        CHECK(co.ok && b.collarCount == 1 && b.likeHim == 1 && b.collarWall.size() == 1 && co.collarSoldiers == g.collarSoldiers);
        // The orders' fourth options.
        b.await("d", "Tom Arlow", 3);
        auto rel = b.choose(Fate::Choice::RELEASE, t0, g, Order::WARDEN, false, true, false);
        CHECK(rel.ok && rel.flag == "ex_enemy_d");
        b.await("e", "Linnet Grieve", 4);
        CHECK(b.choose(Fate::Choice::EXPOSE, t0, g, Order::SENTINEL, false, false, true).exposeRegion);
        // Saved and restored.
        b.await("f", "Harl Teague", 8);
        std::string s = b.serialize();
        Fate::Book back; back.deserialize(s);
        CHECK(back.serialize() == s && back.pending.active && back.collarWall[0] == "Jory Kell");
        // Collar drain once the heart exists.
        Territory::System sys; sys.reset(t0, g);
        float full = sys.playerEffective(g, 10, false);
        CHECK(sys.playerEffective(g, 10, true) < full);
    }


    // --- Research (ResearchSystem.h) ---
    {
        GameConfig g;
        long long t0 = 1795000000;
        CHECK(Research::Lab::open(0, false, g) == 0 && Research::Lab::open(1, false, g) == 1 && Research::Lab::open(3, false, g) == 2 && Research::Lab::open(3, true, g) == 3);
        Research::Lab lab;
        CHECK(!lab.start("forge_2", t0, 1, g).ok);                    // needs forge_1
        auto st = lab.start("forge_1", t0, 1, g);
        CHECK(st.ok && st.gold == 600 + g.researchDailyWage);
        CHECK(!lab.start("cast_1", t0, 1, g).ok);                     // one researcher
        CHECK(lab.update(t0 + 3 * 3600).empty());
        CHECK(lab.update(t0 + 4 * 3600).size() == 1 && lab.done.count("forge_1"));
        // A long study: paid a day, it pauses at 24 h; progress kept; paying resumes it.
        lab.start("forge_2", t0, 1, g);
        lab.update(t0 + 20 * 3600);
        CHECK(lab.done.count("forge_2"));
        lab.start("forge_3", t0 + 20 * 3600, 1, g);                   // 40 h, paid to t0 + 44 h
        lab.update(t0 + 50 * 3600);
        CHECK(lab.slots[0].paused(t0 + 50 * 3600));
        double at = lab.slots[0].doneSeconds;
        CHECK(at >= 24 * 3600 - 1 && at <= 24 * 3600 + 1);
        lab.update(t0 + 70 * 3600);
        CHECK(lab.slots[0].doneSeconds == at);                         // nothing while unpaid
        CHECK(lab.pay(0, t0 + 70 * 3600, g).ok);
        CHECK(!lab.slots[0].paused(t0 + 70 * 3600));
        CHECK(lab.update(t0 + 85 * 3600).empty());                     // 39 h
        CHECK(lab.update(t0 + 86 * 3600).size() == 1 && lab.done.count("forge_3"));
        // Saved mid-study.
        lab.start("net_intel", t0, 2, g);
        lab.update(t0 + 3600);
        std::string s = lab.serialize();
        Research::Lab back; back.deserialize(s);
        CHECK(back.serialize() == s);
        CHECK(lab.intelMult() == 1.0f);
        lab.update(t0 + 6 * 3600);
        CHECK(lab.intelMult() < 1.0f);
    }


    // --- Server stubs (Services.h) ---
    {
        auto& h = Services::hub();
        CHECK(h.band.members().size() == 3 && h.band.pledgedFighters(8).size() == 2 && !h.band.canSplit());
        CHECK(!h.market.list({"sword", 100}) && h.market.browse().empty());
        int granted = 0;
        h.store.grant = [&](int n) { granted += n; };
        CHECK(h.store.purchase("shards_100") && granted == 100);
        CHECK(!h.store.purchase("shards_x") && !h.store.purchase("nothing"));
        CHECK(h.integrity.clean());
        h.integrity.note("input_timing", "50 taps at 20 ms");
        h.integrity.note("weather", "nice");
        CHECK(h.integrity.wouldFlag.size() == 1);
        h.leaderboard.submit("stages", "A", 10); h.leaderboard.submit("stages", "B", 30); h.leaderboard.submit("stages", "A", 40);
        auto top = h.leaderboard.top("stages", 1);
        CHECK(top.size() == 1 && top[0].first == "A" && top[0].second == 40);
        // The daily craft cap through the debug setter.
        LocalAuthority& la = localAuthority();
        la.debugSetCrafted(la.config().craftDailyCap - 1);
        CHECK(la.requestCraft(1) && !la.requestCraft(1));
    }

    // Alts (section 9): five slots, an armour set is one, gold one capped at 5000;
    // carried gear scales to the new level and grows back with it.
    {
        GameConfig cfg;
        auto armour = [](Slot sl, ArmorClass c) { auto i = std::make_shared<Item>("Vanguard piece", sl); i->setArmorClass(c); i->getStats().defense = 40; return i; };
        auto sword = std::make_shared<Item>("Longsword", Slot::HAND_R);
        sword->getStats().rawDamage = 100; sword->getStats().attack = 20; sword->getStats().durability = 70;
        std::vector<CarryPick> picks = {
            {{sword}, 0},
            {{armour(Slot::TORSO, ArmorClass::HEAVY), armour(Slot::LEG_L, ArmorClass::HEAVY), armour(Slot::HEAD, ArmorClass::HEAVY)}, 0},
            {{}, 5000},
        };
        CHECK(Alts::check(picks, cfg).empty());
        auto five = picks;
        five.push_back({{std::make_shared<Item>("Ring", Slot::FINGER_L1)}, 0});
        five.push_back({{std::make_shared<Item>("Amulet", Slot::NECKLACE)}, 0});
        CHECK(Alts::check(five, cfg).empty());
        auto six = five;
        six.push_back({{std::make_shared<Item>("Earring", Slot::EARRING_L)}, 0});
        CHECK(!Alts::check(six, cfg).empty());                                                    // a sixth slot
        CHECK(!Alts::check({{{}, 5001}}, cfg).empty());                                            // over the gold cap
        CHECK(!Alts::check({{{}, 100}, {{}, 100}}, cfg).empty());                                  // gold twice
        CHECK(!Alts::check({{{sword, armour(Slot::TORSO, ArmorClass::HEAVY)}, 0}}, cfg).empty());  // a sword in a set
        CHECK(!Alts::check({{{armour(Slot::TORSO, ArmorClass::HEAVY), armour(Slot::TORSO, ArmorClass::HEAVY)}, 0}}, cfg).empty());
        CHECK(!Alts::check({{{armour(Slot::TORSO, ArmorClass::HEAVY), armour(Slot::HEAD, ArmorClass::LIGHT)}, 0}}, cfg).empty());
        CHECK(!Alts::check({{{sword}, 0}, {{sword}, 0}}, cfg).empty());                            // the same item twice

        // Giving is permanent: the items leave the giver's pack, the gold its purse.
        std::vector<std::shared_ptr<Item>> pack;
        for (const auto& p : five) for (const auto& it : p.items) pack.push_back(it);
        auto spare = std::make_shared<Item>("Dagger", Slot::HAND_L);
        pack.push_back(spare);
        const std::string swordBefore = sword->serialize();
        int purse = 4000;
        CHECK(!Alts::transfer(picks, pack, purse, 20, 1, cfg).error.empty() && purse == 4000 && pack.size() == 7);   // not enough gold: nothing moves
        purse = 6000;
        auto got = Alts::transfer(picks, pack, purse, 20, 1, cfg);
        CHECK(got.error.empty() && got.items.size() == 4 && got.gold == 5000);
        CHECK(purse == 1000 && pack.size() == 3);                                                 // ring, amulet, dagger stay
        CHECK(std::find(pack.begin(), pack.end(), sword) == pack.end() && got.items[0] == sword); // the same item, moved
        CHECK(!Alts::transfer({{{sword}, 0}}, pack, purse, 20, 1, cfg).error.empty());            // gone: can't be given twice
        auto& s1 = got.items[0];
        CHECK(s1->getScaledToLevel() == 20 && s1->getStats().rawDamage == 5.0f && s1->getStats().durability == 70.0f);
        // Saved and loaded scaled, then grown back.
        auto back = Item::deserialize(s1->serialize());
        CHECK(back && back->getScaledToLevel() == 20 && back->getStats().rawDamage == 5.0f);
        back->scaleFor(10);
        CHECK(back->getStats().rawDamage == 50.0f && back->getStats().attack == 10.0f);
        back->scaleFor(20);
        CHECK(back->getScaledToLevel() == 0 && back->getStats().rawDamage == 100.0f);
        CHECK(back->serialize() == swordBefore);
        // An old save's item (no scaling field) loads unscaled.
        std::string old = swordBefore;
        old = old.substr(0, old.rfind('#'));
        auto oldItem = Item::deserialize(old);
        CHECK(oldItem && oldItem->getScaledToLevel() == 0 && oldItem->getStats().rawDamage == 100.0f);
    }

    // One button (Interact.h): the closest thing in reach inside the cone in front wins.
    {
        using namespace Interact;
        std::vector<Candidate> c = {
            {Kind::TALK, Source::NPC, 1, 0.0f, 2.0f, 2.4f, false, "Rewi"},      // 2 m straight ahead (yaw 0 faces +z)
            {Kind::OPEN, Source::OBJECT, 7, 1.5f, 1.2f, 2.5f, false, "Locker"},  // nearer, but 51 degrees off
            {Kind::MINE, Source::VEIN, 0, 0.0f, -2.0f, 2.6f, false, "Vein"},     // behind
        };
        Target none;
        Target t = pick(c, 0, 0, 0.0f, none);
        CHECK(t.kind == Kind::TALK && t.id == 1);
        t = pick(c, 0, 0, 180.0f, none);                       // turned round: the vein behind
        CHECK(t.kind == Kind::MINE);
        t = pick(c, 0, 0, 51.0f, none);                        // facing the locker
        CHECK(t.kind == Kind::OPEN && t.id == 7);
        CHECK(pick(c, 0, 0, 90.0f, none).kind == Kind::NONE);  // nothing to the right
        CHECK(pick(c, 0.0f, 0.3f, 90.0f, none).kind == Kind::TALK);   // 1.7 m off: within 75% of its reach, any facing
        // Right up against it, facing doesn't matter.
        CHECK(pick(c, 0.0f, 1.3f, 90.0f, none).kind == Kind::TALK);
        // Out of reach: nothing.
        CHECK(pick(c, 0, -10.0f, 0.0f, none).kind == Kind::NONE);
        // An area (a town plot) only when nothing else is in reach.
        std::vector<Candidate> a = c;
        a.push_back({Kind::BUILD, Source::PLOT, 3, 0.0f, 0.0f, 1.0f, true, "Farm"});
        CHECK(pick(a, 0, 0, 0.0f, none).kind == Kind::TALK);
        CHECK(pick(a, 0, 0, 90.0f, none).kind == Kind::BUILD);
        // The current target holds a little past its cone (no flicker on the edge).
        Target held = pick(c, 0, 0, 0.0f, none);
        CHECK(pick(c, 0, 0, 36.0f, held).kind == Kind::TALK);
        CHECK(pick(c, 0, 0, 36.0f, none).kind == Kind::OPEN);   // fresh, the nearer locker
        CHECK(pick(c, 0, 0, 40.0f, held).kind == Kind::TALK);
        CHECK(pick(c, 0, 0, 44.0f, held).kind == Kind::OPEN);   // past the held margin
    }

    // Dialogue standing (docs/story/DIALOGUE_AND_STANDING.md).
    {
        using namespace Standing;
        Ledger L;
        // Starting scores and bands.
        CHECK(L.npcScore("Sgt. Rewi") == 30 && L.npcBand("Sgt. Rewi") == Band::Friendly);
        CHECK(L.npcScore("Ardan") == -20 && L.npcBand("Ardan") == Band::Displeased);
        CHECK(L.factionScore("horde") == -30 && L.factionScore("free_cities") == 0);
        CHECK(bandOf(25) == Band::Friendly && bandOf(24) == Band::Neutral && bandOf(-14) == Band::Neutral);
        CHECK(bandOf(-15) == Band::Displeased && bandOf(-49) == Band::Displeased && bandOf(-50) == Band::Hated);
        // Two traits add: Haska loves Kind (+5 notable) and loves Funny (+5).
        Reaction kf; kf.traits = {Trait::Kind, Trait::Funny}; kf.size = Size::Notable;
        CHECK(Ledger::deltaFor("Haska", kf) == 10);
        // A response: Haska spoken to, Rewi and Hale witnesses (half, towards zero).
        auto n = L.respond("cp1", kf, "Haska", {"Sgt. Rewi", "Pvt. Hale"});
        CHECK(L.npcScore("Haska") == 10);
        CHECK(L.npcScore("Sgt. Rewi") == 30 - 1);   // Funny disliked: -3 notable, halved towards zero = -1
        CHECK(L.npcScore("Pvt. Hale") == 30 + 4);   // Kind liked +3, Funny loved +5 = 8, halved = 4
        CHECK(L.mercy() == 3 && L.iron() == 0);      // Kind feeds Mercy once per response
        CHECK(L.factionScore("council") == -20 + 2); // Haska's +10, a quarter = 2; witnesses don't feed
        CHECK(n.size() == 3 && n[0].who == "Haska" && n[0].approves && n[1].who == "Sgt. Rewi" && !n[1].approves);
        // No farming: the same choice point again changes nothing.
        CHECK(L.respond("cp1", kf, "Haska").empty() && L.npcScore("Haska") == 10 && L.mercy() == 3);
        // An override replaces the tastes for that NPC.
        Reaction ov; ov.traits = {Trait::Ruthless}; ov.size = Size::Major; ov.overrides = {{"Haska", 7}};
        L.respond("cp2", ov, "Haska");
        CHECK(L.npcScore("Haska") == 17 && L.iron() == 5);
        // Clamp, Red, refusal and amends.
        L.setNpc("Tarrow", -95);
        Reaction dm; dm.traits = {Trait::Dismissive}; dm.size = Size::Major;
        L.respond("cp3", dm, "Tarrow");
        CHECK(L.npcScore("Tarrow") == -100 && L.refuses("Tarrow"));
        L.finishAmends("Tarrow");
        CHECK(L.npcScore("Tarrow") == kAmendsScore && L.npcBand("Tarrow") == Band::Displeased && !L.refuses("Tarrow"));
        L.setNpc("The Broker", -80);
        CHECK(!L.refuses("The Broker"));   // enemies never refuse
        // Gifts: loved +2, once a day, never past +50, not at Red.
        L.setNpc("Grell", 49);
        CHECK(L.give("Grell", Gift::Food, 100) == Ledger::GiftResult::Loved && L.npcScore("Grell") == 50);
        CHECK(L.give("Grell", Gift::Food, 100) == Ledger::GiftResult::AlreadyToday);
        CHECK(L.give("Grell", Gift::Food, 101) == Ledger::GiftResult::Loved && L.npcScore("Grell") == 50);
        CHECK(L.give("Grell", Gift::Iron, 102) == Ledger::GiftResult::Nothing);
        L.setNpc("Harrow", -60);
        CHECK(L.give("Harrow", Gift::Steel, 100) == Ledger::GiftResult::Refused);
        // Favours: White and up, once a day, +2.
        CHECK(!L.favourOpen("Harrow", 100) && L.favourOpen("Grell", 100));
        L.markFavourTaken("Grell", 100);
        CHECK(!L.favourOpen("Grell", 100) && L.favourOpen("Grell", 101));
        L.favourDone("Ennis Marlow");
        CHECK(L.npcScore("Ennis Marlow") == 2);
        // Boss verdicts and reputation.
        Ledger R;
        for (int i = 0; i < 4; i++) R.verdict(Ledger::Verdict::Trial);
        CHECK(R.mercy() == 20 && R.reputation() == Reputation::Just);
        for (int i = 0; i < 5; i++) R.verdict(Ledger::Verdict::Collar);
        CHECK(R.collars() == 5 && R.reputation() == Reputation::LikeHim);
        // Faction moves directly; quarter rule rounds towards zero.
        Reaction fx; fx.factions = {{"deep", -25}};
        L.respond("cp4", fx, "");
        CHECK(L.factionScore("deep") == -55 && L.factionBand("deep") == Band::Hated);
        L.payFine("deep");
        CHECK(L.factionScore("deep") == kAmendsScore);
        // The last battle.
        Ledger B;
        B.setNpc("Haska", 40); B.setRole("Haska", Role::Beasts);
        CHECK(B.lastBattleFate("Haska", true, false) == BattleFate::HeroMoment);
        CHECK(B.lastBattleFate("Haska", false, false) == BattleFate::Survives);
        B.setRole("Haska", Role::Quays);
        CHECK(B.lastBattleFate("Haska", false, false) == BattleFate::Falls);
        B.setNpc("Tamsin", 0); B.setRole("Tamsin", Role::Healers);
        CHECK(B.lastBattleFate("Tamsin", false, false) == BattleFate::Falls);
        CHECK(B.lastBattleFate("Tamsin", false, true) == BattleFate::Survives);
        B.setNpc("Grell", -20);
        CHECK(B.lastBattleFate("Grell", true, true) == BattleFate::Absent);
        CHECK(B.lastBattleFate("Sister Mary", false, false) == BattleFate::Survives);   // book-protected
        CHECK(B.musterStrength(0.0f) == 0 + 1 + 1 && B.musterStrength(1.0f) == 6);
        // Save round trip.
        std::string s = L.serialize();
        CHECK(s.find(',') == std::string::npos && s.find('|') == std::string::npos && s.find(';') == std::string::npos);
        Ledger L2;
        CHECK(L2.deserialize(s) && L2.serialize() == s && L2.npcScore("Haska") == 17 && L2.made("cp1") && L2.giftedToday("Grell", 102));
        CHECK(!L2.deserialize("not a ledger"));
        // Choice ids are stable and distinct.
        CHECK(autoChoiceId("Haska", "a") == autoChoiceId("Haska", "a") && autoChoiceId("Haska", "a") != autoChoiceId("Haska", "b"));
    }

    // Slaver camps (SlaverCamps.h): held, fought, freed, retaken stronger; the save round trip.
    {
        using namespace Slavers;
        Camps C;
        long long t0 = 1795000000;
        CHECK(count() == 4 && C.held(0) && C.held(3) && !C.held(4) && C.tier(0) == 0);
        CHECK(C.captives(0) >= 3 && C.captives(0) <= 6);
        CHECK(C.heldNear(sites()[1].x + 5, sites()[1].z, kEnterRadius) == 1 && C.heldNear(0, 0, kEnterRadius) == -1);
        auto w = C.waves(0);
        CHECK(w.size() == 2 && w[1][0].foe == Foe::MASTER_WOLF && C.waves(1)[1][0].foe == Foe::MASTER_BOUDA);
        int caged = C.captives(2);
        Freed f = C.free(2, t0, true);
        CHECK(f.captives == caged && f.settlers + f.fighters == caged && f.fighters >= 1 && f.gold > 0 && !C.held(2));
        CHECK(C.free(2, t0, true).captives == 0);                      // nothing to free twice
        CHECK(C.heldNear(sites()[2].x, sites()[2].z, kEnterRadius) == -1);
        CHECK(C.refresh(t0 + kRetakeSeconds - 1).empty() && !C.held(2));
        auto back = C.refresh(t0 + kRetakeSeconds);
        CHECK(back.size() == 1 && back[0] == 2 && C.held(2) && C.tier(2) == 1 && C.totalFreed() == caged);
        for (int k = 0; k < 6; ++k) { C.free(2, t0 + k * 100000, true); C.refresh(t0 + (k + 1) * 100000); }
        CHECK(C.tier(2) == kMaxTier && C.waves(2)[0].size() == 3);   // a veteran with the guards from tier 3
        std::string s = C.serialize();
        CHECK(s.find('|') == std::string::npos);
        Camps D;
        CHECK(D.deserialize(s) && D.serialize() == s && D.timesFreed(2) == C.timesFreed(2) && D.totalFreed() == C.totalFreed());
        CHECK(!D.deserialize("junk") && D.serialize() == s);
        C.debugSet(1, true, t0);
        CHECK(!C.held(1) && C.retakeAt(1) == t0 + kRetakeSeconds);
        // No settlement yet: the settlers wait at the den, counted, and go up to it once it's founded.
        CHECK(f.waiting == 0 && C.waiting() == 0);
        Freed g = C.free(0, t0, false);
        CHECK(g.waiting == g.settlers && g.settlers > 0 && C.waiting() == g.settlers);
        Camps E;
        CHECK(E.deserialize(C.serialize()) && E.waiting() == g.settlers && E.totalFreed() == C.totalFreed());
        CHECK(E.deserialize("0,0,0;0,0,0;0,0,0;0,0,0#5") && E.totalFreed() == 5 && E.waiting() == 0);   // older saves
        CHECK(C.settleWaiting() == g.settlers && C.waiting() == 0);
        float gx, gz, gy;
        guardSpot(0, 0, 5, gx, gz, gy);
        CHECK(std::fabs(gx - sites()[0].x) < 8.0f && std::fabs(gz - sites()[0].z) < 8.0f);
        CHECK(std::string(thanks(0, 0)).size() > 10);
    }

    // Legendaries (Legendary.h): one per weapon kind; a named drop saves its effect and is given once.
    {
        bool everyKind = true;
        for (int i = 1; i < Legend::COUNT; ++i) everyKind = everyKind && Legend::forKind(Legend::def(i).kind) == i && Legend::def(i).text[0];
        CHECK(Legend::COUNT - 1 == 13 && everyKind && Legend::forKind(WeaponKind::SHIELD) == Legend::NONE);
        auto g = LegendaryItems::named(WeaponKind::GREATSWORD, 10, 40.0f);
        CHECK(g && g->getLegend() == Legend::FAULTLINE && g->giftsLeft() == 1 && g->getWeaponKind() == WeaponKind::GREATSWORD &&
              g->getStats().rawDamage >= 48.0f && g->getRank() == EquipmentRank::LEGENDARY);
        auto back = Item::deserialize(g->serialize());
        CHECK(back && back->getLegend() == Legend::FAULTLINE && back->giftsLeft() == 1 && back->getName() == "Faultline");
        Item plain("Iron Sword", Slot::HAND_R);
        std::string old = plain.serialize();
        old = old.substr(0, old.rfind('#'));   // a save from before legendaries
        auto oldBack = Item::deserialize(old);
        CHECK(oldBack && oldBack->getLegend() == 0 && oldBack->giftsLeft() == -1);
        // Given once to another character, then bound.
        GameConfig gc;
        std::vector<std::shared_ptr<Item>> pack1 = {g};
        int gold1 = 0;
        auto first = Alts::transfer({{{g}, 0}}, pack1, gold1, 10, 1, gc);
        CHECK(first.error.empty() && g->giftsLeft() == 0);
        std::vector<std::shared_ptr<Item>> pack2 = {g};
        auto second = Alts::transfer({{{g}, 0}}, pack2, gold1, 1, 1, gc);
        CHECK(!second.error.empty() && pack2.size() == 1);
    }

    // Rift runs (RiftRuns.h): currents by level, the same seed the same tear, the pay and the ladder.
    {
        CHECK(Rifts::currentsAt(1) == 1 && Rifts::currentsAt(5) == 2 && Rifts::currentsAt(13) == 4 && Rifts::currentsAt(60) == 4);
        CHECK(Rifts::enemyLevel(1) == 3 && Rifts::enemyLevel(99) == Rifts::kMaxLevel + 2);
        bool distinct = true, same = true, varies = false;
        for (uint32_t seed = 1; seed < 200; ++seed)
            for (int lv : {1, 4, 5, 9, 13, 40}) {
                uint16_t c = Rifts::rollCurrents(lv, seed);
                if (Rifts::countCurrents(c) != Rifts::currentsAt(lv)) distinct = false;
                if (c != Rifts::rollCurrents(lv, seed)) same = false;
                if (c != Rifts::rollCurrents(lv, seed + 1)) varies = true;
            }
        CHECK(distinct && same && varies);
        CHECK(Rifts::affixesFor(Rifts::SWIFT_TIDE | Rifts::UNBENDING | Rifts::THICK_HIDES) == (1 | 16));
        CHECK(Rifts::healthMul(Rifts::THICK_HIDES) > 1.0f && Rifts::damageMul(0) == 1.0f);
        // The plan: four rooms then the lord alone; no room over six (kMaxLivePull); a commander from 5.
        bool shape = true;
        for (uint32_t seed = 1; seed < 60; ++seed)
            for (int lv : {1, 3, 5, 12, 30, 60}) {
                Rifts::Plan pl = Rifts::plan(lv, seed);
                if (pl.stage.pulls.size() != 5 || pl.stage.pulls.back().size() != 1 || !pl.stage.bossPull) shape = false;
                for (size_t r = 0; r + 1 < pl.stage.pulls.size(); ++r) if (pl.stage.pulls[r].size() > 6 || pl.stage.pulls[r].empty()) shape = false;
                if (pl.stage.pulls.back()[0].cls != (lv >= 5 ? MonsterClass::COMMANDER : MonsterClass::CAPTAIN)) shape = false;
                if (pl.lord.find("Tear-Lord") == std::string::npos || pl.stage.level != lv + 2) shape = false;
            }
        CHECK(shape);
        // Pay: in time opens one, under half opens two, over time half the gold and nothing opened.
        Rifts::Pay inTime = Rifts::pay(6, Rifts::SWIFT_TIDE, 200.0f, false);
        Rifts::Pay fast = Rifts::pay(6, Rifts::SWIFT_TIDE, 120.0f, false);
        Rifts::Pay late = Rifts::pay(6, Rifts::SWIFT_TIDE, 400.0f, false);
        CHECK(inTime.opens == 1 && fast.opens == 2 && late.opens == 0);
        CHECK(late.gold * 2 <= inTime.gold + 1 && late.salvage < inTime.salvage);
        CHECK(Rifts::pay(10, 0, 100.0f, true).stones == 1 && Rifts::pay(10, 0, 100.0f, false).stones == 0 && Rifts::pay(9, 0, 100.0f, true).stones == 0);
        CHECK(Rifts::pay(10, Rifts::SWIFT_TIDE | Rifts::RED_MOON, 100.0f, false).gold > Rifts::pay(10, Rifts::SWIFT_TIDE, 100.0f, false).gold);
        // The ladder: a timed close raises it, a fall doesn't; every run reseeds; it saves and loads.
        Rifts::Progress pr;
        CHECK(pr.canRun(1) && !pr.canRun(2));
        uint32_t s0 = pr.seed;
        pr.closed(1, 2);
        CHECK(pr.open == 3 && pr.best == 1 && pr.seed != s0 && pr.runs == 1);
        pr.failed();
        CHECK(pr.open == 3 && pr.runs == 2);
        pr.closed(3, 0);
        CHECK(pr.open == 3 && pr.best == 1);
        pr.salvage = 17;
        Rifts::Progress back;
        back.deserialize(pr.serialize());
        CHECK(back.open == 3 && back.best == 1 && back.seed == pr.seed && back.salvage == 17 && back.runs == 3);
        Rifts::Progress junk;
        junk.deserialize("x:y");
        CHECK(junk.open == 1 && junk.seed != 0);
        Rifts::Progress top;
        top.closed(Rifts::kMaxLevel, 2);
        CHECK(top.open == Rifts::kMaxLevel);
    }

    // The anvil by hand (ForgeCraft::anvil): work, Strength, Smithing, Dexterity, the forge.
    {
        using namespace ForgeCraft;
        const auto& plain = techniques()[0];
        const auto& heart = techniques()[5];
        Smith novice;   // Smithing 1, no Strength, no Dexterity, no forge
        Anvil a0 = anvil(novice, plain, (int) MetalType::IRON);
        // A plain iron piece takes the technique's 3 blows at 75% (as the fixed count did).
        CHECK(a0.minBlows == 2 && a0.maxBlows == 8 && typicalBlows(a0) == 3);
        CHECK(a0.soften == 1.0f && a0.floor == 0.0f && std::fabs(a0.spot / plain.spot - smithingReach(1)) < 0.01f);
        // Harder metal takes more work; Strength takes fewer blows, never under the floor.
        Anvil hard = anvil(novice, heart, (int) MetalType::MITHRIL);
        CHECK(hard.work > a0.work * 3.0f && typicalBlows(hard) > typicalBlows(a0));
        Smith strong = novice; strong.strength = 300;
        Anvil hardStrong = anvil(strong, heart, (int) MetalType::MITHRIL);
        CHECK(typicalBlows(hardStrong) < typicalBlows(hard) && typicalBlows(hardStrong) >= hardStrong.minBlows);
        CHECK(typicalBlows(anvil(strong, plain, (int) MetalType::IRON)) == 2);   // the floor: never one blow
        CHECK(strengthWork(0) == 1.0f && strengthWork(100000) <= 2.2f);
        // Smithing widens the hot spot (not Dexterity); Dexterity softens misses (not the spot).
        Smith master = novice; master.level = 100;
        CHECK(std::fabs(anvil(master, plain, 0).spot / plain.spot - 1.35f) < 0.01f);
        Smith deft = novice; deft.dexterity = 100000;
        Anvil ad = anvil(deft, plain, 0);
        CHECK(std::fabs(ad.spot - a0.spot) < 0.001f && ad.soften > 1.59f && ad.soften <= 1.6f && ad.floor > 0.19f && ad.floor <= 0.2f);
        // A better forge heats faster and burns later; no forge is a level 1 hearth.
        Smith forge5 = novice; forge5.forgeLevel = 5;
        CHECK(anvil(forge5, plain, 0).heatRate > a0.heatRate * 2.0f && anvil(forge5, plain, 0).burnGrace > a0.burnGrace * 2.0f);
        CHECK(forgeHeatLevel(novice) == 1);
        // Blows: a miss does no work; cold steel counts for less; the row has 18 fields.
        CHECK(blowWork(1.0f, 0.0f) == 0.0f && std::fabs(blowWork(1.0f, 1.0f) - 1.0f) < 0.001f);
        CHECK(heatWorth(kHeatOut) == 1.0f && heatWorth(0.3f) < 0.5f);
        std::string row = anvilRow(a0, novice);
        int bars = 0; for (char ch : row) bars += ch == '|';
        CHECK(row.rfind("A|", 0) == 0 && bars == 17);
    }

    {   // The element counter cycle (DEV_BRIEF Task 4): earth > wind > water > fire > earth
        using M = MagicSystem;
        CHECK(M::isStrongerThan(Element::EARTH, Element::WIND) && M::isStrongerThan(Element::WIND, Element::WATER));
        CHECK(M::isStrongerThan(Element::WATER, Element::FIRE) && M::isStrongerThan(Element::FIRE, Element::EARTH));
        CHECK(!M::isStrongerThan(Element::WIND, Element::EARTH) && !M::isStrongerThan(Element::EARTH, Element::WATER));
        CHECK(M::counterMult(Element::EARTH, Element::WIND) > 1.0f && M::counterMult(Element::WIND, Element::EARTH) < 1.0f);
        CHECK(M::counterMult(Element::FIRE, Element::FIRE) == 1.0f && M::counterMult(Element::LIGHT, Element::WIND) == 1.0f);
        CHECK(M::getWardNegation(Element::WATER, Element::WIND) == 0.75f && M::getWardNegation(Element::WATER, Element::FIRE) == 1.0f);
    }

    {   // Utility perks (UtilityPerks.h): held by rank and level, counted per effect
        using namespace UtilityPerks;
        auto setAt = [](Skill sk, int rank, int level) {
            Set s;
            for (const auto& d : all()) if (d.skill == sk && held(d, rank, level)) s.n[d.effect]++;
            return s;
        };
        CHECK(setAt(ATHLETICISM, 0, 0).runMult() == 1.0f);                       // untrained: nothing
        CHECK(setAt(ATHLETICISM, 0, 1).has(ATH_SPRINT) && !setAt(ATHLETICISM, 0, 4).has(ATH_STAMINA));
        CHECK(setAt(ATHLETICISM, 2, 15).count(ATH_STRIDE) == 3 && setAt(ATHLETICISM, 2, 15).count(ATH_LIGHT_STEP) == 2);
        CHECK(std::fabs(setAt(ATHLETICISM, 1, 10).dodgeCostMult() - 0.84f) < 0.001f);
        CHECK(setAt(SNEAK, 1, 1).ambushMult() == 2.0f && setAt(SNEAK, 3, 1).ambushMult() > 3.0f);
        CHECK(setAt(SNEAK, 5, 1).noticeMult() <= 0.5f && setAt(SNEAK, 0, 1).noticeMult() < 1.0f);
        CHECK(setAt(LOCKPICKING, 0, 0).lockTier() == 0 && setAt(LOCKPICKING, 2, 1).lockTier() == 3 && setAt(LOCKPICKING, 5, 1).lockTier() == 6);
        CHECK(setAt(SUMMONING, 0, 1).shades() == 1 && setAt(SUMMONING, 5, 1).shades() == 4 && setAt(SUMMONING, 0, 0).shades() == 0);
        CHECK(setAt(SUPPORT, 0, 1).mendPerSec(true) == 0.0f && setAt(SUPPORT, 5, 1).mendPerSec(true) > 0.0f);
        CHECK(setAt(APPRAISAL, 3, 1).buyMult() < 1.0f && setAt(APPRAISAL, 1, 1).sellMult() > 1.0f);
        CHECK(setAt(MINING, 5, 20).mineRegrow() == 0.25f && setAt(MINING, 4, 10).mineExtraOre() == 3);
        bool named = true; for (const auto& d : all()) named = named && d.name && *d.name && d.about && *d.about && d.rank >= 0 && d.rank <= 5 && d.level >= 1 && d.level <= 30;
        CHECK(named);
    }

    {   // The title tree (TitleTree.h): families, ranks, names, one family once, unlearn, save
        using namespace TitleTree;
        std::map<std::string, int> lv;
        auto L = [&](const std::string& n) { auto it = lv.find(n); return it == lv.end() ? 1 : it->second; };
        bool allTracks = true;
        for (const auto& f : families()) for (const auto& t : f.tracks) allTracks = allTracks && track(t) && !track(t)->nodes.empty();
        CHECK(allTracks && families().size() == 26);
        Tree t;
        int fire = t.add("Fire", -1, 0, 0, 0, -90);
        CHECK(fire == 0 && t.title(0, L) == "Apprentice fire mage");
        CHECK(t.add("Fire", 0, 1, 100, 0, 0) == -1);                    // once on the tree
        int sneak = t.add("Sneak", 0, 1, 150, 80, 30);
        CHECK(sneak == 1 && t.name(1) == "fire assassin" && t.add("Water", 0, 1, 0, 0, 0) == -1);   // a placeholder grows one
        int sw = t.add("One-Handed", 1, 0, 300, 80, 0), sm = t.add("Smithing", 2, 0, 400, 80, 0);
        CHECK(sw == 2 && sm == 3 && t.name(3) == "battle engineer");
        // Journeyman needs every track at 10%: the fire branches' five nodes each
        const Track* off = track("Fire/0");
        CHECK(off && nextNode(*off, L) == off->nodes[0]);
        for (const auto& id : family("Fire")->tracks) for (const auto* n : track(id)->nodes) lv[n->name] = SkillTreeData::capOf(*n) / 4 + 1;
        CHECK(t.rank(0, L) == 1);
        { auto b = t.boosts(L); CHECK(b.empty()); }                        // nothing worn: no boost
        CHECK(t.wear(0));
        { auto b = t.boosts(L); CHECK(b["Fire/0"] > 0.0f && b["Fire/2"] == b["Fire/0"] && b.count("Sneak") == 0); }   // worn Journeyman: a small boost
        t.wear(1);
        CHECK(t.boosts(L).empty());                                         // only the worn title counts: they never stack
        t.circles[2].spent["Recruit Swordsman"] = 3;
        CHECK(t.remove(2).empty() && t.circles.size() == 4);              // something grew from it
        auto back = t.remove(3);
        CHECK(back.empty() && t.circles.size() == 3);
        back = t.remove(2);
        CHECK(back["Recruit Swordsman"] == 3 && t.circles.size() == 2);
        t.earned = {"Apprentice fire mage", "Apprentice fire assassin"};
        t.wear(1);
        Tree u; u.deserialize(t.serialize());
        CHECK(u.worn == 1);
        CHECK(u.circles.size() == 2 && u.circles[1].parent == 0 && u.circles[1].x == 150.0f && u.earned.size() == 2 && u.name(1) == "fire assassin");
        Tree bad; bad.deserialize("garbage,,;;^");
        CHECK(bad.circles.empty());
        CHECK(loadNames("{\"pairs\":{\"Sneak+Fire\":\"cinder knife\"},\"families\":{\"Fire\":{\"solo\":\"pyromancer\"}}}") && u.name(1) == "cinder knife" && u.name(0) == "pyromancer");
        CHECK(!loadNames("not json"));
    }

    {   // Hidden magic (HiddenMagic.h): two elements at Journeyman wake a third
        using namespace HiddenMagic;
        std::map<std::string, int> lv;
        auto L = [&](const std::string& n) { auto it = lv.find(n); return it == lv.end() ? 1 : it->second; };
        auto raise = [&](const char* el, float share) {
            for (int b = 0; b < 3; ++b) for (const auto* n : TitleTree::track(std::string(el) + "/" + std::to_string(b))->nodes)
                lv[n->name] = 1 + (int) std::ceil(share * (SkillTreeData::capOf(*n) - 1));
        };
        const Combo* blast = comboOf(Element::BLAST);
        CHECK(blast && blast->a == Element::FIRE && blast->b == Element::WIND && combos().size() == 6);
        CHECK(comboOf(Element::SAND)->a == Element::EARTH && comboOf(Element::SAND)->b == Element::WIND);
        CHECK(comboOf(Element::PLANT)->a == Element::EARTH && comboOf(Element::PLANT)->b == Element::WATER);
        CHECK(!awake(*blast, L));
        raise("Fire", 0.12f);
        CHECK(!awake(*blast, L));                                  // one element isn't enough
        raise("Wind", 0.12f);
        CHECK(awake(*blast, L) && spellLevel(*blast, L) == 1);
        CHECK(!awake(*comboOf(Element::LIGHTNING), L));            // water still a novice
        raise("Wind", 1.0f); raise("Fire", 1.0f);
        CHECK(spellLevel(*blast, L) == 10);
        CHECK(!isHidden(Element::FIRE) && isHidden(Element::LAVA));
        // Each has a full tree, the same shape as an element's, its bolt and wave kept as nodes.
        for (const auto& c : combos()) {
            const auto& t = nodes(c.element);
            CHECK(std::string(t[1].name) == c.bolt && std::string(t[3].name) == c.wave);
            CHECK(t[4].branch == SkillTreeData::Branch::OFFENSIVE && t[4].tier == 4);
            CHECK(t[5].branch == SkillTreeData::Branch::DEFENSIVE && t[14].branch == SkillTreeData::Branch::PASSIVE);
            for (const auto& n : t) CHECK(comboOfSkill(n.name) == &c && SkillTreeData::findNode(n.name) == &n);
            CHECK(TitleTree::family(c.name) && TitleTree::track(std::string(c.name) + "/2"));
        }
        CHECK(!comboOfSkill("Ember Spark") && comboNamed("Sand") == comboOf(Element::SAND));
    }

    {   // The Collar Room, a room of the Hall (TownSystem.h): +1% XP a name, 5 pegs a Hall level
        Town t;
        CHECK(t.collarPegs() == 0 && t.collarXpMult(3) == 1.0f);                 // no town, no room
        t.deserialize("2;0;80;2,2,2,1,1,1,1,1,0,0,0,1;;0,0,0,0,0,0,0;12;0;4,4,4");
        CHECK(t.collarPegs() == 10);
        CHECK(std::fabs(t.collarXpMult(3) - 1.03f) < 1e-5f);
        CHECK(std::fabs(t.collarXpMult(25) - 1.10f) < 1e-5f);                   // past the pegs: nothing more
        CHECK(!t.whyCannotBuild(BuildingType::COLLAR_WALL, MilitaryRank::GENERAL).empty());
    }

    std::printf(failures ? "FAILED %d\n" : "ALL PASSED\n", failures);
    return failures ? 1 : 0;
}
