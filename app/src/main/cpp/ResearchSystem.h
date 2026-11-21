#ifndef RIFTS_RESEARCHSYSTEM_H
#define RIFTS_RESEARCHSYSTEM_H

// Timed research (docs/TERRITORY_BRIEF.md section 8), in the town's Research
// Hall: gold plus real time, no salvage. Three trees: the Forge (the
// Collar-Smith), Casting (Ennis) and the network (Tamsin: faster intel,
// cheaper trade posts, stronger shore-up). Node contents are placeholders
// except the network's.
//
// Slots: 1; a second once the Research Hall reaches slot2BuildingLevel; a
// third is a permanent unlock (Account::slot3Unlocked; sold later, debug now).
// Wages: each researcher costs dailyWage per real day, paid in advance at the
// hall (a tap pays a day; starting pays the first). A researcher whose paid
// time runs out pauses; progress is never lost; paying resumes it.
//
// Rules only: no GL, no JNI, no Character. The owner pays and reads the effects.

#include <algorithm>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "GameConfig.h"

namespace Research {

    enum class Tree { FORGE, CASTING, NETWORK };
    inline const char* treeName(Tree t) {
        static const char* n[] = {"The Forge (the Collar-Smith)", "Casting (Ennis)", "The network (Tamsin)"};
        return n[(int) t];
    }

    struct Node { const char* id; Tree tree; const char* name; const char* about; int gold; float hours; const char* needs; };
    inline const std::vector<Node>& nodes() {
        static const std::vector<Node> n = {
            {"forge_1", Tree::FORGE, "Tempered Stock", "Placeholder: the forge's first study", 600, 4, ""},
            {"forge_2", Tree::FORGE, "The Smith's Eye", "Placeholder", 1500, 20, "forge_1"},
            {"forge_3", Tree::FORGE, "Collar Iron", "Placeholder", 3000, 40, "forge_2"},
            {"cast_1", Tree::CASTING, "Steady Hands", "Placeholder: casting's first study", 600, 4, ""},
            {"cast_2", Tree::CASTING, "The Second Word", "Placeholder", 1500, 20, "cast_1"},
            {"cast_3", Tree::CASTING, "Deep Wells", "Placeholder", 3000, 40, "cast_2"},
            {"net_intel", Tree::NETWORK, "Fast Riders", "Trade-route reports come 15% sooner", 800, 6, ""},
            {"net_posts", Tree::NETWORK, "Front Companies", "Trade posts cost 20% less", 1500, 20, "net_intel"},
            {"net_shore", Tree::NETWORK, "Safe Houses", "Shore-up after a takeover lasts 24 h longer", 3000, 48, "net_posts"},
        };
        return n;
    }
    inline const Node* find(const std::string& id) { for (const auto& n : nodes()) if (id == n.id) return &n; return nullptr; }

    constexpr int kMaxSlots = 3;

    struct Slot {
        std::string node;            // empty: idle
        double doneSeconds = 0;      // research time accrued (only while paid)
        long long paidThrough = 0;   // wages paid up to here
        long long lastTick = 0;
        bool busy() const { return !node.empty(); }
        bool paused(long long now) const { return busy() && now >= paidThrough; }
    };

    struct Outcome { bool ok = false; std::string message; int gold = 0; };

    class Lab {
    public:
        std::set<std::string> done;
        Slot slots[kMaxSlots];

        static int open(int hallLevel, bool slot3, const GameConfig& c) {
            if (hallLevel < 1) return 0;
            return 1 + (hallLevel >= c.researchSlot2BuildingLevel ? 1 : 0) + (slot3 ? 1 : 0);
        }
        bool researching(const std::string& id) const { for (const auto& s : slots) if (s.node == id) return true; return false; }
        bool available(const Node& n) const { return !done.count(n.id) && !researching(n.id) && (!*n.needs || done.count(n.needs)); }

        // Start `id` in a free slot: its gold plus the first day's wage (the owner pays `gold`).
        Outcome start(const std::string& id, long long now, int openSlots, const GameConfig& c) {
            const Node* n = find(id);
            if (!n) return {false, "No such study"};
            if (!available(*n)) return {false, done.count(id) ? "Already known" : researching(id) ? "Already under way" : "Study what it needs first"};
            for (int i = 0; i < std::min(openSlots, kMaxSlots); ++i) {
                if (slots[i].busy()) continue;
                slots[i] = {n->id, 0.0, now + 86400, now};
                return {true, std::string("Research begun: ") + n->name, n->gold + c.researchDailyWage};
            }
            return {false, openSlots <= 0 ? "Build the Research Hall first" : "No free researcher"};
        }

        // A day's wage for slot i (the owner pays `gold`). Paid while paused, it resumes from now.
        Outcome pay(int i, long long now, const GameConfig& c) {
            if (i < 0 || i >= kMaxSlots || !slots[i].busy()) return {false, "Nobody to pay"};
            Slot& s = slots[i];
            update(now);   // count the time up to now first
            s.paidThrough = std::max(s.paidThrough, now) + 86400;
            return {true, "Paid a day's wage", c.researchDailyWage};
        }

        // Time passes: paid time accrues, finished studies are known. Returns what finished.
        std::vector<std::string> update(long long now) {
            std::vector<std::string> out;
            for (auto& s : slots) {
                if (!s.busy()) continue;
                long long from = std::max(s.lastTick, 0LL), to = std::min(now, s.paidThrough);
                if (to > from) s.doneSeconds += (double) (to - from);
                s.lastTick = now;
                const Node* n = find(s.node);
                if (n && s.doneSeconds >= n->hours * 3600.0) {
                    done.insert(s.node);
                    out.push_back(std::string("Research complete: ") + n->name);
                    s = Slot();
                }
            }
            return out;
        }
        double progress(const Slot& s) const { const Node* n = find(s.node); return n ? std::min(1.0, s.doneSeconds / (n->hours * 3600.0)) : 0.0; }

        // The network's effects.
        float intelMult() const { return done.count("net_intel") ? 0.85f : 1.0f; }
        float postCostMult() const { return done.count("net_posts") ? 0.8f : 1.0f; }
        float shoreUpBonusHours() const { return done.count("net_shore") ? 24.0f : 0.0f; }

        // "done,done;node@seconds@paid@tick^..."
        std::string serialize() const {
            std::ostringstream s;
            bool first = true;
            for (const auto& d : done) { s << (first ? "" : ",") << d; first = false; }
            s << ";";
            for (int i = 0; i < kMaxSlots; ++i)
                s << (i ? "^" : "") << slots[i].node << "@" << (long long) slots[i].doneSeconds << "@" << slots[i].paidThrough << "@" << slots[i].lastTick;
            return s.str();
        }
        void deserialize(const std::string& text) {
            *this = Lab();
            if (text.empty()) return;
            std::string a = text.substr(0, text.find(';')), b = text.find(';') == std::string::npos ? "" : text.substr(text.find(';') + 1);
            std::istringstream da(a); std::string x;
            while (std::getline(da, x, ',')) if (find(x)) done.insert(x);
            std::istringstream sb(b);
            for (int i = 0; i < kMaxSlots && std::getline(sb, x, '^'); ++i) {
                std::vector<std::string> f; std::istringstream fs(x); std::string y;
                while (std::getline(fs, y, '@')) f.push_back(y);
                if (f.size() < 4 || !find(f[0])) continue;
                try { slots[i] = {f[0], (double) std::stoll(f[1]), std::stoll(f[2]), std::stoll(f[3])}; } catch (...) {}
            }
        }
    };
}

#endif
