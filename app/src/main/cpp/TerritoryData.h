#ifndef RIFTS_TERRITORYDATA_H
#define RIFTS_TERRITORYDATA_H

// Season one's territory map (docs/TERRITORY_BRIEF.md section 3): 22
// territories in five regions, each held for the Broker by a sub-lieutenant.
// All names are provisional (Cameron's table); so are the garrisons, the
// thresholds and the map positions, which only lay the regions out
// schematically (coast west, Free Cities heartland, borderlands in the middle,
// the steppe edge east by the den, the Deep's approaches south). Canon guard:
// nothing here names anything past reveal layer 3.
//
// Unseating quests are placeholders (defeat enemies, work ore veins) until the
// acts that hold these places are written; each sets "terr_<id>_q<n>" when done.
//
// Data only: no GL, no JNI, no Character.

#include <string>
#include <vector>
#include "QuestTracker.h"

namespace Territory {

    struct Region { const char* id; const char* name; const char* lieutenant; };
    inline const std::vector<Region>& regions() {
        static const std::vector<Region> r = {
            {"heartland", "Free Cities heartland", "Factor Aldous Penhallow"},
            {"coast", "Saltreach coast", "Captain Isolde Varr"},
            {"borderlands", "Borderlands", "Tithe-Master Corvane Hesk"},
            {"steppe", "Steppe edge", "Red Dagny of the Dust Riders"},
            {"deep", "Deep's approaches", "the Broker, Skarn"},
        };
        return r;
    }

    struct Def {
        std::string id, name, regionId, subLieutenant;
        float mapX, mapY;              // the strategic map, 0..1 (also the fort's place until its zone exists)
        float threshold;               // effective strength needed to hold it
        int baseGarrison;              // the "usual garrison" scouting reports quote
        std::vector<std::string> adjacent;
        bool handWritten;              // the sub-lieutenant has bespoke content (later)
        bool final = false;            // the Counting House
    };

    inline const std::vector<Def>& all() {
        static const std::vector<Def> d = [] {
            std::vector<Def> v = {
                // Free Cities heartland
                {"havenmere_exchange", "Havenmere, Exchange Quarter", "heartland", "Clerk-Registrar Osric Dell", 0.29f, 0.12f, 70, 130, {}, true},
                {"havenmere_river", "Havenmere, River Quarter", "heartland", "Alderman Bennet Crale", 0.38f, 0.26f, 65, 120, {}, false},
                {"selvara", "Selvara", "heartland", "Councillor Ysolde Marne", 0.26f, 0.40f, 70, 125, {}, true},
                {"brightwater", "Brightwater", "heartland", "Harbour-Reeve Tom Arlow", 0.21f, 0.60f, 60, 110, {}, false},
                {"caldor", "Caldor", "heartland", "Magistrate Linnet Grieve", 0.37f, 0.56f, 60, 110, {}, false},
                // Saltreach coast
                {"saltreach", "Saltreach Free Port", "coast", "Yard-Master Jory Kell", 0.10f, 0.74f, 75, 140, {}, true},
                {"reef_passage", "The Reef Passage", "coast", "Mate Corran Pelham", 0.05f, 0.52f, 55, 100, {}, false},
                {"gulls_rest", "Gull's Rest", "coast", "Quartermaster Nessa Brine", 0.06f, 0.30f, 50, 95, {}, false},
                {"western_lanes", "The Western Lanes", "coast", "Captain Harl Teague", 0.07f, 0.12f, 55, 100, {}, false},
                // Borderlands
                {"ferry_crossing", "The Ferry Crossing", "borderlands", "Ferryman Abel Rusk", 0.49f, 0.48f, 45, 85, {}, false},
                {"greyshaft", "Greyshaft Mine", "borderlands", "Pit-Boss Dunmore Vale", 0.51f, 0.34f, 55, 100, {}, true},
                {"tithe_road", "The Tithe Road", "borderlands", "Drover-Captain Ivo Thresh", 0.62f, 0.42f, 45, 85, {}, false},
                {"millbrook", "Millbrook Granary", "borderlands", "Steward Perrin Coll", 0.63f, 0.20f, 40, 75, {}, false},
                {"column_camps", "The Column Camps", "borderlands", "Overseer Edda Sayle", 0.53f, 0.68f, 50, 95, {}, false},
                // Steppe edge (next to the den: intel from the start)
                {"holding_marches", "The Holding Marches", "steppe", "Wulf Redd", 0.73f, 0.12f, 25, 45, {}, true},
                {"drover_tracks", "The Drover Tracks", "steppe", "Raider Captain Kesh One-Eye", 0.93f, 0.10f, 22, 40, {}, false},
                {"salt_pan", "The Salt Pan", "steppe", "Tolly Varga", 0.94f, 0.30f, 25, 45, {}, false},
                {"north_downs", "The North Downs", "steppe", "Hob Greaves", 0.84f, 0.46f, 30, 55, {}, false},
                // The Deep's approaches
                {"anvil_road", "The Anvil Road", "deep", "Toll-Captain Ralf Mott", 0.63f, 0.84f, 90, 160, {}, false},
                {"delvers_tunnels", "The Delvers' Tunnels", "deep", "Tunnel-Boss Grisk", 0.82f, 0.66f, 95, 170, {}, false},
                {"cinderhithe", "The Cinderhithe Quays", "deep", "Quaymaster Silas Orme", 0.84f, 0.88f, 110, 200, {}, true},
                {"counting_house", "The Counting House", "deep", "Skarn Grey-Hide", 0.68f, 0.96f, 220, 400, {}, false, true},
            };
            auto find = [&](const std::string& id) -> Def* { for (auto& t : v) if (t.id == id) return &t; return nullptr; };
            auto link = [&](const std::string& a, const std::string& b) {
                Def* x = find(a); Def* y = find(b);
                if (!x || !y) return;
                x->adjacent.push_back(b); y->adjacent.push_back(a);
            };
            // Each region chained in table order...
            for (size_t i = 1; i < v.size(); ++i)
                if (v[i].regionId == v[i - 1].regionId) link(v[i - 1].id, v[i].id);
            // ...then the regions joined (the brief's links; Cameron will adjust).
            link("brightwater", "saltreach");
            link("caldor", "ferry_crossing");
            link("millbrook", "holding_marches");
            link("column_camps", "anvil_road");
            link("north_downs", "delvers_tunnels");
            return v;
        }();
        return d;
    }

