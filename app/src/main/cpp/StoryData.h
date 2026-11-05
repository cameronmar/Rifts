#ifndef RIFTS_STORYDATA_H
#define RIFTS_STORYDATA_H

// "Free Ground" content from Story Bible v2: The Collar - the prologue and Act 1.
// Pure data: edit text here; QuestManager and the Renderer do the rest.
//
// A zone: arrive (arrival beats) -> hub (quest givers ! / ?) -> the field
// (roaming packs) -> encounters (scripted fights, dungeons, raids) -> the
// last quest's ending moves you on. Scenes are quests with no objectives that
// start and finish by themselves.
//
// The opening scenes are the bible's text. Lines marked DRAFT are new, for
// the collar chain the bible only outlines.

#include <string>
#include <vector>
#include "Monster.h"
#include "QuestTracker.h"

enum class EncounterKind { FIGHT, DUNGEON, RAID };

struct EncounterWave {
    MonsterRace race;
    MonsterClass cls;
    std::string name;
    int count;
};

struct Encounter {
    std::string id, name;
    EncounterKind kind = EncounterKind::FIGHT;
    std::vector<EncounterWave> waves;  // fought in order; a raid's last wave is its boss
    bool unarmed = false;              // collared and weaponless (the camp raid)
    std::vector<StoryBeat> enter, cleared;
    std::vector<StoryBeat> phase2, phase3; // raids: at 66% and 33% boss health
    std::vector<EncounterWave> phaseAdds;  // raids: adds that join at each phase
    bool placed = false;               // a fight at a spot (a beacon there), not where you stand
    float atX = 0.0f, atZ = 0.0f;
};

struct StoryZone {
    std::string act, name, hub;
    int minLevel, maxLevel;
    std::vector<std::string> npcs;     // who stands in the hub
    std::vector<EncounterWave> field;  // roaming packs
    std::vector<Encounter> encounters;
    std::vector<StoryBeat> arrival;    // first visit only
};

namespace story {
using B = StoryBeat;

inline B say(const std::string& who, const std::string& line) { B b; b.speaker = who; b.line = line; return b; }
inline B tell(const std::string& line) { return say("", line); }
inline B sayIf(const std::string& flag, const std::string& who, const std::string& line) { B b = say(who, line); b.ifFlag = flag; return b; }
inline B sayUnless(const std::string& flag, const std::string& who, const std::string& line) { B b = say(who, line); b.unlessFlag = flag; return b; }
inline B ask(const std::string& who, const std::string& line, std::vector<StoryChoice> choices) { B b = say(who, line); b.choices = std::move(choices); return b; }
inline StoryChoice pick(const std::string& label, ChoiceTone tone, std::vector<std::string> flags, std::vector<B> reply) {
    StoryChoice c; c.label = label; c.tone = tone; c.setFlags = std::move(flags); c.reply = std::move(reply); return c;
}

inline QuestObjective killNamed(const std::string& name, int n) { QuestObjective o{ObjectiveType::KILL_NAMED, name}; o.required = n; o.label = "Defeat " + name; return o; }
inline QuestObjective killRace(MonsterRace r, int n, const std::string& label) { QuestObjective o{ObjectiveType::KILL_RACE, ""}; o.value = (int)r; o.required = n; o.label = label; return o; }
inline QuestObjective talkTo(const std::string& npc, std::vector<B> beats) { QuestObjective o{ObjectiveType::TALK_TO, npc}; o.label = "Talk to " + npc; o.talkBeats = std::move(beats); return o; }
inline QuestObjective clear(const std::string& id, const std::string& label) { QuestObjective o{ObjectiveType::CLEAR_ENCOUNTER, id}; o.label = label; return o; }

inline Quest quest(int zone, const std::string& id, const std::string& title, QuestType type, const std::string& giver,
                   const std::string& prereq, std::vector<QuestObjective> objectives, int xp, int gold) {
    Quest q; q.zone = zone; q.id = id; q.title = title; q.type = type; q.giver = giver; q.prereq = prereq;
    q.objectives = std::move(objectives); q.rewardXP = xp; q.rewardGold = gold;
    return q;
}
// A scene or scripted step that starts by itself when its prereq is done.
inline Quest scene(int zone, const std::string& id, const std::string& title, const std::string& prereq,
                   std::vector<QuestObjective> objectives = {}) {
    Quest q = quest(zone, id, title, QuestType::MAIN, "", prereq, std::move(objectives), 0, 0);
    q.autoStart = true; q.autoComplete = true;
    return q;
}
} // namespace story

