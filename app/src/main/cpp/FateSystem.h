#ifndef RIFTS_FATESYSTEM_H
#define RIFTS_FATESYSTEM_H

// Kill, trial or collar (docs/TERRITORY_BRIEF.md section 7): after every
// territory takeover and every dungeon boss (its first clear), the player
// decides the defeated enemy's fate. Per character; it feeds the endings later.
//
//   kill    feared += 1   held territories resist bribes (+killBribeResist each), pledges come slower (-killPledgePenalty each)
//   trial   just += 1     costs trialGold and trialHours before it resolves; raises Free Cities trust
//   collar  likeHim += 1  they work for you (+collarSoldiers pledged); their name goes on the collar wall
//
// Orders (the player's own, and any Mary taught): the matching choice is
// softened by orderSoftening (Templar: kill's pledge penalty; Sentinel: the
// trial's cost and time; Warden: the quiet release's chance of coming back),
// and each order held adds a fourth option: Templar "Stand guard" (walls for
// the territory), Warden "Let them go" (flag ex_enemy_<id>), Sentinel "Expose
// them" (the Broker's garrisons in that region drop). Collar is never softened.
// After "player_heart" each collar drains effective strength (TerritorySystem).
//
// Rules only: no GL, no JNI, no Character. The owner pays the gold, sets the
// flags and applies the territory effects it's told about.

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>
#include "GameConfig.h"
#include "GameEnums.h"

namespace Fate {

    enum class Choice { KILL, TRIAL, COLLAR, GUARD, RELEASE, EXPOSE };
    inline const char* choiceName(Choice c) {
        static const char* n[] = {"kill", "trial", "collar", "guard", "release", "expose"};
        return n[(int) c];
    }
    inline bool parse(const std::string& s, Choice& out) {
        for (int i = 0; i <= (int) Choice::EXPOSE; ++i) if (s == choiceName((Choice) i)) { out = (Choice) i; return true; }
        return false;
    }

    // Who's waiting for a verdict (one at a time).
    struct Pending { std::string id, name; int territory = -1; bool active = false; bool main = false; };

    // Collared bosses ("generals"), held in the Hall's Collar Room (Cameron, 18 Dec: "X main bosses, X medium bosses"
    // by the room's level). [placeholder] One main and two medium to start, one more of each per Hall level. Each gives
    // a small boost while collared ([placeholder] +2% damage a main boss, +1% a medium one).
    inline int mainRoom(int hall) { return 1 + std::max(0, hall); }
    inline int mediumRoom(int hall) { return 2 + std::max(0, hall); }
    struct Trial { std::string name; long long resolveAt = 0; };

    struct Outcome {
        bool ok = false;
        std::string message;
        int goldCost = 0;                 // the owner pays it (a trial)
        int collarSoldiers = 0;           // pledged by the collared
        int fortify = 0;                  // stand guard: walls on the territory
        bool exposeRegion = false;        // expose: the Broker's support in the region drops
        std::string flag;                 // let them go: ex_enemy_<id>
    };

    class Book {
    public:
        int feared = 0, just = 0, likeHim = 0, collarCount = 0, trust = 0, released = 0;
        std::vector<std::string> collarWall;
        std::vector<std::string> generals;   // collared bosses: "M:name" (a main boss) or "m:name" (medium)
        std::vector<Trial> trials;
        Pending pending;

        // The options for the pending verdict, given the orders held (the
        // player's own and any taught by Mary).
        std::vector<Choice> options(bool templar, bool warden, bool sentinel) const {
            std::vector<Choice> o = {Choice::KILL, Choice::TRIAL, Choice::COLLAR};
            if (templar) o.push_back(Choice::GUARD);
            if (warden) o.push_back(Choice::RELEASE);
            if (sentinel) o.push_back(Choice::EXPOSE);
            return o;
        }

        void await(const std::string& id, const std::string& name, int territory, bool mainBoss = false) { pending = {id, name, territory, true, mainBoss}; }
        bool pendingIsBoss() const { return pending.id.rfind("boss_", 0) == 0; }
        int generalsOf(bool mainBoss) const { int n = 0; for (auto& g : generals) n += (g[0] == 'M') == mainBoss; return n; }
        // Room for the pending one, if it's a boss.
        bool roomFor(bool mainBoss, int hall) const { return generalsOf(mainBoss) < (mainBoss ? mainRoom(hall) : mediumRoom(hall)); }
        float collarDamageMult() const { float k = 1.0f; for (auto& g : generals) k += g[0] == 'M' ? 0.02f : 0.01f; return k; }
        // [placeholder] Free one (they stay with you if you treated them well: more trust than fear; else they go back to
        // the enemy) or kill one, to make room.
        std::string letGo(const std::string& name, bool kill) {
            for (auto it = generals.begin(); it != generals.end(); ++it)
                if (it->substr(2) == name) {
                    generals.erase(it);
                    if (kill) { feared++; return name + " is dead. The peg is empty."; }
                    released++;
                    return trust >= feared ? name + " walks free, and stays on your side." : name + " walks free, and goes back to the enemy.";
                }
            return "";
        }

        // What a trial would cost now (Sentinel halves it).
        static int trialGold(const GameConfig& c, bool sentinel) { return (int) (c.trialGold * (sentinel ? c.orderSoftening : 1.0f)); }
        static float trialHours(const GameConfig& c, bool sentinel) { return c.trialHours * (sentinel ? c.orderSoftening : 1.0f); }

