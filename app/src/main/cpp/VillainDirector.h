#ifndef RIFTS_VILLAINDIRECTOR_H
#define RIFTS_VILLAINDIRECTOR_H

// The season villain's moves (docs/TERRITORY_BRIEF.md section 5). Every
// moveIntervalHours (Authority time; after a closed game, the missed moves in
// order, at most three) the villain picks a move by its weights:
//
//   true lead   a fort lightly held for a window: strike at the reported strength
//   false lead  the same card, but the real garrison is reported x falseLeadMultiplier
//   bandits     one of your trade routes cut, its intel stopped, until a bandit quest clears it
//   sacrifice   solid intel on a weak sub-lieutenant; strike, and he takes a foothold far away
//   fork        a contingent left A for B, next to your C: attack A, reinforce C, or split
//   charge      a straight counterattack on a held territory
//
// Attacks lean toward your weakest (smallest margin over its threshold) or
// most profitable (trade post) territories. Every lead shows a scouting
// report (usual and reported garrison, a skull when you're under the usual);
// the game never says which leads are false. Until the story sets
// "tobin_revealed", any lead may come "from our man inside"; after it, false
// leads never carry that label.
//
// Data-driven (Def) so later seasons swap the villain and the moves.
// Rules only: no GL, no JNI, no Character. The owner starts the quests and
// battles it asks for and grants titles through Titles (TitleSystem.h).

#include <algorithm>
#include <deque>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "GameConfig.h"
#include "TerritorySystem.h"
#include "TitleSystem.h"

namespace Villain {

    enum class Move { FALSE_LEAD, TRUE_LEAD, BANDITS, SACRIFICE, FORK, CHARGE, COUNT };
    inline const char* moveName(Move m) {
        static const char* n[] = {"false lead", "true lead", "bandits", "sacrifice", "fork", "charge"};
        return n[std::clamp((int) m, 0, 5)];
    }

    // A season's villain. Season one: the Broker.
    struct Def {
        std::string id, name;
        std::vector<int> weights;   // by Move
    };
    inline Def seasonOne(const GameConfig& c) {
        return {"broker", "the Broker", {c.wFalseLead, c.wTrueLead, c.wBandits, c.wSacrifice, c.wFork, c.wCharge}};
    }

    struct Lead {
        int id = 0;
        Move move = Move::TRUE_LEAD;
        int target = -1;     // the fort struck (leads, sacrifice), the route cut (bandits), A (fork), the territory charged
        int other = -1;      // sacrifice: where the foothold goes. fork: C, your territory
        int via = -1;        // fork: B, where the contingent went
        int usual = 0, reported = 0, real = 0;
        long long created = 0, expires = 0;
        bool inside = false; // "intel from our man inside"
        int quest = -1;      // bandits: which of the territory's bandit quests
        bool open = true;
    };

    // What a step asks the owner to do.
    struct Ask {
        std::vector<std::string> news;
        std::vector<std::string> startQuests;
        std::vector<std::string> titles;   // granted
        int battle = -1;                   // a territory to fight for (the arena)
        bool defend = false;
        float battleStrength = 0;          // the enemy's effective strength there
        float boost = 0;                   // Against All Odds, when it applies
        std::string message;
        bool ok = false;
    };

    constexpr int kMaxCatchUp = 3;

    class Director {
    public:
        void reset(long long now, const GameConfig& c) {
            nextMoveAt_ = now + hours(c.moveIntervalHours);
            rng_ = (unsigned) (now & 0x7fffffff) | 1u;
            nextId_ = 1;
            leads_.clear();
            strike_ = -1;
        }

        // Moves due since last time (catch-up capped), leads expiring, bandit quests done.
        Ask update(long long now, Territory::System& sys, const GameConfig& c, const std::set<std::string>& flags) {
            Ask a;
            if (nextMoveAt_ <= 0) nextMoveAt_ = now + hours(c.moveIntervalHours);
            int made = 0;
            while (now >= nextMoveAt_ && made < kMaxCatchUp) {
                fireLocked(pick(sys, c), nextMoveAt_, sys, c, flags, a);
                nextMoveAt_ += hours(c.moveIntervalHours);
                made++;
            }
            if (now >= nextMoveAt_) nextMoveAt_ = now + hours(c.moveIntervalHours);   // more than three missed: the rest are lost
            for (auto& l : leads_) {
                if (!l.open) continue;
                if (l.move == Move::BANDITS) {
                    if (l.quest >= 0 && flags.count(banditQuestId(l.target, l.quest))) {
                        l.open = false;
                        Territory::Run& r = sys.editRun(l.target);
                        r.route = true;
                        if (r.state == Territory::State::INTEL && r.nextReport < now) r.nextReport = now + hours(c.intelReportHours);
                        r.broker.soldiers = (int) (r.broker.soldiers * 0.9f);   // his support there drops
                        a.news.push_back("The road to " + name(l.target) + " is open again. The bandits were paid by the Broker.");
                    }
                    continue;
                }
                if (now >= l.expires && l.id != strike_) {
                    l.open = false;
                    a.news.push_back("The window on " + name(l.target) + " has closed");
                }
            }
            // Keep the last few closed ones out of the save.
            leads_.erase(std::remove_if(leads_.begin(), leads_.end(), [&](const Lead& l) { return !l.open && now - l.created > 7 * 86400; }), leads_.end());
            return a;
        }

