#include "EnemyCards.h"
#include <algorithm>
#include <cstring>
#include "AndroidOut.h"
#include "ThirdParty/json.hpp"

namespace {
    const char* kRaceKeys[EnemyCards::kRaceCount] = {"BEAST_MEN", "CAEL_HARAN", "HREN_DAR", "DEMON", "FALLEN", "ANGELIC",
                                                     "HUMAN", "LIZARD_MEN", "ORC", "FROST_TROLL", "BOG_LIZARD", "BOUDA", "KOBOLD", "WEREWOLF", "WOLF"};
    const char* kClassKeys[EnemyCards::kClassCount] = {"FOOT_SOLDIER", "ELITE", "CAPTAIN", "COMMANDER", "GENERAL"};
    const char* kElementKeys[] = {"FIRE", "WATER", "WIND", "EARTH", "LIGHTNING", "ICE", "METAL", "PLANT", "LIGHT", "BLAST", "LAVA", "SAND", "NONE"};
    const char* kElementNames[] = {"Fire", "Water", "Wind", "Earth", "Lightning", "Ice", "Metal", "Plant", "Light", "Blast", "Lava", "Sand", "Physical"};

    struct ClassCard {
        std::string name = "Foot Soldier";
        float health = 1.0f, damage = 1.0f, defense = 0.0f, xp = 1.0f, resistAll = 0.0f;
    };
    EnemyCards::Race races[EnemyCards::kRaceCount];
    ClassCard classes[EnemyCards::kClassCount];
    struct { float health = 0.1f, damage = 0.08f, defense = 0.05f, xp = 0.1f; } growth;

    Element elementOf(const std::string& key) {
        for (int k = 0; k <= (int) Element::NONE; k++) if (key == kElementKeys[k]) return (Element) k;
        return Element::NONE;
    }
}

void EnemyCards::load(const std::string& json) {
    auto doc = nlohmann::json::parse(json, nullptr, false);
    if (doc.is_discarded()) {
        aout << "EnemyCards: enemies.json didn't parse" << std::endl;
        return;
    }
    auto g = doc.value("growth", nlohmann::json::object());
    growth.health = g.value("health", growth.health);
    growth.damage = g.value("damage", growth.damage);
    growth.defense = g.value("defense", growth.defense);
    growth.xp = g.value("xp", growth.xp);
    auto cs = doc.value("classes", nlohmann::json::object());
    for (int k = 0; k < kClassCount; k++) {
        if (!cs.contains(kClassKeys[k])) continue;
        const auto& c = cs[kClassKeys[k]];
        ClassCard& out = classes[k];
        out.name = c.value("name", out.name);
        out.health = c.value("health", out.health);
        out.damage = c.value("damage", out.damage);
        out.defense = c.value("defense", out.defense);
        out.xp = c.value("xp", out.xp);
        out.resistAll = c.value("resistAll", out.resistAll);
    }
    auto rs = doc.value("races", nlohmann::json::object());
    int loaded = 0;
    for (int k = 0; k < kRaceCount; k++) {
        if (!rs.contains(kRaceKeys[k])) continue;
        const auto& r = rs[kRaceKeys[k]];
        Race& out = races[k];
        out.name = r.value("name", out.name);
        out.blurb = r.value("blurb", out.blurb);
        out.health = r.value("health", out.health);
        out.damage = r.value("damage", out.damage);
        out.defense = r.value("defense", out.defense);
        out.xp = r.value("xp", out.xp);
        out.boss = r.value("boss", false);
        out.show = r.value("show", false);
        out.attack = elementOf(r.value("attack", std::string("NONE")));
        std::fill(std::begin(out.resist), std::end(out.resist), 0.0f);
        for (const auto& [element, amount] : r.value("resist", nlohmann::json::object()).items())
            out.resist[(int) elementOf(element)] = amount.get<float>();
        loaded++;
    }
    aout << "EnemyCards: " << loaded << " races" << std::endl;
}

const EnemyCards::Race& EnemyCards::race(MonsterRace r) { return races[(int) r]; }
const char* EnemyCards::className(MonsterClass c) { return classes[(int) c].name.c_str(); }
const char* EnemyCards::elementName(Element e) { return kElementNames[(int) e]; }

EnemyCards::Stats EnemyCards::stats(MonsterRace r, MonsterClass c, int level) {
    const Race& rc = races[(int) r];
    const ClassCard& cc = classes[(int) c];
    float past = (float) std::max(level - 1, 0);
    float hp = rc.boss ? rc.health : rc.health * cc.health;
    float dmg = rc.boss ? rc.damage : rc.damage * cc.damage;
    if (rc.boss || c >= MonsterClass::CAPTAIN) { hp *= EnemyCards::kBossHealth; dmg *= EnemyCards::kBossDamage; }
    float def = rc.boss ? rc.defense : rc.defense + cc.defense;
    return {hp * (1.0f + growth.health * past), EnemyCards::kHitHarder * dmg * (1.0f + growth.damage * past),
            def * (1.0f + growth.defense * past), rc.xp * cc.xp * (1.0f + growth.xp * past), cc.resistAll};
}
