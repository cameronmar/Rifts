#include "SmithingSystem.h"
#include "Character.h"

std::shared_ptr<Item> SmithingSystem::createGear(std::string name, Slot slot, MetalType metal, int stoneCount, ManaStoneRank stoneRank, WeaponType weaponType) {
    MetalProperties props = Materials::getProperties(metal);

    EquipmentRank initialRank = EquipmentRank::STANDARD;
    if (metal == MetalType::ADAMANTIUM || stoneCount >= 10) initialRank = EquipmentRank::UNIQUE;
    else if (metal == MetalType::TITANIUM || stoneCount >= 5) initialRank = EquipmentRank::SPECIAL_HIGH;

    auto item = std::make_shared<Item>(name, slot, initialRank);
    item->setWeaponType(weaponType);
    auto& s = item->getStats();

    float stoneBonus = 1.0f + ((int)stoneRank * 0.5f) * stoneCount;
    s.defense = props.baseDefense * stoneBonus;
    s.rawDamage = props.baseDamage * stoneBonus;
    s.uniqueness = props.uniquenessBonus;
    // durability/maxDurability keep ItemStats' 100/100 default - freshly
    // forged gear starts undamaged.

    aout << "SMITHING: Created " << name << " from " << props.name << std::endl;
    return item;
}

bool SmithingSystem::improveGear(std::shared_ptr<Item> item, int componentCount, ManaStoneRank stoneRank) {
    if (!item) return false;

    float boost = 1.0f + ((int)stoneRank * 0.5f);
    item->getStats().defense += 5.0f * boost;
    item->getStats().rawDamage += 10.0f * boost;
    item->getStats().uniqueness = std::min(1.0f, item->getStats().uniqueness + 0.05f);
    // Upgrading reinforces the piece: raises its durability ceiling and
    // fully restores it to that new max (there's no separate repair action
    // yet, so this is the only thing that currently heals durability).
    item->getStats().maxDurability += 10.0f * boost;
    item->getStats().durability = item->getStats().maxDurability;

    if (item->getStats().uniqueness >= 0.8f && item->getRank() < EquipmentRank::LEGENDARY_2) {
        item->setRank((EquipmentRank)((int)item->getRank() + 1));
        aout << "SMITHING SUCCESS: " << item->getName() << " ranked up to Tier " << (int)item->getRank() << "!" << std::endl;
    }

    return true;
}

void SmithingSystem::rerollAttributes(Character& character, std::shared_ptr<Item> item, ManaStoneRank stoneRank) {
    if (!item) return;

    item->getMagicAttributes().clear();
    bool forceLegendary = false;
    if (stoneRank == ManaStoneRank::LEGENDARY) {
        if (character.getRerollMisses() >= 5) {
            forceLegendary = true;
            character.resetRerollMisses();
        } else {
            if ((float)rand()/RAND_MAX < 0.1f) character.resetRerollMisses();
            else character.recordRerollMiss();
        }
    }

    std::string rankPrefix = (stoneRank == ManaStoneRank::LEGENDARY) ? "Legendary " : "Common ";
    if (forceLegendary) rankPrefix = "GUARANTEED Legendary ";

    for (int i = 0; i < 3; ++i) {
        item->addMagicAttribute(rankPrefix + "Trait " + std::to_string(i));
    }
    aout << "SMITHING: Rerolled traits on " << item->getName() << ". Pity status: " << character.getRerollMisses() << "/5" << std::endl;
}

bool SmithingSystem::socketStone(std::shared_ptr<Item> item, int socketIndex, ManaStoneRank stoneRank) {
    if (!item || socketIndex >= item->getSockets().size()) return false;
    std::string stoneName = (stoneRank == ManaStoneRank::LEGENDARY) ? "Legendary Stone" : "Common Stone";
    item->getSockets()[socketIndex] = stoneName;
    return true;
}
