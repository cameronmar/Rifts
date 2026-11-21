#ifndef RIFTS_TERRITORYSYSTEM_H
#define RIFTS_TERRITORYSYSTEM_H

// Territory mode (docs/TERRITORY_BRIEF.md sections 3 and 4): the state of each
// of the 22 territories, the two world strength counters and each territory's
// local strengths, and the timers between. Rules only: the owner (Character)
// pays costs and starts quests; the map screen shows rows and sends requests.
//
//   UNSCOUTED -> INTEL -> SCOUTED -> UNSEATING -> BATTLE_READY -> HELD -> UNDER_COUNTER -> HELD
//                                                                           \-> ENEMY (lost)
//
// `contested` is not a state: both sides have local strength there. After any
// strength change the threshold check runs: a contested territory where the
// player's local effective strength is under its threshold flips to ENEMY.
// Every timer reads the time it's given (Authority::nowSeconds()).

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "GameConfig.h"
#include "TerritoryData.h"

namespace Territory {

    enum class State { UNSCOUTED, INTEL, SCOUTED, UNSEATING, BATTLE_READY, HELD, UNDER_COUNTER, ENEMY };
    inline const char* stateName(State s) {
        static const char* n[] = {"UNSCOUTED", "INTEL", "SCOUTED", "UNSEATING", "BATTLE_READY", "HELD", "UNDER_COUNTER", "ENEMY"};
        return n[(int) s];
    }

    struct Force {
        int soldiers = 0, mages = 0;
        float effective(const GameConfig& c) const { return soldiers * c.soldierWeight + mages * c.mageWeight; }
        int bodies() const { return soldiers + mages; }
        bool any() const { return soldiers > 0 || mages > 0; }
    };

    // A territory's live state.
    struct Run {
        State state = State::UNSCOUTED;
        bool route = false;            // a trade route reaches it (intel flows)
        bool post = false;             // a trade post / front company there
        int reports = 0;               // trader reports received
        long long nextReport = 0;      // when the next one arrives
        long long shoreUntil = 0;      // HELD: the Broker can't counter before this
        long long counterAt = 0;       // UNDER_COUNTER: when the attack lands
        Force player, broker;          // local strength
        int fortify = 0;               // fortifications bought (each adds effective strength)
        int lastReported = 0;          // the latest report's garrison figure
    };

    // What a step asks the owner to do (start quests, start a fight), and what
    // to tell the player.
    struct Outcome {
        bool ok = false;
        std::string message;
        std::vector<std::string> startQuests;
        int battle = 0;                // 1 takeover, 2 defence: the owner starts the fight
    };

    class System {
    public:
        System() { reset(0, GameConfig()); }

        // A new campaign: the Broker holds everything; the steppe edge, next
        // to the den, has trade routes and intel from the start.
        void reset(long long now, const GameConfig& c) {
            runs_.assign(count(), Run{});
            for (int i = 0; i < count(); ++i) {
                const Def& d = all()[i];
                Run& r = runs_[i];
                r.broker = garrisonOf(d, c);
                if (d.regionId == "steppe") { r.state = State::INTEL; r.route = true; r.nextReport = now + hours(c.intelReportHours); }
            }
            hired_ = {};
            pledged_.clear();
            brokerReserve_ = {c.brokerSoldiers, c.brokerMages};
            lost_ = {};
        }

        // --- the counters ---
        // The player's whole strength: the band, pledges, hires, less the fallen.
        Force playerWorld(const GameConfig& c) const {
            Force f{c.startSoldiers, c.startMages};
            for (const auto& p : pledged_) { Force g = pledgeOf(p, c); f.soldiers += (int) (g.soldiers * pledgeMult_); f.mages += (int) (g.mages * pledgeMult_); }
            f.soldiers += hired_.soldiers - lost_.soldiers;
            f.mages += hired_.mages - lost_.mages;
            f.soldiers = std::max(0, f.soldiers); f.mages = std::max(0, f.mages);
            return f;
        }
        // Not stationed anywhere: what can be sent.
        Force playerFree(const GameConfig& c) const {
            Force f = playerWorld(c);
            for (const auto& r : runs_) { f.soldiers -= r.player.soldiers; f.mages -= r.player.mages; }
            f.soldiers = std::max(0, f.soldiers); f.mages = std::max(0, f.mages);
            return f;
        }
        // The Broker's: his reserve plus every garrison.
        Force brokerWorld() const {
            Force f = brokerReserve_;
            for (const auto& r : runs_) { f.soldiers += r.broker.soldiers; f.mages += r.broker.mages; }
            return f;
        }
        // The player's effective strength, less the collar drain (section 7) once their heart exists.
        float playerEffective(const GameConfig& c, int collars, bool heart) const {
            float e = playerWorld(c).effective(c);
            if (heart) e *= std::max(0.0f, 1.0f - c.collarDrainPerCollar * collars);
            return e;
        }
        float localEffective(int i, const GameConfig& c) const {
            const Run& r = runs_[i];
            return r.player.effective(c) + r.fortify * c.fortifyStrength;
        }
        bool contested(int i) const { return runs_[i].player.any() && runs_[i].broker.any(); }