class StoryData {
public:
    static constexpr int kSiloLine = 0;
    static constexpr int kSteppe = 1;

    static const StoryZone* zone(int i) {
        const auto& z = zones();
        return i >= 0 && i < (int)z.size() ? &z[i] : nullptr;
    }

    static const Encounter* encounter(int zoneIndex, const std::string& id) {
        if (const StoryZone* z = zone(zoneIndex))
            for (const auto& e : z->encounters) if (e.id == id) return &e;
        return nullptr;
    }

    // Scripted fights that happen at a place (a beacon leads you there).
    static std::vector<StoryZone> placeFights(std::vector<StoryZone> z) {
        for (auto& e : z[kSiloLine].encounters)
            if (e.id == "gantry") { e.placed = true; e.atX = 8.0f; e.atZ = -9.0f; }   // in front of the silo row
        return z;
    }

    static const std::vector<StoryZone>& zones() {
        using namespace story;
        using R = MonsterRace;
        using C = MonsterClass;
        static const std::vector<StoryZone> z = placeFights({
            // 0 - Prologue: The Long Paddock ----------------------------------------------
            { "Prologue", "Canterbury Silo Line", "The Levy Post", 1, 3,
              { "Sgt. Rewi", "Pvt. Hale", "Sister Mary" },
              { {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Grain-Thief", 2}, {R::LIZARD_MEN, C::FOOT_SOLDIER, "Lizardman Raider", 1} },
              {
                { "gantry", "The Silo Gantry", EncounterKind::FIGHT,
                  { {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Grain-Thief", 3}, {R::ORC, C::FOOT_SOLDIER, "Tusked Raider", 2} },
                  false,
                  { tell("Ropes drop from the tear. Kobolds swarm the silo ladders with hooks and nets, and bigger shapes with tusks come down behind them."),
                    tell("Hale fires first. Ordinary rounds spark off scale."),
                    say("Sgt. Rewi", "Good rounds, Farmer. Pick your shot.") },
                  { tell("The last of them goes off the gantry rail.") } },
                { "silo_seven", "Silo Seven", EncounterKind::DUNGEON,
                  { {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Grain-Thief", 3}, {R::LIZARD_MEN, C::CAPTAIN, "Red-Crest Lieutenant", 1} },
                  false,
                  { tell("Inside silo seven, grain hisses down the chute in a gold sheet."),
                    tell("A lizardman with a crest of red spines is dragging the main chute open.") },
                  { tell("You fire. Green light flares under its scales, and it folds over the rail."),
                    tell("Five.") } },
              },
              { tell("The header's still running at midnight."),
                tell("You can hear it from the silo line, a mile off across the stubble. The Petersens are racing the weather on their last forty acres."),
                tell("Harvest week on the plains means nobody sleeps. Not the farmers, not the truckies, and not the levy."),
                say("Sgt. Rewi", "Farmer. What's that noise?"),
                say("You", "Petersens' header, Sarge. Reel bearing's on its way out."),
                say("Sgt. Rewi", "See? Useful."),
                say("Pvt. Hale", "I could've told him it was a bearing."),
                say("Sgt. Rewi", "You grew up above a laundromat."),
                say("Pvt. Hale", "Next to a farm."),
                say("Sgt. Rewi", "Across the road from a farm supply store."),
                say("Pvt. Hale", "Which is basically a farm.") } },

            // 1 - Act 1: The Collar --------------------------------------------------------
            { "Act 1: The Collar", "The Horizon Steppe", "The Den", 3, 10,
              { "Haska", "Mother Vell", "Ennis Marlow", "Ardan", "Sister Mary", "The Collar-Smith" },
              { {R::WEREWOLF, C::FOOT_SOLDIER, "Werewolf Raider", 1}, {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Packrunner", 2} },
              {
                { "camp_raid", "The Raid", EncounterKind::FIGHT,
                  { {R::BOUDA, C::FOOT_SOLDIER, "Bouda Guard", 2} },
                  true,
                  { tell("The bear reaches your cage and pulls the door off like a lid. You're out."),
                    tell("A bouda comes at you out of the smoke, chains swinging, and you have nothing but your hands and a collar that drinks whatever your hands try to do.") },
                  { tell("When it's down, Mary's at the gap in the wall, helping an old woman over the rubble. She waves you on.") } },
                { "arms_wagons", "The Arms Wagons", EncounterKind::DUNGEON,
                  { {R::KOBOLD, C::FOOT_SOLDIER, "Wagon Hand", 3}, {R::WEREWOLF, C::FOOT_SOLDIER, "Wagon Guard", 2},
                    {R::ORC, C::ELITE, "The Collar-Master", 1} },
                  false,
                  { tell("The tribute wagons stand in a ring for the night, tarps lashed down tight."), // DRAFT
                    say("Haska", "Whatever they're guarding that hard, I want to see it.") },          // DRAFT
                  { tell("The Collar-Master goes down among the crates."),                             // DRAFT
                    tell("Chained to the last wagon is an Ironblood smith, iron bands clamped round both his arms.") } }, // DRAFT
                { "the_pens", "The Pens", EncounterKind::RAID,
                  { {R::BOUDA, C::FOOT_SOLDIER, "Pen Guard", 2}, {R::WEREWOLF, C::CAPTAIN, "Skarn Grey-Hide", 1} },
                  false,
                  { tell("The resistance hits the camp at moonrise. Every cage in the pens is full."),     // DRAFT
                    say("Skarn Grey-Hide", "The Earthborn came back. Good. I like it when they come back.") }, // DRAFT
                  { tell("Skarn Grey-Hide goes down in the mud of the pens. The cages open, one by one.") }, // DRAFT
                  { say("Skarn Grey-Hide", "Pack! To me!"), tell("Werewolves pour over the palisade.") },  // DRAFT
                  { tell("Skarn tears off his grey mantle. He isn't calling the pack any more.") },       // DRAFT
                  { {R::WEREWOLF, C::FOOT_SOLDIER, "Werewolf Raider", 1} } },
              },
              {} },
        });
        return z;
    }

    static const std::vector<Quest>& quests() {
        using namespace story;
        using R = MonsterRace;
        static const std::vector<Quest> q = [] {
            std::vector<Quest> v;
            const int P = kSiloLine, A = kSteppe;

            // --- Prologue ---------------------------------------------------------------
            Quest harvest = quest(P, "p_harvest", "Harvest Week", QuestType::MAIN, "Sgt. Rewi", "",
                { talkTo("Sister Mary", {
                    tell("At the end of the row, the lamp is on over the door of the Vigil depot."),
                    tell("Sister Mary stands under it with her ledger, waiting on a grain train that's running late."),
                    say("Pvt. Hale", "Goodnight, Sister."),
                    say("Sister Mary", "Goodnight, Corin.") }) }, 40, 5);
            harvest.offer = { say("Sgt. Rewi", "Walk the line to the depot. Make sure the Sister's train isn't sitting out there in the dark.") };
            harvest.waitingLine = "The depot, Farmer. End of the row.";
            harvest.complete = {
                tell("You carry a levy-issue carbine older than you are. In the pouch on your hip sit six rounds with charged-jade cores."),
                tell("They're the only bullets in the city that can kill what comes through a rift. Nothing's ever come through here."),
                tell("The header stops."),
                tell("Out at the Petersens' place, the dogs start up. All of them at once."),
                tell("Your ears pop. Grain dust lifts off the silo roofs and streams sideways, toward a point above silo seven where there's nothing at all."),
                tell("Then there's something. A line of light draws itself down the sky, thin as fencing wire."),
                tell("Something steps through onto the lip of the tear, tall and scaled, and tastes the air. From the other side, a great many voices answer."),
                say("Pvt. Hale", "They're here for the wheat."),
                say("Sgt. Rewi", "Then they can't have it. Hale, Farmer, on me. Sister, get inside and bar the door."),
                say("Sister Mary", "Yes, Sergeant."),
                say("Sgt. Rewi", "To the silos. Move!") };   // DRAFT: the fight is at the silo row
            v.push_back(harvest);

            Quest rounds = scene(P, "p_six_rounds", "Six Rounds", "p_harvest", { clear("gantry", "Hold the silo gantry") });
            rounds.complete = {
                tell("A man in an oilskin coat walks out of the dark with two short knives, and the orc in front of Rewi drops before you see him move."),
                say("Hermes", "Evening. Wardens. Well, a Warden. Call me Hermes. Please don't salute."),
                tell("Then he's gone, up the side of silo seven.") };
            rounds.rewardXP = 60;
            v.push_back(rounds);

            Quest silo = quest(P, "p_silo_seven", "Silo Seven", QuestType::DUNGEON, "Sgt. Rewi", "p_six_rounds",
                { clear("silo_seven", "Clear Silo Seven") }, 120, 15);
            silo.offer = { say("Sgt. Rewi", "The main chute in seven's open. Something's working the gantry in there. Shut it down.") };
            silo.waitingLine = "Seven, Farmer. Before we lose the lot.";
            silo.autoComplete = true;
            v.push_back(silo);

            Quest left = scene(P, "p_left", "Nobody Gets Left", "p_silo_seven", {
                talkTo("Sister Mary", {
                    tell("You run the line to the depot for more rounds. A lizardman lies dead across the doorway with its own blade in its chest."),
                    tell("Inside, Sister Mary is on her knees, gathering spilled papers."),
                    say("You", "Are you hurt?"),
                    say("Sister Mary", "No. Mind the door."),
                    tell("You don't think about it until much later.") }) });
            left.offer = { say("Sgt. Rewi", "Farmer! Rounds from the depot, now!") };
            left.complete = {
                tell("On the silo roof, light crawls along the edge of the tear like a lit fuse. Hermes has done something to it."),
                tell("It starts to close, and as it closes, it pulls. It's the whole world leaning one way: grain, nets, kobolds, the gantry rail."),
                tell("Your boots slide."),
                say("Sgt. Rewi", "Hold on to each other! Nobody gets left over there!"),
                tell("Hale grabs your jacket. You grab Rewi's arm. The depot door tears off its hinges, and something small and dark in a nun's habit goes past you into the light."),
                tell("Below, at the rail, Hermes looks up. For the first time tonight he isn't smiling."),
                say("Hermes", "Keep your heads down! I'll come and find you!"),
                tell("The night folds shut.") };
            left.rewardXP = 80;
            left.travelToZone = A;
            v.push_back(left);

            // --- Act 1: The Collar -----------------------------------------------------
            Quest wake = scene(A, "a1_wake", "The Collar", "p_left");
            wake.offer = {
                tell("It's the cold that wakes you. Iron, at your throat."),
                tell("A band of dark metal sits snug around your neck. No clasp. No hinge. A single raised rune at the front hums when you swallow."),
                tell("You're in a cage of iron bars lashed to a wagon bed. Grass to the horizon, a bruise-coloured sky, two thin moons."),
                say("Pvt. Hale", "Morning. Good news. I found the wheat."),
                tell("He's in the next cage, propped against grain sacks stamped with the Canterbury co-op logo. He's wearing a collar too."),
                say("You", "Where's Rewi?"),
                say("Pvt. Hale", "Haven't seen him. Haven't seen anyone. Except the Sister."),
                tell("Mary sits very straight with her ledger in her lap. Her collar looks wrong on her, like a bridle on a church."),
                say("Ennis Marlow", "Don't pull at it. Twenty years. You stop noticing. Mostly. Ennis Marlow. Frostharbour, once."),
                say("You", "What is it?"),
                say("Ennis Marlow", "A promise. Theirs, not yours. Cast without leave and it bites."),
                say("You", "I can't cast."),
                say("Ennis Marlow", "Not yet."),
                tell("Your hands are warm. The rune at your throat hums, and the warmth drains out of your palms like water down a plughole."),
                say("Ennis Marlow", "That. That's it biting."),
                tell("Mary is watching your hands. She doesn't look surprised."),
                tell("A bouda walks the line of cages with a tally board, spare collars clinking at her hip. A man in a fine coat walks beside her, buying."),
                say("The Broker", "This one. Earthborn, and earth-touched. The Deep pays double for those."),
                say("Pvt. Hale", "Hey. We're a set. You can't split a set."),
                tell("They roll him away. He twists round to keep you in sight."),
                say("Pvt. Hale", "Farmer! You're on dishes till I get back!"),
                say("Sister Mary", "We'll get him back."),
                say("Ennis Marlow", "Then whatever you're going to do, do it tonight.") };
            wake.rewardXP = 40;
            v.push_back(wake);

            Quest raid = scene(A, "a1_raid", "The Raid", "a1_wake", { clear("camp_raid", "Survive the raid") });
            raid.offer = {
                tell("Night. The steppe has gone quiet. Then something roars, and the palisade at the edge of the camp explodes inward."),
                tell("A lion the size of a cart horse comes through the gap. Behind it, a bear tears a wagon off its wheels. Behind the bear comes an elephant."),
                tell("A great grey wolf lands on top of your cage. Its eyes are pale gold, and they're looking at you."),
                say("Grey Wolf", "Earthborn. Can you walk?"),
                tell("The wolf is talking. You decide to deal with that later."),
                say("You", "Yes.") };
            raid.complete = {
                ask("", "Ennis is still in his cage. The door's jammed. His hands are flat on the bars.", {
                    pick("Go back for him", ChoiceTone::NONE, { "went_back", "templar_t1" },
                         { tell("You go back."), tell("The grey wolf watches you do it.") }),
                    pick("Run for the gap", ChoiceTone::NONE, { "ran" },
                         { tell("You run. Behind you, the grey wolf goes back for the old man instead.") }) }) };
            raid.rewardXP = 100;
            v.push_back(raid);

            Quest council = scene(A, "a1_deliberation", "The Deliberation", "a1_raid");
            council.offer = {
                tell("The den is a long ravine with a stream at the bottom. The freed captives sit in groups along the bank. Nobody's collar has come off."),
                tell("The grey wolf is called Haska. The lion is Ardan. The eldest is an elephant they call Mother Vell."),
                say("Ardan", "They smell of another world. And listen to their collars. They sing a note I've never heard. They could be leashes."),
                sayIf("went_back", "Haska", "He went back for the old man. Leashes don't do that."),
                sayIf("went_back", "Ardan", "Leashes do whatever they're told."),
                sayUnless("went_back", "Ardan", "This one ran. Haska had to go back for the old man."),
                sayUnless("went_back", "Haska", "Everyone runs, the first time."),
                ask("Mother Vell", "What are you, child?", {
                    pick("A soldier. Levy, from a free city on Earth.", ChoiceTone::FRIENDLY, {}, {}),
                    pick("Someone who's going to pull that camp apart.", ChoiceTone::AGGRESSIVE, {}, {}),
                    pick("Tired. Ask me in the morning.", ChoiceTone::APATHETIC, {}, {}) }),
                ask("Ardan", "Then tell me, soldier. What does that collar do?", {
                    pick("I don't know.", ChoiceTone::NONE, { "sentinel_t1" },
                         { say("Ardan", "Hm. At least that's honest.") }),
                    pick("It stops me casting. That's all.", ChoiceTone::NONE, {},
                         { say("Ardan", "That's all you've seen it do.") }),
                    pick("Nothing I can't handle.", ChoiceTone::AGGRESSIVE, {},
                         { say("Ardan", "Everyone says that. Until it bites.") }) }),
                say("Mother Vell", "Then here is our word. You may stay. You may fight beside us. But you won't learn where we sleep until that collar is gone."),
                sayUnless("went_back", "Mother Vell", "And Ardan will watch you, until you give him reason not to."),
                say("You", "How do I get it off?"),
                tell("Nobody answers. Down the bank, Ennis turns his face away."),
                say("Mother Vell", "Then you'll be the first. Find out what made it. Find out how to unmake it."),
                say("Haska", "Welcome to the resistance. The pay is terrible.") };
            council.rewardXP = 60;
            v.push_back(council);

            Quest tribute = quest(A, "a1_tribute", "The Arms Tribute", QuestType::MAIN, "Haska", "a1_deliberation",
                { killRace(R::BEAST_MEN, 6, "Ambush the tribute guards") }, 200, 30);
            tribute.offer = {
                say("Haska", "The host sends wagons west every week. Arms, it says. Tribute. Nobody's ever looked inside."), // DRAFT
                say("Haska", "Thin out the guards on the road, and we'll find out what they're carrying.") };           // DRAFT
            tribute.waitingLine = "The road west. Thin them out.";
            tribute.complete = {
                tell("Haska noses a crate open. It's full of collars, packed in straw."),                              // DRAFT
                say("Ennis Marlow", "That mark. I've worn it twenty years."),                                         // DRAFT
                say("Haska", "Whose is it?"),                                                                        // DRAFT
                say("Ennis Marlow", "Barzuel's.") };                                                                 // DRAFT
            v.push_back(tribute);

            Quest smith = quest(A, "a1_smith", "The Collar-Smith", QuestType::DUNGEON, "Haska", "a1_tribute",
                { clear("arms_wagons", "Raid the arms wagons"),
                  talkTo("The Collar-Smith", {
                      say("The Collar-Smith", "You want to know who made these? He made us. He banded us first, so we'd never choose to leave. Then he made these."),
                      say("The Collar-Smith", "Barzuel collars every human mage in his service. The rest he sells to the host, and to every Judge."),
                      tell("He touches the old iron band on his arm, the way Ennis touches his collar.") }) }, 300, 40);
            smith.offer = {
                say("Haska", "There's a smith travelling with the next train of wagons. Ironblood. If anyone knows how a collar works, he does."), // DRAFT
                say("Haska", "Bring him back alive.") };                                                                                         // DRAFT
            smith.turnIn = "Ennis Marlow";
            smith.waitingLine = "The wagons. Bring the smith back alive.";
            smith.complete = { say("Ennis Marlow", "Twenty years, and nobody ever told me that. Ask him the next question. The one I never dared to.") }; // DRAFT
            v.push_back(smith);

            Quest breakIt = quest(A, "a1_break", "Break Your Collar", QuestType::MAIN, "Ennis Marlow", "a1_smith",
                { talkTo("The Collar-Smith", {
                    say("You", "How do I break it?"),
                    say("The Collar-Smith", "It drinks what you cast. Give it more than it can drink."),                     // DRAFT
                    say("The Collar-Smith", "Your own mana, all of it, at once. Past empty. It might kill you."),         // DRAFT
                    say("The Collar-Smith", "Every collar I've ever made has that one weakness. I made sure of it.") }) }, // DRAFT
                350, 0);
            breakIt.offer = { say("Ennis Marlow", "He knows how it's done. I can see it in him. Go and ask.") }; // DRAFT
            breakIt.autoComplete = true;
            breakIt.completeFlags = { "collar_broken" };
            breakIt.complete = {
                tell("You close your eyes and pull. The rune at your throat hums, then whines."),        // DRAFT
                tell("Past empty, the world goes grey at the edges. You keep pulling."),                 // DRAFT
                tell("The collar cracks like ice on a trough, and the warmth in your hands doesn't drain this time."), // DRAFT
                ask("", "Something under your skin wakes all the way. It answers to one element.", {
                    pick("Fire", ChoiceTone::NONE, { "affinity_fire" }, { tell("It pours and bursts.") }),
                    pick("Water", ChoiceTone::NONE, { "affinity_water" }, { tell("It flows, freezes and anchors.") }),
                    pick("Earth", ChoiceTone::NONE, { "affinity_earth" }, { tell("It rises and holds.") }),
                    pick("Wind", ChoiceTone::NONE, { "affinity_wind" }, { tell("It gusts and flings.") }) }),
                say("Ennis Marlow", "The first. You're the first.") }; // DRAFT
            v.push_back(breakIt);

            Quest pens = quest(A, "a1_pens", "The Pens", QuestType::RAID, "Mother Vell", "a1_break",
                { clear("the_pens", "Raid: The Pens") }, 600, 80);
            pens.offer = {
                say("Mother Vell", "One collar broken. Now we know it can be done."),               // DRAFT
                say("Mother Vell", "The pens hold every captive the host has left. We take them all, tonight.") }; // DRAFT
            pens.waitingLine = "The pens. Tonight.";
            pens.complete = {
                tell("Before he goes back to the Deep, the collar-smith stops beside you."),
                say("The Collar-Smith", "Every collar in Eden hangs on two chains. Nobody's ever seen where they go.") };
            pens.completeFlags = { "smith_gone" };
            v.push_back(pens);

            // --- Mary's test, step 1 (hidden: no marker until the garden) --------------
            Quest thread = quest(A, "mary_thread", "Thread", QuestType::SIDE, "Sister Mary", "a1_deliberation",
                { talkTo("Haska", {
                    say("Haska", "Thread? There was cloth on the wagons we turned over. Take what she needs.") }) }, 50, 0);
            thread.hidden = true;
            thread.blockedByFlag = "mary_closed";
            thread.offer = {
                ask("Sister Mary", "The captives' clothes are in rags. If you come across any blue thread, I could mend them.", {
                    pick("I'll find some.", ChoiceTone::FRIENDLY, {}, { say("Sister Mary", "Thank you.") }),
                    pick("Mend them yourself.", ChoiceTone::AGGRESSIVE, { "mary_closed" }, { tell("She nods, and goes back to her ledger.") }),
                    pick("If I see any.", ChoiceTone::APATHETIC, {}, { say("Sister Mary", "That's all I ask.") }) }) };
            thread.waitingLine = "Blue, if you can. It's for the captives.";
            thread.complete = {
                tell("Mary stitches by the stream, quick and neat."),
                say("Ennis Marlow", "That pattern. I've only seen it on the oldest Vigil banners."),
                say("Sister Mary", "It's a common stitch.") };
            thread.completeFlags = { "mary_1" };
            v.push_back(thread);

            return v;
        }();
        return q;
    }
};

#endif //RIFTS_STORYDATA_H
