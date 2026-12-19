#ifndef RIFTS_QUESTTRACKER_H
#define RIFTS_QUESTTRACKER_H

// Quest rules: givers with ! and ?, objective chains, encounters (field fights,
// dungeons, raids), radiant jobs, story flags and dialogue choices. No drawing
// and no JNI here (build order task 2), so it can run headless or on a server.
// Content lives in StoryData.h; docs/DEV_BRIEF.md has the specs.

#include <string>
#include <vector>
#include <map>
#include <set>
#include <sstream>
#include <algorithm>
#include <cstdlib>
#include "AndroidOut.h"
#include "Standing.h"

enum class QuestStatus { NOT_STARTED, IN_PROGRESS, READY_TO_TURN_IN, COMPLETED, FAILED };
enum class QuestType { MAIN, SIDE, DUNGEON, RAID, RADIANT };
enum class ObjectiveType { KILL_RACE, KILL_NAMED, TALK_TO, VISIT_ZONE, CLEAR_ENCOUNTER, COLLECT_STONES,
                           VISIT_SPOT,   // go to each spot in turn (investigate, find items); a beacon on the next
                           ESCORT,       // bring `target` (a story person, who follows you) to spots[0]
                           GATHER };     // mine `required` of ore kind `value` (StoryData::OreKind); a beacon on spots[0]

// The tone of a dialogue choice: the HUD's Friendly / Aggressive / Apathetic
// buttons (PersonalityStats ResponseType order). NONE = a named choice that
// moves no reputation (for example the affinity at the collar).
enum class ChoiceTone { FRIENDLY = 0, AGGRESSIVE = 1, APATHETIC = 2, NONE = 3 };

struct StoryBeat;

struct StoryChoice {
    std::string label;                // button text
    ChoiceTone tone = ChoiceTone::NONE;
    std::vector<std::string> setFlags;
    std::vector<StoryBeat> reply;     // played after the choice
    // --- Standing (docs/story/DIALOGUE_AND_STANDING.md, Standing.h) ---
    std::vector<Standing::Trait> traits;   // one or two; none = moves nobody (Mary's order tests)
    Standing::Size size = Standing::Size::Small;
    Standing::Tone color = Standing::Tone::Plain;   // blue (Mercy) / red (Iron) responses
    int needsMercy = 0, needsIron = 0;     // a blue/red response that fails shows greyed with a lock
    std::string tag;                       // shown first, "[Farmer]"; also a condition (StoryDirector::tagHeld)
    std::string ifFlag, unlessFlag;        // an ordinary response that fails is hidden
    std::vector<std::pair<std::string, int>> overrides;   // writer-set change for one NPC
    std::vector<std::pair<std::string, int>> factions;    // moves a faction directly
    std::vector<std::pair<int, int>> giveItems;           // handed over with it ({kind, count} as Quest::rewardItems)
    std::string action;                    // generated menus: "@gift", "@give:N", "@favour", "@why", "@amends"
};

// A timed prompt during a scene (§6): blue on the left, red on the right, ~3 s; let it pass and
// the scene plays on. Taking it cuts the line and plays `reply`.
struct StoryInterrupt {
    bool on = false;
    std::string label;
    Standing::Tone color = Standing::Tone::Mercy;
    float window = 3.0f;
    int needsMercy = 0, needsIron = 0;
    std::vector<Standing::Trait> traits;
    Standing::Size size = Standing::Size::Notable;
    std::vector<std::string> setFlags;
    std::vector<StoryBeat> reply;
};

// A cutscene's camera shot (Cameron, 22 Nov: "we also need to add some in-game cutscenes"), carried
// by the story line it starts on: from that line the camera leaves the player and frames the shot,
// moving from eye0/at0 to eye1/at1 over `seconds`, until a later line brings the next shot. The
// scene's last line closes and the camera eases back. Offsets are from the anchor, in its frame:
//   "world"                  world axes (x, y, z) from the origin
//   "player", a story person (right, up, forward) of whoever it is, from their feet
//   "enemy"                  the same, of the enemy in front of you
//   "pair:<person>"          (side, up, along) from their feet, along running from them toward you:
//                            them, seen from your side
// A cue fires as the shot starts: "black_in"/"white_in" (fade up from black/white), "black_out"/
// "white_out" (fade down over the shot), "rift_open"/"rift_close" (the tear over silo seven),
// "shake" (the camera shakes).
struct CamShot {
    bool on = false;
    std::string anchor = "world";
    float eye0[3] = {0, 0, 0}, at0[3] = {0, 0, 0}, eye1[3] = {0, 0, 0}, at1[3] = {0, 0, 0};
    float seconds = 6.0f;
    std::string cue;
    // A framed shot (StoryDirector makes them for spoken lines in a scene that has none of their own):
    // the renderer sets the eye and look from the person's height - their upper body, from the waist up,
    // with a slow push in. Its anchor is "pair:<speaker>" or "rpair:<listener>" (you, seen from them).
    bool frame = false;
};