        // Debug (and the scheduler): make a move now. False if it couldn't (nothing to target).
        Ask fire(Move m, long long now, Territory::System& sys, const GameConfig& c, const std::set<std::string>& flags) {
            Ask a;
            a.ok = fireLocked(m, now, sys, c, flags, a);
            if (!a.ok) a.message = std::string("No target for a ") + moveName(m);
            return a;
        }

        // The player acts on a lead. choice: fork 0 attack A, 1 reinforce C, 2 split; else ignored.
        Ask act(int leadId, int choice, long long now, Territory::System& sys, const GameConfig& c) {
            Ask a;
            Lead* l = find(leadId);
            if (!l || !l->open) { a.message = "That's gone"; return a; }
            if (now >= l->expires && l->move != Move::BANDITS) { a.message = "Too late"; return a; }
            if (strike_ >= 0) { a.message = "One battle at a time"; return a; }
            Territory::Force free = sys.playerFree(c);
            switch (l->move) {
                case Move::TRUE_LEAD: case Move::FALSE_LEAD: case Move::SACRIFICE:
                    a = strikeAsk(*l, sys, c, l->real);
                    break;
                case Move::FORK:
                    if (choice == 1) {   // reinforce C: walls; A's window closes
                        sys.editRun(l->other).fortify += 2;
                        l->open = false;
                        a.ok = true; a.message = name(l->other) + " reinforced. The chance at " + name(l->target) + " is gone.";
                        return a;
                    }
                    if (choice == 2 && free.soldiers < c.forkSplitMinFree) {
                        a.message = "Too few free troops to split (need " + std::to_string(c.forkSplitMinFree) + " soldiers)";
                        return a;
                    }
                    a = strikeAsk(*l, sys, c, l->real);
                    if (!a.ok) return a;
                    if (choice == 2) {
                        // Split: half the free soldiers hold C while you strike A; C's fight is decided by strength.
                        Territory::Run& cr = sys.editRun(l->other);
                        Territory::Force send{free.soldiers / 2, 0};
                        sys.station(l->other, send.soldiers, 0, c);
                        float atk = Territory::System::garrisonOf(Territory::all()[l->via], c).effective(c) * c.counterForceShare;
                        bool held = sys.localEffective(l->other, c) >= atk;
                        a.news.push_back(name(l->other) + (held ? " held while you struck" : " fell while you struck"));
                        if (!held) { cr.broker = Territory::System::garrisonOf(Territory::all()[l->via], c); sys.station(l->other, -100000, -100000, c); }
                    } else {
                        // Attack A: C is attacked at once.
                        auto o = sys.announceCounter(l->other, now, c, true);
                        if (o.ok) { sys.editRun(l->other).counterAt = now; a.news.push_back(name(l->other) + " is attacked at once"); }
                    }
                    break;
                default:
                    a.message = "Nothing to strike";
                    return a;
            }
            return a;
        }

        // The struck lead's battle is over.
        Ask strikeResult(bool won, long long now, Territory::System& sys, const GameConfig& c, float playerEffective) {
            Ask a;
            Lead* l = find(strike_);
            strike_ = -1;
            if (!l) return a;
            l->open = false;
            Territory::Run& r = sys.editRun(l->target);
            float enemy = (float) l->real * (c.soldierWeight * (1 - c.garrisonMageShare) + c.mageWeight * c.garrisonMageShare);
            if (won) {
                r.state = Territory::State::BATTLE_READY;
                sys.battleResult(l->target, true, false, now, c);
                a.news.push_back(name(l->target) + " taken on a lead");
                if (l->move == Move::TRUE_LEAD && now - l->created <= hours(c.leadFastHours)) a.titles.push_back("fast_intel");
                if (enemy > playerEffective) a.titles.push_back("against_all_odds");
                if (l->move == Move::SACRIFICE && l->other >= 0) {
                    // The point of it: he gives up a weak man to plant himself somewhere far.
                    Territory::Run& f = sys.editRun(l->other);
                    Territory::Force g = Territory::System::garrisonOf(Territory::all()[l->other], c);
                    f.broker.soldiers += g.soldiers / 2; f.broker.mages += g.mages / 2;
                    if (f.state == Territory::State::HELD || f.state == Territory::State::UNDER_COUNTER) sys.station(l->other, 0, 0, c);   // threshold check
                    a.news.push_back("The Broker has a foothold in " + name(l->other));
                }
            } else {
                sys.loseFree(c.allyLossOnDefeat, l->target, c);
                a.news.push_back("The strike on " + name(l->target) + " failed. Men were lost.");
            }
            return a;
        }

