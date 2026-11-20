#ifndef RIFTS_TITLESYSTEM_H
#define RIFTS_TITLESYSTEM_H

// Titles (docs/TERRITORY_BRIEF.md section 5): account-wide, held in Account.h,
// so every character on the install has them. Band titles are a stub until Bands.
// This build has two:
//  - Against All Odds: won a battle the Broker's numbers said you'd lose.
//    +againstAllOdds damage while the enemy's strength is above yours.
//  - the fast-intel title (provisional name "Ninja", the real one to come):
//    struck a true lead fast. Trade-route reports come fastIntel sooner.
// Data and rules only: no GL, no JNI, no Character.

#include <mutex>
#include <string>
#include <vector>
#include "Account.h"

namespace Titles {
    struct Title { const char* id; const char* name; const char* about; };
    inline const std::vector<Title>& all() {
        static const std::vector<Title> t = {
            {"against_all_odds", "Against All Odds", "More damage while the enemy is stronger than you"},
            {"fast_intel", "Ninja (name to come)", "Trade-route reports come sooner"},
        };
        return t;
    }
    inline bool has(const std::string& id) { std::lock_guard<std::mutex> g(accountMutex()); return account().titles.count(id) > 0; }
    // True if it's new.
    inline bool grant(const std::string& id) { std::lock_guard<std::mutex> g(accountMutex()); return account().titles.insert(id).second; }
    inline void revoke(const std::string& id) { std::lock_guard<std::mutex> g(accountMutex()); account().titles.erase(id); }
    inline const char* name(const std::string& id) { for (const auto& t : all()) if (id == t.id) return t.name; return "?"; }
    // Band titles: stored for the Band too, once there's a server.
    inline bool grantBand(const std::string&) { return false; }
}

#endif