        int heldCount() const { int n = 0; for (const auto& r : runs_) if (r.state == State::HELD || r.state == State::UNDER_COUNTER) n++; return n; }
        float heldShare() const { return (float) heldCount() / (float) count(); }

        // Story pledges (freed captives, sworn allies): counted once each.
        // `flags` are the character's story flags and completed quest ids.
        bool notePledges(const std::set<std::string>& flags, const GameConfig& c) {
            bool changed = false;
            for (const char* p : {"a1_pens"})
                if (flags.count(p) && pledged_.insert(p).second) changed = true;
            (void) c;
            return changed;
        }
        void hire(int soldiers, int mages) { hired_.soldiers += soldiers; hired_.mages += mages; }
        // Kills make pledges come slower (FateSystem.h); set by the owner each tick.
        void setPledgeMult(float m) { pledgeMult_ = std::clamp(m, 0.0f, 1.0f); }

        // --- time ---
        // Reports arrive, the Broker's counters land. Returns lines for the log.
        // `intelMult` shortens the report interval (the fast-intel title). Before
        // "tobin_revealed" some trader reports are false (a garrison under-reported).
        std::vector<std::string> update(long long now, const GameConfig& c, const std::set<std::string>& flags, float intelMult = 1.0f) {
            bool tobin = flags.count("tobin_revealed") > 0;
            std::vector<std::string> out;
            for (int i = 0; i < count(); ++i) {
                Run& r = runs_[i];
                const Def& d = all()[i];
                if (r.state == State::INTEL && r.route) {
                    if (r.nextReport <= 0) r.nextReport = now + hours(c.intelReportHours * intelMult);
                    while (r.nextReport > 0 && now >= r.nextReport && r.reports < 99) {
                        r.reports++;
                        r.lastReported = reportedGarrison(i);
                        if (!tobin && (std::hash<std::string>()(d.id) + r.reports) % 4 == 0) r.lastReported = r.lastReported * 6 / 10;   // a false report
                        r.nextReport += hours(c.intelReportHours * intelMult);
                        if (r.reports <= c.intelReportsToScout)   // past that, the figure updates without news
                            out.push_back("Trader report " + std::to_string(r.reports) + " from " + d.name + ": about " +
                                          std::to_string(r.lastReported) + " men");
                    }
                }
                if (r.state == State::UNSEATING) {
                    bool all = true;
                    for (int n = 0; n < kUnseatQuests; ++n) if (!flags.count(questId(d, n))) all = false;
                    if (all) { r.state = State::BATTLE_READY; out.push_back(d.name + ": the sub-lieutenant is exposed. Take it."); }
                }
                if (r.state == State::UNDER_COUNTER && now >= r.counterAt + hours(c.counterAutoResolveHours)) {
                    // Nobody stood to defend it: decided by strength.
                    bool held = localEffective(i, c) >= r.broker.effective(c);
                    out.push_back(d.name + ": the counterattack " + (held ? "broke on the garrison" : "took it"));
                    battleResult(i, held, true, now, c);
                }
            }
            return out;
        }