        int striking() const { return strike_; }
        // Kills make held territories resist bribes (FateSystem.h); set by the owner each tick.
        void setBribeResist(float r) { bribeResist_ = std::clamp(r, 0.0f, 0.95f); }
        int movesMade() const { return nextId_ - 1; }
        const std::vector<Lead>& leads() const { return leads_; }
        long long nextMoveAt() const { return nextMoveAt_; }
        void debugMoveNow(long long now) { nextMoveAt_ = now; }

        // A lead's scouting report: a skull when your free strength is under the usual garrison.
        static bool skull(const Lead& l, const Territory::System& sys, const GameConfig& c) {
            return sys.playerFree(c).effective(c) < l.usual;
        }

        // Saved: "next,rng,nextId;lead;lead..." lead = id,move,target,other,via,usual,reported,real,created,expires,inside,quest,open
        std::string serialize() const {
            std::ostringstream s;
            s << nextMoveAt_ << "," << rng_ << "," << nextId_;
            for (const auto& l : leads_)
                s << ";" << l.id << "," << (int) l.move << "," << l.target << "," << l.other << "," << l.via << "," << l.usual << "," << l.reported
                  << "," << l.real << "," << l.created << "," << l.expires << "," << l.inside << "," << l.quest << "," << l.open;
            return s.str();
        }
        void deserialize(const std::string& text, long long now, const GameConfig& c) {
            reset(now, c);
            if (text.empty()) return;
            std::istringstream in(text);
            std::string part;
            bool head = true;
            while (std::getline(in, part, ';')) {
                std::vector<long long> f;
                std::istringstream fs(part); std::string x;
                while (std::getline(fs, x, ',')) { try { f.push_back(std::stoll(x)); } catch (...) { f.push_back(0); } }
                if (head) {
                    head = false;
                    if (f.size() >= 3) { nextMoveAt_ = f[0]; rng_ = (unsigned) f[1]; nextId_ = (int) f[2]; }
                    continue;
                }
                if (f.size() < 13) continue;
                Lead l;
                l.id = (int) f[0]; l.move = (Move) std::clamp((int) f[1], 0, (int) Move::COUNT - 1);
                l.target = (int) f[2]; l.other = (int) f[3]; l.via = (int) f[4];
                l.usual = (int) f[5]; l.reported = (int) f[6]; l.real = (int) f[7];
                l.created = f[8]; l.expires = f[9]; l.inside = f[10] != 0; l.quest = (int) f[11]; l.open = f[12] != 0;
                if (l.target < 0 || l.target >= Territory::count()) continue;
                leads_.push_back(l);
            }
        }

        static std::string banditQuestId(int t, int n) { return Territory::banditQuestId(Territory::all()[t], n); }

    private:
        long long nextMoveAt_ = 0;
        unsigned rng_ = 1;
        int nextId_ = 1;
        std::vector<Lead> leads_;
        int strike_ = -1;   // the lead whose battle is on (not saved: a battle doesn't survive a restart)
        float bribeResist_ = 0.0f;

        static long long hours(float h) { return (long long) (h * 3600.0f); }
        static std::string name(int i) { return i >= 0 && i < Territory::count() ? Territory::all()[i].name : "?"; }
        // Without a leading "The" (after "your").
        static std::string bare(int i) { std::string n = name(i); return n.rfind("The ", 0) == 0 ? n.substr(4) : n; }
        unsigned next() { rng_ = rng_ * 1103515245u + 12345u; return (rng_ >> 8) & 0xffffff; }
        float unit() { return (float) next() / (float) 0xffffff; }
        Lead* find(int id) { for (auto& l : leads_) if (l.id == id) return &l; return nullptr; }
        bool leadOn(int t) const { for (const auto& l : leads_) if (l.open && l.target == t) return true; return false; }

