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
#include "Settlement.h"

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
    // A boss that gets away (STORYBOARD.md A1.8, Skarn at the Pens): after the last phase it
    // breaks off at this share of its health and the fight is won without the kill. 0 = it dies.
    float bossEscapesAt = 0.0f;
    // A fight you can't win (A1.4b, the First Beating): the enemy never drops below half its
    // health, and the fight ends, as won, when yours falls to this share. 0 = an ordinary fight.
    float endsAtPlayer = 0.0f;
    // A fight you're expected to lose, and can win (the first boss): it ends when your health falls to this share, with no
    // death and nothing lost ("fell_<id>"), or when the boss does ("beat_<id>", and Simulation::grantKillRewards' prize).
    float losesAtPlayer = 0.0f;
};

// Ore veins (Simulation::updateMining): worked with the pick the Collar-Smith
// hands over. A spent vein grows back after a few minutes.
enum class OreKind { IRON, STEEL, MANA, COUNT };
struct OreVein { float x, z; OreKind kind; };
inline const char* oreName(OreKind k) { static const char* n[] = {"iron ore", "steel ore", "mana crystal"}; return n[(int) k]; }
// The Mining level (Character::miningLevel) that can work it: steel ore at 3 (a Novice's), mana crystal at 6 (an Apprentice's).
inline int oreMiningNeeded(OreKind k) { static const int n[] = {1, 3, 6}; return n[(int) k]; }

// Herbs (claude/gathering-brewing.md) [placeholder names, places and levels]. Their patches regrow like ore veins;
// gathering trains Herbalism (Character::herbalismLevel). Quest GATHER objectives count a herb as kHerbQuestBase + kind.
// The first five grow on the steppe (Tamsin's brews); the last five on Earth's prologue map, one-time patches of
// three for Gran's cauldron (the Hedge Brewer title).
enum class HerbKind { SAGE, BLOODROOT, IRONBARK, WINDWHISTLE, HEARTGLOW, KAWAKAWA, MANUKA, HOROPITO, YARROW, THYME, COUNT };
constexpr int kSteppeHerbKinds = 5;
struct HerbPatch { float x, z; HerbKind kind; };
constexpr int kHerbQuestBase = 100;
constexpr int kWandererQuestKind = 200;   // the Wanderer's Road's GATHER objective: one a piece found
inline const char* herbName(HerbKind k) {
    static const char* n[] = {"steppe sage", "bloodroot", "ironbark resin", "windwhistle reed", "heartglow moss",
                              "kawakawa leaf", "manuka flower", "horopito", "yarrow", "wild thyme"};
    return n[(int) k];
}
inline int herbNeeded(HerbKind k) { static const int n[] = {1, 1, 3, 3, 6, 1, 1, 1, 1, 1}; return n[(int) k]; }
inline bool herbFromEarth(HerbKind k) { return (int) k >= kSteppeHerbKinds; }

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
inline B unlessSet(const std::string& flag, B b) { b.unlessFlag = flag; return b; }
inline B onlyIf(const std::string& flag, B b) { b.ifFlag = flag; return b; }
inline B ask(const std::string& who, const std::string& line, std::vector<StoryChoice> choices) { B b = say(who, line); b.choices = std::move(choices); return b; }
// A line that starts a cutscene shot (CamShot): framed on `anchor`, the eye moving e0 -> e1 and the
// look a0 -> a1 over `secs`.
struct V3 { float x, y, z; };
inline B cam(B b, const std::string& anchor, V3 e0, V3 a0, V3 e1, V3 a1, float secs = 6.0f, const std::string& cue = "") {
    CamShot& s = b.shot;
    s.on = true; s.anchor = anchor; s.seconds = secs; s.cue = cue;
    float* d[] = {s.eye0, s.at0, s.eye1, s.at1};
    const V3* v[] = {&e0, &a0, &e1, &a1};
    for (int i = 0; i < 4; i++) { d[i][0] = v[i]->x; d[i][1] = v[i]->y; d[i][2] = v[i]->z; }
    return b;
}
// A held shot (no move).
inline B cam(B b, const std::string& anchor, V3 e, V3 a, const std::string& cue = "") { return cam(std::move(b), anchor, e, a, e, a, 6.0f, cue); }
inline StoryChoice pick(const std::string& label, ChoiceTone tone, std::vector<std::string> flags, std::vector<B> reply) {
    StoryChoice c; c.label = label; c.tone = tone; c.setFlags = std::move(flags); c.reply = std::move(reply); return c;
}

// --- Standing (docs/story/DIALOGUE_AND_STANDING.md) ---
// A response's traits and size: who approves (each NPC's tastes), and Mercy or Iron.
using Tr = Standing::Trait;
using Sz = Standing::Size;
inline StoryChoice traits(StoryChoice c, std::vector<Standing::Trait> t, Standing::Size size = Standing::Size::Small) {
    c.traits = std::move(t); c.size = size; return c;
}
// Blue (Mercy) and red (Iron) responses: better outcomes, for a score of at least `needs`
// (writers' guide, Standing::actThreshold). Below it they show greyed with a lock.
inline StoryChoice mercy(StoryChoice c, int needs) { c.color = Standing::Tone::Mercy; c.needsMercy = needs; return c; }
inline StoryChoice iron(StoryChoice c, int needs) { c.color = Standing::Tone::Iron; c.needsIron = needs; return c; }
// A writer-set change for one person (replaces what their tastes would make of it).
inline StoryChoice moves(StoryChoice c, std::vector<std::pair<std::string, int>> who) { c.overrides = std::move(who); return c; }
inline StoryChoice choiceIf(const std::string& flag, StoryChoice c) { c.ifFlag = flag; return c; }
inline StoryChoice choiceUnless(const std::string& flag, StoryChoice c) { c.unlessFlag = flag; return c; }
// The first answer anyone notices: after it, how it works (DRAFT).
inline StoryChoice standingLesson(StoryChoice c) {
    c.reply.push_back(say("How people see you", "People remember what you say and do. The ones it touches like you more or less for it, and so does anyone watching. Rewi has the glasses on you from the post."));
    c.reply.push_back(say("How people see you", "Kind and honest answers build Mercy. Hard ones build Iron. Later on, some answers only open to someone with enough of one or the other. It's all on your character sheet."));
    return c;
}
// A tagged option only some players see: "Farmer", "Templar", "Fang", "Council: Green".
inline StoryChoice tagged(StoryChoice c, const std::string& tag) { c.tag = tag; return c; }
// Items a response hands over ({kind, count} as Quest::rewardItems).
inline StoryChoice giving(StoryChoice c, std::vector<std::pair<int, int>> items) { c.giveItems = std::move(items); return c; }
// NPCs present but not spoken to: half the change.
inline B witnessed(B b, std::vector<std::string> who) { b.witnesses = std::move(who); return b; }
// A sound as the line comes up (Sfx.kt's names).
inline B sound(B b, const std::string& name) { b.sfx = name; return b; }
// A timed prompt while this line shows (§6): blue on the left, red on the right.
inline B interrupt(B b, const std::string& label, Standing::Tone color, std::vector<Standing::Trait> t, Standing::Size size,
                   std::vector<std::string> flags, std::vector<B> reply, int needs = 0) {
    StoryInterrupt it; it.on = true; it.label = label; it.color = color; it.traits = std::move(t); it.size = size;
    it.setFlags = std::move(flags); it.reply = std::move(reply);
    if (color == Standing::Tone::Iron) it.needsIron = needs; else it.needsMercy = needs;
    b.interrupt = {it};
    return b;
}

inline QuestObjective killNamed(const std::string& name, int n) { QuestObjective o{ObjectiveType::KILL_NAMED, name}; o.required = n; o.label = "Defeat " + name; return o; }
inline QuestObjective killRace(MonsterRace r, int n, const std::string& label) { QuestObjective o{ObjectiveType::KILL_RACE, ""}; o.value = (int)r; o.required = n; o.label = label; return o; }
inline QuestObjective talkTo(const std::string& npc, std::vector<B> beats) { QuestObjective o{ObjectiveType::TALK_TO, npc}; o.label = "Talk to " + npc; o.talkBeats = std::move(beats); return o; }
inline QuestObjective clear(const std::string& id, const std::string& label) { QuestObjective o{ObjectiveType::CLEAR_ENCOUNTER, id}; o.label = label; return o; }
// Investigate / find items: each spot in turn, with what's found there.
inline QuestObjective visit(const std::string& label, std::vector<std::pair<float, float>> spots, std::vector<std::vector<B>> found) {
    QuestObjective o{ObjectiveType::VISIT_SPOT, ""}; o.label = label; o.required = (int) spots.size();
    o.spots = std::move(spots); o.spotBeats = std::move(found); return o;
}
// Escort: `who` (a story person in the zone) follows you to x,z.
// Gather: mine n of an ore (anywhere); the beacon shows where it's found.
inline QuestObjective gather(OreKind kind, int n, const std::string& label, float x, float z) {
    QuestObjective o{ObjectiveType::GATHER, ""}; o.value = (int) kind; o.required = n; o.label = label; o.spots = {{x, z}}; return o;
}
// Gather herbs: n of a herb (StoryData::herbs); the beacon on its nearest patch.
inline QuestObjective gatherHerb(HerbKind kind, int n, const std::string& label, float x, float z) {
    QuestObjective o{ObjectiveType::GATHER, ""}; o.value = kHerbQuestBase + (int) kind; o.required = n; o.label = label; o.spots = {{x, z}}; return o;
}
inline QuestObjective escort(const std::string& who, float x, float z, const std::string& label) {
    QuestObjective o{ObjectiveType::ESCORT, who}; o.label = label; o.spots = {{x, z}}; return o;
}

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
// A side quest: given by `giver`, turned in to them, paying XP, gold and materials
// ({kind, count}: 0 iron, 1 steel, 10 common / 11 uncommon / 12 rare mana stones, 20 components).
inline Quest side(int zone, const std::string& id, const std::string& title, const std::string& giver, const std::string& prereq,
                  std::vector<QuestObjective> objectives, int xp, int gold, std::vector<std::pair<int, int>> items) {
    Quest q = quest(zone, id, title, QuestType::SIDE, giver, prereq, std::move(objectives), xp, gold);
    q.rewardItems = std::move(items);
    return q;
}
} // namespace story

class StoryData {
public:
    static constexpr int kSiloLine = 0;
    static constexpr int kSteppe = 1;
    static constexpr int kDungeonHall = 90;   // not a story zone: the dungeons' halls (DungeonHall.h), for their ore

    static const StoryZone* zone(int i) {
        const auto& z = zones();
        return i >= 0 && i < (int)z.size() ? &z[i] : nullptr;
    }

    // The ore veins of a zone. The steppe's: two in the den's ravine wall
    // (safe to learn on), iron in the downs north-west by the wagon road,
    // steel south-west, and mana crystal past the host's north gate, where
    // the Heart's light has soaked the ground (the packs roam there).
    static const std::vector<OreVein>& veins(int zoneIndex) {
        static const std::vector<OreVein> kNone;
        static const std::vector<OreVein> kSteppeVeins = [] {
            using K = OreKind;
            auto denPath = Settlement::detail::den().ravine.path;
            auto wall = [&](float s, float lat, K k) { auto p = Settlement::detail::along(denPath, s, lat); return OreVein{p.x, p.z, k}; };
            return std::vector<OreVein>{
                wall(20.0f, -9.0f, K::IRON), wall(46.0f, -9.0f, K::IRON),
                {-98.0f, -38.0f, K::IRON}, {-106.0f, -31.0f, K::IRON}, {-90.0f, -44.0f, K::IRON}, {-112.0f, -22.0f, K::IRON},   // past the town grid's south-west edge
                {-20.0f, 70.0f, K::STEEL}, {-12.0f, 78.0f, K::STEEL}, {-27.0f, 82.0f, K::STEEL},
                {72.0f, -84.0f, K::MANA}, {81.0f, -76.0f, K::MANA}, {64.0f, -91.0f, K::MANA},
            };
        }();
        // Inside a dungeon's hall (DungeonHall.h, origin 0,0): one vein in each room's alcove.
        static const std::vector<OreVein> kHallVeins = {{9.0f, 22.0f, OreKind::IRON}, {9.0f, 0.0f, OreKind::STEEL}, {-9.0f, -22.0f, OreKind::MANA}};
        if (zoneIndex == kDungeonHall) return kHallVeins;
        return zoneIndex == kSteppe ? kSteppeVeins : kNone;
    }

