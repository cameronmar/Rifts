#ifndef RIFTS_AUTHORITY_H
#define RIFTS_AUTHORITY_H

// The local authority (docs/TERRITORY_BRIEF.md section 1): the one place every
// system asks before anything is granted. Offline it approves whatever is valid
// and writes it to an append-only audit log that rides in the save. Later a
// network client replaces LocalAuthority and the systems don't change.
//
// Two seams matter:
//  - Gold, xp, items and shards only change after grantReward / spendCurrency
//    says yes. Character's addGold / spendGold / addOverallExperience /
//    addItemToInventory / addLoot ask here; nothing else writes those numbers.
//  - Every real-time timer (towns, the daily board, territories, research,
//    the Broker's moves) reads nowSeconds(), never the device clock. Offline
//    it's the device clock plus a debug fast-forward; later it's server time.
//
// Data and rules only: no GL, no JNI, no Character. Logging goes through
// `log`, which the game points at logcat.

#include <algorithm>
#include <ctime>
#include <deque>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>
#include "GameConfig.h"

enum class Currency { GOLD, CREATION_SHARDS };

struct RewardRequest {
    int gold = 0;
    float xp = 0;
    int items = 0;        // gear pieces into the pack
    int shards = 0;       // Creation Shards
    std::string reason;   // "loot", "quest", "board", "sale", ...
};

// What a territory battle (step 5) reports. Carries an id so two battles at
// once (a Band split) fit the data model, though solo play runs one at a time.
struct BattleResult {
    int battleId = 0;
    std::string territoryId;
    bool won = false;
    int rosterSize = 1;
    float playerStrengthLost = 0, enemyStrengthLost = 0;
};

class Authority {
public:
    virtual ~Authority() = default;
    virtual bool grantReward(const RewardRequest&) = 0;      // xp, gold, items, shards
    virtual bool spendCurrency(Currency, int amount, const char* reason) = 0;
    virtual bool recordBattleResult(const BattleResult&) = 0;
    virtual bool requestCraft(int itemCount) = 0;            // enforces the daily craft cap
    virtual bool requestMarketListing() = 0;                 // enforces listings per hour (no open market offline)
    virtual long long nowSeconds() = 0;                      // ALL real-time timers read this
    virtual const GameConfig& config() = 0;
};

class LocalAuthority : public Authority {
public:
    struct Entry { long long seq, when; std::string what; };
    static constexpr size_t kKeep = 200;   // newest entries kept in the save; `seq` keeps counting

    std::function<void(const std::string&)> log;

    bool grantReward(const RewardRequest& r) override {
        if (r.gold < 0 || r.xp < 0 || r.items < 0 || r.shards < 0) return deny("negative grant", r.reason);
        if (r.gold == 0 && r.xp <= 0 && r.items == 0 && r.shards == 0) return true;
        std::ostringstream w;
        w << "grant";
        if (r.gold) w << " " << r.gold << "g";
        if (r.xp > 0) w << " " << (int) (r.xp + 0.5f) << "xp";
        if (r.items) w << " " << r.items << "item";
        if (r.shards) w << " " << r.shards << "shard";
        w << " (" << r.reason << ")";
        append(w.str());
        return true;
    }

    bool spendCurrency(Currency c, int amount, const char* reason) override {
        if (amount < 0) return deny("negative spend", reason);
        if (amount == 0) return true;
        countPurchase();
        append("spend " + std::to_string(amount) + (c == Currency::GOLD ? "g" : "shard") + " (" + reason + ")");
        return true;
    }

    bool recordBattleResult(const BattleResult& b) override {
        append("battle #" + std::to_string(b.battleId) + " " + b.territoryId + (b.won ? " won" : " lost") +
               " roster " + std::to_string(b.rosterSize));
        return true;
    }

    // The forge and smithing ask before making anything: craftDailyCap pieces
    // a local day, counted across the whole account.
    bool requestCraft(int itemCount) override {
        std::lock_guard<std::mutex> g(m_);
        long long day = localDayLocked();
        if (day != craftDay_) { craftDay_ = day; craftedToday_ = 0; }
        if (craftedToday_ + itemCount > config_.craftDailyCap) { appendLocked("craft refused: cap " + std::to_string(config_.craftDailyCap)); return false; }
        craftedToday_ += itemCount;
        return true;
    }
    int craftedToday() { std::lock_guard<std::mutex> g(m_); return localDayLocked() == craftDay_ ? craftedToday_ : 0; }
    // Debug: today's count set directly (to try the cap without forging fifty pieces).
    void debugSetCrafted(int n) { std::lock_guard<std::mutex> g(m_); craftDay_ = localDayLocked(); craftedToday_ = std::max(0, n); }

    // The open market's rule: listingsPerHour in any rolling hour. (No market
    // offline: this is here so the rule is written and tested.)
    bool requestMarketListing() override {
        std::lock_guard<std::mutex> g(m_);
        long long now = nowLocked();
        while (!listings_.empty() && now - listings_.front() >= 3600) listings_.pop_front();
        if ((int) listings_.size() >= config_.listingsPerHour) { appendLocked("listing refused"); return false; }
        listings_.push_back(now);
        appendLocked("listing");
        return true;
    }

