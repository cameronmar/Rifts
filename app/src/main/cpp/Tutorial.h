#ifndef RIFTS_TUTORIAL_H
#define RIFTS_TUTORIAL_H

// The first fight's lessons, one at a time (docs/TUTORIAL.md; Cameron, 29 Nov 2026), and which of the
// HUD's controls have been introduced so far. Rules only: no drawing, no story, no JNI, so
// tools/tests/live_rules_test.cpp can play it.
//
// Each lesson waits for its action. One that isn't managed in a while moves on, so nobody is stuck.

#include <cstdint>

struct Tutorial {
    enum Step { OFF, ATTACK, PARRY, WAKE, MAGIC, DODGE, ROLL, FINISH };
    static constexpr int kLessons = 5;              // attack, parry, magic, dodge, roll

    Step step = OFF;
    int hits = 0;                                   // blows landed in the first lesson
    float t = 0.0f;                                 // seconds in this lesson
    float praise = 0.0f;                            // seconds left of "well done", before the next lesson's timer runs
    bool managed = true;                            // the last lesson was done, not moved on from
    bool skipped = false;                           // "skip the lessons" (the creator): only the magic's waking

    static constexpr int kHits = 3;
    static constexpr float kPraise = 1.1f;
    static constexpr float kHealthFloor = 0.35f;    // the player can't fall below this during the lessons
    static constexpr float kFoeFloor = 0.15f;       // nor the one they're learning on
    static constexpr float kParrySlow = 0.30f;      // the world's speed while a parry would land

    static float patience(Step s) {
        switch (s) {
            case ATTACK: return 60.0f;
            case PARRY: return 45.0f;
            case MAGIC: return 40.0f;
            case DODGE: case ROLL: return 30.0f;
            default: return 1e9f;                   // WAKE ends with its choice, FINISH with the fight
        }
    }

    // skip: the player chose to skip the lessons - the fight is a plain one, but the magic still
    // wakes in it (the element is chosen there), so it starts at WAKE (or is over, if it's awake).
    void begin(bool skip = false, bool awake = false) {
        *this = Tutorial();
        skipped = skip;
        step = !skip ? ATTACK : awake ? FINISH : WAKE;
    }
    void end() { *this = Tutorial(); }
    bool on() const { return step != OFF; }
    bool learning() const { return step > OFF && step < FINISH; }

    void advance(bool didIt, bool magicAwake) {
        managed = didIt;
        step = (Step) (step + 1);
        if (step == WAKE && magicAwake) step = MAGIC;   // a second try: it has already woken
        if (skipped && step > WAKE) step = FINISH;      // no lessons after the waking
        t = 0.0f;
        praise = step == WAKE ? 0.0f : kPraise;
    }

    // What the player did. True if it finished the lesson.
    bool landed(bool awake) { if (step != ATTACK || ++hits < kHits) return false; advance(true, awake); return true; }
    bool parried(bool awake) { return done(PARRY, awake); }
    bool cast(bool awake) { return done(MAGIC, awake); }
    bool dodged(bool awake) { return done(DODGE, awake); }
    bool rolled(bool awake) { return done(ROLL, awake); }
    bool woke() { return done(WAKE, true); }

    // Each frame of the fight. True if a lesson was moved on from.
    bool update(float dt, bool awake) {
        if (!on()) return false;
        if (praise > 0.0f) { praise -= dt; return false; }
        t += dt;
        if (t < patience(step)) return false;
        advance(false, awake);
        return true;
    }

    // 0..kLessons, for the lesson marks.
    int lessonsDone() const {
        switch (step) {
            case OFF: case ATTACK: return 0;
            case PARRY: return 1;
            case WAKE: case MAGIC: return 2;
            case DODGE: return 3;
            case ROLL: return 4;
            default: return 5;
        }
    }

private:
    bool done(Step s, bool awake) { if (step != s) return false; advance(true, awake); return true; }
};

// The HUD's controls and the menu's stations: shown once they've been introduced.
namespace HudUnlock {
    enum Bit : uint32_t {
        MAGIC = 1, DODGE = 2, ROLL = 4, TARGET = 8, QUESTS = 16, MENU = 32, ULTIMATE = 64,
        DUNGEONS = 128, FORGE = 256, SETTLEMENT = 512, COMMAND = 1024, HEAL = 2048, ALL = 4095
    };
    // Where the story has got to.
    struct Progress {
        bool earth = false;           // still on the silo line
        bool taught = false;          // the first fight is won
        bool wolvesGiven = false, wolvesDone = false, siloDone = false;
        bool raidDone = false, collarBroken = false, freePlay = false;
        Tutorial::Step step = Tutorial::OFF;
        bool awake = false, dodge = false, roll = false;   // already given, if the fight was left and tried again
    };
    inline uint32_t mask(const Progress& p) {
        uint32_t m = 0;
        const bool past = p.taught || !p.earth;
        if (past || p.awake || p.step >= Tutorial::MAGIC) m |= MAGIC;
        if (past || p.dodge || p.step >= Tutorial::DODGE) m |= DODGE;
        if (past || p.roll || p.step >= Tutorial::ROLL) m |= ROLL;
        if (past) m |= QUESTS;
        if (p.wolvesGiven || !p.earth) m |= TARGET | HEAL; // the first fight with several to choose from; Rewi's healing potions
        if (p.wolvesDone || !p.earth) m |= MENU;           // the first points to spend
        if (p.siloDone || !p.earth) m |= DUNGEONS;
        if (p.raidDone || p.collarBroken) m |= FORGE;      // the den and its smith
        if (p.collarBroken) m |= ULTIMATE | SETTLEMENT;
        if (p.freePlay) m |= COMMAND;
        return m;
    }
}

#endif // RIFTS_TUTORIAL_H
