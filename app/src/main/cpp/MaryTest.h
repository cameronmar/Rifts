#ifndef RIFTS_MARYTEST_H
#define RIFTS_MARYTEST_H

// Mary's test (Story Bible v2, "The secret quest: Mary's test"): nine hidden
// decisions across Acts 1-4, three per order, scored at the lesson (Act 3 or
// 4) into a second order, all three, or a blessing. Nothing names it in the
// game; decisions are story flags set by dialogue choices (StoryData.h) and
// only read here.
//
// Flags: <order>_t1..t3 for a right choice in that order's trial; mary_1..6
// for the Mending steps done; mary_closed for any cruelty to her (the test
// ends there). Act 1 sets templar_t1 (went back for Ennis), sentinel_t1
// ("I don't know" to Ardan) and mary_1 (the thread).

#include <set>
#include <string>
#include "GameEnums.h"

namespace MaryTest {

enum class Result { NOTHING, BLESSING, DUAL, UNDIVIDED };

inline const char* trialPrefix(Order o) {
    switch (o) {
        case Order::TEMPLAR: return "templar_t";
        case Order::WARDEN: return "warden_t";
        case Order::SENTINEL: return "sentinel_t";
        default: return "";
    }
}

// A trial passes only if all three of its decisions were right.
inline int trialScore(const std::set<std::string>& flags, Order o) {
    int n = 0;
    for (int k = 1; k <= 3; ++k) n += flags.count(std::string(trialPrefix(o)) + std::to_string(k)) ? 1 : 0;
    return n;
}
inline bool trialPassed(const std::set<std::string>& flags, Order o) { return trialScore(flags, o) == 3; }

// The orders that count: the two the player didn't start in.
inline void otherOrders(Order own, Order out[2]) {
    int i = 0;
    for (Order o : {Order::SENTINEL, Order::WARDEN, Order::TEMPLAR})
        if (o != own && i < 2) out[i++] = o;
}

inline Result result(const std::set<std::string>& flags, Order own) {
    if (flags.count("mary_closed")) return Result::NOTHING;
    Order other[2];
    otherOrders(own, other);
    int passed = (trialPassed(flags, other[0]) ? 1 : 0) + (trialPassed(flags, other[1]) ? 1 : 0);
    return passed == 2 ? Result::UNDIVIDED : passed == 1 ? Result::DUAL : Result::BLESSING;
}

// What the lesson teaches (step 6): the orders whose trials passed.
inline std::set<Order> taught(const std::set<std::string>& flags, Order own) {
    std::set<Order> out;
    if (flags.count("mary_closed")) return out;
    Order other[2];
    otherOrders(own, other);
    for (Order o : other) if (trialPassed(flags, o)) out.insert(o);
    return out;
}

// Mending steps done so far (mary_1..6, in order).
inline int stepsDone(const std::set<std::string>& flags) {
    int n = 0;
    while (n < 6 && flags.count("mary_" + std::to_string(n + 1))) ++n;
    return n;
}

// Device tests only (the DEBUG dump): never shown to the player.
inline std::string debugLine(const std::set<std::string>& flags, Order own) {
    static const char* names[] = {"nothing", "blessing", "dual", "undivided"};
    return std::string("mary steps ") + std::to_string(stepsDone(flags)) + "/6 | templar " +
           std::to_string(trialScore(flags, Order::TEMPLAR)) + "/3 warden " + std::to_string(trialScore(flags, Order::WARDEN)) +
           "/3 sentinel " + std::to_string(trialScore(flags, Order::SENTINEL)) + "/3 | so far " +
           names[(int) result(flags, own)] + (flags.count("mary_closed") ? " (closed)" : "");
}

}  // namespace MaryTest

#endif //RIFTS_MARYTEST_H
