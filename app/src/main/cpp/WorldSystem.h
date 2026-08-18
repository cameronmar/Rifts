#ifndef RIFTS_WORLDSYSTEM_H
#define RIFTS_WORLDSYSTEM_H

#include <string>
#include <vector>
#include <map>

enum class EnvironmentType {
    LUSH_PLAINS, GREEN_FOREST, GOLDEN_PLAINS, SANDY_DESERT,
    RED_MUD_CANYON, DESOLATE_DARK_LANDS, FIERY_CITADEL,
    FOREST_CITY, FROZEN_TUNDRA, BARBARIAN_CAMP, VIKING_TOWN, ETHEREAL_CITY
};

enum class SubMapType { CAVE, CELLAR, CRYPT, NONE };

struct NPC {
    enum class Role { SHOP, BLACKSMITH, HEALER, QUEST_GIVER };
    std::string name;
    Role role;
    std::string questId = "";
};

struct Prop {
    Vector3 pos;
    Vector3 scale;
};

struct Zone {
    std::string name;
    EnvironmentType env;
    std::vector<NPC> settlementNPCs;
    std::vector<Prop> props;
    float subMapChance = 0.2f;
    std::vector<SubMapType> possibleSubMaps;
    Vector3 groundColor;
};

class WorldSystem {
public:
    static Zone getZone(EnvironmentType type) {
        Zone z;
        z.env = type;
        switch (type) {
            case EnvironmentType::LUSH_PLAINS:
                z.name = "Lush Green Plains"; z.groundColor = {0.2f, 0.8f, 0.2f};
                z.settlementNPCs = { {"Elena", NPC::Role::SHOP}, {"Grog", NPC::Role::BLACKSMITH}, {"Aria", NPC::Role::QUEST_GIVER, "q_plains_01"} };
                z.props = { {{5,0,-5}, {1,3,1}}, {{-5,0,-8}, {1,2,1}}, {{8,0,0}, {1,4,1}} };
                z.possibleSubMaps = { SubMapType::CELLAR };
                break;
            case EnvironmentType::GREEN_FOREST:
                z.name = "Orc Forest"; z.groundColor = {0.15f, 0.45f, 0.15f};
                z.settlementNPCs = { {"Torv", NPC::Role::BLACKSMITH}, {"Sella", NPC::Role::HEALER} };
                z.props = { {{4,0,-4}, {1,3,1}}, {{-6,0,-6}, {1,2.5f,1}}, {{7,0,-9}, {1,3.5f,1}}, {{-3,0,-10}, {1,2,1}} };
                z.possibleSubMaps = { SubMapType::CAVE };
                break;
            case EnvironmentType::SANDY_DESERT:
                z.name = "Sandy Desert"; z.groundColor = {0.9f, 0.8f, 0.4f};
                z.settlementNPCs = { {"Zaid", NPC::Role::SHOP}, {"Kael", NPC::Role::HEALER}, {"Nura", NPC::Role::QUEST_GIVER, "q_desert_01"} };
                z.props = { {{6,0,-2}, {2,1,2}}, {{-4,0,-6}, {1,1,1}} };
                z.possibleSubMaps = { SubMapType::CAVE };
                break;
            case EnvironmentType::FIERY_CITADEL:
                z.name = "Fiery Mountain Citadel"; z.groundColor = {0.8f, 0.2f, 0.1f};
                z.settlementNPCs = { {"Ignis", NPC::Role::BLACKSMITH}, {"Bane", NPC::Role::QUEST_GIVER, "q_citadel_01"} };
                z.possibleSubMaps = { SubMapType::CRYPT };
                break;
            // ... other environments ...
            default: break;
        }
        return z;
    }
};

#endif //RIFTS_WORLDSYSTEM_H
