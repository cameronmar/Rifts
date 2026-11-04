#ifndef RIFTS_CAMP_H
#define RIFTS_CAMP_H

#include <cstdio>
#include <string>
#include "GameEnums.h"
#include "Character.h"

// The camp: a sanctuary in the west clearing where the orders keep a
// quartermaster, a smith, a healer and an emissary from each order. No wave
// follows the player inside (enemies stop at its edge). People there react
// to the player's renown and to whether they are respected or feared, and
// the other orders' emissaries hand out errands that earn recognition.
// Names are placeholders until the story export (docs/story/).
namespace Camp {
    // Where the camp fire is: the story zone's hub (Settlement::ZoneWorld::hub),
    // set by the Renderer when the world changes. The wilds' west clearing by default.
    inline float gX = -25.0f, gZ = 10.0f;
    inline float x() { return gX; }
    inline float z() { return gZ; }
    inline void moveTo(float px, float pz) { gX = px; gZ = pz; }
    constexpr float kRadius = 8.0f;            // the sanctuary; enemies are held outside
    constexpr float kTalkRange = 2.4f;

    enum class Role { QUARTERMASTER, SMITH, HEALER, EMISSARY };
    struct Npc {
        const char* name;
        const char* title;
        Role role;
        Order order;          // the emissaries' order
        bool female;
        int head;             // models/heads.json index
        const char* gearSet;  // worn armour set (Renderer::gearSetOf names)
        float x, z;           // offset from the camp centre
    };
    inline const Npc kNpcs[] = {
        {"Maren",  "Quartermaster",     Role::QUARTERMASTER, Order::NONE,     true,  2, "vanguard",  2.5f, -3.0f},
        {"Hollis", "Smith",             Role::SMITH,         Order::NONE,     false, 3, "vanguard", -3.0f, -2.0f},
        {"Isolde", "Healer",            Role::HEALER,        Order::NONE,     true,  3, "sentinel", -3.5f,  2.5f},
        {"Corin",  "Sentinel emissary", Role::EMISSARY,      Order::SENTINEL, false, 1, "sentinel",  0.5f,  4.0f},
        {"Brenna", "Warden emissary",   Role::EMISSARY,      Order::WARDEN,   true,  1, "warden",    3.5f,  2.0f},
        {"Aldric", "Templar emissary",  Role::EMISSARY,      Order::TEMPLAR,  false, 2, "templar",   4.0f, -0.5f},
    };
    constexpr int kNpcCount = sizeof(kNpcs) / sizeof(kNpcs[0]);
    inline bool present(const Npc& n, Order playerOrder) {
        // Your own order's work comes from your quartermaster at the HQ.
        return n.role != Role::EMISSARY || n.order != playerOrder;
    }

    // Renown tiers.
    inline int renownTier(int renown) {
        return renown < 60 ? 0 : renown < 200 ? 1 : renown < 450 ? 2 : renown < 800 ? 3 : 4;
    }
    inline const char* renownName(int renown) {
        static const char* kNames[] = {"Unknown", "Noticed", "Known", "Renowned", "Legendary"};
        return kNames[renownTier(renown)];
    }
    // Standing with an order from its recognition.
    inline const char* standingName(int recognition) {
        return recognition <= 0 ? "Stranger" : recognition < 3 ? "Ally" : recognition < 6 ? "Friend" : "Honoured";
    }

    // How people carry themselves around the player: 0 wary (feared),
    // 1 plain, 2 warm (respected).
    inline int tone(const PersonalityStats& p) {
        if (p.fear > p.respect + 10) return 0;
        if (p.respect > p.fear + 10) return 2;
        return 1;
    }

    // The greeting: renown sets how well they know you, tone how they feel.
    inline std::string greeting(const Npc& n, Character& c) {
        int tier = renownTier(c.getRenown());
        int t = tone(c.getPersonality());
        const std::string who = c.getName().empty() ? std::string("traveller") : c.getName();
        const std::string rank = c.getOrderName() + " " + (tier >= 2 ? "of note" : "recruit");
        static const char* kLines[3][3] = {
            // unknown / noticed
            {"Another blade at the fire. Keep your hands where I can see them.",
             "New face. The camp is safe - mind you keep it that way.",
             "Welcome to the fire, friend. Rest a while."},
            // known / renowned
            {"%s. I heard what you did out there. ...What do you need?",
             "%s - the %s. What brings you to my corner?",
             "%s! Good to see you whole. Sit, sit - what do you need?"},
            // legendary
            {"%s. Take what you need. Please.",
             "%s, at our fire. We are honoured. How can I serve?",
             "%s - they sing of you at every fire. Anything you need, it's yours."},
        };
        int band = tier == 0 || tier == 1 ? 0 : tier < 4 ? 1 : 2;
        char buf[256];
        snprintf(buf, sizeof buf, kLines[band][t], band == 0 ? "" : who.c_str(), rank.c_str());
        std::string line = buf;
        switch (n.role) {
            case Role::QUARTERMASTER: line += " I keep the camp's stores."; break;
            case Role::SMITH:         line += " The forge is hot if you need it."; break;
            case Role::HEALER:        line += " Hurt? I can mend that."; break;
            case Role::EMISSARY: {
                int rec = c.getRecognition(n.order);
                line += std::string(" The ") + Character::getOrderName(n.order) + "s count you a " +
                        (rec <= 0 ? "stranger" : standingName(rec)) + ".";
                break;
            }
        }
        return line;
    }

    // Replies to the player's tone choices: kind (0) or hard (1) words.
    inline const char* reply(int choice, int toneAfter) {
        if (choice == 0) return toneAfter == 2 ? "Kind words. They're rare out here - thank you." : "...Well. Thank you.";
        return toneAfter == 0 ? "Easy. Easy - no one here wants trouble with you." : "Watch your tongue at this fire.";
    }
}

#endif //RIFTS_CAMP_H
