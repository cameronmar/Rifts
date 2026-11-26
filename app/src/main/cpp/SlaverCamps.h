#ifndef RIFTS_SLAVERCAMPS_H
#define RIFTS_SLAVERCAMPS_H

// Slave-camp liberation (docs/BUILD_ORDER.md step 9; docs/SLAVER_CAMPS.md). The Systems
// Design doc: once the collar breaks "the steppe stays dangerous (raids, patrols, slavers)",
// freeing camps is one of the things to do again, and "settlers come from freed slave camps,
// so the resistance loop feeds the village with workers, smiths and guards".
//
// The host's slavers hold small camps out on the steppe, a few captives caged in each.
// Walk in and they come at you: their guards, then the one who holds the keys. Beat them
// and the cages open. The freed thank you and swear to you. They go to your settlement; with
// none founded yet they wait at the den, loyal and counted, and walk up to the settlement the
// day it's founded (Cameron, 27 Nov 2026). One in three takes up arms with the resistance (the
// territory campaign's soldiers). A while later the slavers take the camp back with new
// captives, a little stronger each time. Until you walk in, the slavers stand round their fire.
//
// Data and rules only: no GL, no Character, so the PC tests run it. The owner (Character)
// pays the rewards. All numbers are placeholders.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace Slavers {

// Where the camps stand on the Horizon Steppe (Settlement::forZone builds them), clear of
// the Horizon Camp, the den's ravine, the arms road and the settlement's safe ground.
struct Site { const char* id; const char* name; float x, z, yaw; };
inline const std::vector<Site>& sites() {
    static const std::vector<Site> k = {
        {"dry_wash", "Dry Wash", 62.0f, 74.0f, 0.4f},
        {"thornfold", "Thornfold", 14.0f, 84.0f, 2.2f},
        {"salt_stakes", "The Salt Stakes", 72.0f, -80.0f, -0.6f},
        {"ridge_pens", "Ridge Pens", -6.0f, -86.0f, 1.3f},
    };
    return k;
}
inline int count() { return (int) sites().size(); }

// Who holds a camp. The renderer gives each a race: kobold slavers, Bouda catchers,
// a werewolf or Bouda master (the host's Act 1 enemies).
enum class Foe { SLAVER, CATCHER, ELITE_CATCHER, MASTER_WOLF, MASTER_BOUDA };
struct Guard { Foe foe; const char* name; int count; };

constexpr long long kRetakeSeconds = 6 * 3600;   // a freed camp is the slavers' again after this
constexpr float kEnterRadius = 13.0f;            // step this close to its middle and they come at you
constexpr float kLeaveRadius = 35.0f;            // walk this far off mid-fight and it's broken off
constexpr int kMaxTier = 4;

// What freeing a camp gave, for the banner and the log. `waiting`: of the settlers, those who
// went to the den because there's no settlement yet.
struct Freed { int captives = 0, settlers = 0, fighters = 0, gold = 0, waiting = 0; float xpShare = 0.0f; };

// Where a camp's k-th slaver (of `total`, both waves in order) stands round its fire before
// you walk in, and the way it faces (degrees, 0 = +z): towards the fire. The fire is at the
// camp's local (4.5, 0) (Settlement::detail::slaverCamp).
inline void guardSpot(int camp, int k, int total, float& x, float& z, float& yawDeg) {
    const Site& s = sites()[camp];
    const float c = cosf(s.yaw), sn = sinf(s.yaw);
    float fx = s.x + c * 4.5f, fz = s.z - sn * 4.5f;
    float a = 0.4f + 6.2831853f * (float) k / (float) std::max(1, total);
    float r = k == total - 1 ? 3.2f : 2.6f;
    x = fx + r * sinf(a);
    z = fz + r * cosf(a);
    yawDeg = (a + 3.14159265f) * (180.0f / 3.14159265f);
}

// What the freed say: thanks, and loyalty (approved by Cameron, 27 Nov 2026).
inline const char* thanks(int camp, int times) {
    static const char* k[] = {
        "You came for strangers. Nobody does that. Whatever you're building, count me in it.",
        "I'd stopped listening for the keys. Tell me where to go, Earthborn. I'll go.",
        "They said nobody fights the host. We'll tell everyone you did, and we'll stand with you.",
        "Thank you. My hands still work. Give them something to do, and they're yours.",
        "I won't forget whose face I saw at the bars. I'm with you, as long as you'll have me.",
    };
    return k[(camp * 3 + times) % 5];
}

class Camps {
public:
    struct State { bool freed = false; long long retakeAt = 0; int times = 0; };

    Camps() : st_(count()) {}

    // Held by the slavers (fight there) or free (cages open, nobody home).
    bool held(int i) const { return valid(i) && !st_[i].freed; }
    int timesFreed(int i) const { return valid(i) ? st_[i].times : 0; }
    long long retakeAt(int i) const { return valid(i) ? st_[i].retakeAt : 0; }
    // How hard its slavers are: up with each time it's been freed.
    int tier(int i) const { return std::min(kMaxTier, timesFreed(i)); }