        // --- actions (the owner has already paid what they cost) ---
        // A trade route into an unscouted territory next to one you hold or trade in.
        Outcome openRoute(int i, long long now, const GameConfig& c) {
            Run& r = runs_[i];
            if (r.state != State::UNSCOUTED) return {false, "A route already reaches it"};
            if (!reachable(i)) return {false, "Too far: trade or hold somewhere next to it first"};
            r.state = State::INTEL; r.route = true; r.reports = 0;
            r.nextReport = now + hours(c.intelReportHours);
            return {true, "Traders are on the road to " + all()[i].name};
        }
        Outcome buildPost(int i, const GameConfig& c) {
            Run& r = runs_[i];
            if (r.state != State::INTEL) return {false, "Not now"};
            if (r.reports < c.intelReportsToScout) return {false, "Need " + std::to_string(c.intelReportsToScout) + " trader reports first"};
            r.post = true; r.state = State::SCOUTED;
            return {true, "A trade post opens in " + all()[i].name + ". You can see the fort now"};
        }
        Outcome startUnseating(int i) {
            Run& r = runs_[i];
            if (r.state != State::SCOUTED) return {false, "Not now"};
            r.state = State::UNSEATING;
            Outcome o{true, "Unseating " + all()[i].subLieutenant + " has begun"};
            for (int n = 0; n < kUnseatQuests; ++n) o.startQuests.push_back(questId(all()[i], n));
            return o;
        }
        Outcome takeIt(int i) {
            if (runs_[i].state != State::BATTLE_READY) return {false, "Finish the unseating quests first"};
            Outcome o{true, "To battle for " + all()[i].name};
            o.battle = 1;
            return o;
        }
        Outcome defend(int i, long long now) {
            const Run& r = runs_[i];
            if (r.state != State::UNDER_COUNTER) return {false, "Nothing to defend"};
            if (now < r.counterAt) return {false, "They haven't come yet"};
            Outcome o{true, "Hold " + all()[i].name};
            o.battle = 2;
            return o;
        }
        // Move troops between the free pool and a territory you hold.
        Outcome station(int i, int soldiers, int mages, const GameConfig& c) {
            Run& r = runs_[i];
            if (r.state != State::HELD && r.state != State::UNDER_COUNTER) return {false, "Station troops where you hold"};
            Force free = playerFree(c);
            soldiers = std::clamp(soldiers, -r.player.soldiers, free.soldiers);
            mages = std::clamp(mages, -r.player.mages, free.mages);
            r.player.soldiers += soldiers; r.player.mages += mages;
            thresholdCheck(i, c);
            return {true, "Garrison now " + std::to_string(r.player.soldiers) + " soldiers, " + std::to_string(r.player.mages) + " mages"};
        }
        Outcome fortifyIt(int i) {
            Run& r = runs_[i];
            if (r.state != State::HELD && r.state != State::UNDER_COUNTER) return {false, "Fortify what you hold"};
            r.fortify++;
            return {true, "Walls raised (" + std::to_string(r.fortify) + ")"};
        }
        // The Broker's counterattack is announced (VillainDirector's charge, or debug).
        Outcome announceCounter(int i, long long now, const GameConfig& c, bool ignoreShoreUp = false) {
            Run& r = runs_[i];
            if (r.state != State::HELD) return {false, "Not held"};
            if (!ignoreShoreUp && now < r.shoreUntil) return {false, "Still shoring up"};
            r.state = State::UNDER_COUNTER;
            r.counterAt = now + hours(c.counterWarningHours);
            Force atk = garrisonOf(all()[i], c);
            atk.soldiers = (int) std::round(atk.soldiers * c.counterForceShare);
            atk.mages = (int) std::round(atk.mages * c.counterForceShare);
            atk.soldiers = std::min(atk.soldiers, brokerReserve_.soldiers);
            atk.mages = std::min(atk.mages, brokerReserve_.mages);
            brokerReserve_.soldiers -= atk.soldiers; brokerReserve_.mages -= atk.mages;
            r.broker = atk;
            thresholdCheck(i, c);
            return {true, "The Broker marches on " + all()[i].name};
        }

        // A takeover (defend=false) or defence battle is over.
        void battleResult(int i, bool won, bool defend, long long now, const GameConfig& c) {
            Run& r = runs_[i];
            if (won) {
                r.broker = {};   // his men there are gone (from his world counter too)
                if (!defend) {
                    r.state = State::HELD;
                    // The free pool garrisons it, up to its threshold.
                    Force free = playerFree(c);
                    int want = (int) std::ceil(all()[i].threshold / std::max(0.1f, c.soldierWeight));
                    r.player.soldiers += std::min(free.soldiers, want);
                    if (free.mages > 0 && r.player.effective(c) < all()[i].threshold) r.player.mages++;
                }
                if (r.state == State::UNDER_COUNTER) r.state = State::HELD;
                r.shoreUntil = now + hours(c.shoreUpHours);
            } else {
                // Lose allyLossOnDefeat of the strength pledged there.
                int ls = (int) std::ceil(r.player.soldiers * c.allyLossOnDefeat), lm = (int) std::ceil(r.player.mages * c.allyLossOnDefeat);
                r.player.soldiers -= ls; r.player.mages -= lm;
                lost_.soldiers += ls; lost_.mages += lm;
                if (!defend && r.state == State::BATTLE_READY) r.state = State::SCOUTED;   // try again: unseat afresh later
                if (defend && !r.player.any()) loseIt(i, c);
            }
            thresholdCheck(i, c);
        }

