#ifndef RIFTS_GAMECONFIG_H
#define RIFTS_GAMECONFIG_H

// Every tunable number of the Free Ground live systems (docs/TERRITORY_BRIEF.md
// section 2), read from assets/config/game_config.json at start. Later the
// server sends the same file. Data only: no GL, no JNI, no Character.
//
// Values the brief marks (C) are Cameron's and locked: roster.cap,
// endgame.marshalShare, market.listingsPerHour, market.purchaseFlagPerMinute,
// craft.dailyCap, boost.*. The defaults below match the json, so a missing or
// broken file still runs with the right numbers.

#include <string>
#include "ThirdParty/json.hpp"

struct GameConfig {
    // roster / endgame
    int rosterCap = 8;                       // (C)
    float marshalShare = 0.80f;              // (C)
    float minFinaleShare = 0.40f;
    float cornerShare = 1.00f;
    // market / craft / boosts
    int listingsPerHour = 4;                 // (C)
    int purchaseFlagPerMinute = 100;         // (C)
    int craftDailyCap = 50;                  // (C)
    float paidArmourSet = 0.05f;             // (C)
    float bandItemMin = 0.01f, bandItemMax = 0.02f;   // (C)
    // strength
    float mageWeight = 3.0f, soldierWeight = 1.0f;
    // territory
    float shoreUpHours = 72, counterWarningHours = 12, intelReportHours = 6;
    int intelReportsToScout = 3;
    // territory placeholders (not in the brief's table: costs and starting strengths to tune)
    int tradeRouteGold = 300, tradePostGold = 1200, fortifyGold = 500, hireSoldierGold = 150, hireMageGold = 600;
    float fortifyStrength = 10, counterForceShare = 0.8f, counterAutoResolveHours = 2, garrisonMageShare = 0.1f;
    int startSoldiers = 12, startMages = 1, pensFreedSoldiers = 25, brokerSoldiers = 3000, brokerMages = 180;
    // villain
    float moveIntervalHours = 48;
    int wFalseLead = 25, wTrueLead = 20, wBandits = 20, wSacrifice = 10, wFork = 10, wCharge = 15;
    float falseLeadMultiplier = 1.8f;
    // villain placeholders: how long a lead's window lasts, what counts as striking fast,
    // how light a lead says the fort is, the free soldiers a fork's split needs
    float leadWindowHours = 24, leadFastHours = 6, leadReportedShare = 0.5f;
    int forkSplitMinFree = 10;
    // battle
    float hordePerFighter = 1.0f, rewardPerFighter = 1.0f, allyLossOnDefeat = 0.30f;
    // titles
    float againstAllOdds = 0.05f, fastIntel = 0.25f;
    // kill / trial / collar
    float orderSoftening = 0.5f, killBribeResist = 0.10f, killPledgePenalty = 0.10f;
    int trialGold = 500; float trialHours = 24;
    float collarDrainPerCollar = 0.01f;
    int collarSoldiers = 5;          // placeholder: what a collared enemy pledges
    float releaseComeback = 0.3f;    // placeholder: chance a released enemy comes back on you (later stories)
    // research
    int researchSlot2BuildingLevel = 3, researchDailyWage = 200;
    // alts and New Game Plus
    int carrySlots = 5, goldPerSlot = 5000;

    bool loaded = false;

