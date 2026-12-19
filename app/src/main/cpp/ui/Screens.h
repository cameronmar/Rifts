#pragma once
// Every screen of the in-engine UI, made by name. Each lives in ui/screens/<Name>.cpp and ports the Kotlin
// screen of the same name (app/src/main/java/com/example/rifts/), calling the Renderer as its JNI calls do.
#include "Shell.h"

namespace ui {

// The start of the game (start_screen.xml, MainActivity.setupStartFlow)
std::unique_ptr<Screen> makeTitle();
std::unique_ptr<Screen> makeSlotPicker(bool newGame);   // PLAY / CONTINUE's slot lists
std::unique_ptr<Screen> makeTestModes();                // TestModesScreen.kt
std::unique_ptr<Screen> makeCreator();                  // CharacterCreator.kt

// Over the game
std::unique_ptr<Screen> makePause();                    // pause_ui.xml + LionMenu.kt
std::unique_ptr<Screen> makeControls();                 // the PC's keys and pad, to look up
std::unique_ptr<Screen> makeSettings();                 // SettingsScreen.kt
std::unique_ptr<Screen> makeDeath();                    // death_ui.xml
std::unique_ptr<Screen> makeFightingStyle();            // MainActivity.showFightingStyle
std::unique_ptr<Screen> makeInventory();                // InventoryScreen.kt
std::unique_ptr<Screen> makeCharacter();                // CharacterScreen.kt
// view: 0 titles, 1 all skills (the ring), 2 the list; tree: a tree to open close up in all skills ("Fire", "Smithing"...)
std::unique_ptr<Screen> makeSkills(int view = 0, const std::string& tree = "");                   // skill categories + SkillWebView + TitleTreeView + tree view
std::unique_ptr<Screen> makeJournal();                  // QuestJournalScreen.kt
std::unique_ptr<Screen> makeMap();                      // MiniMapView.kt, full screen
std::unique_ptr<Screen> makeMapAt(float x, float z);    // the same, opened close in on a spot (the journal's SHOW ON THE MAP)
void drawMiniMap(Ui& ui, Shell& sh, Rect frame);        // MiniMapView.kt, docked (the HUD's)
// A picture turned deg degrees clockwise about its centre, size px across (Map.cpp).
void rotatedSprite(Ui& ui, const Texture& t, float cx, float cy, float size, float deg, Color tint);
std::unique_ptr<Screen> makeLoot();                     // LootWindow.kt
std::unique_ptr<Screen> makeEnemyCards(int level, int enemyClass);   // EnemyCardsScreen.kt
std::unique_ptr<Screen> makeBrew();
std::unique_ptr<Screen> makeCauldron();                  // Gran's cauldron (Renderer::cauldronRows)                      // brewing at the Den's pot (Renderer::brewRows)
std::unique_ptr<Screen> makeGemShop();                   // the gem shop, offline placeholder (Renderer::gemShopRows)
std::unique_ptr<Screen> makeShop(int kind);             // MainActivity.showShop (shop_ui.xml)

// The smithy and the forge
std::unique_ptr<Screen> makeSmithy();                   // SmithyScreen.kt
std::unique_ptr<Screen> makeForge();                    // ForgeScreen.kt + ForgeAnvilView.kt
std::unique_ptr<Screen> makeRankUp();                   // RankUpScreen.kt
std::unique_ptr<Screen> makeCounter();                  // CounterScreen.kt

// The town and the headquarters
std::unique_ptr<Screen> makeBuilding(int plot);         // BuildingScreen.kt (a town plot or building)
std::unique_ptr<Screen> makeHq();                       // HoloTable.kt + fortress_hq_ui.xml
std::unique_ptr<Screen> makeTerritory();                // TerritoryMapScreen.kt
std::unique_ptr<Screen> makeResearch();                 // ResearchScreen.kt
std::unique_ptr<Screen> makeBoard();                    // BoardScreen.kt
std::unique_ptr<Screen> makeDungeons(bool rift);        // DungeonScreen.kt
std::unique_ptr<Screen> makeStageResult(const std::string& line);   // its result card (null for "")

// A placeholder for a screen not built yet: says so, and closes.
std::unique_ptr<Screen> makeNotYet(const std::string& what);

}  // namespace ui
