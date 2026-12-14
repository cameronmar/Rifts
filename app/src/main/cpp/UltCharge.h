#ifndef RIFTS_ULTCHARGE_H
#define RIFTS_ULTCHARGE_H

// The ultimates' charge (docs/ULTIMATES.md; Cameron, 29 Nov 2026: "charged by killstreak ... a meter go
// around the joystick control that fills with each kill"). Each kill adds to it, a tougher one more, and
// one that follows quickly on the last more again. It never drains: a full ring waits. Rules only, so
// tools/tests/live_rules_test.cpp can play it.

#include <algorithm>

struct UltCharge {
    static constexpr float kNeed = 10.0f;         // ordinary kills, one at a time, to fill it
    static constexpr float kStreak = 8.0f;        // seconds a streak waits for its next kill
    static constexpr float kStreakMore = 0.25f;   // each kill in a streak is worth this much more than the last...
    static constexpr int kStreakMost = 4;         // ...up to twice as much
    static constexpr float kSpentFor = 5.0f;      // an ultimate's own kills don't charge the next one

    float charge = 0.0f;    // 0..1
    int streak = 0;
    float left = 0.0f;      // seconds left of the streak
    float spent = 0.0f;     // seconds since an ultimate that its kills don't count

    bool ready() const { return charge >= 0.9999f; }

    // rank: the enemy's class, 0 a foot soldier, 1 an elite, 2 a captain, and up.
    void kill(int rank) {
        if (spent > 0.0f) return;
        streak = left > 0.0f ? streak + 1 : 1;
        left = kStreak;
        float worth = (1.0f + 1.5f * std::max(0, rank)) * (1.0f + kStreakMore * std::min(streak - 1, kStreakMost));
        charge = std::min(1.0f, charge + worth / kNeed);
    }
    void update(float dt) {
        spent = std::max(0.0f, spent - dt);
        left = std::max(0.0f, left - dt);
        if (left <= 0.0f) streak = 0;
    }
    bool spend() {
        if (!ready()) return false;
        charge = 0.0f; streak = 0; left = 0.0f; spent = kSpentFor;
        return true;
    }
    void refund() { charge = 1.0f; spent = 0.0f; }   // it never left the hand
};

#endif // RIFTS_ULTCHARGE_H