struct StoryBeat {
    std::string speaker;              // empty = narration, "You" = the player
    std::string line;
    std::string ifFlag, unlessFlag;   // play only when the flag is / isn't set
    std::vector<StoryChoice> choices; // 2 to 4; the panel waits for one
    CamShot shot;                     // a cutscene shot starts on this line (shot.on)
    std::string choiceId;             // fires once per character; empty = speaker + line (Standing::autoChoiceId)
    std::vector<std::string> witnesses;   // NPCs present but not spoken to: half the change
    std::vector<StoryInterrupt> interrupt; // 0 or 1: a prompt while this line shows
    std::string sfx;                  // a sound as the line comes up (Sfx.kt name: "collar_crack")
};

struct QuestObjective {
    ObjectiveType type;
    std::string target;    // monster name, NPC name, encounter id
    int value = -1;        // race id (KILL_RACE) or zone index (VISIT_ZONE)
    int required = 1;
    std::string label;     // shown on the HUD
    std::vector<StoryBeat> talkBeats; // TALK_TO: what the target says
    std::vector<std::pair<float, float>> spots;     // VISIT_SPOT: in order; ESCORT: the destination
    std::vector<std::vector<StoryBeat>> spotBeats;  // VISIT_SPOT: what you find at each spot
    int progress = 0;
    bool done() const { return progress >= required; }
};

struct Quest {
    std::string id;
    std::string title;
    QuestType type = QuestType::MAIN;
    int zone = -1;                // story zone it belongs to; -1 = any
    std::string giver;            // NPC name; empty = starts by itself (autoStart)
    std::string turnIn;           // NPC name; empty = giver
    std::string prereq;           // quest id that must be COMPLETED first
    std::string requiresFlag;     // story flag needed before it's offered
    std::string blockedByFlag;    // the quest fails (or is never offered) once this is set
    std::vector<std::string> requiresSome;   // ...and at least requiresSomeCount of these flags
    int requiresSomeCount = 0;               // (Mary's thread: two of the three prologue seeds)
    std::string requiresSomeOnlyWith;        // if set, requiresSome applies only once this flag is held
    // A step added to the story after saves exist: a save that has already started this
    // later quest counts it as done (its flags set) instead of playing it out of order.
    std::string skipIfStarted;
    std::vector<QuestObjective> objectives;
    std::vector<StoryBeat> offer;     // played on accept
    std::vector<StoryBeat> complete;  // played on turn-in
    std::string waitingLine;          // giver's line while in progress
    std::vector<std::string> completeFlags; // set when it completes
    int rewardXP = 0;
    int rewardGold = 0;
    // Materials paid on completion: {kind, count}, kind = a MetalType (0 iron,
    // 1 steel, 2 orichalcum...), 10 + a ManaStoneRank (10 common, 11 uncommon,
    // 12 rare), 20 components.
    std::vector<std::pair<int, int>> rewardItems;
    int travelToZone = -1;        // story zone to move to after completion
    bool autoStart = false;       // offered by itself, no giver needed
    bool autoComplete = false;    // completes the moment objectives are done (no turn-in)
    bool hidden = false;          // never shows a ! (Mary's test, until the garden)
    bool repeatable = false;      // radiant: resets to NOT_STARTED after turn-in
    QuestStatus status = QuestStatus::NOT_STARTED;

    const std::string& turnInNpc() const { return turnIn.empty() ? giver : turnIn; }
};

struct TalkResult {
    std::vector<StoryBeat> beats;
    const Quest* completed = nullptr; // set when a quest was turned in (rewards to grant)
};

class QuestManager {
public:
    QuestManager() = default;

    void addQuest(const Quest& q) { if (!quests_.count(q.id)) { quests_[q.id] = q; order_.push_back(q.id); } }
    bool hasQuests() const { return !quests_.empty(); }
    // Starts a quest that nobody offers (territory unseating quests). False if
    // it's unknown or already taken.
    bool start(const std::string& id) {
        auto it = quests_.find(id);
        if (it == quests_.end() || it->second.status != QuestStatus::NOT_STARTED) return false;
        accept(it->second);
        return true;
    }
    const Quest* find(const std::string& id) const { auto it = quests_.find(id); return it == quests_.end() ? nullptr : &it->second; }