        // Debug: skip a territory's next timer.
        std::string skipTimer(int i, long long now) {
            Run& r = runs_[i];
            if (r.state == State::INTEL && r.route) { long long d = r.nextReport - now; r.nextReport = now; return "report due (" + std::to_string(d / 60) + " min skipped)"; }
            if (r.state == State::HELD) { r.shoreUntil = now; return "shore-up over"; }
            if (r.state == State::UNDER_COUNTER) { r.counterAt = now; return "the attack is here"; }
            return "no timer";
        }

        const Run& run(int i) const { return runs_[i]; }
        Run& editRun(int i) { return runs_[i]; }

        // Seconds until the territory's next timer, or -1.
        long long timerLeft(int i, long long now) const {
            const Run& r = runs_[i];
            if (r.state == State::INTEL && r.route) return std::max(0LL, r.nextReport - now);
            if (r.state == State::HELD && r.shoreUntil > now) return r.shoreUntil - now;
            if (r.state == State::UNDER_COUNTER) return std::max(0LL, r.counterAt - now);
            return -1;
        }

        // What a report says the garrison is (the usual garrison, give or take).
        int reportedGarrison(int i) const {
            const Def& d = all()[i];
            int wobble = (int) ((std::hash<std::string>()(d.id) + runs_[i].reports * 7919) % 21) - 10;   // -10..+10 %
            return std::max(1, d.baseGarrison * (100 + wobble) / 100);
        }

        // Saved: "hiredS,hiredM,lostS,lostM,reserveS,reserveM,pledges(+)" then per territory
        // ";state,route,post,reports,nextReport,shoreUntil,counterAt,pS,pM,bS,bM,fortify,lastReported".
        std::string serialize() const {
            std::ostringstream s;
            s << hired_.soldiers << "," << hired_.mages << "," << lost_.soldiers << "," << lost_.mages << ","
              << brokerReserve_.soldiers << "," << brokerReserve_.mages << ",";
            bool first = true;
            for (const auto& p : pledged_) { s << (first ? "" : "+") << p; first = false; }
            for (const auto& r : runs_)
                s << ";" << (int) r.state << "," << r.route << "," << r.post << "," << r.reports << "," << r.nextReport << ","
                  << r.shoreUntil << "," << r.counterAt << "," << r.player.soldiers << "," << r.player.mages << ","
                  << r.broker.soldiers << "," << r.broker.mages << "," << r.fortify << "," << r.lastReported;
            return s.str();
        }
        // Empty (a save from before territories): a new campaign.
        void deserialize(const std::string& text, long long now, const GameConfig& c) {
            reset(now, c);
            if (text.empty()) return;
            std::vector<std::string> parts;
            std::istringstream in(text);
            std::string p;
            while (std::getline(in, p, ';')) parts.push_back(p);
            auto fields = [](const std::string& s) {
                std::vector<std::string> f; std::istringstream fs(s); std::string x;
                while (std::getline(fs, x, ',')) f.push_back(x);
                return f;
            };
            auto ll = [](const std::vector<std::string>& f, size_t i) -> long long { try { return i < f.size() ? std::stoll(f[i]) : 0; } catch (...) { return 0; } };
            auto head = fields(parts[0]);
            hired_ = {(int) ll(head, 0), (int) ll(head, 1)};
            lost_ = {(int) ll(head, 2), (int) ll(head, 3)};
            brokerReserve_ = {(int) ll(head, 4), (int) ll(head, 5)};
            if (head.size() > 6) { std::istringstream ps(head[6]); std::string x; while (std::getline(ps, x, '+')) if (!x.empty()) pledged_.insert(x); }
            for (size_t i = 1; i < parts.size() && (int) i - 1 < count(); ++i) {
                auto f = fields(parts[i]);
                Run& r = runs_[i - 1];
                r.state = (State) std::clamp((int) ll(f, 0), 0, (int) State::ENEMY);
                r.route = ll(f, 1) != 0; r.post = ll(f, 2) != 0; r.reports = (int) ll(f, 3);
                r.nextReport = ll(f, 4); r.shoreUntil = ll(f, 5); r.counterAt = ll(f, 6);
                r.player = {(int) ll(f, 7), (int) ll(f, 8)}; r.broker = {(int) ll(f, 9), (int) ll(f, 10)};
                r.fortify = (int) ll(f, 11); r.lastReported = (int) ll(f, 12);
            }
        }