    // The herb patches of a zone [placeholder places]. The steppe's: sage along the Den's ravine and the near downs,
    // bloodroot in the ravine's stream and the wallows, ironbark on the thorn trees of the downs by the steel,
    // windwhistle round the salt pan, and heartglow moss where the Heart's light soaks the ground (the packs roam).
    static const std::vector<HerbPatch>& herbs(int zoneIndex) {
        static const std::vector<HerbPatch> kNone;
        static const std::vector<HerbPatch> kSteppeHerbs = [] {
            using K = HerbKind;
            auto denPath = Settlement::detail::den().ravine.path;
            auto in = [&](float s, float lat, K k) { auto p = Settlement::detail::along(denPath, s, lat); return HerbPatch{p.x, p.z, k}; };
            return std::vector<HerbPatch>{
                in(10.0f, 6.0f, K::SAGE), in(34.0f, 6.0f, K::SAGE), {-25.0f, 9.0f, K::SAGE}, {-33.0f, -12.0f, K::SAGE}, {-13.0f, 46.0f, K::SAGE},
                in(26.0f, 0.0f, K::BLOODROOT), in(54.0f, 0.0f, K::BLOODROOT), {-16.0f, -44.0f, K::BLOODROOT}, {-8.0f, -39.0f, K::BLOODROOT},
                {-36.0f, 62.0f, K::IRONBARK}, {-4.0f, 90.0f, K::IRONBARK}, {8.0f, 68.0f, K::IRONBARK},
                {-49.0f, -23.0f, K::WINDWHISTLE}, {-33.0f, -39.0f, K::WINDWHISTLE}, {-53.0f, -36.0f, K::WINDWHISTLE},
                {67.0f, -79.0f, K::HEARTGLOW}, {78.0f, -68.0f, K::HEARTGLOW}, {59.0f, -90.0f, K::HEARTGLOW},
            };
        }();
        // Earth's prologue map [placeholder places]: one patch of each, tucked into the corners and along the
        // shelterbelts, picked once (three each: enough for three tries at Gran's cauldron).
        static const std::vector<HerbPatch> kSiloHerbs = {
            {-40.0f, 50.0f, HerbKind::KAWAKAWA}, {50.0f, -25.0f, HerbKind::MANUKA}, {-42.0f, -24.0f, HerbKind::HOROPITO},
            {32.0f, 50.0f, HerbKind::YARROW}, {54.0f, 30.0f, HerbKind::THYME},
        };
        return zoneIndex == kSteppe ? kSteppeHerbs : zoneIndex == kSiloLine ? kSiloHerbs : kNone;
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
        for (auto& e : z[kSteppe].encounters)
            if (e.id == "the_pens") e.bossEscapesAt = 0.15f;   // Skarn goes over the palisade (A1.8)
        using namespace story;
        using R = MonsterRace;
        using C = MonsterClass;
        auto at = [](const std::string& id, const std::string& name, std::vector<EncounterWave> waves, float x, float z,
                     std::vector<StoryBeat> enter, std::vector<StoryBeat> cleared) {
            Encounter e; e.id = id; e.name = name; e.kind = EncounterKind::FIGHT; e.waves = std::move(waves);
            e.enter = std::move(enter); e.cleared = std::move(cleared); e.placed = true; e.atX = x; e.atZ = z;
            return e;
        };
        // --- The opening (Cameron, 29 Nov: "loyalists were chasing the family and you step in to stop
        // them"): the lessons' fight (Tutorial.h), one loyalist to learn on and then two more. The family
        // is the one off the back block that Hale has just been talking about. All DRAFT.
        // The first fork (Cameron, 18 Dec: "he can choose to let them take the family, he can choose to stand up for them being
        // heroic, or he can choose to fight them because he doesn't like how they talk to him"). It's a fight whichever he picks
        // (the lessons are in it); what's said, who's left afterwards and what they think of him change. "back_block_said": a
        // second try at the fight doesn't ask again.
        z[kSiloLine].encounters.push_back(at("back_block", "The Back Block",
            { {R::HUMAN, C::FOOT_SOLDIER, "Collective Loyalist", 1}, {R::HUMAN, C::FOOT_SOLDIER, "Collective Loyalist", 2} }, 0.0f, 14.0f,
            { unlessSet("back_block_said", cam(tell("A man and a woman come running off the stubble, each with a child by the hand. They get behind you and stop, because the children can't run any more."), "world", {-11.0f, 2.0f, 20.5f}, {-5.8f, 1.2f, 17.0f}, {-10.0f, 1.8f, 19.8f}, {-5.8f, 1.2f, 17.0f}, 7.0f)),
              unlessSet("back_block_said", cam(say("The Father", "They're from the collective. They've come for our son."), "The Father", {1.0f, 1.6f, 1.5f}, {0, 1.5f, 0}, {0.85f, 1.58f, 1.25f}, {0, 1.5f, 0}, 6.0f)),
              unlessSet("back_block_said", cam(say("Collective Loyalist", "The boy's due at intake. He belongs to the collective. Stand aside, levy."), "enemy", {0.5f, 1.7f, 2.2f}, {0, 1.55f, 0}, {0.4f, 1.65f, 1.7f}, {0, 1.55f, 0}, 7.0f)),
              onlyIf("back_block_said", say("Collective Loyalist", "Back again, levy?")),
              unlessSet("back_block_said", witnessed(ask("Collective Loyalist", "Well? Are you going to move, levy, or do I move you?", {
                  standingLesson(moves(traits(mercy(pick("Not on this side of the line.", ChoiceTone::FRIENDLY, { "back_block_said", "stood_for_family" },
                        { cam(say("The Father", "You heard. Get behind. Hold hands."), "The Father", {1.0f, 1.6f, 1.5f}, {0, 1.5f, 0}, {0.85f, 1.58f, 1.25f}, {0, 1.5f, 0}, 5.0f),
                          cam(say("Collective Loyalist", "Have it your way."), "enemy", {0.5f, 1.7f, 2.2f}, {0, 1.55f, 0}, {0.4f, 1.65f, 1.7f}, {0, 1.55f, 0}, 4.0f) }), 0),
                        {Tr::Brave, Tr::Kind}, Sz::Major), {{"The Father", 25}, {"The Mother", 30}})),
                  standingLesson(moves(traits(iron(pick("Call me levy again. Go on.", ChoiceTone::AGGRESSIVE, { "back_block_said", "fought_for_pride" },
                        { cam(say("Collective Loyalist", "What's the matter, levy?"), "enemy", {0.5f, 1.7f, 2.2f}, {0, 1.55f, 0}, {0.4f, 1.65f, 1.7f}, {0, 1.55f, 0}, 4.0f),
                          cam(tell("You're already moving before you've decided to."), "player", {0.5f, 1.65f, 1.7f}, {0, 1.5f, 0}, {0.4f, 1.6f, 1.4f}, {0, 1.5f, 0}, 5.0f) }), 0),
                        {Tr::Brave, Tr::Ruthless}, Sz::Notable), {{"The Father", 8}, {"The Mother", 5}})),
                  standingLesson(moves(traits(pick("It's not my business. Take him.", ChoiceTone::APATHETIC, { "back_block_said", "gave_up_boy" },
                        { cam(tell("The loyalist takes the boy by the wrist and hands him back to someone in the dark. The boy looks at you the whole way."), "enemy", {0.8f, 1.7f, 2.8f}, {0, 1.3f, 0}, {1.0f, 1.8f, 3.2f}, {0, 1.3f, 0}, 7.0f),
                          cam(say("The Mother", "You're the levy. You're supposed to be the levy."), "The Mother", {0.8f, 1.55f, 1.5f}, {0, 1.45f, 0}, {0.7f, 1.5f, 1.25f}, {0, 1.45f, 0}, 6.0f),
                          cam(say("Collective Loyalist", "Sensible. Now you. You've seen our faces on the wrong side of the line, and we don't leave that lying about."), "enemy", {0.5f, 1.7f, 2.2f}, {0, 1.55f, 0}, {0.4f, 1.65f, 1.7f}, {0, 1.55f, 0}, 7.0f) }),
                        {Tr::Dismissive}, Sz::Major), {{"The Father", -45}, {"The Mother", -60}, {"Sgt. Rewi", -12}, {"Pvt. Hale", -18}})) }),
                  {"Sgt. Rewi", "Pvt. Hale"})) },
            { cam(tell("Out past the boundary an engine starts. It drives off with its lights out."), "world", {-4, 3, 6}, {30, 2, 40}, {-3, 3.2f, 7}, {32, 2, 42}, 6.0f),
              onlyIf("gave_up_boy", cam(say("The Girl", "Your hands were glowing. Why didn't you do that before?"), "The Girl", {0.8f, 1.25f, 1.4f}, {0, 1.05f, 0}, {0.7f, 1.2f, 1.2f}, {0, 1.05f, 0}, 6.0f)),
              onlyIf("gave_up_boy", cam(tell("Her father picks her up and walks past you toward the post. Her mother is still looking at the place where the engine was."), "The Mother", {0.8f, 1.55f, 1.5f}, {0, 1.45f, 0}, {0.7f, 1.5f, 1.25f}, {0, 1.45f, 0}, 7.0f)),
              unlessSet("gave_up_boy", cam(say("The Boy", "Your hands were glowing. How did you do that?"), "The Boy", {0.8f, 1.35f, 1.4f}, {0, 1.2f, 0}, {0.7f, 1.3f, 1.2f}, {0, 1.2f, 0}, 6.0f)),
              unlessSet("gave_up_boy", say("You", "I don't know. I've never done it before.")),
              onlyIf("fought_for_pride", cam(say("The Father", "I don't think that was for us. Thank you anyway."), "The Father", {1.0f, 1.6f, 1.5f}, {0, 1.5f, 0}, {0.85f, 1.58f, 1.25f}, {0, 1.5f, 0}, 6.0f)),
              unlessSet("gave_up_boy", cam(say("The Mother", "Thank you. Both hands, whatever they are. Thank you."), "The Mother", {0.8f, 1.55f, 1.5f}, {0, 1.45f, 0}, {0.7f, 1.5f, 1.25f}, {0, 1.45f, 0}, 6.0f)) }));
        // --- The second fight (Cameron, 22 Nov: "the first mission should be a normal fight of some kind,
        // some wolves or something"): wolves at the Petersens' ewes, on the boundary fence by the paddock. ---
        z[kSiloLine].encounters.push_back(at("boundary", "The Boundary Fence",
            { {R::WOLF, C::FOOT_SOLDIER, "Plains Wolf", 2}, {R::WOLF, C::FOOT_SOLDIER, "Plains Wolf", 2},
              {R::WOLF, C::CAPTAIN, "Old Grey", 1} } /* (Cameron, 18 Dec: a button-masher should lose to him too: a captain, and his lunge - Simulation::greyLunge) */, 22.0f, 19.0f,
            { cam(tell("Three ewes are down against the boundary fence. Grey shapes are working along the wire, low and quick."), "pair:enemy", {-2.2f, 1.6f, 5.5f}, {0, 0.5f, 0}, {-1.8f, 1.3f, 4.2f}, {0, 0.5f, 0}, 6.0f),   // DRAFT
              cam(tell("Wolves, down off the foothills in a dry year. One lifts its muzzle from the wool and looks at you."), "enemy", {0.7f, 1.25f, 3.6f}, {0, 1.05f, 0.4f}, {0.5f, 1.2f, 2.9f}, {0, 1.1f, 0.4f}, 5.0f) },   // DRAFT
            { cam(tell("The last of the pack goes over the fence and away across the stubble."), "player", {2.5f, 2.2f, 3.5f}, {0, 1, 0}, {3.0f, 2.6f, 4.2f}, {0, 1, 0}, 6.0f),   // DRAFT
              // The second fork (DRAFT, Cameron 18 Dec).
              witnessed(ask("", "One of them hasn't gone. A young one, hung up by the back leg in the bottom wire. It has stopped pulling. It watches you come.", {
                  traits(mercy(pick("Cut it loose.", ChoiceTone::FRIENDLY, { "wolf_freed" },
                      { tell("It takes you three goes, and it only bites you once. It goes away over the stubble on three legs and doesn't look back."),
                        say("Pvt. Hale", "Farmer let it go, Sarge. Actually let it go.") }), 0), {Tr::Kind}, Sz::Notable),
                  traits(pick("Finish it. Quickly.", ChoiceTone::NONE, { "wolf_finished" },
                      { tell("You do it properly, and it's over before it knows."), say("Sgt. Rewi", "That's the job. Nobody likes it.") }), {Tr::Practical}, Sz::Notable),
                  traits(iron(pick("Leave it there. Let the others see.", ChoiceTone::AGGRESSIVE, { "wolf_left" },
                      { tell("You walk back along the fence. It starts to cry when you're about halfway."), say("Pvt. Hale", "Are you just going to leave it?") }), 0), {Tr::Ruthless, Tr::Dismissive}, Sz::Notable) }),
                  {"Sgt. Rewi", "Pvt. Hale"}) }));
        // --- The first boss (Cameron, 17 Dec 2026: "if a truly skilled player beats it they get a reward that's a decent
        // boost to power, and if they don't it's the expected normal outcome"). The engine that drove off comes back. All DRAFT.
        {
            Encounter e = at("proctor", "The Proctor", { {R::HUMAN, C::CAPTAIN, "Proctor Dunmore", 1} }, 4.0f, 17.0f,
                { cam(tell("A truck stands on the paddock track with its lights out. The man who gets down from it takes his time. He's a head taller than the others were."), "enemy", {1.2f, 1.2f, 4.2f}, {0, 1.2f, 0}, {0.8f, 1.1f, 3.2f}, {0, 1.3f, 0}, 6.5f),
              unlessSet("gave_up_boy", cam(say("Proctor Dunmore", "You put three of mine on the ground over one boy."), "enemy", {0.5f, 1.8f, 2.2f}, {0, 1.65f, 0}, {0.4f, 1.75f, 1.7f}, {0, 1.65f, 0}, 5.5f)),
                  onlyIf("gave_up_boy", cam(say("Proctor Dunmore", "You gave us the boy. Then you put three of mine on the ground. I've been trying to add that up all the way here."), "enemy", {0.5f, 1.8f, 2.2f}, {0, 1.65f, 0}, {0.4f, 1.75f, 1.7f}, {0, 1.65f, 0}, 7.0f)),
                  // The third fork (DRAFT, Cameron 18 Dec).
                  unlessSet("proctor_said", witnessed(ask("Proctor Dunmore", "Say what you've got to say. People usually want to.", {
                      choiceUnless("gave_up_boy", traits(mercy(pick("He's eleven.", ChoiceTone::FRIENDLY, { "proctor_said" },
                          { say("Proctor Dunmore", "They all are, once.") }), 0), {Tr::Kind, Tr::Honest}, Sz::Notable)),
                      choiceIf("gave_up_boy", traits(mercy(pick("I was wrong. Give him back.", ChoiceTone::FRIENDLY, { "proctor_said", "asked_for_boy" },
                          { say("Proctor Dunmore", "He's in the truck. You're welcome to walk past me and get him.") }), 0), {Tr::Brave, Tr::Honest}, Sz::Notable)),
                      traits(pick("Your three swung first. Write that down.", ChoiceTone::APATHETIC, { "proctor_said" },
                          { say("Proctor Dunmore", "I write everything down.") }), {Tr::Practical, Tr::Honest}),
                      traits(iron(pick("You should have brought four.", ChoiceTone::AGGRESSIVE, { "proctor_said" },
                          { say("Proctor Dunmore", "I did think about it.") }), 0), {Tr::Brave, Tr::Ruthless}, Sz::Notable) }),
                      {"Sgt. Rewi", "Pvt. Hale"})),
                  unlessSet("gave_up_boy", cam(say("Proctor Dunmore", "He's ours next month. I can wait a month. But nobody lays hands on the collective and walks home."), "enemy", {0.45f, 1.8f, 1.9f}, {0, 1.65f, 0}, {0.35f, 1.75f, 1.5f}, {0, 1.65f, 0}, 7.0f)),
                  onlyIf("gave_up_boy", cam(say("Proctor Dunmore", "It doesn't matter. Nobody lays hands on the collective and walks home."), "enemy", {0.45f, 1.8f, 1.9f}, {0, 1.65f, 0}, {0.35f, 1.75f, 1.5f}, {0, 1.65f, 0}, 6.0f)) },
                { onlyIf("beat_proctor", cam(tell("He goes down on one knee. He looks at you as if you'd said something in another language, and then he goes the rest of the way down."), "player", {1.6f, 1.9f, 2.6f}, {0, 1.3f, 0}, {1.3f, 1.8f, 2.1f}, {0, 1.35f, 0}, 7.0f)),
                  sayIf("beat_proctor", "Pvt. Hale", "Sarge. Sarge, did you see that?"),
                  sayIf("beat_proctor", "Sgt. Rewi", "I saw it. Take what he was carrying, Farmer. You've earned it."),
                  // What winning is worth to someone who gave the boy up.
                  onlyIf("beat_proctor&gave_up_boy", cam(tell("The cab door of the truck opens. It's the boy. He gets down and stands there with one hand on the step."), "world", {4.5f, 1.9f, 23.0f}, {11.0f, 1.5f, 28.5f}, {5.5f, 1.8f, 24.0f}, {10.5f, 1.4f, 28.0f}, 7.0f)),
                  onlyIf("beat_proctor&gave_up_boy", witnessed(cam(ask("The Boy", "Are you taking me back?", {
                      moves(traits(mercy(pick("Yes. I should never have let you go.", ChoiceTone::FRIENDLY, { "boy_home" },
                          { tell("He thinks about that. Then he lets go of the step.") }), 0), {Tr::Kind, Tr::Honest}, Sz::Notable), {{"The Father", 45}, {"The Mother", 60}}),
                      moves(traits(pick("Your mum's at the post. Go on, run.", ChoiceTone::NONE, { "boy_home" },
                          { tell("He runs.") }), {Tr::Practical}), {{"The Father", 40}, {"The Mother", 45}}),
                      moves(traits(iron(pick("Don't read anything into it. Out.", ChoiceTone::APATHETIC, { "boy_home" },
                          { tell("He gets out on the far side of the truck from you.") }), 0), {Tr::Dismissive}), {{"The Father", 25}, {"The Mother", 25}}) }), "The Boy", {0.8f, 1.35f, 1.6f}, {0, 1.2f, 0}, {0.7f, 1.3f, 1.35f}, {0, 1.2f, 0}, 8.0f),
                      {"Sgt. Rewi", "Pvt. Hale"})),
                  unlessSet("beat_proctor", cam(tell("You end up on your back in the stubble, looking at the sky. He stands over you and lifts the rod."), "player", {0.3f, 0.35f, 0.8f}, {0.6f, 3.2f, 4.0f}, {0.3f, 0.35f, 0.8f}, {0.2f, 3.6f, 4.0f}, 7.0f)),   // (your own eyes: he's already out of the fight, so never framed)
                  sayUnless("beat_proctor", "", "Two shots crack past his head. Hale and Rewi are running down the track, carbines up."),
                  sayUnless("beat_proctor", "Sgt. Rewi", "The next one isn't a warning, Proctor."),
                  unlessSet("beat_proctor|gave_up_boy", cam(say("Proctor Dunmore", "Keep him, then. For a month."), "world", {3.6f, 1.7f, 21.6f}, {9.2f, 1.6f, 26.6f}, {4.6f, 1.7f, 22.5f}, {9.2f, 1.6f, 26.6f}, 7.0f)),
                  onlyIf("gave_up_boy", unlessSet("beat_proctor", cam(say("Proctor Dunmore", "The boy stays where he is. You gave him to us, remember?"), "world", {3.6f, 1.7f, 21.6f}, {9.2f, 1.6f, 26.6f}, {4.6f, 1.7f, 22.5f}, {9.2f, 1.6f, 26.6f}, 7.0f))),
                  unlessSet("beat_proctor", cam(tell("The truck drives away. Hale gets you up by the jacket."), "world", {16, 2.6f, 36}, {45, 2, 48}, {17, 2.6f, 36.5f}, {45, 2, 48}, 7.0f)),
                  sayUnless("beat_proctor", "Pvt. Hale", "You stood up to that for longer than I would have.") });
            e.losesAtPlayer = 0.04f;
            z[kSiloLine].encounters.push_back(e);
        }
        // --- Side quests' fights (protect, eliminate, escort ambushes) ---
        z[kSiloLine].encounters.push_back(at("depot_door", "Bar the Door",
            { {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Looter", 2}, {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Looter", 2} }, -30.0f, 8.0f,
            { tell("Kobolds come down the row toward the depot, hooks out, sniffing at the door."),
              say("Sister Mary", "Behind you. I've got the bar.") },
            { tell("The last one drops its hook and runs for the dark.") }));
        z[kSteppe].encounters.push_back(at("tamsin_ambush", "The Drover Track", 
            { {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Snatcher", 2}, {R::BOUDA, C::FOOT_SOLDIER, "Bouda Catcher", 1} }, -20.0f, 62.0f,
            { tell("Something laughs in the long grass. The Bouda has been following the track.") },
            { say("Tamsin", "It knew my name. It had my name on its tally.") }));
        z[kSteppe].encounters.push_back(at("salt_pan", "The Salt Pan",
            { {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Raker", 3} }, -40.0f, -30.0f,
            { tell("Kobolds are raking salt into sacks on the pan. They drop the rakes and come at you.") },
            { tell("The pan is white and flat and quiet again.") }));
        z[kSteppe].encounters.push_back(at("den_mouth", "Hold the Mouth",
            { {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Scout", 2}, {R::WEREWOLF, C::FOOT_SOLDIER, "Werewolf Prober", 1},
              {R::WEREWOLF, C::ELITE, "Pack Scout", 1} }, -87.0f, 97.0f,
            { say("Ardan", "Here they come. Hold where you stand. If they get past us, they find the den."),
              tell("Shapes move in the downs, low and fast.") },
            { say("Ardan", "They'll go back and say there's nothing here. Good.") }));
        z[kSteppe].encounters.push_back(at("salvage_cart", "The Salvage Cart",
            { {R::BOUDA, C::FOOT_SOLDIER, "Bouda Scavenger", 2}, {R::BOUDA, C::FOOT_SOLDIER, "Bouda Scavenger", 2},
              {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Hauler", 2} }, -30.0f, -40.0f,
            { tell("The Bouda want the cart back. They come in pairs, laughing."),
              say("Haska", "Keep them off it. The bears are bringing the harness.") },
            { say("Haska", "That's ours now. Iron, cloth, two good axes.") }));
        z[kSteppe].encounters.push_back(at("old_scar", "Old Scar",
            { {R::WEREWOLF, C::FOOT_SOLDIER, "Old Scar's Pack", 1}, {R::WEREWOLF, C::ELITE, "Old Scar", 1} }, 60.0f, 70.0f,
            { tell("A grey werewolf with a ruined eye stands up out of the grass. His pack fans out around you.") },
            { tell("Old Scar goes down. He's wearing three collars round his wrist like bangles, all of them cut.") }));
        z[kSteppe].encounters.push_back(at("spotted_grin", "Spotted Grin",
            { {R::BOUDA, C::FOOT_SOLDIER, "Tracker's Hound", 1}, {R::BOUDA, C::CAPTAIN /* a commander boss (claude/boss-types.md) */, "Spotted Grin", 1} }, -60.0f, -10.0f,
            { tell("The tracker has her nose to the ground. She looks up, and she grins.") },
            { tell("Spotted Grin's tally board falls in the grass. Every name on it is crossed out but one: yours.") }));
        // --- The First Beating (STORYBOARD.md A1.4b, BROKER_AND_SKARN.md scene 2): on the arms
        // road east of the wagon ring. Skarn can't be beaten; it ends with you on your back.
        {
            Encounter e = at("skarn_road", "The Tribute Road", { {R::WEREWOLF, C::CAPTAIN, "Skarn Grey-Hide", 1} }, -26.0f, -63.0f,
                { tell("Haska and the others are scattered down the road, chasing the wagon guards. You're alone when the werewolf in the grey mantle steps out of the grass."),
                  say("Skarn Grey-Hide", "The Earthborn from the cages. You walk like you think you're free.") },
                { tell("The fight is short. You end it on your back."),
                  say("Skarn Grey-Hide", "The Broker wants you whole. Lucky."),
                  tell("He takes your carbine and slings it across his back."),
                  say("Skarn Grey-Hide", "Come and get it.") });
            e.endsAtPlayer = 0.2f;
            z[kSteppe].encounters.push_back(e);
        }
        return z;
    }

    // Story enemies who come at your own level wherever you meet them, so every fight with
    // them feels close (STORYBOARD.md section 5, item 3), instead of the zone's level range.
    static bool scalesToPlayer(const std::string& name) { return name == "Skarn Grey-Hide" || name == "Proctor Dunmore"; }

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
                    tell("A lizardman with a crest of red spines is hauling the chute wider.") },
                  { tell("You fire. Green light flares under its scales, and it folds over the rail."),
                    tell("Five.") } },
              },
              { cam(tell("The header's still running at midnight."), "world", {-48, 16, 34}, {12, 3, -2}, {-42, 13, 28}, {14, 4, 0}, 9.0f, "black_in"),
                cam(tell("You can hear it from the silo line, a mile off across the stubble. The Petersens are racing the weather on their last forty acres."), "world", {26, 5, 16}, {40, 2, 32}, {29, 4.5f, 19}, {40, 2, 32}, 8.0f),
                cam(tell("Harvest week on the plains means nobody sleeps. Not the farmers, not the truckies, and not the levy."), "world", {-16, 2.5f, -9}, {-8, 7, -21}, {12, 2.5f, -9}, {20, 7, -21}, 9.0f),
                cam(say("Sgt. Rewi", "Farmer. What's that noise?"), "pair:Sgt. Rewi", {0.55f, 1.66f, 2.1f}, {0, 1.5f, 0}, {0.45f, 1.64f, 1.8f}, {0, 1.5f, 0}, 6.0f),
                say("You", "Petersens' header, Sarge. Reel bearing's on its way out."),
                say("Sgt. Rewi", "See? Useful."),
                cam(say("Pvt. Hale", "I could've told him it was a bearing."), "pair:Pvt. Hale", {-0.55f, 1.66f, 2.1f}, {0, 1.5f, 0}, {-0.45f, 1.64f, 1.8f}, {0, 1.5f, 0}, 6.0f),
                cam(say("Sgt. Rewi", "You grew up above a laundromat."), "pair:Sgt. Rewi", {0.55f, 1.66f, 2.1f}, {0, 1.5f, 0}, {0.45f, 1.64f, 1.8f}, {0, 1.5f, 0}, 6.0f),
                say("Pvt. Hale", "Next to a farm."),
                say("Sgt. Rewi", "Across the road from a farm supply store."),
                say("Pvt. Hale", "Which is basically a farm."),
                // The intake exchange (Story Bible v2; "the collective" per book canon, 16 Nov). STORYBOARD.md P1.
                cam(tell("Past the Petersens' boundary, one cottage light is still burning. The family on the back block came over the line from the collective in spring, with two kids and a handcart."), "world", {-14, 3, 10}, {45, 2, 48}, {-10, 3, 13}, {45, 2, 48}, 9.0f),
                cam(say("Pvt. Hale", "Their eldest turns twelve next month. That's why they ran."), "pair:Pvt. Hale", {0.55f, 1.66f, 2.1f}, {0, 1.5f, 0}, {0.45f, 1.64f, 1.8f}, {0, 1.5f, 0}, 6.0f),
                say("You", "Ran from what?"),
                cam(say("Pvt. Hale", "The intake. The collective takes them at twelve. Says it's so they eat. Family gets a stipend. Nobody ever says where the kid goes."), "pair:Pvt. Hale", {0.3f, 1.62f, 1.3f}, {0, 1.55f, 0}, {0.25f, 1.6f, 1.05f}, {0, 1.55f, 0}, 9.0f),
                cam(say("Sgt. Rewi", "Eyes on the line, Corin."), "pair:Sgt. Rewi", {0.4f, 1.65f, 1.5f}, {0, 1.55f, 0}) } },

            // 1 - Act 1: The Collar --------------------------------------------------------
            { "Act 1: The Collar", "The Horizon Steppe", "The Den", 3, 10,
              { "Haska", "Mother Vell", "Ennis Marlow", "Ardan", "Sister Mary", "The Collar-Smith", "Tamsin" },
              { {R::WEREWOLF, C::FOOT_SOLDIER, "Werewolf Raider", 1}, {R::KOBOLD, C::FOOT_SOLDIER, "Kobold Packrunner", 2} },
              {
                { "camp_raid", "The Raid", EncounterKind::FIGHT,
                  { {R::BOUDA, C::FOOT_SOLDIER, "Bouda Guard", 2} },
                  true,
                  { tell("The bear reaches your cage and pulls the door off like a lid. You're out."),
                    tell("A bouda comes at you out of the smoke, chains swinging, and you have nothing but your hands and a collar that drinks whatever your hands try to do.") },
                  { // DRAFT interrupt (DIALOGUE_AND_STANDING §6): blue, always open.
                    witnessed(interrupt(tell("When it's down, Mary's at the gap in the wall, helping an old woman over the rubble. She waves you on."),
                        "Help them over", Standing::Tone::Mercy, {Tr::Kind}, Sz::Notable, {"helped_at_gap"},
                        { tell("You take the old woman's other arm. Between you, she's over the rubble in three steps."),
                          tell("Mary gives you a quick look, and a nod.") }), {"Sister Mary"}) } },
                { "arms_wagons", "The Arms Wagons", EncounterKind::DUNGEON,
                  { {R::KOBOLD, C::FOOT_SOLDIER, "Wagon Hand", 3}, {R::WEREWOLF, C::FOOT_SOLDIER, "Wagon Guard", 2},
                    {R::ORC, C::CAPTAIN, "The Collar-Master", 1} }, /* a heavy boss, the first you can collar (Simulation::collarThrow) */
                  false,
                  { tell("The tribute wagons stand in a ring for the night, tarps lashed down tight."), // DRAFT
                    say("Haska", "Whatever they're guarding that hard, I want to see it.") },          // DRAFT
                  { tell("The Collar-Master goes down among the crates."),                             // DRAFT
                    tell("Chained to the last wagon is an Ironblood smith, iron bands clamped round both his arms.") } }, // DRAFT
                { "the_pens", "The Pens", EncounterKind::RAID,
                  { {R::BOUDA, C::FOOT_SOLDIER, "Pen Guard", 2}, {R::WEREWOLF, C::CAPTAIN, "Skarn Grey-Hide", 1} },
                  false,
                  { tell("The resistance hits the camp at moonrise. Every cage in the pens is full."),     // DRAFT
                    // DRAFT interrupt (§6): red, cut him off mid-speech. Skarn loves it (he's enjoying the hunt).
                    witnessed(interrupt(say("Skarn Grey-Hide", "The Earthborn came back. Good. I like it when they come back."),
                        "Hit him first", Standing::Tone::Iron, {Tr::Brave, Tr::Ruthless}, Sz::Notable, {"hit_skarn_first"},
                        { tell("You don't let him finish. You're across the ground and into him before the pen guards move."),
                          say("Skarn Grey-Hide", "Ha! Yes. Like that.") }), {"Haska"}) }, // DRAFT
                  { tell("Skarn breaks off at the palisade and goes over it. Your carbine is still across his back."),   // STORYBOARD.md A1.8: he escapes (needs encounter code: break off at his last third)
                    tell("At the edge of the camp, a closed wagon waits. The man in the fine coat is watching from inside."),
                    say("The Broker", "Mark it. Earthborn, collar broken, worth watching."),
                    tell("The wagon is driven off into the dark. The cages open, one by one."),
                    // The boy and his mother (claude/placeholder-designs.md section 8) [placeholder]: the back block was
                    // carried through the light after you. Won back at the Proctor's line, both are here; given up, only
                    // she is, looking for him (a hook for the collective's camp later).
                    unlessSet("gave_up_boy", tell("In the last cage, a woman holds a boy against her side. You know them both: the back block, the night the line held.")),
                    unlessSet("gave_up_boy", say("The Mother", "It's you. They took the whole back block through the light after you went. We thought you were dead.")),
                    unlessSet("gave_up_boy", say("The Boy", "Your hands were glowing again, on the wall. I saw.")),
                    unlessSet("gave_up_boy", ask("The Mother", "Where do we even go from here?", {
                        traits(pick("Stay with the resistance. Stay near me.", ChoiceTone::FRIENDLY, {"boy_with_you"},
                            { say("The Mother", "Near you. Yes. He'd like that more than he'll say."),
                              tell("The boy pretends not to hear. He stands a little closer anyway.") }), {Tr::Kind}, Sz::Notable),
                        traits(pick("The Free Cities. Mary says they take in Earthborn.", ChoiceTone::FRIENDLY, {"boy_to_free_cities"},
                            { say("The Mother", "Then that's where we'll be. Find us when this is done."),
                              say("The Boy", "You'll come? Promise.") }), {Tr::Practical, Tr::Honest}),
                        traits(pick("Anywhere but here. I can't look after you.", ChoiceTone::APATHETIC, {"boy_sent_off"},
                            { tell("She nods as if she'd expected it. The boy doesn't look back.") }), {Tr::Dismissive}) })),
                    onlyIf("gave_up_boy", tell("In the last cage, a woman sits alone. You know her: the back block. Her son isn't with her.")),
                    onlyIf("gave_up_boy", say("The Mother", "They took him through the light before us. The collective's people. If you see him, he's twelve now. Tell him I'm looking.")),
                    onlyIf("gave_up_boy", say("You", "I will.")) },
                  { say("Skarn Grey-Hide", "Pack! To me!"), tell("Werewolves pour over the palisade.") },  // DRAFT
                  { tell("Skarn tears off his grey mantle. He isn't calling the pack any more.") },       // DRAFT
                  { {R::WEREWOLF, C::FOOT_SOLDIER, "Werewolf Raider", 1} } },
              },
              {} },
        });
        return z;
    }

