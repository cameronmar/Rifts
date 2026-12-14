#ifndef RIFTS_QUESTBOARD_H
#define RIFTS_QUESTBOARD_H

// The daily and weekly board (docs/DUNGEONS_AND_RAIDS.md, "Daily and weekly"):
// three tasks a day and three a week, drawn from what the character already
// does (a task kind joins the draw once they've done it at least once, so the
// board never asks for a spell before the collar's off). Each task pays when
// it's done; all three of a day open the day's chest, all three of a week the
// week's. The day's chest on consecutive days builds a streak that adds to its
// gold. Days turn at local midnight, weeks on Monday.
//
// What's done waits in `celebrations` for the HUD's banner (QuestRewards.kt).

#include <algorithm>
#include <ctime>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>
#include "Authority.h"

namespace Board {

    enum class Task { SLAY, LEADERS, WAVES, PARRIES, DODGES, SPELL_HITS, WARDS, STAGES, BOSSES, FORGE, ORE, COUNT };

    struct TaskType { Task kind; const char* daily; int dailyTarget; const char* weekly; int weeklyTarget; };
    inline const TaskType& type(Task t) {
        static const TaskType k[] = {
            {Task::SLAY,       "Defeat %d enemies",              40, "Defeat %d enemies",              300},
            {Task::LEADERS,    "Defeat %d captains or greater",   3, "Defeat %d captains or greater",   20},
            {Task::WAVES,      "Clear %d waves or pulls",          8, "Clear %d waves or pulls",          60},
            {Task::PARRIES,    "Parry %d blows",                  10, "Parry %d blows",                  80},
            {Task::DODGES,     "Dodge %d attacks",                15, "Dodge %d attacks",               100},
            {Task::SPELL_HITS, "Land %d spells",                  20, "Land %d spells",                 150},
            {Task::WARDS,      "Raise %d wards in a fight",        5, "Raise %d wards in a fight",        40},
            {Task::STAGES,     "Clear %d dungeon stages",          3, "Clear %d dungeon stages",          20},
            {Task::BOSSES,     "Defeat %d dungeon captain or boss",1, "Defeat %d dungeon captains or bosses", 6},
            {Task::FORGE,      "Forge %d pieces",                  3, "Forge %d pieces",                  20},
            {Task::ORE,        "Work %d ore veins",                4, "Work %d ore veins",                30},
        };
        return k[std::clamp((int) t, 0, (int) Task::COUNT - 1)];
    }
    // Asked for from the first day: the things every character does.
    constexpr unsigned kAlwaysSeen = (1u << (int) Task::SLAY) | (1u << (int) Task::WAVES) | (1u << (int) Task::STAGES);

    struct Slot { int task = 0; int progress = 0; int target = 0; bool done = false; };

    // A finished task or chest, for the banner. kind: 0 daily task, 1 the day's
    // chest, 2 weekly task, 3 the week's chest.
    struct Celebration { int kind; std::string title, rewards; };
    // The banner queue is filled on the render thread (fights) and the UI
    // thread (the forge), and drained on the UI thread.
    inline std::mutex& celebrationMutex() { static std::mutex m; return m; }

    // Seconds left in the local day, and in the week (it turns at Monday 00:00).
    inline long long secondsLeftToday() {
        time_t now = (time_t) authority().nowSeconds();
        struct tm lt {};
        localtime_r(&now, &lt);
        return 86400 - (lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec);
    }
    inline long long secondsLeftThisWeek() {
        time_t now = (time_t) authority().nowSeconds();
        struct tm lt {};
        localtime_r(&now, &lt);
        int daysAfter = (7 - ((lt.tm_wday + 6) % 7) - 1);   // whole days after today until Monday
        return secondsLeftToday() + 86400LL * daysAfter;
    }

    // Local calendar keys: days since 1970 in local time, and the Monday-based week.
    inline long long localDay(long long offsetDays = 0) {
        time_t now = (time_t) authority().nowSeconds();
        struct tm lt {};
        localtime_r(&now, &lt);
#ifdef _WIN32
        // Windows' struct tm has no tm_gmtoff: the zone's offset, and the hour of summer time when it's on.
        long zone = 0; _get_timezone(&zone);
        long long gmtOff = -(long long) zone + (lt.tm_isdst > 0 ? 3600 : 0);
#else
        long long gmtOff = lt.tm_gmtoff;
#endif
        return ((long long) now + gmtOff) / 86400 + offsetDays;
    }
    inline long long weekOf(long long day) { return (day + 3) / 7; }   // 1 Jan 1970 was a Thursday