        Ask strikeAsk(Lead& l, Territory::System& sys, const GameConfig& c, int real) {
            Ask a;
            if (sys.run(l.target).state == Territory::State::HELD) { a.message = "Already yours"; return a; }
            strike_ = l.id;
            a.ok = true;
            a.battle = l.target;
            a.battleStrength = (float) real * (c.soldierWeight * (1 - c.garrisonMageShare) + c.mageWeight * c.garrisonMageShare);
            float mine = sys.playerFree(c).effective(c);
            if (a.battleStrength > mine && Titles::has("against_all_odds")) a.boost = c.againstAllOdds;
            a.message = "Strike " + name(l.target);
            return a;
        }

        // The Broker's forts the player can strike: reachable, not the finale, no lead on them yet.
        std::vector<int> leadTargets(const Territory::System& sys) const {
            std::vector<int> out;
            for (int i = 0; i < Territory::count(); ++i) {
                auto s = sys.run(i).state;
                if (s == Territory::State::HELD || s == Territory::State::UNDER_COUNTER || Territory::all()[i].final || leadOn(i)) continue;
                if (sys.reachable(i)) out.push_back(i);
            }
            return out;
        }
        std::vector<int> held(const Territory::System& sys, long long now, bool pastShoreUp) const {
            std::vector<int> out;
            for (int i = 0; i < Territory::count(); ++i)
                if (sys.run(i).state == Territory::State::HELD && (!pastShoreUp || now >= sys.run(i).shoreUntil) && !leadOn(i)) out.push_back(i);
            return out;
        }
        // Weakest (smallest margin) or most profitable (a trade post): half the time each.
        int pickVictim(const std::vector<int>& v, const Territory::System& sys, const GameConfig& c) {
            if (v.empty()) return -1;
            if (unit() < 0.5f) {
                int best = v[0];
                for (int i : v) if (sys.localEffective(i, c) - Territory::all()[i].threshold < sys.localEffective(best, c) - Territory::all()[best].threshold) best = i;
                return best;
            }
            std::vector<int> rich;
            for (int i : v) if (sys.run(i).post) rich.push_back(i);
            const auto& from = rich.empty() ? v : rich;
            return from[next() % from.size()];
        }

        Move pick(const Territory::System& sys, const GameConfig& c) {
            Def d = seasonOne(c);
            int total = 0;
            for (int w : d.weights) total += std::max(0, w);
            int roll = total > 0 ? (int) (next() % (unsigned) total) : 0;
            for (int m = 0; m < (int) Move::COUNT; ++m) {
                roll -= std::max(0, d.weights[m]);
                if (roll < 0) return (Move) m;
            }
            return Move::TRUE_LEAD;
        }

        bool fireLocked(Move m, long long now, Territory::System& sys, const GameConfig& c, const std::set<std::string>& flags, Ask& a) {
            // A move with nothing to aim at falls back to a lead (there's always somewhere reachable).
            if (!tryMove(m, now, sys, c, flags, a)) {
                if (m == Move::TRUE_LEAD || m == Move::FALSE_LEAD) return false;
                return tryMove(unit() < 0.5f ? Move::TRUE_LEAD : Move::FALSE_LEAD, now, sys, c, flags, a);
            }
            return true;
        }