        // `ownOrder`: the player's starting order; `taught`: orders Mary taught.
        Outcome choose(Choice ch, long long now, const GameConfig& c, Order ownOrder, bool templar, bool warden, bool sentinel, int hall = 0) {
            Outcome o;
            if (!pending.active) { o.message = "No one awaits your verdict"; return o; }
            auto opts = options(templar, warden, sentinel);
            if (std::find(opts.begin(), opts.end(), ch) == opts.end()) { o.message = "Your orders don't allow that"; return o; }
            const std::string who = pending.name;
            switch (ch) {
                case Choice::KILL:
                    feared++;
                    o.message = who + " is dead. Your name is feared.";
                    break;
                case Choice::TRIAL:
                    just++; trust++;
                    o.goldCost = trialGold(c, sentinel);
                    trials.push_back({who, now + (long long) (trialHours(c, sentinel) * 3600.0f)});
                    o.message = who + " will stand trial (" + std::to_string(o.goldCost) + " gold, " +
                                std::to_string((int) trialHours(c, sentinel)) + " h). The Free Cities take note.";
                    break;
                case Choice::COLLAR:
                    if (pendingIsBoss() && !roomFor(pending.main, hall)) {
                        o.message = "Your Collar Room is full (" + std::to_string(mainRoom(hall)) + " main, " + std::to_string(mediumRoom(hall)) +
                                    " medium). Free or kill one of your generals, or build up the Hall.";
                        return o;
                    }
                    if (pendingIsBoss()) generals.push_back(std::string(pending.main ? "M:" : "m:") + who);
                    likeHim++; collarCount++;
                    collarWall.push_back(who);
                    o.collarSoldiers = c.collarSoldiers;
                    o.message = who + " wears your collar now. The name goes on the wall.";
                    break;
                case Choice::GUARD:
                    feared++;   // a Templar's kill, held in check
                    o.fortify = 1;
                    o.message = "You stand guard over " + who + "'s ground. Your support there holds.";
                    break;
                case Choice::RELEASE:
                    released++;
                    o.flag = "ex_enemy_" + pending.id;
                    o.message = who + " goes free. It may come back on you.";
                    break;
                case Choice::EXPOSE:
                    just++;
                    o.exposeRegion = true;
                    o.message = who + "'s dealings are made public. The Broker's support there falls.";
                    break;
            }
            (void) ownOrder;
            pending.active = false;
            o.ok = true;
            return o;
        }

        // Trials whose time is up: their names, once.
        std::vector<std::string> resolveTrials(long long now) {
            std::vector<std::string> done;
            for (auto it = trials.begin(); it != trials.end();)
                if (now >= it->resolveAt) { done.push_back(it->name); it = trials.erase(it); } else ++it;
            return done;
        }

        // Kill's lasting effects (Templar softens the pledge penalty).
        float bribeResist(const GameConfig& c) const { return std::min(0.9f, feared * c.killBribeResist); }
        float pledgeMult(const GameConfig& c, bool templar) const {
            float per = c.killPledgePenalty * (templar ? c.orderSoftening : 1.0f);
            return std::max(0.1f, 1.0f - feared * per);
        }
        // Warden's quiet release: the chance one comes back on you (later stories).
        static float comebackChance(const GameConfig& c, bool warden) { return c.releaseComeback * (warden ? c.orderSoftening : 1.0f); }

        // "f,j,l,c,t,r;wall1^wall2;trial@when^...;pendingId@name@territory@active"
        std::string serialize() const {
            std::ostringstream s;
            s << feared << "," << just << "," << likeHim << "," << collarCount << "," << trust << "," << released << ";";
            for (size_t i = 0; i < collarWall.size(); ++i) s << (i ? "^" : "") << clean(collarWall[i]);
            s << ";";
            for (size_t i = 0; i < trials.size(); ++i) s << (i ? "^" : "") << clean(trials[i].name) << "@" << trials[i].resolveAt;
            s << ";" << clean(pending.id) << "@" << clean(pending.name) << "@" << pending.territory << "@" << (pending.active ? 1 : 0) << "@" << (pending.main ? 1 : 0);
            s << ";";
            for (size_t i = 0; i < generals.size(); ++i) s << (i ? "^" : "") << generals[i].substr(0, 2) << clean(generals[i].substr(2));
            return s.str();
        }
        void deserialize(const std::string& text) {
            *this = Book();
            if (text.empty()) return;
            std::vector<std::string> part;
            std::istringstream in(text); std::string p;
            while (std::getline(in, p, ';')) part.push_back(p);
            auto split = [](const std::string& s, char d) { std::vector<std::string> v; std::istringstream ss(s); std::string x; while (std::getline(ss, x, d)) v.push_back(x); return v; };
            auto num = [](const std::string& s) -> long long { try { return std::stoll(s); } catch (...) { return 0; } };
            if (part.size() > 0) {
                auto f = split(part[0], ',');
                int* dst[] = {&feared, &just, &likeHim, &collarCount, &trust, &released};
                for (size_t i = 0; i < f.size() && i < 6; ++i) *dst[i] = (int) num(f[i]);
            }
            if (part.size() > 1) for (auto& n : split(part[1], '^')) if (!n.empty()) collarWall.push_back(n);
            if (part.size() > 2) for (auto& t : split(part[2], '^')) { auto f = split(t, '@'); if (f.size() == 2) trials.push_back({f[0], num(f[1])}); }
            if (part.size() > 3) { auto f = split(part[3], '@'); if (f.size() >= 4) pending = {f[0], f[1], (int) num(f[2]), f[3] == "1", f.size() > 4 && f[4] == "1"}; }
            if (part.size() > 4) for (auto& g : split(part[4], '^')) if (g.size() > 2) generals.push_back(g);
        }

    private:
        static std::string clean(std::string s) {
            s.erase(std::remove_if(s.begin(), s.end(), [](char ch) { return ch == '|' || ch == ';' || ch == '^' || ch == '@' || ch == ','; }), s.end());
            return s;
        }
    };
}

#endif