    struct State {
        long long day = -1, week = -1;
        long long lastChestDay = -10;
        int streak = 0;
        unsigned seen = kAlwaysSeen;
        Slot daily[3], weekly[3];
        bool dailyChest = false, weeklyChest = false;
        std::vector<Celebration> celebrations;

        static void draw(Slot (&slots)[3], unsigned seen, long long seed, bool weeklyDraw) {
            std::vector<int> pool;
            for (int t = 0; t < (int) Task::COUNT; ++t) if (seen & (1u << t)) pool.push_back(t);
            unsigned long long x = (unsigned long long) seed * 6364136223846793005ULL + (weeklyDraw ? 1442695040888963407ULL : 3ULL);
            for (int i = 0; i < 3; ++i) {
                Slot s;
                if (!pool.empty()) {
                    x = x * 6364136223846793005ULL + 1442695040888963407ULL;
                    int k = (int) ((x >> 33) % pool.size());
                    s.task = pool[k];
                    pool.erase(pool.begin() + k);
                } else s.task = (int) Task::SLAY;
                const TaskType& tt = type((Task) s.task);
                s.target = weeklyDraw ? tt.weeklyTarget : tt.dailyTarget;
                slots[i] = s;
            }
        }

        // Turns the day and the week over if the calendar has moved on. True if anything changed.
        bool roll(long long today) {
            bool changed = false;
            if (today != day) {
                day = today; dailyChest = false; changed = true;
                draw(daily, seen, today, false);
            }
            long long w = weekOf(today);
            if (w != week) {
                week = w; weeklyChest = false; changed = true;
                draw(weekly, seen, w, true);
            }
            return changed;
        }

        static std::string text(const Slot& s, bool weeklySlot) {
            const TaskType& tt = type((Task) s.task);
            char buf[96];
            snprintf(buf, sizeof(buf), weeklySlot ? tt.weekly : tt.daily, s.target);
            return buf;
        }

        bool allDone(const Slot (&slots)[3]) const { for (auto& s : slots) if (!s.done) return false; return true; }

        std::string serialize() const {
            std::stringstream ss;
            ss << day << "," << week << "," << lastChestDay << "," << streak << "," << seen << "," << (dailyChest ? 1 : 0) << "," << (weeklyChest ? 1 : 0);
            for (const Slot (*slots)[3] : {&daily, &weekly}) {
                ss << ";";
                for (int i = 0; i < 3; ++i) {
                    const Slot& s = (*slots)[i];
                    ss << (i ? "/" : "") << s.task << ":" << s.progress << ":" << s.target << ":" << (s.done ? 1 : 0);
                }
            }
            return ss.str();
        }

        void load(const std::string& raw) {
            std::vector<std::string> parts;
            std::stringstream ss(raw);
            std::string p;
            while (std::getline(ss, p, ';')) parts.push_back(p);
            try {
                if (!parts.empty()) {
                    std::stringstream hs(parts[0]);
                    std::string v;
                    std::vector<long long> n;
                    while (std::getline(hs, v, ',')) n.push_back(std::stoll(v));
                    if (n.size() >= 7) {
                        day = n[0]; week = n[1]; lastChestDay = n[2]; streak = (int) n[3];
                        seen = (unsigned) n[4] | kAlwaysSeen; dailyChest = n[5] != 0; weeklyChest = n[6] != 0;
                    }
                }
                for (int g = 0; g < 2 && (size_t) (g + 1) < parts.size(); ++g) {
                    Slot (&slots)[3] = g == 0 ? daily : weekly;
                    std::stringstream gs(parts[g + 1]);
                    std::string one;
                    for (int i = 0; i < 3 && std::getline(gs, one, '/'); ++i) {
                        std::stringstream fs(one);
                        std::string f;
                        int vals[4] = {0, 0, 0, 0};
                        for (int k = 0; k < 4 && std::getline(fs, f, ':'); ++k) vals[k] = std::stoi(f);
                        slots[i].task = std::clamp(vals[0], 0, (int) Task::COUNT - 1);
                        slots[i].progress = std::max(0, vals[1]);
                        slots[i].target = std::max(1, vals[2]);
                        slots[i].done = vals[3] != 0;
                    }
                }
            } catch (...) { day = week = -1; }   // a bad line: a fresh board tomorrow, today
        }
    };
}

#endif