    QuestStatus getQuestStatus(const std::string& id) const {
        auto it = quests_.find(id);
        return it == quests_.end() ? QuestStatus::NOT_STARTED : it->second.status;
    }

    bool isAvailable(const Quest& q) const {
        // DIALOGUE_AND_STANDING §3: a Red NPC gives no side work; their main story still plays.
        if (q.type != QuestType::MAIN && !q.giver.empty() && Standing::npc(q.giver) &&
            standing.npcBand(q.giver) == Standing::Band::Hated) return false;
        return q.status == QuestStatus::NOT_STARTED &&
               (q.prereq.empty() || getQuestStatus(q.prereq) == QuestStatus::COMPLETED) &&
               (q.requiresFlag.empty() || hasFlag(q.requiresFlag)) &&
               (q.blockedByFlag.empty() || !hasFlag(q.blockedByFlag)) &&
               (q.requiresSomeCount <= 0 || (!q.requiresSomeOnlyWith.empty() && !hasFlag(q.requiresSomeOnlyWith)) || (int) std::count_if(q.requiresSome.begin(), q.requiresSome.end(),
                    [&](const std::string& f) { return hasFlag(f); }) >= q.requiresSomeCount);
    }

    // --- Story flags: choices that pay off later (saved with the quests) ---
    bool hasFlag(const std::string& f) const { return flags_.count(f) > 0 || standingFlag(f); }
    // Standing as conditions (DIALOGUE_AND_STANDING §1): "green:Haska", "amber:council" (an NPC's or
    // faction's band), "mercy:10", "iron:25" (at least). Never set, never saved: read from the ledger.
    bool standingFlag(const std::string& f) const {
        auto c = f.find(':');
        if (c == std::string::npos || c > 6) return false;
        std::string k = f.substr(0, c), v = f.substr(c + 1);
        if (k == "mercy") return standing.mercy() >= std::atoi(v.c_str());
        if (k == "iron") return standing.iron() >= std::atoi(v.c_str());
        static const char* kBands[] = {"red", "amber", "white", "green"};
        for (int b = 0; b < 4; b++)
            if (k == kBands[b]) {
                bool isFaction = Standing::faction(v) != nullptr;
                Standing::Band have = isFaction ? standing.factionBand(v) : standing.npcBand(v);
                return (int) have == b;
            }
        return false;
    }
    void setFlag(const std::string& f) {
        if (f.empty() || !flags_.insert(f).second) return;
        aout << "STORY FLAG: " << f << std::endl;
        for (auto& id : order_) {   // a flag can end a quest (mary_closed ends Mary's)
            Quest& q = quests_[id];
            if (!q.blockedByFlag.empty() && q.blockedByFlag == f &&
                (q.status == QuestStatus::IN_PROGRESS || q.status == QuestStatus::READY_TO_TURN_IN)) {
                q.status = QuestStatus::FAILED;
                aout << "QUEST LOST: " << q.title << std::endl;
            }
        }
    }
    const std::set<std::string>& flags() const { return flags_; }
    void clearFlag(const std::string& f) { flags_.erase(f); }   // debug toggles only

    // A beat list with the flag conditions applied.
    // A line's condition: one flag, "a&b" (all of them) or "a|b" (any).
    bool holds(const std::string& cond) const {
        const char by = cond.find('|') != std::string::npos ? '|' : '&';
        size_t at = 0;
        while (true) {
            size_t next = cond.find(by, at);
            bool has = hasFlag(cond.substr(at, next == std::string::npos ? std::string::npos : next - at));
            if (by == '|' && has) return true;
            if (by == '&' && !has) return false;
            if (next == std::string::npos) return by == '&';
            at = next + 1;
        }
    }
    std::vector<StoryBeat> resolve(const std::vector<StoryBeat>& beats) const {
        std::vector<StoryBeat> out;
        for (const auto& b : beats)
            if ((b.ifFlag.empty() || holds(b.ifFlag)) && (b.unlessFlag.empty() || !holds(b.unlessFlag)))
                out.push_back(b);
        return out;
    }

    // The player picked a choice: set its flags and return its reply.
    std::vector<StoryBeat> choose(const StoryChoice& c) {
        for (const auto& f : c.setFlags) setFlag(f);
        return resolve(c.reply);
    }