    inline int count() { return (int) all().size(); }
    inline int indexOf(const std::string& id) {
        for (int i = 0; i < count(); ++i) if (all()[i].id == id) return i;
        return -1;
    }
    inline const Region* region(const std::string& id) {
        for (const auto& r : regions()) if (id == r.id) return &r;
        return nullptr;
    }

    // The placeholder unseating quests: thin the garrison, cut its ore.
    // Bigger garrisons ask for more. Each completes by itself and sets its flag.
    inline std::string questId(const Def& t, int n) { return "terr_" + t.id + "_q" + std::to_string(n); }
    constexpr int kUnseatQuests = 2;
    // Bandits on a trade route (VillainDirector's bandits move): up to three a territory.
    constexpr int kBanditQuests = 3;
    inline std::string banditQuestId(const Def& t, int n) { return "terr_" + t.id + "_bandits" + std::to_string(n); }
    inline std::vector<Quest> unseatQuests() {
        std::vector<Quest> out;
        for (const auto& t : all()) {
            for (int n = 0; n < kUnseatQuests; ++n) {
                Quest q;
                q.id = questId(t, n);
                q.type = QuestType::SIDE;
                q.title = t.name + (n == 0 ? ": thin the garrison" : ": cut the ore");
                q.autoComplete = true;
                QuestObjective o{n == 0 ? ObjectiveType::KILL_RACE : ObjectiveType::GATHER, ""};
                o.value = -1;   // any enemy / any ore
                o.required = n == 0 ? std::max(8, t.baseGarrison / 8) : 3;
                o.label = n == 0 ? "Defeat the Broker's men" : "Work ore veins";
                q.objectives.push_back(o);
                q.completeFlags.push_back(q.id);
                q.rewardXP = 40 + t.baseGarrison / 2;
                q.rewardGold = 60 + t.baseGarrison;
                out.push_back(q);
            }
            for (int n = 0; n < kBanditQuests; ++n) {
                Quest q;
                q.id = banditQuestId(t, n);
                q.type = QuestType::SIDE;
                q.title = t.name + ": clear the road";
                q.autoComplete = true;
                QuestObjective o{ObjectiveType::KILL_RACE, ""};
                o.value = -1;
                o.required = 6;
                o.label = "Defeat the bandits on the road";
                q.objectives.push_back(o);
                q.completeFlags.push_back(q.id);
                q.rewardXP = 30; q.rewardGold = 40;
                out.push_back(q);
            }
        }
        return out;
    }
}

#endif