        static Force garrisonOf(const Def& d, const GameConfig& c) {
            int mages = (int) std::round(d.baseGarrison * c.garrisonMageShare);
            return {d.baseGarrison - mages, mages};
        }
        static Force pledgeOf(const std::string& p, const GameConfig& c) {
            if (p == "a1_pens") return {c.pensFreedSoldiers, 0};
            return {};
        }

        // Next to somewhere you hold or have a trade post (or on the steppe, by the den).
        bool reachable(int i) const {
            if (all()[i].regionId == "steppe") return true;
            for (const auto& a : all()[i].adjacent) {
                int j = indexOf(a);
                if (j < 0) continue;
                const Run& r = runs_[j];
                if (r.post || r.state == State::HELD || r.state == State::UNDER_COUNTER) return true;
            }
            return false;
        }
        // Roads between two territories (a large number if there's no way).
        static int steps(int a, int b) {
            if (a == b) return 0;
            std::vector<int> dist(count(), -1);
            std::vector<int> q{a};
            dist[a] = 0;
            for (size_t k = 0; k < q.size(); ++k)
                for (const auto& n : all()[q[k]].adjacent) {
                    int j = indexOf(n);
                    if (j < 0 || dist[j] >= 0) continue;
                    dist[j] = dist[q[k]] + 1;
                    if (j == b) return dist[j];
                    q.push_back(j);
                }
            return 1000;
        }
        // Allies who fell in a battle: from the garrison there (a defence) or the free troops.
        void casualties(int i, int soldiers, int mages, bool defend, const GameConfig& c) {
            if (soldiers <= 0 && mages <= 0) return;
            if (defend) {
                Run& r = runs_[i];
                int s = std::min(soldiers, r.player.soldiers), m = std::min(mages, r.player.mages);
                r.player.soldiers -= s; r.player.mages -= m;
            }
            lost_.soldiers += soldiers; lost_.mages += mages;
            if (defend) thresholdCheck(i, c);
        }
        // A failed strike: `share` of the free troops lost, and the same share of
        // the garrison nearest `near` (the men sent from there), then its threshold check.
        void loseFree(float share, int near, const GameConfig& c) {
            Force free = playerFree(c);
            int ls = (int) std::ceil(free.soldiers * share), lm = (int) std::ceil(free.mages * share);
            lost_.soldiers += ls; lost_.mages += lm;
            int best = -1;
            for (int i = 0; i < count(); ++i)
                if ((runs_[i].state == State::HELD || runs_[i].state == State::UNDER_COUNTER) && runs_[i].player.any() &&
                    (best < 0 || steps(near, i) < steps(near, best))) best = i;
            if (best >= 0) {
                Run& r = runs_[best];
                int s = (int) std::ceil(r.player.soldiers * share), m = (int) std::ceil(r.player.mages * share);
                r.player.soldiers -= s; r.player.mages -= m;
                lost_.soldiers += s; lost_.mages += m;
                thresholdCheck(best, c);
            }
        }

    private:
        float pledgeMult_ = 1.0f;
        std::vector<Run> runs_;
        Force hired_, lost_, brokerReserve_;
        std::set<std::string> pledged_;

        static long long hours(float h) { return (long long) (h * 3600.0f); }

        void thresholdCheck(int i, const GameConfig& c) {
            Run& r = runs_[i];
            // His men there and yours under the threshold (or none left at all): his.
            if ((r.state == State::HELD || r.state == State::UNDER_COUNTER) && r.broker.any() && localEffective(i, c) < all()[i].threshold)
                loseIt(i, c);
        }

        // The Broker holds it outright. The free pool takes back the survivors.
        // Back to SCOUTED if the trade post stands, else INTEL.
        void loseIt(int i, const GameConfig& c) {
            Run& r = runs_[i];
            r.player = {};
            r.fortify = 0;
            if (!r.broker.any()) r.broker = garrisonOf(all()[i], c);
            r.state = State::ENEMY;
        }

    public:
        // ENEMY -> re-entered: from SCOUTED if the post survives, else INTEL.
        Outcome reenter(int i, long long now, const GameConfig& c) {
            Run& r = runs_[i];
            if (r.state != State::ENEMY) return {false, "Not lost"};
            if (r.post) { r.state = State::SCOUTED; return {true, "Your trade post still stands: unseat them again"}; }
            r.state = State::INTEL; r.route = true; r.reports = 0; r.nextReport = now + hours(c.intelReportHours);
            return {true, "Traders go back in"};
        }
    };
}

#endif