    // --- World events. Each returns HUD/log notices and may make quests ready. ---
    std::vector<std::string> onKill(int raceId, const std::string& name) {
        return advance([&](const QuestObjective& o) {
            return (o.type == ObjectiveType::KILL_RACE && (o.value == raceId || o.value < 0)) ||   // < 0: any enemy
                   (o.type == ObjectiveType::KILL_NAMED && o.target == name);
        }, 1);
    }
    std::vector<std::string> onStones(int count) {
        if (count <= 0) return {};
        return advance([](const QuestObjective& o) { return o.type == ObjectiveType::COLLECT_STONES; }, count);
    }
    std::vector<std::string> onGather(int kind, int count) {
        if (count <= 0) return {};
        return advance([&](const QuestObjective& o) { return o.type == ObjectiveType::GATHER && (o.value == kind || (o.value < 0 && kind < 100)); }, count);   // (< 0: any ore; herbs are 100+)
    }
    std::vector<std::string> onVisitZone(int zone) {
        return advance([&](const QuestObjective& o) { return o.type == ObjectiveType::VISIT_ZONE && o.value == zone; }, 1);
    }
    std::vector<std::string> onClearEncounter(const std::string& id) {
        return advance([&](const QuestObjective& o) { return o.type == ObjectiveType::CLEAR_ENCOUNTER && o.target == id; }, 1);
    }

    // You reach a spot: the next spot of any VISIT_SPOT objective in this zone
    // within `radius` counts, and returns what's found there.
    std::vector<StoryBeat> reachSpot(int zone, float x, float z, float radius) {
        std::vector<StoryBeat> out;
        for (auto& id : order_) {
            Quest& q = quests_[id];
            if (q.status != QuestStatus::IN_PROGRESS || (q.zone >= 0 && q.zone != zone)) continue;
            for (auto& o : q.objectives) {
                if (o.type != ObjectiveType::VISIT_SPOT || o.done() || o.progress >= (int) o.spots.size()) continue;
                auto s = o.spots[o.progress];
                if ((s.first - x) * (s.first - x) + (s.second - z) * (s.second - z) > radius * radius) continue;
                if (o.progress < (int) o.spotBeats.size()) {
                    auto b = resolve(o.spotBeats[o.progress]);
                    out.insert(out.end(), b.begin(), b.end());
                }
                o.progress++;
                aout << "QUEST: " << q.title << " - " << o.label << " " << o.progress << "/" << o.required << std::endl;
                checkReady(q);
            }
        }
        return out;
    }
    // Where the beacons go: the next spot of each spot objective, an escort's destination.
    std::vector<std::pair<float, float>> nextSpots(int zone) const {
        std::vector<std::pair<float, float>> out;
        for (auto& id : order_) {
            const Quest& q = quests_.at(id);
            if (q.status != QuestStatus::IN_PROGRESS || (q.zone >= 0 && q.zone != zone)) continue;
            for (auto& o : q.objectives)
                if ((o.type == ObjectiveType::VISIT_SPOT || o.type == ObjectiveType::ESCORT) && !o.done() &&
                    o.progress < (int) o.spots.size())
                    out.push_back(o.spots[o.type == ObjectiveType::ESCORT ? 0 : o.progress]);
                else if (o.type == ObjectiveType::GATHER && !o.done() && !o.spots.empty())
                    out.push_back(o.spots[0]);
        }
        return out;
    }
    // Escorts under way in this zone: {who, destination}.
    struct Escort { std::string who; float x, z; };
    std::vector<Escort> activeEscorts(int zone) const {
        std::vector<Escort> out;
        for (auto& id : order_) {
            const Quest& q = quests_.at(id);
            if (q.status != QuestStatus::IN_PROGRESS || (q.zone >= 0 && q.zone != zone)) continue;
            for (auto& o : q.objectives)
                if (o.type == ObjectiveType::ESCORT && !o.done() && !o.spots.empty())
                    out.push_back({o.target, o.spots[0].first, o.spots[0].second});
        }
        return out;
    }
    void escortArrived(const std::string& who) {
        advance([&](const QuestObjective& o) { return o.type == ObjectiveType::ESCORT && o.target == who; }, 1);
    }

    // Quests that start by themselves in this zone: accepted now, offers returned in order.
    std::vector<const Quest*> takeAutoStarted(int zone) {
        std::vector<const Quest*> out;
        for (auto& id : order_) {
            Quest& q = quests_[id];
            if (q.autoStart && (q.zone < 0 || q.zone == zone) && isAvailable(q)) {
                accept(q);
                out.push_back(&q);
                if (checkReady(q) && q.autoComplete) break; // a scene: let it finish before the next starts
            }
        }
        return out;
    }