        bool tryMove(Move m, long long now, Territory::System& sys, const GameConfig& c, const std::set<std::string>& flags, Ask& a) {
            bool tobin = flags.count("tobin_revealed") > 0;
            Lead l;
            l.id = nextId_;
            l.move = m;
            l.created = now;
            l.expires = now + hours(c.leadWindowHours);
            switch (m) {
                case Move::TRUE_LEAD: case Move::FALSE_LEAD: {
                    auto t = leadTargets(sys);
                    if (t.empty()) return false;
                    l.target = t[next() % t.size()];
                    l.usual = Territory::all()[l.target].baseGarrison;
                    l.reported = std::max(1, (int) (l.usual * c.leadReportedShare));
                    l.real = m == Move::FALSE_LEAD ? (int) (l.reported * c.falseLeadMultiplier) : l.reported;
                    // Before Tobin's reveal any lead may come "from our man inside"; after it, never a false one.
                    l.inside = !tobin ? unit() < 0.5f : (m == Move::TRUE_LEAD && unit() < 0.3f);
                    a.news.push_back(std::string(l.inside ? "Intel from our man inside: " : "A lead: ") + name(l.target) + " is lightly held");
                    break;
                }
                case Move::BANDITS: {
                    std::vector<int> routes;
                    for (int i = 0; i < Territory::count(); ++i) {
                        const auto& r = sys.run(i);
                        if (r.route && (r.state == Territory::State::INTEL || r.post) && !leadOn(i) && freeBanditQuest(i, flags) >= 0) routes.push_back(i);
                    }
                    l.target = pickVictim(routes, sys, c);
                    if (l.target < 0) return false;
                    // A held territory may refuse the Broker's bribe.
                    if (sys.run(l.target).state == Territory::State::HELD && unit() < bribeResist_) {
                        a.news.push_back("The Broker tried to buy bandits near " + name(l.target) + ". Nobody would take his money.");
                        return true;
                    }
                    l.quest = freeBanditQuest(l.target, flags);
                    l.expires = now + hours(24 * 365);
                    sys.editRun(l.target).route = false;
                    a.startQuests.push_back(banditQuestId(l.target, l.quest));
                    a.news.push_back("Bandits have cut the road to " + name(l.target) + ". No reports until it's cleared.");
                    break;
                }
                case Move::SACRIFICE: {
                    auto t = leadTargets(sys);
                    if (t.empty()) return false;
                    int weak = t[0];
                    for (int i : t) if (Territory::all()[i].baseGarrison < Territory::all()[weak].baseGarrison) weak = i;
                    // The foothold: two or more roads from the target, yours if you hold such a place, else where you trade.
                    int foot = -1;
                    for (int pass = 0; pass < 3 && foot < 0; ++pass)
                        for (int i = 0; i < Territory::count() && foot < 0; ++i) {
                            const auto& r = sys.run(i);
                            // yours, else where you trade, else a fort of his you can reach (he reinforces it)
                            bool ok = pass == 0 ? r.state == Territory::State::HELD : pass == 1 ? r.post
                                    : sys.reachable(i) && r.state != Territory::State::HELD && r.state != Territory::State::UNDER_COUNTER && !Territory::all()[i].final;
                            if (ok && i != weak && sys.steps(weak, i) >= 2) foot = i;
                        }
                    if (foot < 0) return false;
                    l.target = weak; l.other = foot;
                    l.usual = Territory::all()[weak].baseGarrison;
                    l.reported = l.real = std::max(1, (int) (l.usual * c.leadReportedShare));
                    l.inside = !tobin && unit() < 0.5f;
                    a.news.push_back("Solid intel: " + Territory::all()[weak].subLieutenant + " in " + name(weak) + " can be removed");
                    break;
                }
                case Move::FORK: {
                    // C: yours, past shore-up or not. B: his, next to C. A: his, next to B (or any he holds nearby).
                    for (int cI : held(sys, now, false)) {
                        for (const auto& bId : Territory::all()[cI].adjacent) {
                            int b = Territory::indexOf(bId);
                            if (b < 0) continue;
                            auto bs = sys.run(b).state;
                            if (bs == Territory::State::HELD || bs == Territory::State::UNDER_COUNTER) continue;
                            for (const auto& aId : Territory::all()[b].adjacent) {
                                int ai = Territory::indexOf(aId);
                                if (ai < 0) continue;
                                auto as = sys.run(ai).state;
                                if (ai == cI || as == Territory::State::HELD || as == Territory::State::UNDER_COUNTER || Territory::all()[ai].final || leadOn(ai)) continue;
                                l.target = ai; l.via = b; l.other = cI;
                                break;
                            }
                            if (l.target >= 0) break;
                        }
                        if (l.target >= 0) break;
                    }
                    if (l.target < 0) return false;
                    l.usual = Territory::all()[l.target].baseGarrison;
                    l.reported = l.real = std::max(1, l.usual / 2);   // the contingent left
                    l.inside = !tobin && unit() < 0.5f;
                    a.news.push_back("A contingent left " + name(l.target) + " for " + name(l.via) + ", next to your " + bare(l.other));
                    break;
                }
                case Move::CHARGE: {
                    l.target = pickVictim(held(sys, now, true), sys, c);
                    if (l.target < 0) return false;
                    auto o = sys.announceCounter(l.target, now, c);
                    if (!o.ok) return false;
                    a.news.push_back("The Broker marches on " + name(l.target) + "!");
                    nextId_++;
                    return true;   // no card: the territory shows UNDER_COUNTER
                }
                default: return false;
            }
            leads_.push_back(l);
            nextId_++;
            return true;
        }

        int freeBanditQuest(int t, const std::set<std::string>& flags) const {
            for (int n = 0; n < Territory::kBanditQuests; ++n) {
                bool used = flags.count(banditQuestId(t, n)) > 0;
                for (const auto& l : leads_) if (l.move == Move::BANDITS && l.target == t && l.quest == n) used = true;
                if (!used) return n;
            }
            return -1;
        }
    };
}

#endif