    // Reads the json over the defaults; keys it doesn't have keep them.
    bool load(const std::string& text) {
        auto doc = nlohmann::json::parse(text, nullptr, false);
        if (doc.is_discarded() || !doc.is_object()) return false;
        auto sec = [&](const char* k) { return doc.value(k, nlohmann::json::object()); };
        auto r = sec("roster");    rosterCap = r.value("cap", rosterCap);
        auto e = sec("endgame");   marshalShare = e.value("marshalShare", marshalShare);
        minFinaleShare = e.value("minFinaleShare", minFinaleShare); cornerShare = e.value("cornerShare", cornerShare);
        auto m = sec("market");    listingsPerHour = m.value("listingsPerHour", listingsPerHour);
        purchaseFlagPerMinute = m.value("purchaseFlagPerMinute", purchaseFlagPerMinute);
        auto c = sec("craft");     craftDailyCap = c.value("dailyCap", craftDailyCap);
        auto b = sec("boost");     paidArmourSet = b.value("paidArmourSet", paidArmourSet);
        bandItemMin = b.value("bandItemMin", bandItemMin); bandItemMax = b.value("bandItemMax", bandItemMax);
        auto s = sec("strength");  mageWeight = s.value("mageWeight", mageWeight); soldierWeight = s.value("soldierWeight", soldierWeight);
        auto t = sec("territory"); shoreUpHours = t.value("shoreUpHours", shoreUpHours);
        counterWarningHours = t.value("counterWarningHours", counterWarningHours);
        intelReportHours = t.value("intelReportHours", intelReportHours);
        intelReportsToScout = t.value("intelReportsToScout", intelReportsToScout);
        tradeRouteGold = t.value("tradeRouteGold", tradeRouteGold); tradePostGold = t.value("tradePostGold", tradePostGold);
        fortifyGold = t.value("fortifyGold", fortifyGold); fortifyStrength = t.value("fortifyStrength", fortifyStrength);
        hireSoldierGold = t.value("hireSoldierGold", hireSoldierGold); hireMageGold = t.value("hireMageGold", hireMageGold);
        counterForceShare = t.value("counterForceShare", counterForceShare);
        counterAutoResolveHours = t.value("counterAutoResolveHours", counterAutoResolveHours);
        garrisonMageShare = t.value("garrisonMageShare", garrisonMageShare);
        startSoldiers = s.value("startSoldiers", startSoldiers); startMages = s.value("startMages", startMages);
        pensFreedSoldiers = s.value("pensFreedSoldiers", pensFreedSoldiers);
        brokerSoldiers = s.value("brokerSoldiers", brokerSoldiers); brokerMages = s.value("brokerMages", brokerMages);
        auto v = sec("villain");   moveIntervalHours = v.value("moveIntervalHours", moveIntervalHours);
        falseLeadMultiplier = v.value("falseLeadMultiplier", falseLeadMultiplier);
        leadWindowHours = v.value("leadWindowHours", leadWindowHours); leadFastHours = v.value("leadFastHours", leadFastHours);
        leadReportedShare = v.value("leadReportedShare", leadReportedShare); forkSplitMinFree = v.value("forkSplitMinFree", forkSplitMinFree);
        auto w = v.value("moveWeights", nlohmann::json::object());
        wFalseLead = w.value("falseLead", wFalseLead); wTrueLead = w.value("trueLead", wTrueLead);
        wBandits = w.value("bandits", wBandits); wSacrifice = w.value("sacrifice", wSacrifice);
        wFork = w.value("fork", wFork); wCharge = w.value("charge", wCharge);
        auto bt = sec("battle");   hordePerFighter = bt.value("hordePerFighter", hordePerFighter);
        rewardPerFighter = bt.value("rewardPerFighter", rewardPerFighter);
        allyLossOnDefeat = bt.value("allyLossOnDefeat", allyLossOnDefeat);
        auto ti = sec("title");    againstAllOdds = ti.value("againstAllOdds", againstAllOdds); fastIntel = ti.value("fastIntel", fastIntel);
        auto ch = sec("choice");   orderSoftening = ch.value("orderSoftening", orderSoftening);
        killBribeResist = ch.value("killBribeResist", killBribeResist); killPledgePenalty = ch.value("killPledgePenalty", killPledgePenalty);
        trialGold = ch.value("trialGold", trialGold); trialHours = ch.value("trialHours", trialHours);
        collarDrainPerCollar = ch.value("collarDrainPerCollar", collarDrainPerCollar);
        collarSoldiers = ch.value("collarSoldiers", collarSoldiers); releaseComeback = ch.value("releaseComeback", releaseComeback);
        auto re = sec("research"); researchSlot2BuildingLevel = re.value("slot2BuildingLevel", researchSlot2BuildingLevel);
        researchDailyWage = re.value("dailyWage", researchDailyWage);
        auto ng = sec("ngplus");   carrySlots = ng.value("carrySlots", carrySlots); goldPerSlot = ng.value("goldPerSlot", goldPerSlot);
        loaded = true;
        return true;
    }
};

#endif