    // Quests whose objectives finished and that complete without a turn-in.
    std::vector<const Quest*> takeAutoCompleted() {
        std::vector<const Quest*> out;
        for (auto& id : order_) {
            Quest& q = quests_[id];
            if (q.autoComplete && q.status == QuestStatus::READY_TO_TURN_IN) { finish(q); out.push_back(&q); }
        }
        return out;
    }

    // --- NPC interaction: turn in > talk objective > offer > waiting line ---
    TalkResult talk(const std::string& npc) {
        TalkResult r;
        for (auto& id : order_) {
            Quest& q = quests_[id];
            if (q.status == QuestStatus::READY_TO_TURN_IN && !q.autoComplete && q.turnInNpc() == npc) {
                finish(q);
                r.beats = resolve(q.complete);
                r.completed = &q;
                return r;
            }
        }
        for (auto& id : order_) {
            Quest& q = quests_[id];
            if (q.status != QuestStatus::IN_PROGRESS) continue;
            for (auto& o : q.objectives) {
                if (o.type == ObjectiveType::TALK_TO && o.target == npc && !o.done()) {
                    o.progress = o.required;
                    checkReady(q);
                    r.beats = resolve(o.talkBeats);
                    return r;
                }
            }
        }
        for (auto& id : order_) {
            Quest& q = quests_[id];
            if (!q.autoStart && q.giver == npc && isAvailable(q)) {
                accept(q);
                r.beats = resolve(q.offer);
                return r;
            }
        }
        for (auto& id : order_) {
            Quest& q = quests_[id];
            if (q.giver == npc && q.status == QuestStatus::IN_PROGRESS) {
                r.beats = { {npc, q.waitingLine.empty() ? objectiveText(q) : q.waitingLine} };
                return r;
            }
        }
        return r;
    }

    // 2 = turn-in ready (?), 1 = quest available (!), 0 = nothing
    int markerFor(const std::string& npc) const {
        int m = 0;
        for (auto const& [id, q] : quests_) {
            if (q.hidden) continue;
            if (q.status == QuestStatus::READY_TO_TURN_IN && !q.autoComplete && q.turnInNpc() == npc) return 2;
            if (!q.autoStart && q.giver == npc && isAvailable(q)) m = 1;
        }
        return m;
    }

    // An encounter some quest in progress is waiting on (dungeon or raid entrance shows).
    bool encounterWanted(const std::string& encounterId) const {
        for (auto const& [id, q] : quests_) {
            if (q.status != QuestStatus::IN_PROGRESS) continue;
            for (auto const& o : q.objectives)
                if (o.type == ObjectiveType::CLEAR_ENCOUNTER && o.target == encounterId && !o.done()) return true;
        }
        return false;
    }

    // The quest the HUD line, the compass and the map follow: the one picked
    // in the journal while it's still open, else the first main quest in
    // progress, else any visible quest in progress.
    void setTracked(const std::string& id) { tracked_ = id; }
    const std::string& trackedId() const { return tracked_; }
    const Quest* tracked() const {
        auto open = [](const Quest& q) { return q.status == QuestStatus::IN_PROGRESS || q.status == QuestStatus::READY_TO_TURN_IN; };
        if (auto it = quests_.find(tracked_); it != quests_.end() && open(it->second)) return &it->second;
        const Quest* pick = nullptr;
        for (auto& id : order_) {
            const Quest& q = quests_.at(id);
            if (!open(q) || q.hidden) continue;
            if (!pick || (q.type == QuestType::MAIN && pick->type != QuestType::MAIN)) pick = &q;
        }
        return pick;
    }
    const std::vector<std::string>& order() const { return order_; }

    std::string getActiveObjectiveText() const {
        const Quest* pick = tracked();
        if (!pick) return "";
        if (pick->status == QuestStatus::READY_TO_TURN_IN)
            return pick->title + ": " + (pick->autoComplete ? "Done" : "Return to " + pick->turnInNpc());
        return pick->title + ": " + objectiveText(*pick);
    }

    // --- Save: "id=status,p1,p2;id=...;" and flags "a,b,c" ---
    std::string serialize() const {
        std::stringstream ss;
        for (auto& id : order_) {
            const Quest& q = quests_.at(id);
            if (q.status == QuestStatus::NOT_STARTED) continue;
            ss << id << "=" << (int)q.status;
            for (auto& o : q.objectives) ss << "," << o.progress;
            ss << ";";
        }
        return ss.str();
    }

