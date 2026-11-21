#ifndef RIFTS_ACCOUNT_H
#define RIFTS_ACCOUNT_H

// What belongs to the player rather than to one character
// (docs/TERRITORY_BRIEF.md section 9): Creation Shards, titles, cosmetics,
// the forge level, a Band seat (stub), and the authority's audit log and clock.
// Saved on its own ("account" in SharedPreferences rifts_save, beside the three
// character slots), so every character on the install shares it. Everything
// else (story, quests, gear, gold, territories, research) is the character's.
//
// Data and rules only: no GL, no JNI, no Character.

#include <algorithm>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "Authority.h"

struct Account {
    int version = 1;
    int shards = 0;
    std::set<std::string> titles;      // TitleSystem ids (step 4)
    std::set<std::string> cosmetics;
    int forgeLevel = 0;                // the best Smithing any character has reached
    std::string bandSeat;              // stub until Bands
    bool slot3Unlocked = false;        // research slot 3 (sold later; debug for now)
    bool loaded = false;

    // One line: "v1|shards|forge|slot3|titles,..|cosmetics,..|band|auth...". The
    // authority's state is last because it has its own separators.
    std::string serialize() const {
        std::ostringstream s;
        auto list = [&](const std::set<std::string>& l) { bool f = true; for (auto& x : l) { s << (f ? "" : ",") << x; f = false; } };
        s << "v" << version << "|" << shards << "|" << forgeLevel << "|" << (slot3Unlocked ? 1 : 0) << "|";
        list(titles); s << "|"; list(cosmetics); s << "|" << bandSeat << "|" << localAuthority().serialize();
        return s.str();
    }

    // An empty or unreadable string is a new account (installs from before
    // the split): nothing earned, the authority's log empty.
    void deserialize(const std::string& text) {
        *this = Account();
        loaded = true;
        if (text.empty() || text[0] != 'v') { localAuthority().deserialize(""); return; }
        std::vector<std::string> f;
        std::istringstream in(text);
        std::string part;
        for (int i = 0; i < 7 && std::getline(in, part, '|'); ++i) f.push_back(part);
        std::string auth;
        std::getline(in, auth, '\0');
        auto num = [&](size_t i) { try { return i < f.size() ? std::stoi(f[i]) : 0; } catch (...) { return 0; } };
        auto list = [&](size_t i, std::set<std::string>& out) {
            if (i >= f.size()) return;
            std::istringstream ls(f[i]); std::string x;
            while (std::getline(ls, x, ',')) if (!x.empty()) out.insert(x);
        };
        try { version = std::stoi(f[0].substr(1)); } catch (...) { version = 1; }
        shards = std::max(0, num(1));
        forgeLevel = std::max(0, num(2));
        slot3Unlocked = num(3) != 0;
        list(4, titles); list(5, cosmetics);
        bandSeat = f.size() > 6 ? f[6] : "";
        localAuthority().deserialize(auth);
    }
};

// The one account on this install. The UI thread loads and saves it; the
// render thread adds shards and titles, so changes take the lock.
inline std::mutex& accountMutex() { static std::mutex m; return m; }
inline Account& account() { static Account a; return a; }

#endif
