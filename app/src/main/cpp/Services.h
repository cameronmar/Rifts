#ifndef RIFTS_SERVICES_H
#define RIFTS_SERVICES_H

// What needs a server (docs/TERRITORY_BRIEF.md section 10): an interface and
// an offline fake for each, so the systems compile and can be tested now and a
// network client can replace a fake later without touching its callers.
//
//   BandService         members, pledges, AFK pledged fighters, the Band research hall, splitting into two battles
//                       (fake: three NPC "mates")
//   MarketService       the open market (fake: rejects everything; Authority::requestMarketListing holds the 4/hour rule)
//   StoreService        real-money purchases, the season pass (fake: debug grants through the Authority)
//   IntegrityService    anti-bot and Play Integrity (fake: always clean, but logs what it would flag)
//   LeaderboardService  (fake: local only)
//
// Data and rules only: no GL, no JNI, no Character.

#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "Authority.h"

namespace Services {

    // --- Bands ---
    struct Mate { std::string id, name; int level = 1; bool afk = false; int pledgedSoldiers = 0, pledgedMages = 0; };
    class BandService {
    public:
        virtual ~BandService() = default;
        virtual std::vector<Mate> members() = 0;
        // Fighters the Band can lend a battle (AFK mates fight as pledged fighters).
        virtual std::vector<Mate> pledgedFighters(int max) = 0;
        virtual bool canSplit() = 0;   // two battles at once (solo: never)
        virtual int researchSlots() = 0;
    };
    class FakeBand : public BandService {
    public:
        std::vector<Mate> members() override {
            return {{"mate_1", "Tessa Vane", 6, true, 6, 1}, {"mate_2", "Oren Holt", 5, false, 4, 0}, {"mate_3", "Brannoc", 7, true, 5, 2}};
        }
        std::vector<Mate> pledgedFighters(int max) override {
            std::vector<Mate> out;
            for (const auto& m : members()) if (m.afk && (int) out.size() < max) out.push_back(m);
            return out;
        }
        bool canSplit() override { return false; }
        int researchSlots() override { return 0; }
    };

    // --- The open market ---
    struct Listing { std::string itemId; int price = 0; };
    class MarketService {
    public:
        virtual ~MarketService() = default;
        virtual bool list(const Listing&) = 0;
        virtual bool buy(const std::string& listingId) = 0;
        virtual std::vector<Listing> browse() = 0;
    };
    class FakeMarket : public MarketService {
    public:
        bool list(const Listing&) override { return false; }   // no market offline (the 4/hour rule is the Authority's)
        bool buy(const std::string&) override { return false; }
        std::vector<Listing> browse() override { return {}; }
    };

    // --- Real money ---
    class StoreService {
    public:
        virtual ~StoreService() = default;
        virtual bool purchase(const std::string& sku) = 0;      // grants through the Authority on success
        virtual bool hasSeasonPass() = 0;
    };
    class FakeStore : public StoreService {
    public:
        // Debug grants: "shards_100" gives 100 Creation Shards (through `grant`, which the owner points at the account).
        std::function<void(int shards)> grant;
        bool pass = false;
        bool purchase(const std::string& sku) override {
            if (sku.rfind("shards_", 0) == 0) {
                int n = 0;
                try { n = std::stoi(sku.substr(7)); } catch (...) { return false; }
                RewardRequest r; r.shards = n; r.reason = "store (debug)";
                if (n <= 0 || !authority().grantReward(r)) return false;
                if (grant) grant(n);
                return true;
            }
            if (sku == "season_pass") { pass = true; return true; }
            return false;
        }
        bool hasSeasonPass() override { return pass; }
    };

    // --- Integrity ---
    struct Signal { std::string kind, detail; };
    class IntegrityService {
    public:
        virtual ~IntegrityService() = default;
        virtual bool clean() = 0;
        // The game reports what it sees; a real service decides.
        virtual void note(const std::string& kind, const std::string& detail) = 0;
    };
    class FakeIntegrity : public IntegrityService {
    public:
        std::vector<Signal> wouldFlag;   // logged, never acted on
        std::function<void(const std::string&)> log;
        bool clean() override { return true; }
        void note(const std::string& kind, const std::string& detail) override {
            // What it would flag: inhumanly even input timing, the same route again and again, very long sessions.
            if (kind == "input_timing" || kind == "repeated_route" || kind == "long_session") {
                wouldFlag.push_back({kind, detail});
                if (log) log("INTEGRITY: would flag " + kind + " (" + detail + ")");
            }
        }
    };

    // --- Leaderboards ---
    class LeaderboardService {
    public:
        virtual ~LeaderboardService() = default;
        virtual void submit(const std::string& board, const std::string& who, long long score) = 0;
        virtual std::vector<std::pair<std::string, long long>> top(const std::string& board, int n) = 0;
    };
    class LocalLeaderboard : public LeaderboardService {
    public:
        void submit(const std::string& board, const std::string& who, long long score) override {
            auto& b = boards_[board];
            auto it = std::find_if(b.begin(), b.end(), [&](const auto& e) { return e.first == who; });
            if (it == b.end()) b.push_back({who, score}); else it->second = std::max(it->second, score);
        }
        std::vector<std::pair<std::string, long long>> top(const std::string& board, int n) override {
            auto b = boards_[board];
            std::sort(b.begin(), b.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
            if ((int) b.size() > n) b.resize(n);
            return b;
        }
    private:
        std::map<std::string, std::vector<std::pair<std::string, long long>>> boards_;
    };

    // The services the game uses. Offline: the fakes.
    struct Hub {
        FakeBand band; FakeMarket market; FakeStore store; FakeIntegrity integrity; LocalLeaderboard leaderboard;
    };
    inline Hub& hub() { static Hub h; return h; }
}

#endif