    void deserialize(const std::string& data) {
        std::stringstream all(data);
        std::string entry;
        while (std::getline(all, entry, ';')) {
            auto eq = entry.find('=');
            if (eq == std::string::npos) continue;
            auto it = quests_.find(entry.substr(0, eq));
            if (it == quests_.end()) continue;
            std::stringstream fields(entry.substr(eq + 1));
            std::string f;
            int i = -1;
            while (std::getline(fields, f, ',')) {
                int v = std::atoi(f.c_str());
                if (i < 0) it->second.status = (QuestStatus)std::clamp(v, 0, (int)QuestStatus::FAILED);
                else if (i < (int)it->second.objectives.size()) it->second.objectives[i].progress = v;
                ++i;
            }
        }
        // Steps added since the save was made (skipIfStarted): the latest first, as one skipped
        // step can be what another goes by (p_back_block by p_wolves, p_wolves by p_harvest).
        for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
            Quest& q = quests_[*it];
            if (q.status != QuestStatus::NOT_STARTED || q.skipIfStarted.empty() ||
                getQuestStatus(q.skipIfStarted) == QuestStatus::NOT_STARTED) continue;
            q.status = QuestStatus::COMPLETED;
            for (const auto& f : q.completeFlags) setFlag(f);
            aout << "QUEST: " << q.title << " counted as done (the save is past it)" << std::endl;
        }
    }

    // The standing ledger rides along as one more entry ("~st|...", Standing::Ledger::serialize).
    std::string serializeFlags() const {
        std::string s;
        for (const auto& f : flags_) s += (s.empty() ? "" : ",") + f;
        s += (s.empty() ? "" : ",") + standing.serialize();
        return s;
    }
    void deserializeFlags(const std::string& data) {
        std::stringstream ss(data);
        std::string f;
        while (std::getline(ss, f, ',')) {
            if (f.empty()) continue;
            if (f.rfind(Standing::Ledger::kPrefix, 0) == 0) standing.deserialize(f);
            else flags_.insert(f);
        }
    }

    // Standing with NPCs and factions, Mercy and Iron (Standing.h): saved with the flags.
    Standing::Ledger standing;

private:
    template <typename Match>
    std::vector<std::string> advance(Match match, int amount) {
        std::vector<std::string> notices;
        for (auto& id : order_) {
            Quest& q = quests_[id];
            if (q.status != QuestStatus::IN_PROGRESS) continue;
            for (auto& o : q.objectives) {
                if (o.done() || !match(o)) continue;
                o.progress = std::min(o.required, o.progress + amount);
                if (!q.hidden && o.required > 1)
                    notices.push_back(q.title + ": " + o.label + " " + std::to_string(o.progress) + "/" + std::to_string(o.required));
            }
            if (checkReady(q) && !q.hidden && !q.autoComplete) notices.push_back(q.title + ": return to " + q.turnInNpc());
        }
        for (auto& n : notices) aout << "QUEST: " << n << std::endl;
        return notices;
    }

    void accept(Quest& q) {
        q.status = QuestStatus::IN_PROGRESS;
        for (auto& o : q.objectives) o.progress = 0;
        aout << "QUEST ACCEPTED: " << q.title << std::endl;
    }

    bool checkReady(Quest& q) {
        if (q.status != QuestStatus::IN_PROGRESS) return false;
        for (auto& o : q.objectives) if (!o.done()) return false;
        q.status = QuestStatus::READY_TO_TURN_IN;
        return true;
    }

    void finish(Quest& q) {
        aout << "QUEST COMPLETE: " << q.title << std::endl;
        q.status = q.repeatable ? QuestStatus::NOT_STARTED : QuestStatus::COMPLETED;
        if (q.repeatable) for (auto& o : q.objectives) o.progress = 0;
        for (const auto& f : q.completeFlags) setFlag(f);
    }

    static std::string objectiveText(const Quest& q) {
        for (auto& o : q.objectives)
            if (!o.done()) return o.label + (o.required > 1 ? " " + std::to_string(o.progress) + "/" + std::to_string(o.required) : "");
        return "Done";
    }

    std::map<std::string, Quest> quests_;
    std::vector<std::string> order_;   // declaration order, so chains read top-down
    std::set<std::string> flags_;
    std::string tracked_;   // the journal's pick (not saved)
};

#endif //RIFTS_QUESTTRACKER_H
