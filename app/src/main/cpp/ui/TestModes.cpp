// The test modes (MainActivity.testGroups, docs/TEST_MODES.md): a throwaway character with the story where
// the feature is played. Every mode the phone has, the ones that open a menu included.
#include "Shell.h"
#include "Screens.h"

#include "AndroidOut.h"
#include "Renderer.h"

namespace ui {

namespace {
void live(Shell& sh, const std::string& c) { aout << "TEST: live " << c << " -> " << sh.r.debugLive(c) << std::endl; }

// Points spread over the skill trees, committed, so the skills screen has something to show: the first skill of
// every other tree to 5 (opening the next), and Fire's offensive line two further.
void spreadSkills(Shell& sh) {
    const char* trees[] = {"Fire", "Water", "Wind", "Earth", "One-Handed", "Two-Handed", "Ranged", "Shield", "Smithing", "Mining", "Herbalism",
                           "Lock picking", "Sneak", "Cartographer", "Appraisal", "Athleticism", "Transfiguration", "Support",
                           "Summoning", "Enchanting", "Alteration"};
    int k = 0;
    for (const char* t : trees) {
        bool fire = std::string(t) == "Fire";
        if (k++ % 2 && !fire) continue;
        for (auto& line : sh.r.getTreeInfo(t)) {
            // name|level|cap|branch|tier|...
            size_t a = line.find('|');
            if (a == std::string::npos) continue;
            std::string name = line.substr(0, a);
            int f[4] = {0, 0, 0, 0};
            size_t p = a + 1;
            for (int i = 0; i < 4 && p != std::string::npos; i++) {
                f[i] = atoi(line.c_str() + p);
                p = line.find('|', p);
                if (p != std::string::npos) p++;
            }
            int branch = f[2], tier = f[3];
            int want = tier == 0 ? 5 : fire && branch == 0 && tier <= 2 ? 5 : 0;
            for (int i = 0; i < want; i++) sh.r.investSkillPoint(name);
        }
    }
    sh.r.commitPoints();
}
}

std::vector<TestGroup> testGroups() {
    auto mode = [](std::string name, std::string about) { TestMode m; m.name = std::move(name); m.about = std::move(about); return m; };
    std::vector<TestGroup> g;
    {
        TestGroup t{"Town", "Your settlement on the Horizon Steppe. Building is free and a build's hour takes six seconds.", {}};
        TestMode m = mode("Settlement: new", "Your town just founded, on the Hall square. Walk to a plot and build.");
        m.place = 1; m.x = -140; m.z = -17; m.town = 1; m.hint = "Walk to a plot marker and press E to build. Set builders at the Hall."; t.modes.push_back(m);
        m = mode("Settlement: built up", "A working town: Hall 2, houses, farms, mine, smithy, trader, Research Hall, 12 people.");
        m.place = 1; m.x = -140; m.z = -17; m.town = 2; m.hint = "Walk up to a building and press E."; t.modes.push_back(m);
        m = mode("Headquarters", "The holo table: war table, research, the board.");
        m.place = 1; m.x = -140; m.z = -17; m.town = 2; m.hint = "The HQ holo table."; m.then = [](Shell& sh) { sh.push(makeHq()); }; t.modes.push_back(m);
        m = mode("Territory", "The war map: scout, pledge, hire troops, take ground from the Broker and hold it.");
        m.place = 1; m.x = -140; m.z = -17; m.town = 2; m.hint = "The territory map."; m.then = [](Shell& sh) { sh.push(makeTerritory()); }; t.modes.push_back(m);
        m = mode("Research", "The Research Hall's studies (Forge, Casting, the network), with gold for wages.");
        m.place = 1; m.x = -140; m.z = -17; m.town = 2; m.hint = "The Research Hall."; m.then = [](Shell& sh) { sh.push(makeResearch()); }; t.modes.push_back(m);
        g.push_back(t);
    }
    {
        TestGroup t{"Crafting", "Every bar, coal, ore, mana stone grade, 20000 gold, and the Smithing tree's points.", {}};
        TestMode m = mode("Forge", "Straight into the smithy: smelt, trade at the counter, forge by hand or auto, rank a weapon up.");
        m.place = 1; m.x = -116; m.z = -16; m.town = 2; m.hint = "The smelter, the counter or the forge."; m.then = [](Shell& sh) { sh.push(makeSmithy()); }; t.modes.push_back(m);
        m = mode("Forge: master smith", "The smithy as a Legendary smith: every Smithing node at its cap, Strength and Dexterity +60, a level 5 forge.");
        m.place = 1; m.x = -116; m.z = -16; m.town = 2; m.hint = "A master's hands. The forge.";
        m.then = [](Shell& sh) { live(sh, "mastersmith"); sh.push(makeSmithy()); }; t.modes.push_back(m);
        m = mode("Legendaries", "Every legendary (one per weapon kind) in your pack, the sword's in hand, then waves to try them on.");
        m.hint = "Open the pack (I) to swap legendaries. Waves keep coming.";
        m.then = [](Shell& sh) { live(sh, "legend all"); live(sh, "legend"); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        m = mode("Legendary drop", "The next captain or greater drops a legendary: the first slaver camp is ahead.");
        m.place = 4; m.hint = "The slaver camp is ahead. Its leader drops a legendary."; m.then = [](Shell& sh) { live(sh, "legend drop"); }; t.modes.push_back(m);
        m = mode("Mining", "Beside an ore vein, with the pick."); m.place = 5; m.hint = "Press E at the vein."; t.modes.push_back(m);
        g.push_back(t);
    }
    {
        TestGroup t{"Battle", "Fights, from waves on the steppe to the endgame.", {}};
        TestMode m = mode("Dungeons", "Both dungeons open: fight stages, earn stars, open Hard. The board counts as you go.");
        m.hint = "Pick a dungeon and a stage."; m.then = [](Shell& sh) { sh.push(makeDungeons(false)); }; t.modes.push_back(m);
        m = mode("Rift runs", "Rift levels 1-10 open and 40 salvage: currents, the 5-minute clock, the Tear-Lord.");
        m.hint = "Pick a rift level and START.";
        m.then = [](Shell& sh) { live(sh, "rift open 10"); live(sh, "rift salvage 40"); sh.push(makeDungeons(true)); }; t.modes.push_back(m);
        m = mode("The Pens raid", "The Act 1 raid, started, with you at the Pens' gate.");
        m.skip = "a1_pens"; m.quest = "a1_pens"; m.place = 2; m.hint = "The raid on the Pens."; t.modes.push_back(m);
        m = mode("The arms wagons", "The Collar-Master's wagons (The Collar-Smith), started: a heavy boss, his thrown collar, then your verdict.");
        m.skip = "a1_smith"; m.quest = "a1_smith"; m.place = 0; m.hint = "Raid the arms wagons."; t.modes.push_back(m);
        m = mode("The camp raid", "The night the beasts break the camp: the cutscene, then the fight.");
        m.skip = "a1_raid"; m.place = 0; m.hint = "The raid on the Horizon Camp."; t.modes.push_back(m);
        m = mode("Slaver camps", "The four camps on the steppe are held. The first is just ahead.");
        m.place = 4; m.hint = "The slaver camp is ahead. Free the captives."; t.modes.push_back(m);
        m = mode("Band battle", "A territory battle with a full band of hired fighters (5 soldiers, 2 mages).");
        m.hint = "A band battle."; m.then = [](Shell& sh) { sh.r.requestTerritoryBattle(0, false, 0, 1, 0.0f, 5, 2); }; t.modes.push_back(m);
        m = mode("Horde", "Endless waves on the steppe, to test fights and frame rate.");
        m.hint = "The horde: waves keep coming."; m.then = [](Shell&) { Renderer::debugGauntlet(); }; t.modes.push_back(m);
        static const char* kUlt[4][2] = {{"fire", "Cataclysm charged and on its button, then waves. Each kill fills the ring again."},
                                         {"water", "Water's ultimate charged: a wave out and back."},
                                         {"wind", "Wind's ultimate charged: a cyclone that draws them in."},
                                         {"earth", "Earth's ultimate charged: the ground opens in rings."}};
        for (auto& u : kUlt) {
            std::string e = u[0];
            m = mode("Ultimates: " + e, u[1]);
            m.hint = "The ring is full: R casts the ultimate.";
            m.then = [e](Shell& sh) { live(sh, e + "spells"); live(sh, "ult"); Renderer::debugGauntlet(); };
            t.modes.push_back(m);
        }
        m = mode("Cinematic skills", "Every built cinematic skill learned, four slotted, then waves.");
        m.hint = "1-4 hold cinematic skills."; m.then = [](Shell& sh) { Renderer::debugCineSkills(); live(sh, "ult"); Renderer::debugGauntlet(); };
        t.modes.push_back(m);
        static const char* kMagic[4][2] = {{"fire", "Every fire spell with empty hands: Ember Spark on the attack, the other four on 1-4, then waves."},
                                           {"water", "Every water spell with empty hands: the hands give way and pour forward. Then waves."},
                                           {"wind", "Every wind spell with empty hands: quick, the body whipping round. Then waves."},
                                           {"earth", "Every earth spell with empty hands: low and heavy, with a stomp. Then waves."}};
        for (auto& mg : kMagic) {
            std::string e = mg[0];
            m = mode("Magic: " + e, mg[1]);
            m.hint = "Click to cast the basic spell, 1-4 for the others, R for the ultimate.";
            m.then = [e](Shell& sh) { live(sh, e + "spells"); Renderer::debugGauntlet(); };
            t.modes.push_back(m);
        }
        m = mode("Magic: staff", "Fire spells cast from a mage's staff; its ultimate hits everything round you. Then waves.");
        m.hint = "Click to cast, hold to charge. Let them close in, then R.";
        m.then = [](Shell& sh) { live(sh, "firespells"); Renderer::debugEquip("Mage Staff"); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        m = mode("Magic: quick attack", "A spell on the attack button, which empties your hands (a staff is the only weapon allowed), then waves.");
        m.hint = "Click to cast. Try to equip a sword."; m.then = [](Shell& sh) { live(sh, "quick Ember Spark"); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        m = mode("Magic: staff, collared", "Still collared, with a mage's staff and no magic yet: it stays on your back and you fight with your fists. Then waves.");
        m.skip = "a1_break"; m.hint = "The staff is on your back. Click to punch.";
        m.then = [](Shell&) { Renderer::debugEquip("Mage Staff"); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        m = mode("Sword: the starting blade", "The one-handed sword with no shield: click for cut, backhand, lunge and the flat slice through the middle, hold for the heavy. Then waves.");
        m.hint = "Click four times for the combo, hold for the heavy.";
        m.then = [](Shell&) { Renderer::debugEquip("Warden's Blade"); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        m = mode("Out of the dark", "Waves in the close third-person view: they come out of the dark off to one side. First person does the same.");
        m.hint = "Watch to either side. They come out of the dark."; m.then = [](Shell&) { Renderer::cameraView_.store(1); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        m = mode("Weapons and styles", "Every weapon kind in the pack, a greatsword in hand, then waves. Styles are in the pause menu.");
        m.hint = "Swap weapons in the pack (I); styles in the pause menu (Esc).";
        m.then = [](Shell&) { Renderer::debugEquip("Steel Greatsword"); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        g.push_back(t);
    }
    {
        TestGroup t{"Story", "Start the story at any chapter, everything before it done.", {}};
        auto story = [&](const char* n, const char* about, const char* skip) {
            TestMode m = mode(n, about); m.skip = skip; m.place = 0; t.modes.push_back(m);
        };
        story("Prologue: the very start", "Earth: the opening, its lessons and the controls appearing one by one, with no creator.", "");
        story("The Boundary Fence", "The wolves: the minor quest after the lessons, and the healing potions.", "p_wolves");
        story("The Proctor", "The first boss: the story goes on whether you win or lose.", "p_proctor");
        story("Six Rounds", "The silo gantry fight.", "p_six_rounds");
        story("Silo Seven", "The prologue's dungeon.", "p_silo_seven");
        story("Act 1: The Collar", "Waking in the cage on the steppe.", "a1_wake");
        story("The Deliberation", "The beasts' council after the raid.", "a1_deliberation");
        story("The Arms Tribute", "Haska's tribute at the arms wagons.", "a1_tribute");
        story("The Collar-Smith", "The Act 1 dungeon.", "a1_smith");
        story("Break Your Collar", "Ennis and the collar.", "a1_break");
        story("The Pens (offered)", "Mother Vell's raid, before you take it.", "a1_pens");
        TestMode m = mode("Act 1 done", "Free roam at the den with Act 1 finished, and a gift kit for the camp's people.");
        m.hint = "Act 1 done. Talk to anyone (E)."; m.then = [](Shell& sh) { live(sh, "giftkit"); }; t.modes.push_back(m);
        g.push_back(t);
    }
    {
        TestGroup t{"Display", "The menus and how they show: the skills screen's ring of trees, its close view, titles, the list, the HUD's boxes.", {}};
        TestMode m = mode("All skills: the ring", "Every skill tree a heading on a turning ring. Arrow keys, the wheel, a drag or the tabs turn it; click the front one.");
        m.hint = "The ring of skill trees. K opens it again."; m.then = [](Shell& sh) { sh.push(makeSkills(1)); }; t.modes.push_back(m);
        m = mode("All skills: well along", "The ring with points in half the trees: stars lit, bars part full, the next skill named on each heading.");
        m.hint = "Points in half the trees. K opens the skills again.";
        m.then = [](Shell& sh) { spreadSkills(sh); sh.push(makeSkills(1)); }; t.modes.push_back(m);
        m = mode("All skills: a tree close up", "Fire opened close up: its three lines, a skill chosen, what it gives and what comes next. Esc or BACK to the ring.");
        m.hint = "Fire, close up. Esc goes back to the ring.";
        m.then = [](Shell& sh) { spreadSkills(sh); sh.push(makeSkills(1, "Fire")); }; t.modes.push_back(m);
        m = mode("All skills: a craft close up", "Smithing at its cap, close up: a single line, every rank mastered, its perks.");
        m.place = 1; m.x = -116; m.z = -16; m.town = 2; m.hint = "Smithing, close up.";
        m.then = [](Shell& sh) { live(sh, "mastersmith"); sh.push(makeSkills(1, "Smithing")); }; t.modes.push_back(m);
        m = mode("Titles", "The title tree: choose a first skill, train its placeholders, grow branches.");
        m.hint = "The title tree."; m.then = [](Shell& sh) { sh.push(makeSkills(0)); }; t.modes.push_back(m);
        m = mode("Skill list", "The plain list of the skills outside the trees.");
        m.hint = "The skill list."; m.then = [](Shell& sh) { sh.push(makeSkills(2)); }; t.modes.push_back(m);
        m = mode("HUD boxes", "The HUD with its containers outlined, to check nothing overlaps (F4 turns them off and on).");
        m.hint = "F4 hides the outlines."; m.then = [](Shell& sh) { sh.hudBoxes = true; }; t.modes.push_back(m);
        g.push_back(t);
    }
    {
        TestGroup t{"World", "Getting around, and how it looks.", {}};
        TestMode m = mode("Free roam", "The steppe with Act 1 done, at the den."); m.hint = "Free roam."; t.modes.push_back(m);
        m = mode("First person", "The camera in your eyes (Camera view, not saved).");
        m.hint = "First person (V changes the view)."; m.then = [](Shell&) { Renderer::cameraView_.store(2); }; t.modes.push_back(m);
        m = mode("Close third person", "The over-the-shoulder camera (not saved).");
        m.hint = "Close third person (V changes the view)."; m.then = [](Shell&) { Renderer::cameraView_.store(1); }; t.modes.push_back(m);
        g.push_back(t);
    }
    return g;
}

}  // namespace ui