    long long nowSeconds() override { std::lock_guard<std::mutex> g(m_); return nowLocked(); }
    const GameConfig& config() override { return config_; }
    GameConfig& editConfig() { return config_; }

    // Debug: move the clock on (the debug panel's fast-forward). Saved, so a
    // timer that's been skipped stays skipped after a reload.
    void debugAdvance(long long seconds) {
        std::lock_guard<std::mutex> g(m_);
        offset_ += std::max(0LL, seconds);
        appendLocked("clock +" + std::to_string(seconds) + "s");
    }
    long long debugOffset() { std::lock_guard<std::mutex> g(m_); return offset_; }
    // Tests set the wall clock itself.
    std::function<long long()> wallClock = [] { return (long long) time(nullptr); };

    long long auditCount() { std::lock_guard<std::mutex> g(m_); return seq_; }
    std::vector<Entry> recent(size_t n) {
        std::lock_guard<std::mutex> g(m_);
        n = std::min(n, audit_.size());
        return {audit_.end() - (long) n, audit_.end()};
    }
    // Purchases in the last minute past purchaseFlagPerMinute are logged,
    // never refused (section 9).
    int purchaseFlags() { std::lock_guard<std::mutex> g(m_); return flags_; }

    // Saved as one field with no '|': offset;craftDay;crafted;seq;flags;entries
    // where entries are seq,when,what joined by '^' (what has '^' and '|' and ';' removed).
    std::string serialize() {
        std::lock_guard<std::mutex> g(m_);
        std::ostringstream s;
        s << offset_ << ";" << craftDay_ << ";" << craftedToday_ << ";" << seq_ << ";" << flags_ << ";";
        bool first = true;
        for (const auto& e : audit_) { s << (first ? "" : "^") << e.seq << "," << e.when << "," << e.what; first = false; }
        return s.str();
    }
    void deserialize(const std::string& text) {
        std::lock_guard<std::mutex> g(m_);
        reset();
        std::vector<std::string> f;
        std::string part;
        std::istringstream in(text);
        for (int i = 0; i < 5 && std::getline(in, part, ';'); ++i) f.push_back(part);
        std::string rest;
        std::getline(in, rest, '\0');
        auto num = [&](size_t i) -> long long { try { return i < f.size() ? std::stoll(f[i]) : 0; } catch (...) { return 0; } };
        offset_ = std::max(0LL, num(0)); craftDay_ = num(1); craftedToday_ = (int) num(2); seq_ = num(3); flags_ = (int) num(4);
        std::istringstream es(rest);
        while (std::getline(es, part, '^')) {
            size_t a = part.find(','), b = a == std::string::npos ? a : part.find(',', a + 1);
            if (b == std::string::npos) continue;
            try { audit_.push_back({std::stoll(part.substr(0, a)), std::stoll(part.substr(a + 1, b - a - 1)), part.substr(b + 1)}); }
            catch (...) {}
        }
        while (audit_.size() > kKeep) audit_.pop_front();
    }
    // A new game: nothing granted yet, the clock back to the device's.
    void reset() { offset_ = 0; craftDay_ = -1; craftedToday_ = 0; seq_ = 0; flags_ = 0; audit_.clear(); listings_.clear(); purchases_.clear(); }

private:
    std::mutex m_;
    GameConfig config_;
    long long offset_ = 0;
    long long craftDay_ = -1; int craftedToday_ = 0;
    long long seq_ = 0;
    int flags_ = 0;
    std::deque<Entry> audit_;
    std::deque<long long> listings_, purchases_;

    long long nowLocked() { return wallClock() + offset_; }
    long long localDayLocked() {
        time_t now = (time_t) nowLocked();
        struct tm lt {};
#ifdef _WIN32   // the unit tests' host build (tools/tests/host.sh)
        localtime_s(&lt, &now);
        return ((long long) _mkgmtime(&lt)) / 86400;
#else
        localtime_r(&now, &lt);
        return ((long long) now + lt.tm_gmtoff) / 86400;
#endif
    }
    bool deny(const char* why, const std::string& reason) { append(std::string("DENIED ") + why + " (" + reason + ")"); return false; }
    void append(const std::string& what) { std::lock_guard<std::mutex> g(m_); appendLocked(what); }
    void appendLocked(std::string what) {
        what.erase(std::remove_if(what.begin(), what.end(), [](char c) { return c == '|' || c == ';' || c == '^' || c == '\n'; }), what.end());
        audit_.push_back({++seq_, nowLocked(), what});
        while (audit_.size() > kKeep) audit_.pop_front();
        if (log) log("AUTH: #" + std::to_string(seq_) + " " + what);
    }
    void countPurchase() {
        std::lock_guard<std::mutex> g(m_);
        long long now = nowLocked();
        purchases_.push_back(now);
        while (!purchases_.empty() && now - purchases_.front() >= 60) purchases_.pop_front();
        if ((int) purchases_.size() > config_.purchaseFlagPerMinute) { flags_++; appendLocked("FLAG purchase rate " + std::to_string(purchases_.size()) + "/min"); }
    }
};

// The one authority the game asks. Offline it's this LocalAuthority.
inline LocalAuthority& localAuthority() { static LocalAuthority a; return a; }
inline Authority& authority() { return localAuthority(); }

#endif