    // The slavers come back to camps freed long enough ago. Returns those retaken.
    std::vector<int> refresh(long long now) {
        std::vector<int> back;
        for (int i = 0; i < count(); ++i)
            if (st_[i].freed && now >= st_[i].retakeAt) { st_[i].freed = false; back.push_back(i); }
        return back;
    }

    // Who's caged there now: 3 to 6, changing each time the slavers come back.
    int captives(int i) const {
        if (!valid(i)) return 0;
        uint32_t h = (uint32_t) (i * 2654435761u) ^ (uint32_t) (st_[i].times * 40503u + 17u);
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        return 3 + (int) (h % 4u);
    }

    // The fight, wave by wave: the guards, then the master with whoever's left.
    std::vector<std::vector<Guard>> waves(int i) const {
        int t = tier(i);
        std::vector<Guard> first = {{Foe::SLAVER, "Slaver", 2 + t / 2}, {Foe::CATCHER, "Slave-Catcher", 1}};
        if (t >= 3) first.push_back({Foe::ELITE_CATCHER, "Catcher Veteran", 1});
        std::vector<Guard> last = {{i % 2 == 0 ? Foe::MASTER_WOLF : Foe::MASTER_BOUDA,
                                    i % 2 == 0 ? "Slave-Master" : "Slave-Driver", 1},
                                   {Foe::SLAVER, "Slaver", 1 + t / 3}};
        return {first, last};
    }

    // The last of them down: the cages open. Pays out on a held camp only. With no settlement
    // (`settlement` false), the settlers wait at the den.
    Freed free(int i, long long now, bool settlement) {
        Freed f;
        if (!held(i)) return f;
        f.captives = captives(i);
        f.fighters = std::max(1, f.captives / 3);
        f.settlers = f.captives - f.fighters;
        if (!settlement) { f.waiting = f.settlers; waiting_ += f.settlers; }
        f.gold = 60 + 20 * f.captives + 25 * tier(i);
        f.xpShare = 0.25f;
        st_[i].freed = true;
        st_[i].retakeAt = now + kRetakeSeconds;
        st_[i].times++;
        totalFreed_ += f.captives;
        return f;
    }
    int totalFreed() const { return totalFreed_; }
    // Loyal freed waiting at the den for a settlement.
    int waiting() const { return waiting_; }
    // The settlement's founded: everyone waiting goes up to it. Returns how many.
    int settleWaiting() { int n = waiting_; waiting_ = 0; return n; }

    // Nearest held camp within `r` of (x, z), or -1.
    int heldNear(float x, float z, float r) const {
        int best = -1;
        float bd = r * r;
        for (int i = 0; i < count(); ++i) {
            if (!held(i)) continue;
            float dx = x - sites()[i].x, dz = z - sites()[i].z, d = dx * dx + dz * dz;
            if (d <= bd) { bd = d; best = i; }
        }
        return best;
    }

    // "freed,retakeAt,times;..." then "#total,waiting". No '|' (the save's separator).
    std::string serialize() const {
        std::ostringstream ss;
        for (int i = 0; i < count(); ++i)
            ss << (i ? ";" : "") << (st_[i].freed ? 1 : 0) << "," << st_[i].retakeAt << "," << st_[i].times;
        ss << "#" << totalFreed_ << "," << waiting_;
        return ss.str();
    }
    bool deserialize(const std::string& s) {
        Camps c;
        std::string body = s, total;
        if (size_t h = s.find('#'); h != std::string::npos) { body = s.substr(0, h); total = s.substr(h + 1); }
        std::stringstream ss(body);
        std::string row;
        int i = 0;
        try {
            while (std::getline(ss, row, ';') && i < count()) {
                long long f = 0, at = 0, n = 0;
                char c1 = 0, c2 = 0;
                std::stringstream rs(row);
                if (!(rs >> f >> c1 >> at >> c2 >> n) || c1 != ',' || c2 != ',') return false;
                c.st_[i] = {f != 0, at, (int) std::max(0LL, n)};
                ++i;
            }
            if (!total.empty()) {
                size_t comma = total.find(',');
                c.totalFreed_ = std::max(0, std::stoi(total.substr(0, comma)));
                if (comma != std::string::npos) c.waiting_ = std::max(0, std::stoi(total.substr(comma + 1)));
            }
        } catch (...) { return false; }
        if (i == 0) return false;
        *this = c;
        return true;
    }

    // Debug builds: free or hand back a camp without the fight.
    void debugSet(int i, bool freed, long long now) {
        if (!valid(i)) return;
        st_[i].freed = freed;
        st_[i].retakeAt = freed ? now + kRetakeSeconds : 0;
    }

private:
    bool valid(int i) const { return i >= 0 && i < (int) st_.size(); }
    std::vector<State> st_;
    int totalFreed_ = 0;
    int waiting_ = 0;
};

}  // namespace Slavers

#endif  // RIFTS_SLAVERCAMPS_H