    // The first fight's third lesson: the magic wakes, and the player says which element it answers to
    // (the collar's scene doesn't ask again). DRAFT.
    static std::vector<StoryBeat> magicWakes() {
        using namespace story;
        return { tell("His next blow jars your arm to the shoulder. Underneath the pain, your palms are warm."),
                 ask("", "The warmth answers to one element. Which?", {
                    pick("Fire", ChoiceTone::NONE, { "affinity_fire", "earth_magic" }, { tell("It pours and bursts.") }),
                    pick("Water", ChoiceTone::NONE, { "affinity_water", "earth_magic" }, { tell("It flows, freezes and anchors.") }),
                    pick("Earth", ChoiceTone::NONE, { "affinity_earth", "earth_magic" }, { tell("It rises and holds.") }),
                    pick("Wind", ChoiceTone::NONE, { "affinity_wind", "earth_magic" }, { tell("It gusts and flings.") }) }) };
    }

    static const std::vector<Quest>& quests() {
        using namespace story;
        using R = MonsterRace;
        static const std::vector<Quest> q = [] {
            std::vector<Quest> v;
            const int P = kSiloLine, A = kSteppe;

            // --- Prologue ---------------------------------------------------------------
            // The opening: the lessons' fight, straight after the arrival lines (DRAFT, Cameron 29 Nov).
            Quest block = scene(P, "p_back_block", "The Back Block", "", { clear("back_block", "Get to the family off the back block") });
            block.offer = {
                cam(tell("Past the Petersens' boundary, the cottage light goes out. Three torches come on in the paddock and start to run."), "world", {-14, 3, 10}, {45, 2, 48}, {-12, 3, 12}, {40, 2, 44}, 7.0f),
                say("Pvt. Hale", "Sarge, the family's out on the stubble. Someone's chasing them."),
                say("Sgt. Rewi", "Farmer, you're nearest. Get to them. Hale and I'll hold the post in case there's more.") };
            block.complete = {
                sayUnless("gave_up_boy", "Sgt. Rewi", "I'll get them inside and give them something hot. Good work, Farmer."),
                sayIf("fought_for_pride", "Sgt. Rewi", "Next time, try being angry before he's rude to you."),
                sayIf("gave_up_boy", "Sgt. Rewi", "I had the glasses on you, Farmer. I saw what you let them do."),
                sayIf("gave_up_boy", "Sgt. Rewi", "I'll get the three of them inside. You stay out here.") };
            block.rewardXP = 40;
            block.skipIfStarted = "p_wolves";   // saves made before the opening was added are past it
            v.push_back(block);

            // A plain fight before the night goes wrong (DRAFT, Cameron 22 Nov).
            Quest wolves = quest(P, "p_wolves", "The Boundary Fence", QuestType::MAIN, "Sgt. Rewi", "p_back_block",
                { clear("boundary", "Drive the wolves off the Petersens' ewes") }, 40, 5);
            wolves.offer = {
                say("Sgt. Rewi", "Hear that? Not the header. The Petersens' dogs are going spare."),        // DRAFT
                say("Sgt. Rewi", "Something's at the ewes on the boundary fence. Go and see to it, Farmer."),   // DRAFT
                tell("He takes three small red bottles off his belt and puts them in your hand."),              // DRAFT (the healing potion, Cameron 17 Dec)
                say("Sgt. Rewi", "Healing draught. Tastes like a battery. Get clear before you drink it, or you'll be wearing it.") };   // DRAFT
            wolves.waitingLine = "The boundary fence, Farmer. Past the paddock gate.";   // DRAFT
            wolves.autoComplete = true;
            wolves.complete = {
                say("Pvt. Hale", "Wolves. This far down the plains."),      // DRAFT
                say("Sgt. Rewi", "Dry year. They're hungry. Back to me, Farmer.") };   // DRAFT
            wolves.skipIfStarted = "p_harvest";   // saves made before this fight was added are past it
            v.push_back(wolves);

            // The first boss, straight after the wolves (DRAFT, Cameron 17 Dec): won or lost, the story goes on.
            Quest proctor = scene(P, "p_proctor", "The Proctor", "p_wolves", { clear("proctor", "Face the man from the truck") });
            proctor.offer = {
                say("Pvt. Hale", "Sarge, that truck's back. Paddock track, lights out."),
                say("Sgt. Rewi", "One man this time. Then he's somebody. Keep him busy, Farmer, we're coming round.") };
            proctor.rewardXP = 60;
            proctor.skipIfStarted = "p_harvest";   // saves made before this fight was added are past it
            v.push_back(proctor);

            Quest harvest = quest(P, "p_harvest", "Harvest Week", QuestType::MAIN, "Sgt. Rewi", "p_proctor",
                { talkTo("Sister Mary", {
                    tell("At the end of the row, the lamp is on over the door of the Vigil depot."),
                    tell("Sister Mary stands under it with her ledger, waiting on a grain train that's running late."),
                    say("Pvt. Hale", "Goodnight, Sister."),
                    say("Sister Mary", "Goodnight, Corin.") }) }, 40, 5);
            harvest.offer = { say("Sgt. Rewi", "Walk the line to the depot. Make sure the Sister's train isn't sitting out there in the dark.") };
            harvest.waitingLine = "The depot, Farmer. End of the row.";
            harvest.complete = {
                cam(tell("You carry a levy-issue carbine older than you are. In the pouch on your hip sit six charged rounds: mana-steel cores in ward jackets."), "player", {1.0f, 1.6f, 1.7f}, {0, 1.3f, 0}, {0.7f, 1.55f, 1.3f}, {0, 1.3f, 0}, 8.0f),
                tell("They're the only bullets in the city that can kill what comes through a rift. Nothing's ever come through here."),
                cam(tell("The header stops."), "world", {30, 4, 22}, {40, 2.2f, 32}, {31, 3.8f, 23}, {40, 2.2f, 32}, 5.0f, "header_stop"),
                cam(tell("Out at the Petersens' place, the dogs start up. All of them at once."), "world", {18, 2.5f, 24}, {48, 3, 46}, {21, 2.5f, 26}, {48, 3, 46}, 6.0f, "dogs"),
                cam(tell("Your ears pop. Grain dust lifts off the silo roofs and streams sideways, toward a point above silo seven where there's nothing at all."), "world", {12, 1.8f, -5}, {33, 14, -21}, {16, 1.8f, -6}, {33, 20, -21}, 7.0f, "shake"),
                cam(tell("Then there's something. A line of light draws itself down the sky, thin as fencing wire."), "world", {16, 3, -2}, {33, 34, -21}, {17, 3, -3}, {33, 30, -21}, 8.0f, "rift_open"),
                cam(tell("Something steps through onto the lip of the tear, tall and scaled, and tastes the air. From the other side, a great many voices answer."), "world", {24, 12, -8}, {33, 28, -21}, {26, 13, -10}, {33, 26, -21}, 7.0f),
                cam(say("Pvt. Hale", "They're here for the wheat."), "pair:Pvt. Hale", {0.55f, 1.66f, 2.1f}, {0, 1.5f, 0}, {0.45f, 1.64f, 1.8f}, {0, 1.5f, 0}, 5.0f),
                cam(say("Sgt. Rewi", "Then they can't have it. Hale, Farmer, on me. Sister, get inside and bar the door."), "pair:Sgt. Rewi", {-0.55f, 1.66f, 2.1f}, {0, 1.5f, 0}, {-0.45f, 1.64f, 1.8f}, {0, 1.5f, 0}, 6.0f),
                say("Sister Mary", "Yes, Sergeant."),
                say("Sgt. Rewi", "To the silos. Move!") };   // DRAFT: the fight is at the silo row
            v.push_back(harvest);

            Quest rounds = scene(P, "p_six_rounds", "Six Rounds", "p_harvest", { clear("gantry", "Hold the silo gantry") });
            rounds.complete = {
                cam(tell("A man in an oilskin coat walks out of the dark with two short knives, and the orc in front of Rewi drops before you see him move."), "player", {-2.5f, 1.8f, -2.5f}, {0, 1.2f, 4}, {-2.2f, 1.7f, -2.0f}, {0, 1.2f, 4}, 7.0f),
                say("Hermes", "Evening. Wardens. Well, a Warden. Call me Hermes. Please don't salute."),
                cam(tell("Then he's gone, up the side of silo seven."), "world", {22, 2, -8}, {33, 12, -21}, {23, 2, -9}, {33, 18, -21}, 6.0f) };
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
                    cam(tell("You run the line to the depot for more rounds. A lizardman lies dead across the doorway with its own blade in its chest."), "world", {-32.5f, 1.7f, 4.5f}, {-38, 0.8f, -1}, {-34, 1.6f, 3}, {-38, 0.8f, -1}, 7.0f),
                    cam(tell("Inside, Sister Mary is on her knees, gathering spilled papers."), "Sister Mary", {1.2f, 1.55f, 1.9f}, {0, 1.4f, 0}, {0.9f, 1.5f, 1.5f}, {0, 1.4f, 0}, 7.0f),
                    say("You", "Are you hurt?"),
                    cam(say("Sister Mary", "No. Mind the door."), "Sister Mary", {0.35f, 1.45f, 1.2f}, {0, 1.4f, 0}, {0.32f, 1.45f, 1.1f}, {0, 1.4f, 0}, 5.0f),
                    cam(tell("You don't think about it until much later."), "Sister Mary", {0.3f, 1.45f, 1.15f}, {0, 1.42f, 0}, {0.22f, 1.45f, 0.9f}, {0, 1.42f, 0}, 10.0f) }) });
            left.offer = { say("Sgt. Rewi", "Farmer! Rounds from the depot, now!") };
            left.complete = {
                cam(tell("On the silo roof, light crawls along the edge of the tear like a lit fuse. Hermes has done something to it."), "world", {18, 4, -3}, {33, 32, -21}, {19, 4, -4}, {33, 30, -21}, 8.0f, "rift_close"),
                cam(tell("It starts to close, and as it closes, it pulls. It's the whole world leaning one way: grain, nets, kobolds, the gantry rail."), "world", {-27, 2.5f, 9}, {20, 12, -21}, {-25, 2.5f, 7}, {20, 12, -21}, 6.0f, "shake"),
                cam(tell("Your boots slide."), "player", {1.0f, 0.5f, 1.2f}, {0, 0.2f, 0}, {1.1f, 0.45f, 1.0f}, {0, 0.2f, 0}, 4.0f),
                cam(say("Sgt. Rewi", "Hold on to each other! Nobody gets left over there!"), "player", {-2, 1.8f, 2.5f}, {0, 1.3f, 0}, {-1.8f, 1.7f, 2.2f}, {0, 1.3f, 0}, 5.0f, "shake"),
                cam(tell("Hale grabs your jacket. You grab Rewi's arm. The depot door tears off its hinges, and something small and dark in a nun's habit goes past you into the light."), "player", {1.2f, 1.5f, 1.2f}, {0, 1.3f, 0}, {0.8f, 1.5f, 0.8f}, {0, 1.3f, 0}, 7.0f),
                cam(tell("Below, at the rail, Hermes looks up. For the first time tonight he isn't smiling."), "world", {30, 1.5f, -12}, {33, 20, -21}, {30.5f, 1.5f, -12.5f}, {33, 22, -21}, 6.0f),
                say("Hermes", "Keep your heads down! I'll come and find you!"),
                cam(tell("The night folds shut."), "world", {10, 2, -2}, {33, 30, -21}, {11, 2, -3}, {33, 30, -21}, 4.0f, "white_out") };
            left.rewardXP = 80;
            left.completeFlags = { "seeds_v2" };   // left the prologue with the three seeds in the game
            left.travelToZone = A;
            v.push_back(left);

            // --- Act 1: The Collar -----------------------------------------------------
            Quest wake = scene(A, "a1_wake", "The Collar", "p_left");
            wake.offer = {
                cam(tell("It's the cold that wakes you. Iron, at your throat."), "player", {0.45f, 1.62f, 0.85f}, {0, 1.5f, 0}, {0.4f, 1.6f, 0.75f}, {0, 1.5f, 0}, 7.0f, "black_in"),
                tell("A band of dark metal sits snug around your neck. No clasp. No hinge. A single raised rune at the front hums when you swallow."),
                cam(tell("You're in a cage of iron bars lashed to a wagon bed. Grass to the horizon, a bruise-coloured sky, two thin moons."), "player", {3.5f, 2.5f, 3.5f}, {0, 1, 0}, {5, 3.5f, 5}, {0, 1.4f, 0}, 9.0f),
                say("Pvt. Hale", "Morning. Good news. I found the wheat."),
                tell("He's in the next cage, propped against grain sacks stamped with the Canterbury co-op logo. He's wearing a collar too."),
                say("You", "Where's Rewi?"),
                say("Pvt. Hale", "Haven't seen him. Haven't seen anyone. Except the Sister."),
                tell("Mary sits very straight with her ledger in her lap. Her collar looks wrong on her, like a bridle on a church."),
                say("Ennis Marlow", "Don't pull at it. Twenty years. You stop noticing. Mostly. Ennis Marlow. Frostharbour, once."),
                say("You", "What is it?"),
                say("Ennis Marlow", "A promise. Theirs, not yours. Cast without leave and it bites."),
                sayUnless("earth_magic", "You", "I can't cast."),
                sayUnless("earth_magic", "Ennis Marlow", "Not yet."),
                sayIf("earth_magic", "You", "I only started last night."),                                   // DRAFT (the opening fight)
                sayIf("earth_magic", "Ennis Marlow", "Then you'll know what it's taking."),              // DRAFT
                tell("Your hands are warm. The rune at your throat hums, and the warmth drains out of your palms like water down a plughole."),
                say("Ennis Marlow", "That. That's it biting."),
                tell("Mary is watching your hands. She doesn't look surprised."),
                tell("A bouda walks the line of cages with a tally board, spare collars clinking at her hip. A man in a fine coat walks beside her, buying."),
                tell("A step behind him walks a werewolf in a mantle of stitched grey hides, one ear missing."),
                say("The Broker", "This one. Earthborn, and earth-touched. The Deep pays double for those."),
                say("Pvt. Hale", "Hey. We're a set. You can't split a set."),
                tell("They roll him away. He twists round to keep you in sight."),
                say("Pvt. Hale", "Farmer! You're on dishes till I get back!"),
                say("Sister Mary", "We'll get him back."),
                say("Ennis Marlow", "Then whatever you're going to do, do it tonight.") };
            wake.rewardXP = 40;
            v.push_back(wake);

            Quest raid = scene(A, "a1_raid", "The Raid", "a1_wake", { clear("camp_raid", "Survive the raid") });
            // The cutscene (docs/CUTSCENES.md, "The raid"): each beast is hidden until its cue, then comes
            // in from beyond the east wall to its place (Renderer::raidEntry_). The "ground" anchor's heights are
            // above the ground under each point. In the wolf's shots the others aren't drawn (raidSolo_).
            raid.offer = {
                cam(tell("Night. The steppe has gone quiet."), "ground", {58, 1.8f, -18}, {78, 2.2f, -9}, {58.6f, 1.9f, -18.3f}, {78, 2.4f, -9.5f}, 4.0f, "raid_hush"),
                cam(tell("Then something roars, and the palisade at the edge of the camp explodes inward."), "ground", {58, 7.0f, -14}, {77, 1.5f, -10}, {59, 7.2f, -14.5f}, {77, 2.0f, -10}, 3.0f, "raid_breach"),
                cam(tell("A lion the size of a cart horse comes through the gap."), "ground", {62, 1.2f, -6}, {80, 1.8f, -9}, {62.5f, 1.2f, -6.3f}, {76, 1.6f, -9}, 3.0f, "beast:lion"),
                cam(tell("Behind it, a bear tears a wagon off its wheels."), "ground", {60, 5.0f, -18}, {80, 1.0f, -10}, {60.5f, 5.0f, -17.6f}, {70, 1.0f, -10.4f}, 3.5f, "beast:bear"),
                cam(tell("Behind the bear comes an elephant."), "ground", {72, 1.0f, -21}, {94, 4.5f, -14}, {72.4f, 1.0f, -21.2f}, {84, 4.0f, -13}, 5.0f, "beast:vell"),
                cam(tell("A great grey wolf lands on top of your cage. Its eyes are pale gold, and they're looking at you."), "ground", {60.3f, 3.8f, -15.7f}, {67, 5.2f, -13}, {60.6f, 3.8f, -15.5f}, {66.0f, 4.8f, -12.2f}, 3.0f, "beast:wolf"),
                cam(say("Grey Wolf", "Earthborn. Can you walk?"), "ground", {62.4f, 4.8f, -15.2f}, {65.6f, 5.3f, -12.3f}, {62.6f, 4.8f, -15.0f}, {65.6f, 5.3f, -12.3f}, 4.0f),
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
                sayIf("went_back", "Haska", "This one went back for the old man. Leashes don't do that."),
                sayIf("went_back", "Ardan", "Leashes do whatever they're told."),
                sayUnless("went_back", "Ardan", "This one ran. Haska had to go back for the old man."),
                sayUnless("went_back", "Haska", "Everyone runs, the first time."),
                witnessed(ask("Mother Vell", "What are you, child?", {
                    traits(pick("A soldier. Levy, from a free city on Earth.", ChoiceTone::FRIENDLY, {}, {}), {Tr::Honest}, Sz::Notable),
                    traits(pick("Someone who's going to pull that camp apart.", ChoiceTone::AGGRESSIVE, {}, {}), {Tr::Brave, Tr::Ruthless}, Sz::Notable),
                    traits(pick("Tired. Ask me in the morning.", ChoiceTone::APATHETIC, {}, {}), {Tr::Funny, Tr::Dismissive}) }),
                    {"Ardan", "Haska"}),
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

            // STORYBOARD.md A1.3b: the carbine comes back from the camp's loot, so Skarn can take it.
            Quest carbine = scene(A, "a1_carbine", "One Shot Left", "a1_deliberation");
            carbine.offer = {
                tell("The bears drag the camp's loot into the den: axes, chains, tally boards, a crate of grain sacks with the Canterbury co-op logo. Your levy carbine is on top."),
                say("Haska", "This smells of you. And of the fire on the other side."),
                tell("One charged round is still in the chamber. The rest are gone."),
                say("Haska", "Is that a weapon?"),
                say("You", "It was. One shot left."),
                say("Haska", "Then save it for someone who deserves it.") };
            carbine.completeFlags = { "has_carbine" };
            carbine.skipIfStarted = "a1_smith";
            v.push_back(carbine);

            Quest tribute = quest(A, "a1_tribute", "The Arms Tribute", QuestType::MAIN, "Haska", "a1_carbine",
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

            // STORYBOARD.md A1.4b / BROKER_AND_SKARN.md scene 2: the unwinnable fight on the road
            // (encounter skarn_road, endsAtPlayer), then back to Haska at the den.
            Quest beating = scene(A, "a1_first_beating", "The First Beating", "a1_tribute",
                { clear("skarn_road", "Catch up with Haska on the road") });
            beating.autoComplete = false;
            beating.turnIn = "Haska";
            beating.complete = {
                say("Haska", "You're alive. That's the main thing."),
                say("You", "He took my carbine."),
                say("Haska", "Then that's the second thing.") };
            beating.completeFlags = { "skarn_has_carbine" };
            beating.rewardXP = 80;
            beating.skipIfStarted = "a1_smith";   // a save already past it doesn't go back
            v.push_back(beating);

            Quest smith = quest(A, "a1_smith", "The Collar-Smith", QuestType::DUNGEON, "Haska", "a1_first_beating",
                { clear("arms_wagons", "Raid the arms wagons"),
                  talkTo("The Collar-Smith", {
                      say("The Collar-Smith", "You want to know who made these? He made us. He banded us first, so we'd never choose to leave. Then he made these."),
                      say("The Collar-Smith", "Barzuel collars every human mage in his service. The rest he sells to the host, and to every Judge."),
                      tell("He touches the old iron band on his arm, the way Ennis touches his collar."),
                      // DRAFT (DIALOGUE_AND_STANDING): the first blue and red responses, at Act 1's threshold.
                      witnessed(ask("The Collar-Smith", "So. What happens to me now?", {
                          giving(traits(mercy(pick("You're free. Nobody puts a band on you again.", ChoiceTone::FRIENDLY, { "smith_trusts" },
                              { say("The Collar-Smith", "...Then take this. I kept it back from the Collar-Master. It's more yours than mine."),
                                tell("He presses a mana stone into your hand, warm from his pocket.") }), Standing::actThreshold(1)),
                              {Tr::Kind}, Sz::Notable), {{11, 1}}),
                          giving(traits(iron(pick("You work for us now. Or you go back on the wagons.", ChoiceTone::AGGRESSIVE, { "smith_cowed" },
                              { say("The Collar-Smith", "...There's steel under the false floor of the third wagon. Take it. Take it."),
                                tell("He doesn't look at you again.") }), Standing::actThreshold(1)),
                              {Tr::Ruthless}, Sz::Notable), {{1, 3}}),
                          traits(pick("That's up to the beasts.", ChoiceTone::NONE, {},
                              { say("The Collar-Smith", "Then I'll wait. I'm good at that.") }), {Tr::Practical}) }),
                          {"Ennis Marlow", "Haska"}) }) }, 300, 40);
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
                sound(tell("You close your eyes and pull. The rune at your throat hums, then whines."), "collar_hum"),        // DRAFT
                tell("Past empty, the world goes grey at the edges. You keep pulling."),                 // DRAFT
                sound(tell("The collar cracks like ice on a trough, and the warmth in your hands doesn't drain this time."), "collar_crack"), // DRAFT
                sayIf("earth_magic", "", "Everything the collar has taken since the cage comes back at once."),   // DRAFT (chosen in the opening fight)
                unlessSet("earth_magic", ask("", "Something under your skin wakes all the way. It answers to one element.", {
                    pick("Fire", ChoiceTone::NONE, { "affinity_fire" }, { tell("It pours and bursts.") }),
                    pick("Water", ChoiceTone::NONE, { "affinity_water" }, { tell("It flows, freezes and anchors.") }),
                    pick("Earth", ChoiceTone::NONE, { "affinity_earth" }, { tell("It rises and holds.") }),
                    pick("Wind", ChoiceTone::NONE, { "affinity_wind" }, { tell("It gusts and flings.") }) })),
                say("Ennis Marlow", "The first. You're the first.") }; // DRAFT
            v.push_back(breakIt);

            // STORYBOARD.md A1.7: Mother Vell keeps her word, and the world opens (the free-play switch).
            Quest sleep = scene(A, "a1_where_we_sleep", "Where We Sleep", "a1_break");
            sleep.offer = {
                say("Mother Vell", "You kept your side. Now we keep ours."),
                tell("She hangs your collar on a thorn at the mouth of a side ravine. There are no others there yet."),
                say("Mother Vell", "That's where we sleep. Now you know."),
                say("Haska", "It's mostly mud. We were hoping you'd be disappointed."),
                say("Ardan", "I'd still have waited another week."),
                say("Haska", "He'd have waited a year."),
                say("Ardan", "A year, then."),
                say("Mother Vell", "Hear me, child. You owe us nothing now. The collar's gone, and so is the debt."),
                say("Mother Vell", "Havenmere is east, past the downs. People make lives there. Some of them even make good ones."),
                witnessed(ask("Mother Vell", "Or you stay, and fight, and the pay stays terrible.", {
                    traits(pick("I'm staying. Hale's out there.", ChoiceTone::FRIENDLY, { "stay_resistance" }, {}), {Tr::Brave, Tr::Kind}, Sz::Notable),
                    traits(pick("I need to see Havenmere first.", ChoiceTone::APATHETIC, { "free_path" }, {}), {Tr::Practical}),
                    traits(pick("Can I do both?", ChoiceTone::NONE, { "both_paths" },
                         { say("Haska", "Both. The Earthborn wants both. I like this one.") }), {Tr::Funny}) }),
                    {"Haska", "Ardan"}),
                say("Mother Vell", "The chains have held longer than any of us have lived. They'll hold a while longer. Come back when you're ready.") };
            sleep.completeFlags = { "free_play" };
            sleep.skipIfStarted = "a1_pens";
            sleep.rewardXP = 60;
            v.push_back(sleep);

            Quest pens = quest(A, "a1_pens", "The Pens", QuestType::RAID, "Mother Vell", "a1_where_we_sleep",
                { clear("the_pens", "Raid: The Pens") }, 600, 80);
            pens.offer = {
                say("Mother Vell", "One collar broken. Now we know it can be done."),               // DRAFT
                say("Mother Vell", "The pens hold every captive the host has left. We take them all, tonight.") }; // DRAFT
            pens.waitingLine = "The pens. Tonight.";
            pens.complete = {
                tell("The cages stand open. Mary walks the line of freed captives with her ledger, counting. When she gets to the end, she goes back and counts them again."),
                say("Sister Mary", "Forty-three. Nobody left."),
                tell("Before he goes back to the Deep, the collar-smith stops beside you."),
                say("The Collar-Smith", "Every collar in Eden hangs on two chains. Nobody's ever seen where they go."),
                say("You", "Come with us. You're free."),
                say("The Collar-Smith", "I'm banded. Nobody in the Deep is free until the bands come off. I'll keep my anvil warm till then."),
                say("You", "I never asked your name."),
                say("The Collar-Smith", "Harrow. Nobody's used it in a long time."),
                tell("He walks west, toward the Anvil Range. He doesn't look back.") };
            pens.completeFlags = { "smith_gone", "harrow_named" };
            v.push_back(pens);

            // STORYBOARD.md A1.9 / COMPANIONS.md: Tarrow, Haska's sister's son, the beast companion.
            Quest tarrow = scene(A, "a1_tarrow", "Tarrow", "a1_pens");
            tarrow.offer = {
                tell("A young wolf keeps turning up wherever you are: at the stream, at the forge, at the den mouth. He doesn't say anything. He just looks."),
                say("You", "Can I help you?"),
                say("Tarrow", "Why do you walk on two legs? It looks slow."),
                say("Haska", "That's Tarrow. My sister's son. He's decided you're interesting. I'm sorry.") };
            tarrow.completeFlags = { "tarrow_met" };
            v.push_back(tarrow);

            // --- Mary's test, step 1 (hidden: no marker until the garden) --------------
            Quest thread = quest(A, "mary_thread", "Thread", QuestType::SIDE, "Sister Mary", "a1_deliberation",
                { talkTo("Haska", {
                    say("Haska", "Thread? There was cloth on the wagons we turned over. Take what she needs.") }) }, 50, 0);
            thread.hidden = true;
            thread.blockedByFlag = "mary_closed";
            // Offered only after two of the three prologue seeds (STORYBOARD.md A-Mary, section 5 item 12).
            thread.requiresSome = { "templar_p", "sentinel_p", "warden_p" };
            thread.requiresSomeCount = 2;
            thread.requiresSomeOnlyWith = "seeds_v2";   // saves that left the prologue before the seeds existed are let through
            thread.offer = {
                ask("Sister Mary", "The captives' clothes are in rags. If you come across any blue thread, I could mend them.", {
                    traits(pick("I'll find some.", ChoiceTone::FRIENDLY, {}, { say("Sister Mary", "Thank you.") }), {Tr::Kind}),
                    traits(pick("Mend them yourself.", ChoiceTone::AGGRESSIVE, { "mary_closed" }, { tell("She nods, and goes back to her ledger.") }), {Tr::Dismissive}, Sz::Notable),
                    traits(pick("If I see any.", ChoiceTone::APATHETIC, {}, { say("Sister Mary", "That's all I ask.") }), {Tr::Practical}) }) };
            thread.waitingLine = "Blue, if you can. It's for the captives.";
            thread.complete = {
                tell("Mary stitches by the stream, quick and neat."),
                say("Ennis Marlow", "That pattern. I've only seen it on the oldest Vigil banners."),
                say("Sister Mary", "It's a common stitch.") };
            thread.completeFlags = { "mary_1" };
            v.push_back(thread);

            // --- Side quests: escort, protect, eliminate, investigate, find items ----
            // Rewards: XP, gold, materials for the forge ({0 iron | 1 steel | 10 common /
            // 11 uncommon stone | 20 components, count}).
            auto addSide = [&](Quest q, std::vector<StoryBeat> offer, std::string waiting, std::vector<StoryBeat> done) {
                q.offer = std::move(offer); q.waitingLine = std::move(waiting); q.complete = std::move(done);
                v.push_back(q);
            };
            // Prologue.
            addSide(side(P, "s_dogs", "The Petersens' Dogs", "Pvt. Hale", "",
                    { visit("Check on the Petersens' header", {{37.0f, 29.0f}}, {{
                        tell("The header sits in the last of the wheat, engine ticking as it cools. The cab door hangs open."),
                        tell("In the stubble round it: small three-toed prints, a lot of them, all heading for the silos.") }}) },
                    40, 10, {{0, 1}}),
                { say("Pvt. Hale", "The Petersens' dogs have gone quiet. Dogs don't go quiet. Go and look, would you?") },
                "The header, out in the paddock.",
                { say("Pvt. Hale", "Prints. Little ones. Huh."), say("Pvt. Hale", "Probably foxes. Big foxes. With shoes.") });
            // Mary's path, Sentinel seed (STORYBOARD.md, prologue seeds): tell the truth about the missing round.
            addSide(side(P, "s_rounds", "Count Them Twice", "Sgt. Rewi", "p_six_rounds",
                    { visit("Pick up the spilled rounds", {{0.0f, -12.0f}, {15.0f, -11.0f}, {26.0f, -12.0f}}, {
                        { tell("A charged round in the stubble, its ward jacket still warm.") },
                        { tell("Another, half under a dead kobold's net.") },
                        { tell("Two more by seven's ladder. With the one still in your carbine, that's five.") } }) },
                    60, 15, {{10, 1}}),
                { say("Sgt. Rewi", "You fired them all, Farmer. Pick up what didn't hit. We don't get more.") },
                "Rounds, Farmer. Along the row.",
                { ask("Sgt. Rewi", "Six, Farmer?", {
                    pick("Five. I lost one in the dark.", ChoiceTone::NONE, { "sentinel_p" },
                         { say("Sgt. Rewi", "Then that's one on my name I'll have to explain to the depot."),
                           say("Sgt. Rewi", "Next time, count them twice.") }),
                    pick("Six, Sarge.", ChoiceTone::NONE, {},
                         { say("Sgt. Rewi", "Good."),
                           tell("At the depot door, Mary writes something in her ledger.") }) }) });
            addSide(side(P, "s_door", "Bar the Door", "Sister Mary", "p_six_rounds",
                    { clear("depot_door", "Hold the depot door") }, 80, 15, {{0, 1}}),
                { say("Sister Mary", "They'll come for the papers. I'd rather they didn't."), say("Sister Mary", "Stand at the door with me.") },
                "The door, please.",
                { say("Sister Mary", "Thank you. Nobody ever thinks to guard the paperwork.") });
            v.back().completeFlags = { "templar_p" };   // Mary's path, Templar seed
            // Mary's path, Warden seed (STORYBOARD.md): keep the back block family out of the patrol log.
            // TODO(coder): place the cottage gate spot; (44, 36) is a guess near the Petersens' header.
            addSide(side(P, "s_backblock", "The Back Block", "Pvt. Hale", "",
                    { visit("Check the light on the back block", {{44.0f, 36.0f}}, {{
                        tell("The cottage gate opens as you pass. A man in a farm coat steps out, keeping his voice down."),
                        sayIf("gave_up_boy", "Back Block Father", "You. You've got a nerve, coming up here."),
                        sayUnless("gave_up_boy", "Back Block Father", "You're levy. You keep a log, don't you? Of who's out here?"),
                        sayUnless("gave_up_boy", "You", "The sergeant does."),
                        say("Back Block Father", "The Trust reads those logs. They've got our name from the other side. If it's in your book, they'll send the van."),
                        sayUnless("gave_up_boy", "Back Block Father", "Please. We're not here."),
                        sayIf("gave_up_boy", "Back Block Father", "You gave them my boy. You owe me this much. We're not here.") }}) },
                    40, 10, {}),
                { say("Pvt. Hale", "There's still a light on at the back block. Go and see they're all right? I'll cover the line.") },
                "The cottage past the Petersens' boundary.",
                { ask("Sgt. Rewi", "Anything on the back block, Farmer?", {
                    pick("Nothing, Sarge.", ChoiceTone::NONE, { "warden_p" }, {}),
                    pick("A family. They came over the line.", ChoiceTone::NONE, {},
                         { tell("Rewi writes it in the patrol log."),
                           tell("Behind you, the cottage light goes out.") }) }) });
            v.back().turnIn = "Sgt. Rewi";

            // The Wanderer's Road (claude/gathering-brewing.md) [placeholder]: a secret line, out of the journal till its
            // first piece is found (Renderer::useObject starts it). Each map's secret holds a piece of the Wanderer's
            // set; the objective counts them (GATHER kind kWandererQuestKind, no beacon).
            {
                Quest road = quest(P, "secret_wanderer", "The Wanderer's Road", QuestType::SIDE, "", "secret", {}, 0, 0);
                QuestObjective o{ObjectiveType::GATHER, ""};
                o.value = kWandererQuestKind; o.required = 6; o.label = "Find the Wanderer's gear, one piece on every map";
                road.objectives = {o};
                v.push_back(road);
            }

            // Act 1.
            addSide(side(A, "s_sage", "Steppe Sage", "Tamsin", "a1_deliberation",
                    { visit("Gather steppe sage", {{-25.0f, 5.0f}, {-15.0f, -45.0f}, {-35.0f, -15.0f}, {-10.0f, 50.0f}, {5.0f, 85.0f}}, {
                        { tell("Grey-green sage, crushed under a bootprint. You take what's whole.") },
                        { tell("A clump by a dry wallow.") },
                        { tell("A good thick clump. It smells of rain.") },
                        { tell("Sage round a cairn of old stones.") },
                        { tell("The last of it, at the edge of the downs.") } }) },
                    180, 40, {{10, 2}}),
                { say("Tamsin", "The collars rub the skin raw. There's sage on the steppe that takes the sting out. Five clumps would do the whole den.") },
                "Five clumps. The grey-green kind.",
                { say("Tamsin", "That's the one. I'll have a salve by morning.") });
            addSide(side(A, "s_tamsin", "Tamsin's Walk", "Mother Vell", "s_sage",
                    { escort("Tamsin", 10.0f, 70.0f, "Walk Tamsin to the Drover track"), clear("tamsin_ambush", "Keep her safe on the track") },
                    220, 60, {{0, 2}}),
                { say("Mother Vell", "Tamsin's people drove cattle on the far side of the downs. A drover family will take her north."),
                  say("Mother Vell", "Walk her to the track. Stay close. The Bouda count their losses.") },
                "The Drover track, north and east.",
                { say("Mother Vell", "She's gone home. That's one."), tell("Down the bank, someone has left Tamsin's salve in a row of little pots.") });
            v.back().completeFlags = {"gone:Tamsin"};
            addSide(side(A, "s_salt", "The Salt Pan", "Ennis Marlow", "a1_deliberation",
                    { escort("Ennis Marlow", -40.0f, -30.0f, "Walk Ennis to the salt pan"), clear("salt_pan", "Drive off the rakers") },
                    200, 50, {{10, 2}}),
                { say("Ennis Marlow", "Twenty years in a cage. I'd like to see a horizon without bars across it. There's a salt pan south of here."),
                  say("Ennis Marlow", "Walk with me? My knees aren't what they were.") },
                "The salt pan. Slowly.",
                { say("Ennis Marlow", "Flat and white all the way to the edge. I'd forgotten the sky did that.") });
            addSide(side(A, "s_mouth", "Hold the Mouth", "Ardan", "a1_deliberation",
                    { clear("den_mouth", "Hold the den's mouth") }, 260, 70, {{0, 3}}),
                { say("Ardan", "The host sends scouts down the downs at dusk. If one sees the mouth of the den, we move or we die."),
                  say("Ardan", "Stand with me at the mouth. Prove the collar doesn't make you theirs.") },
                "The mouth of the den. South.",
                { say("Ardan", "You stood. I'll remember that.") });
            addSide(side(A, "s_cart", "The Salvage Cart", "Haska", "a1_deliberation",
                    { clear("salvage_cart", "Guard the cart") }, 240, 60, {{1, 1}}),
                { say("Haska", "A supply cart broke an axle on the arms road. The bears are bringing a harness, but the Bouda want it back."),
                  say("Haska", "Keep them off it until the bears get there.") },
                "The cart, south-west on the arms road.",
                { say("Haska", "Iron, cloth, two good axes. The smith will want the iron.") });
            addSide(side(A, "s_scar", "Old Scar", "Haska", "a1_tribute",
                    { clear("old_scar", "Hunt Old Scar") }, 300, 80, {{1, 1}, {11, 1}}),
                { say("Haska", "There's a werewolf the host calls Old Scar. He runs down anyone who gets out of the pens."),
                  say("Haska", "He's out on the eastern downs. Bring back what he's wearing.") },
                "The eastern downs. Old Scar.",
                { tell("You hand over the cut collars."), say("Haska", "Three people he caught. Three people we'll never find."),
                  say("Haska", "Thank you.") });
            addSide(side(A, "s_snares", "Snare Lines", "Ardan", "a1_deliberation",
                    { killRace(MonsterRace::KOBOLD, 8, "Clear the kobold snare crews") }, 200, 50, {{0, 3}}),
                { say("Ardan", "Kobolds string snares across the game trails. The cubs keep stepping in them."),
                  say("Ardan", "Eight of them, and the rest will learn.") },
                "Kobolds. Eight.",
                { say("Ardan", "The cubs can run again. Hm. Good work.") });
            addSide(side(A, "s_grin", "Spotted Grin", "Ardan", "a1_tribute",
                    { clear("spotted_grin", "Hunt the Bouda tracker") }, 280, 70, {{0, 2}, {11, 1}}),
                { say("Ardan", "One of the Bouda is a tracker. She's following the scent of everyone we freed. She calls herself Spotted Grin."),
                  say("Ardan", "West of the camp. End her before she finds the den.") },
                "The tracker, west of the camp.",
                { tell("You hand Ardan the tally board."), say("Ardan", "Your name, and no one else's left. They want you badly, Earthborn."),
                  say("Ardan", "Let them want.") });
            addSide(side(A, "s_wagon", "The Burned Wagon", "Mother Vell", "a1_deliberation",
                    { visit("Follow the burned wagon's trail", {{70.0f, -60.0f}, {85.0f, -80.0f}, {60.0f, -88.0f}}, {
                        { tell("A wagon, burned to its axles. Not by raiders: the fire started inside, where the crates were.") },
                        { tell("Tracks leading away. One set, human, dragging a leg.") },
                        { tell("A courier in the host's colours, dead under a thorn bush. In his satchel, a list: wagon days, and a mark beside each, two chains crossed.") } }) },
                    220, 50, {{11, 1}}),
                { say("Mother Vell", "The wolves found a wagon burned on the southern road. Not our work."),
                  say("Mother Vell", "Find out whose. A thing burned is a thing someone wanted unseen.") },
                "The burned wagon, south-east.",
                { say("Mother Vell", "Two chains crossed. The smith will know that mark."), say("Mother Vell", "Keep the list. It's worth more than the wagon.") });
            addSide(side(A, "s_note", "The Note in the Iron", "Ennis Marlow", "a1_deliberation",
                    { visit("Listen to the camp's collars", {{78.0f, -8.0f}, {55.0f, -12.0f}, {40.0f, -4.0f}}, {
                        { tell("At the broken wall, your collar hums. A single note, very low.") },
                        { tell("By the empty cages the note is louder. The other collars here are hanging open, and they're humming too.") },
                        { tell("At the Heart's wagon the note is so deep you feel it in your teeth. Every collar in the camp is singing along with it.") } }) },
                    200, 40, {{10, 2}}),
                { say("Ennis Marlow", "Ardan says the collars sing. He's right. I've heard it twenty years and never asked where from."),
                  say("Ennis Marlow", "Go back to the camp, carefully. Listen. See where it gets louder.") },
                "Listen for the note.",
                { say("Ennis Marlow", "The Heart. It hums and they answer."), say("Ennis Marlow", "Or something under the Heart. Something it hangs from.") });
            // Den chores (claude/gathering-brewing.md) [placeholder words, places and pay]: small tasks open from the
            // Deliberation, for the player who wants a head start before the First Beating.
            {
                auto denPath = Settlement::detail::den().ravine.path;
                auto at = [&](float s, float lat) { auto p = Settlement::detail::along(denPath, s, lat); return std::pair<float, float>{p.x, p.z}; };
                auto root = at(26.0f, 0.0f);
                addSide(side(A, "c_bloodroot", "Bloodroot for the Salve", "Tamsin", "a1_deliberation",
                        { gatherHerb(HerbKind::BLOODROOT, 4, "Gather bloodroot by the stream", root.first, root.second) },
                        140, 20, {{10, 1}}),
                    { say("Tamsin", "Sage takes the sting out. Bloodroot closes the skin. It grows where the stream runs slow, red at the root."),
                      say("Tamsin", "Four roots, and I can teach you the pot by the fire.") },
                    "Bloodroot. Where the stream runs slow.",
                    { say("Tamsin", "Good roots. The pot's by the fire: sage and bloodroot together make the draught thicker."),
                      tell("Tamsin shows you the brewing pot. You can brew there now.") });
                addSide(side(A, "c_kindling", "Kindling", "Haska", "a1_deliberation",
                        { visit("Gather thornwood on the downs", {{-26.0f, 22.0f}, {-8.0f, 34.0f}, {-40.0f, 30.0f}, {6.0f, 18.0f}}, {
                            { tell("A dead thorn bush, grey and dry. It snaps clean.") },
                            { tell("Thornwood, half buried in the grass. You drag it free.") },
                            { tell("A bundle someone cut and left. Bouda marks on the cord.") },
                            { tell("The last armful. Enough to keep the fire in all night.") } }) },
                        150, 25, {}),
                    { say("Haska", "The fire eats more than we do. Thornwood burns hot and slow."),
                      say("Haska", "Four armfuls from the downs. Watch for scouts.") },
                    "Thornwood. Four armfuls.",
                    { say("Haska", "Warm tonight, then. Everyone will know who to thank.") });
                addSide(side(A, "c_water", "Water for the Den", "Mother Vell", "a1_deliberation",
                        { visit("Fill the skins along the stream", {at(12.0f, 0.0f), at(38.0f, 0.0f), at(60.0f, 0.0f)}, {
                            { tell("The first skin fills cold and clear.") },
                            { tell("Further down, the water's quicker. Fish scatter.") },
                            { tell("At the ravine's end the stream goes under the rock. The last skin, full.") } }) },
                        120, 15, {}),
                    { say("Mother Vell", "Every cub in this ravine is thirsty and none of them listens. Fill the skins along the stream.") },
                    "The skins. Along the stream.",
                    { say("Mother Vell", "Good. Small work, done, is how a den stays alive.") });
                addSide(side(A, "c_reeds", "Reeds for the Roof", "Ennis Marlow", "c_bloodroot",
                        { gatherHerb(HerbKind::WINDWHISTLE, 4, "Cut windwhistle reed at the salt pan", -49.0f, -23.0f) },
                        180, 30, {{10, 1}}),
                    { say("Ennis Marlow", "The shelters leak. Windwhistle reed thatches well, and it grows at the salt pan's edge."),
                      say("Ennis Marlow", "It's tough to cut cleanly. Learn the herbs first, then try.") },
                    "Windwhistle reed. The salt pan.",
                    { say("Ennis Marlow", "Dry heads tonight. And Tamsin says the reed quickens the feet, brewed right.") });
                addSide(side(A, "c_resin", "Ironbark Resin", "Ardan", "c_bloodroot",
                        { gatherHerb(HerbKind::IRONBARK, 3, "Take resin from the thorn trees on the downs", -36.0f, 62.0f) },
                        180, 30, {{10, 1}}),
                    { say("Ardan", "The old thorn trees on the downs bleed a resin. Rubbed on skin, it hardens it. We used it before fights."),
                      say("Ardan", "Bring three lumps. Brewed, it does the same from the inside.") },
                    "Ironbark resin. The downs.",
                    { say("Ardan", "Good. Drink it before you fight, and the blows land softer.") });
            }
            addSide(side(A, "s_tokens", "Den Tokens", "Mother Vell", "a1_deliberation",
                    { visit("Find the scattered den tokens", {{-20.0f, 40.0f}, {0.0f, 60.0f}, {-30.0f, 82.0f}, {-5.0f, 30.0f}}, {
                        { tell("A carved bone token on a cord: a bear's paw.") },
                        { tell("A wooden token, a wolf's head, half trodden into the mud.") },
                        { tell("A stone token with a hole bored through. An elephant.") },
                        { tell("The last: a lion, carved small, the cord bitten through.") } }) },
                    240, 60, {{11, 1}}),
                { say("Mother Vell", "When the host raided the old den, our tokens were scattered over the steppe. Each one is a name."),
                  say("Mother Vell", "There are four still out there. Bring them home.") },
                "Four tokens. Four names.",
                { tell("Mother Vell ties the tokens into her shawl, one by one."), say("Mother Vell", "Now they're remembered again.") });
            addSide(side(A, "s_iron", "Iron for the Smith", "The Collar-Smith", "a1_smith",
                    { visit("Find the tribute iron", {{-48.0f, -36.0f}, {-70.0f, -58.0f}, {-48.0f, -80.0f}}, {
                        { tell("A bundle of bar iron, thrown clear when the wagons broke.") },
                        { tell("Another, sunk in a wallow. You haul it out.") },
                        { tell("The last bundle, still strapped, Barzuel's mark stamped on every bar.") } }) },
                    220, 40, {{0, 4}, {1, 1}}),
                { say("The Collar-Smith", "There's bar iron scattered round the wagons. Bring it to me, and I'll show you what good iron does."),
                  say("The Collar-Smith", "Then the forge is yours to use.") },
                "The iron. Round the wagons.",
                { say("The Collar-Smith", "Good iron. Barzuel's own. Keep it: the forge by the fire is lit now."),
                  say("The Collar-Smith", "Make something that's yours.") });
            addSide(side(A, "s_hale", "Hale's Trail", "Sister Mary", "a1_deliberation",
                    { visit("Search the broker's corner", {{59.0f, -25.0f}, {53.0f, -28.0f}}, {
                        { tell("The broker's tally board, kicked into the dirt. Your section's names are on it. Beside Corin Hale: \"Earthborn, earth-touched. The Deep. The Anvil road.\"") },
                        { tell("In the broker's tent, a sealed letter of sale. Bronze wax, two chains crossed. Paid in collars.") } }) },
                    220, 50, {{11, 1}}),
                { say("Sister Mary", "The broker kept records. Men like that always do."),
                  say("Sister Mary", "Go back to his corner of the camp. I want to know where they took Corin.") },
                "The broker's corner.",
                { say("Sister Mary", "The Deep. The Anvil road."), tell("She writes it in her ledger, very neatly."), say("Sister Mary", "Then we know where.") });
            // Mining (DRAFT, all of it): the smith's pick, then the seams.
            addSide(side(A, "s_ore", "Ore for the Forge", "The Collar-Smith", "s_iron",
                    { gather(OreKind::IRON, 6, "Mine iron ore", -101.0f, -34.0f) },   // the veins past the town grid
                    150, 30, {{10, 1}}),
                { say("The Collar-Smith", "Tribute iron runs out. The ground doesn't."),                                    // DRAFT
                  tell("He hands you a pick, its haft worn dark where other hands held it."),                                // DRAFT
                  say("The Collar-Smith", "There's a seam in the ravine wall here, and more in the downs north-west. Bring me six.") }, // DRAFT
                "Six of iron ore. Swing from the shoulder.",                                                                 // DRAFT
                { say("The Collar-Smith", "Good. Keep the pick. Every ore you bring is yours to work."),                     // DRAFT
                  say("The Collar-Smith", "The more you dig, the better you'll read the rock.") });                          // DRAFT
            addSide(side(A, "s_steel", "Steel in the Downs", "The Collar-Smith", "s_ore",
                    { gather(OreKind::STEEL, 4, "Mine steel ore (Mining 3)", -20.0f, 77.0f) },
                    260, 60, {{11, 1}}),
                { say("The Collar-Smith", "South-west, in the downs, the rock runs grey and hard. Steel ore."),               // DRAFT
                  say("The Collar-Smith", "It won't give for a new arm. Work the iron till you can read it, then go.") },     // DRAFT
                "Four of the grey ore.",                                                                                     // DRAFT
                { say("The Collar-Smith", "Steel. You're a miner now, whether you meant to be or not."),                     // DRAFT
                  say("The Collar-Smith", "Past the host's north gate the Heart's light has soaked into the ground. Crystal grows there. The packs know it too.") }); // DRAFT

            return v;
        }();
        return q;
    }
};

#endif //RIFTS_STORYDATA_H
