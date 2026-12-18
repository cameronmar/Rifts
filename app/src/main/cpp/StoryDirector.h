#ifndef RIFTS_STORYDIRECTOR_H
#define RIFTS_STORYDIRECTOR_H

// Runs the story on top of QuestManager: the current zone, the conversation
// the dialogue panel shows, scenes that play by themselves, and encounters
// (scripted fights, dungeons, raids with phases). No drawing and no JNI: the
// Renderer draws the people, spawns the waves it asks for, and drains its
// events (rewards, travel, tone) on the render thread. Dialogue calls come
// from the UI thread, so every public call takes the lock.

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "StoryData.h"
#include "Settlement.h"
#include "TerritoryData.h"

class StoryDirector {
public:
    // Dialogue ids (Renderer::campNearbyNpc / campDialogue): camp people are
    // 0..Camp::kNpcCount-1, the zone's story people kNpcBase + their index,
    // and a scene that opened by itself kScene.
    static constexpr int kScene = 99;
    static constexpr int kNpcBase = 100;

    // Where dungeon and raid entrances stand: each zone's world (Settlement.h).
    using Place = Settlement::Spot;
    static constexpr float kEntranceRadius = 4.5f;

    struct Event {
        enum Kind { REWARD, TRAVEL, TONE, TO_HUB, ITEM } kind;
        int a = 0, b = 0;      // REWARD: xp, gold. TRAVEL: zone. TONE: ChoiceTone. TO_HUB: none. ITEM: kind, count (Quest::rewardItems)
        std::string text;
    };

    // The game's answers to the dialogue's questions (DIALOGUE_AND_STANDING): which tags the player
    // holds ("Farmer", "Templar", "Fang"), what they carry to give, and today's date for gifts and
    // favours. Set by the Simulation; called under the story's lock, on the UI thread.
    struct Host {
        std::function<bool(const std::string&)> tag;
        std::function<int(Standing::Gift)> giftCount;
        std::function<bool(Standing::Gift, int)> takeGift;
        std::function<long long()> day;
    };
    void setHost(Host h) { std::lock_guard<std::mutex> lock(mutex_); host_ = std::move(h); }
    // An interrupt taken (the panel's timed prompt): dialogue(who, kInterrupt).
    static constexpr int kInterrupt = 1000;

    // Ties the story to a character's quests. Registers the quests the first
    // time, applies saved progress, and enters the saved zone.
    void bind(QuestManager& qm, int zone, int visited, const std::string& savedQuests, const std::string& savedFlags) {
        std::lock_guard<std::mutex> lock(mutex_);
        qm_ = &qm;
        qm = QuestManager();
        for (const auto& q : StoryData::quests()) qm.addQuest(q);
        for (const auto& q : Territory::unseatQuests()) qm.addQuest(q);   // started from the territory map
        for (const auto& q : favourQuests()) qm.addQuest(q);              // DIALOGUE_AND_STANDING §10
        qm.deserialize(savedQuests);
        qm.deserializeFlags(savedFlags);
        queue_.clear();
        open_ = false;
        encounter_.clear();
        pendingTravel_ = -1;
        visited_ = visited;
        enterZoneLocked(std::clamp(zone, 0, (int)StoryData::zones().size() - 1));
    }
    bool bound() const { return qm_ != nullptr; }
    // Device tests: straight into a zone, the zones before it played out
    // (their quests complete, so its opening scene starts as in a real game).
    void debugEnter(int z) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return;
        z = std::clamp(z, 0, (int)StoryData::zones().size() - 1);
        std::string done;
        for (const auto& q : StoryData::quests())
            if (q.zone >= 0 && q.zone < z) done += q.id + "=" + std::to_string((int)QuestStatus::COMPLETED) + ";";
        qm_->deserialize(done);
        queue_.clear();   // the earlier zone's lines that were waiting
        enterZoneLocked(z);
    }
    // Device tests: every quest before `id` done (its flags, its encounters
    // cleared, its XP and gold paid), then into that quest's zone - a stage
    // select for testing the story from the middle.
    void debugSkipTo(const std::string& id) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return;
        const Quest* target = nullptr;
        for (const auto& q : StoryData::quests()) if (q.id == id) target = &q;
        if (!target) { aout << "STORY: no quest " << id << std::endl; return; }
        std::string done;
        int xp = 0, gold = 0;
        for (const auto& q : StoryData::quests()) {
            if (q.id == id) break;
            if (q.hidden) continue;   // side quests stay as they are
            done += q.id + "=" + std::to_string((int)QuestStatus::COMPLETED) + ";";
            for (const auto& f : q.completeFlags) qm_->setFlag(f);
            for (const auto& o : q.objectives) {
                if (o.type == ObjectiveType::CLEAR_ENCOUNTER) {
                    qm_->setFlag("cleared_" + o.target);
                    for (int zi = 0; zi < (int) StoryData::zones().size(); zi++)   // the kills it would have paid
                        if (const Encounter* e = StoryData::encounter(zi, o.target))
                            for (const auto& w : e->waves) xp += 22 * std::max(1, w.count);
                }
                if (o.type == ObjectiveType::KILL_RACE) xp += 22 * o.required;
            }
            xp += q.rewardXP; gold += q.rewardGold;
        }
        qm_->deserialize(done);
        queue_.clear();
        encounter_.clear();
        open_ = false;
        events_.push_back({Event::REWARD, xp, gold, "skipped ahead"});
        visited_ |= 1 << target->zone;   // no arrival lines again
        enterZoneLocked(target->zone);
        if (target->zone == zone_ && !world().startUntil.empty() && playedLocked(world().startUntil))
            events_.push_back({Event::TO_HUB});
        aout << "STORY: skipped to " << id << std::endl;
    }
    void unbind() { std::lock_guard<std::mutex> lock(mutex_); qm_ = nullptr; queue_.clear(); open_ = false; encounter_.clear(); }

    int zone() const { return zone_; }
    const Settlement::ZoneWorld& world() const { return Settlement::forZone(zone_); }
    // Complete, and its lines read: the world changes when the scene says
    // so (Hale's cage goes once he's been rolled away, not as you wake).
    bool questDone(const std::string& id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return playedLocked(id);
    }
    // The zone's opening (Act 1: the cages and the raid) is still playing.
    bool inOpening() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return openingLocked();
    }
    // Where you stand on arriving: the zone's start (the cage line) until its
    // opening is over, then the hub.
    Place arrival() const {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto& w = world();
        return openingLocked() ? w.start : w.wake;
    }
    int visited() const { return visited_; }
    const StoryZone* zoneData() const { return StoryData::zone(zone_); }

    std::vector<Event> takeEvents() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<Event> out;
        out.swap(events_);
        return out;
    }

    // --- The conversation --------------------------------------------------
    // The world holds still while there's something to read.
    bool paused() const { std::lock_guard<std::mutex> lock(mutex_); return open_ || !queue_.empty(); }
    bool sceneWaiting() const { std::lock_guard<std::mutex> lock(mutex_); return !open_ && !queue_.empty(); }
    // A scene is on (its panel open, or lines waiting to show).
    bool busy() const { std::lock_guard<std::mutex> lock(mutex_); return open_ || !queue_.empty(); }
    void panelClosed() { std::lock_guard<std::mutex> lock(mutex_); open_ = false; }
    // The cutscene shot on screen (StoryBeat::shot), if a scene with shots is being read; `serial`
    // changes with each new shot.
    bool cinematic(CamShot& out, int& serial) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!shot_.on || !(open_ || !queue_.empty())) return false;
        out = shot_; serial = shotSerial_;
        return true;
    }

    // The panel's contents: {title, line, button labels...} or {"@close"}.
    // option < 0 opens the conversation with `who`; otherwise it's the
    // button pressed on the line showing (kInterrupt: the timed prompt).
    // Extra fields ride after a \x1f in the title and the labels (CampDialogue.kt reads them):
    // title "band=G" (the speaker's band colour), "irq=M:3:<label>" (an interrupt on this line),
    // "ok=Haska approves:G" (approval lines); a label "t=M"/"t=I" (blue/red), "lock=Mercy 10",
    // "tag=Farmer". A "@close" can carry "ok=" fields too.
    std::vector<std::string> dialogue(int who, int option) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return {"@close"};
        if (option < 0) {
            open_ = true;
            const StoryZone* z = zoneData();
            int k = who - kNpcBase;
            if (who != kScene && queue_.empty() && z && k >= 0 && k < (int)z->npcs.size()) {
                const std::string& npc = z->npcs[k];
                const Standing::NpcDef* def = Standing::npc(npc);
                bool refuses = def && qm_->standing.refuses(npc);
                // §3 Red: they won't deal with you - except main-story people, whose story still plays.
                if (refuses && !def->mainStory) queue_.push_back(redBeatLocked(npc));
                else {
                    TalkResult r = qm_->talk(npc);
                    for (auto& b : r.beats) queue_.push_back(b);
                    if (r.completed) completedLocked(*r.completed);
                    settleLocked();
                    if (queue_.empty()) queue_.push_back(refuses ? redBeatLocked(npc) : idleBeatLocked(npc));
                    else if (!refuses) attachMenuLocked(npc);   // gifts and favours after whatever they had to say
                }
            }
        } else if (option == kInterrupt) {
            if (!queue_.empty() && interruptOpenLocked(queue_.front())) {
                StoryBeat front = queue_.front();
                queue_.pop_front();
                const StoryInterrupt& it = front.interrupt[0];
                Standing::Reaction r; r.traits = it.traits; r.size = it.size;
                respondLocked("irq:" + choiceIdOf(front), r, front);
                for (const auto& f : it.setFlags) qm_->setFlag(f);
                auto reply = qm_->resolve(it.reply);
                for (auto rit = reply.rbegin(); rit != reply.rend(); ++rit) queue_.push_front(*rit);
                aout << "STORY: interrupt taken: " << it.label << std::endl;
            }
        } else if (!queue_.empty()) {
            const StoryBeat& cur = queue_.front();
            if (cur.choices.empty()) queue_.pop_front();
            else if (option < (int) shown_.size() && !shown_[option].locked) {
                StoryBeat front = cur;
                queue_.pop_front();
                const StoryChoice& c = front.choices[shown_[option].index];
                if (c.tone != ChoiceTone::NONE) events_.push_back({Event::TONE, (int)c.tone});
                if (!c.action.empty()) runActionLocked(front, c);
                else {
                    Standing::Reaction r; r.traits = c.traits; r.size = c.size; r.overrides = c.overrides; r.factions = c.factions;
                    if (!r.empty())
                        respondLocked(choiceIdOf(front), r, front);
                    for (const auto& it : c.giveItems) events_.push_back({Event::ITEM, it.first, it.second, c.label});
                    auto reply = qm_->choose(c);
                    for (auto it = reply.rbegin(); it != reply.rend(); ++it) queue_.push_front(*it);
                }
            }
            // (a locked or stale button: the same line shows again)
            if (queue_.empty()) settleLocked();
        }
        // A line's flag condition is checked as it comes up, so a choice made
        // a moment ago already counts. Markers say a quest's lines are read.
        while (!queue_.empty() && (isMarker(queue_.front()) || !visibleLocked(queue_.front()))) {
            if (isMarker(queue_.front())) {
                std::string id = queue_.front().line;
                queue_.pop_front();
                playedOutLocked(id);
            } else queue_.pop_front();
        }
        if (queue_.empty()) {
            open_ = false;
            shot_.on = false;   // the scene is read: the camera goes back to you
            lastSpeaker_.clear();
            if (pendingTravel_ >= 0) { int z = pendingTravel_; pendingTravel_ = -1; enterZoneLocked(z); }
            std::vector<std::string> out = {"@close"};
            if (!notices_.empty()) out.push_back(takeNoticesLocked());
            return out;
        }
        const StoryBeat& b = queue_.front();
        if (b.shot.on) { shot_ = b.shot; shotSerial_++; }
        else if (shot_.on) frameSpeakerLocked(b);
        std::string title = b.speaker.empty() ? zoneTitle() : b.speaker;
        if (Standing::npc(b.speaker)) title += std::string(kSep) + "band=" + Standing::bandLetter(qm_->standing.npcBand(b.speaker));
        if (interruptOpenLocked(b)) {
            const StoryInterrupt& it = b.interrupt[0];
            char secs[16]; snprintf(secs, sizeof secs, "%.1f", it.window);
            title += std::string(kSep) + "irq=" + (it.color == Standing::Tone::Iron ? "I" : "M") + ":" + secs + ":" + it.label;
        }
        if (!b.sfx.empty()) title += std::string(kSep) + "sfx=" + b.sfx;
        title += takeNoticesLocked();
        std::vector<std::string> out = {title, b.line};
        bool more = std::any_of(queue_.begin() + 1, queue_.end(), [&](const StoryBeat& n) { return !isMarker(n) && visibleLocked(n); });
        shown_.clear();
        if (b.choices.empty()) out.push_back(more ? "Continue" : "Close");
        else {
            for (int i = 0; i < (int) b.choices.size(); i++) {
                const StoryChoice& c = b.choices[i];
                if (!choiceAllowedLocked(c)) continue;   // an ordinary response that fails: hidden
                bool locked = qm_->standing.mercy() < c.needsMercy || qm_->standing.iron() < c.needsIron;
                if (locked && c.color == Standing::Tone::Plain) continue;
                shown_.push_back({i, locked});
                std::string label = c.label;
                if (c.color != Standing::Tone::Plain) label += std::string(kSep) + "t=" + (c.color == Standing::Tone::Mercy ? "M" : "I");
                if (locked) label += std::string(kSep) + "lock=" + (c.needsMercy > 0 ? "Mercy " + std::to_string(c.needsMercy) : "Iron " + std::to_string(c.needsIron));
                if (!c.tag.empty()) label += std::string(kSep) + "tag=" + c.tag;
                out.push_back(label);
            }
            if (std::none_of(shown_.begin(), shown_.end(), [](const Shown& s) { return !s.locked; })) {
                // Nothing the player can pick (a writer's slip): the first response, whatever it needs.
                shown_.insert(shown_.begin(), {0, false});
                out.insert(out.begin() + 2, b.choices[0].label);
            }
        }
        return out;
    }

    // --- Standing (DIALOGUE_AND_STANDING) ----------------------------------
    // Boss verdicts (§5): kill, trial, collar.
    void bossVerdict(Standing::Ledger::Verdict v) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (qm_) qm_->standing.verdict(v);
    }
    // A faction's standing moved by something other than talk (a boss verdict).
    void factionShift(const std::string& id, int delta) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (qm_) qm_->standing.shiftFaction(id, delta);
    }
    // The character sheet's rows (Renderer::derivedStats): "Reputation|Mercy|5", "People|Sgt. Rewi|Friendly".
    std::vector<std::string> standingRows() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<std::string> out;
        if (!qm_) return out;
        const auto& L = qm_->standing;
        if (L.mercy() + L.iron() == 0 && L.people().empty()) return out;   // nobody's made anything of you yet
        static const char* kSeen[] = {"Not settled yet", "Just", "Feared", "A collarer"};
        static const char* kBand[] = {"Hates you", "Wary", "Neutral", "Friendly"};
        out.push_back(std::string("Reputation|How you're seen|") + kSeen[(int) L.reputation()]);
        out.push_back("Reputation|Mercy|" + std::to_string(L.mercy()));
        out.push_back("Reputation|Iron|" + std::to_string(L.iron()));
        if (zone_ != StoryData::kSiloLine)   // (Eden's powers: nobody on Earth has heard of them, or knows who'll belong to one)
        for (const auto& [f, v] : L.factionsMoved())
            if (const auto* d = Standing::faction(f)) out.push_back(std::string("Factions|") + d->name + "|" + kBand[(int) Standing::bandOf(v)] + "  (" + std::to_string(v) + ")");
        for (const auto& [who, v] : L.people()) out.push_back("People|" + who + "|" + kBand[(int) Standing::bandOf(v)] + "  (" + std::to_string(v) + ")");
        return out;
    }
    std::string standingDebug() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return qm_ ? qm_->standing.debugLine() : "unbound";
    }
    // Device tests: set an NPC's or faction's score, or the meters ("Haska=-60", "council=30",
    // "mercy=40", "iron=40").
    void debugStanding(const std::string& kv) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return;
        auto eq = kv.find('=');
        if (eq == std::string::npos) return;
        std::string k = kv.substr(0, eq);
        int v = std::atoi(kv.c_str() + eq + 1);
        auto& L = qm_->standing;
        if (k == "mercy") L.addMeters(std::max(0, v - L.mercy()), 0);
        else if (k == "iron") L.addMeters(0, std::max(0, v - L.iron()));
        else if (Standing::faction(k)) L.setFaction(k, v);
        else L.setNpc(k, v);
        aout << "STANDING: " << L.debugLine() << std::endl;
    }

    // --- People ------------------------------------------------------------
    bool npcPresent(int k) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return presentLocked(k);
    }
    std::string npcName(int k) const {
        std::lock_guard<std::mutex> lock(mutex_);
        const StoryZone* z = zoneData();
        return z && k >= 0 && k < (int)z->npcs.size() ? z->npcs[k] : std::string();
    }
    // In a scene (a shot is on), a spoken line with no shot of its own frames whoever speaks: a
    // story person from the waist up, seen from your side; your own lines the other way, on you
    // from the one you're talking to. Narration, and people who aren't standing here, keep the shot.
    void frameSpeakerLocked(const StoryBeat& b) {
        const StoryZone* z = zoneData();
        if (!z || b.speaker.empty()) return;
        std::string anchor;
        if (b.speaker == "You") {
            if (!lastSpeaker_.empty()) anchor = "rpair:" + lastSpeaker_;
        } else {
            // The zone's people while present; anyone else (a place's named figure - Hale in his cage)
            // goes to the camera, which holds the shot if nobody by that name stands here.
            bool zoneNpc = false, here = false;
            for (int k = 0; k < (int)z->npcs.size(); k++)
                if (z->npcs[k] == b.speaker) { zoneNpc = true; here = presentLocked(k); }
            if (here || !zoneNpc) { anchor = "pair:" + b.speaker; lastSpeaker_ = b.speaker; }
        }
        if (anchor.empty() || (shot_.frame && shot_.anchor == anchor)) return;   // (the same speaker again: hold)
        CamShot f;
        f.on = true; f.frame = true; f.anchor = anchor; f.seconds = 7.0f;
        shot_ = f;
        shotSerial_++;
    }
    bool presentLocked(int k) const {
        const StoryZone* z = zoneData();
        if (!qm_ || !z || k < 0 || k >= (int)z->npcs.size()) return false;
        if (qm_->hasFlag("gone:" + z->npcs[k])) return false;   // escorted away (a side quest's completeFlags)
        // The collar-smith walks into the den once he's been taken off the wagons.
        if (z->npcs[k] == "The Collar-Smith") return qm_->hasFlag("cleared_arms_wagons") && !qm_->hasFlag("smith_gone");
        return true;
    }
    int marker(int k) const {
        std::lock_guard<std::mutex> lock(mutex_);
        const StoryZone* z = zoneData();
        return qm_ && z && k >= 0 && k < (int)z->npcs.size() ? qm_->markerFor(z->npcs[k]) : 0;
    }

    bool hasFlag(const std::string& f) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return qm_ && qm_->hasFlag(f);
    }
    void clearFlag(const std::string& f) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (qm_) qm_->clearFlag(f);
    }
    void setFlag(const std::string& f) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (qm_) qm_->setFlag(f);
    }
    // The collar goes on in Eden and comes off in Act 1 (Break Your Collar): never on Earth.
    bool collared() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return qm_ && zone_ != StoryData::kSiloLine && !qm_->hasFlag("collar_broken");
    }
    // No magic to cast: on Earth until it wakes (the first fight), in Eden while the collar drinks it.
    bool magicHeld() const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return false;
        if (zone_ == StoryData::kSiloLine) return !qm_->hasFlag("earth_magic");
        return !qm_->hasFlag("collar_broken");
    }

    // Device tests: zone, quest states, flags, the open encounter, in one line.
    std::string debugDump() const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return "unbound";
        std::string flags;
        for (const auto& f : qm_->flags()) flags += (flags.empty() ? "" : ",") + f;
        return "zone " + std::to_string(zone_) + " | quests " + qm_->serialize() + " | flags " + flags +
               " | encounter " + encounter_ + " | queue " + std::to_string(queue_.size()) + (open_ ? " open" : "");
    }

    // The HUD's line when no quest is tracked: who has something for you.
    std::string hint() const {
        std::lock_guard<std::mutex> lock(mutex_);
        const StoryZone* z = zoneData();
        if (!qm_ || !z) return "";
        std::string pick;
        for (const auto& npc : z->npcs) {
            int m = qm_->markerFor(npc);
            if (m == 2) return "Return to " + npc;
            if (m == 1 && pick.empty()) pick = "Talk to " + npc;
        }
        return pick;
    }

    // --- Quest tracking: the compass, the map and the journal -------------
    // Where the tracked quest wants you next. kind: NONE (nothing to point at:
    // a fight that finds you, another zone), POINT (a spot, an entrance),
    // NPC (a person here, by name: the Renderer knows where they stand),
    // ENEMY (kill objectives: the nearest monster).
    struct Target {
        enum Kind { NONE, POINT, NPC, ENEMY } kind = NONE;
        float x = 0, z = 0;
        std::string npc, label, quest, questId;
    };
    Target target() const {
        std::lock_guard<std::mutex> lock(mutex_);
        Target t;
        if (!qm_) return t;
        const Quest* q = qm_->tracked();
        const StoryZone* z = zoneData();
        auto here = [&](const std::string& npc) {
            if (!z) return false;
            for (int k = 0; k < (int) z->npcs.size(); k++)
                if (z->npcs[k] == npc) return presentLocked(k);
            return false;
        };
        if (!q) {
            // Nothing open: whoever the HUD's hint names - a ? first, else the
            // one offering the next story quest, else any !.
            if (!z) return t;
            std::string pick; int best = 0;
            for (int k = 0; k < (int) z->npcs.size(); k++) {
                if (!presentLocked(k)) continue;
                const std::string& npc = z->npcs[k];
                int m = qm_->markerFor(npc), score = 0;
                if (m == 2) score = 3;
                else if (m == 1) {
                    score = 1;
                    for (const auto& id : qm_->order()) {
                        const Quest* o = qm_->find(id);
                        if (o && o->giver == npc && o->type == QuestType::MAIN && qm_->isAvailable(*o)) score = 2;
                    }
                }
                if (score > best) { best = score; pick = npc; }
            }
            if (!pick.empty()) { t.kind = Target::NPC; t.npc = pick; t.label = (best == 3 ? "Return to " : "Talk to ") + pick; }
            return t;
        }
        t.quest = q->title; t.questId = q->id;
        auto person = [&](const std::string& npc, const std::string& label) {
            t.label = label;
            if (here(npc)) { t.kind = Target::NPC; t.npc = npc; }
        };
        if (q->zone >= 0 && q->zone != zone_) {
            const StoryZone* qz = StoryData::zone(q->zone);
            t.label = "In " + (qz ? qz->name : std::string("another land"));
            return t;
        }
        if (q->status == QuestStatus::READY_TO_TURN_IN) {
            if (!q->autoComplete) person(q->turnInNpc(), "Return to " + q->turnInNpc());
            return t;
        }
        for (const auto& o : q->objectives) {
            if (o.done()) continue;
            t.label = o.label;
            switch (o.type) {
                case ObjectiveType::TALK_TO: person(o.target, o.label); break;
                case ObjectiveType::VISIT_SPOT:
                    if (o.progress < (int) o.spots.size()) { t.kind = Target::POINT; t.x = o.spots[o.progress].first; t.z = o.spots[o.progress].second; }
                    break;
                case ObjectiveType::ESCORT:
                case ObjectiveType::GATHER:
                    if (!o.spots.empty()) { t.kind = Target::POINT; t.x = o.spots[0].first; t.z = o.spots[0].second; }
                    break;
                case ObjectiveType::CLEAR_ENCOUNTER:
                    if (z) for (const auto& e : z->encounters) {
                        if (e.id != o.target) continue;
                        if (e.placed) { t.kind = Target::POINT; t.x = e.atX; t.z = e.atZ; }
                        else if (e.kind == EncounterKind::RAID) { t.kind = Target::POINT; t.x = world().raid.x; t.z = world().raid.z; }
                        else if (e.kind == EncounterKind::DUNGEON) { t.kind = Target::POINT; t.x = world().dungeon.x; t.z = world().dungeon.z; }
                        else if (encounter_ == e.id) t.kind = Target::ENEMY;
                    }
                    break;
                case ObjectiveType::KILL_RACE:
                case ObjectiveType::KILL_NAMED: t.kind = Target::ENEMY; break;
                default: break;
            }
            return t;
        }
        return t;
    }

    void setTracked(const std::string& id) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (qm_) qm_->setTracked(id);
    }

    // The journal: one row per quest you've begun (hidden ones once they're
    // done), fields split by \x1f:
    //   id, title, type (Main/Side/...), status (QuestStatus), giver, zone name,
    //   tracked (1/0), rewards, objectives ("label\x1dprogress\x1drequired" split
    //   by \x1e), what was said when you took it, what was said when it ended.
    std::vector<std::string> journal() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<std::string> out;
        if (!qm_) return out;
        const Quest* tr = qm_->tracked();
        static const char* kType[] = {"Main", "Side", "Dungeon", "Raid", "Radiant"};
        auto lines = [&](const std::vector<StoryBeat>& beats) {
            std::string s;
            for (const auto& b : qm_->resolve(beats)) {
                if (isMarker(b) || b.line.empty()) continue;
                if (!s.empty()) s += "\n";
                s += b.speaker.empty() ? b.line : b.speaker + ": " + b.line;
            }
            return s;
        };
        const std::string F = "\x1f";
        for (const auto& id : qm_->order()) {
            const Quest* q = qm_->find(id);
            if (!q || q->status == QuestStatus::NOT_STARTED) continue;
            if (q->hidden && q->status != QuestStatus::COMPLETED) continue;
            const StoryZone* qz = q->zone >= 0 ? StoryData::zone(q->zone) : nullptr;
            std::string objs;
            for (const auto& o : q->objectives) {
                if (!objs.empty()) objs += "\x1e";
                objs += o.label + "\x1d" + std::to_string(std::min(o.progress, o.required)) + "\x1d" + std::to_string(o.required);
            }
            std::string row = q->id + F + q->title + F + kType[(int) q->type] + F + std::to_string((int) q->status) + F +
                              q->giver + F + (qz ? qz->name : std::string()) + F + (tr == q ? "1" : "0") + F +
                              rewardText(*q) + F + objs + F + lines(q->offer) + F +
                              (q->status == QuestStatus::COMPLETED ? lines(q->complete) : std::string());
            out.push_back(row);
        }
        return out;
    }

    // "220 XP, 60 gold, 2 iron" (empty when it pays nothing).
    static std::string rewardText(const Quest& q) {
        static const char* kMetal[] = {"iron", "steel", "orichalcum", "titanium", "adamantium"};
        static const char* kStone[] = {"common", "uncommon", "rare", "legendary"};
        std::string s;
        auto add = [&](const std::string& part) { s += (s.empty() ? "" : ", ") + part; };
        if (q.rewardXP > 0) add(std::to_string(q.rewardXP) + " XP");
        if (q.rewardGold > 0) add(std::to_string(q.rewardGold) + " gold");
        for (const auto& it : q.rewardItems) {
            std::string part = std::to_string(it.second) + " ";
            if (it.first >= 0 && it.first < 5) part += kMetal[it.first];
            else if (it.first >= 10 && it.first < 14) part += std::string(kStone[it.first - 10]) + (it.second > 1 ? " mana stones" : " mana stone");
            else part += "components";
            add(part);
        }
        return s;
    }

    // --- Encounters -------------------------------------------------------
    bool inEncounter() const { std::lock_guard<std::mutex> lock(mutex_); return !encounter_.empty(); }
    bool unarmed() const {
        std::lock_guard<std::mutex> lock(mutex_);
        const Encounter* e = encounterLocked();
        return e && e->unarmed;
    }
    std::string encounterId() const { std::lock_guard<std::mutex> lock(mutex_); return encounter_; }
    std::string encounterName() const {
        std::lock_guard<std::mutex> lock(mutex_);
        const Encounter* e = encounterLocked();
        return e ? e->name : "";
    }

    // Lines from outside the quests (a freed slaver camp's thanks): read like any others.
    void play(const std::vector<StoryBeat>& beats) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& b : beats) queue_.push_back(b);
    }

    // A fight the story wants now: scripted fights start where the player
    // stands; dungeons and raids when they step onto the entrance.
    bool maybeStartEncounter(float px, float pz) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_ || !encounter_.empty() || open_ || !queue_.empty()) return false;
        const StoryZone* z = zoneData();
        if (!z) return false;
        for (const auto& e : z->encounters) {
            if (!qm_->encounterWanted(e.id)) continue;
            if (e.kind != EncounterKind::FIGHT || e.placed) {
                Place p = e.placed ? Place{e.atX, e.atZ} : e.kind == EncounterKind::RAID ? world().raid : world().dungeon;
                float r = e.placed ? 2.5f * kEntranceRadius : kEntranceRadius;   // a fight's spot is a wide one
                float dx = px - p.x, dz = pz - p.z;
                if (dx * dx + dz * dz > r * r) continue;
            }
            encounter_ = e.id;
            wave_ = 0;
            phase_ = 1;
            for (const auto& b : e.enter) queue_.push_back(b);
            aout << "STORY: encounter " << e.name << std::endl;
            return true;
        }
        return false;
    }

    // Entrances to draw (a beacon at each place a quest is waiting on).
    std::vector<Place> entrances() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<Place> out;
        const StoryZone* z = zoneData();
        if (!qm_ || !z || !encounter_.empty()) return out;
        for (const auto& e : z->encounters)
            if ((e.kind != EncounterKind::FIGHT || e.placed) && qm_->encounterWanted(e.id))
                out.push_back(e.placed ? Place{e.atX, e.atZ} : e.kind == EncounterKind::RAID ? world().raid : world().dungeon);
        for (const auto& s : qm_->nextSpots(zone_)) out.push_back({s.first, s.second});   // side quests' spots
        return out;
    }

    // Each frame, where you stand: the side quests' spots you reach, and the
    // people you're escorting walking after you (they stop to wait 2 m off).
    void updateWorld(float px, float pz, float dt) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return;
        bool moved = false;
        auto found = qm_->reachSpot(zone_, px, pz, 3.5f);
        for (const auto& b : found) queue_.push_back(b);
        moved = !found.empty();
        auto escorts = qm_->activeEscorts(zone_);
        for (auto it = follow_.begin(); it != follow_.end();) {   // finished or dropped escorts go home
            bool live = std::any_of(escorts.begin(), escorts.end(), [&](const QuestManager::Escort& e) { return e.who == it->first; });
            it = live ? std::next(it) : follow_.erase(it);
        }
        for (const auto& e : escorts) {
            auto it = follow_.find(e.who);
            if (it == follow_.end()) {
                Place from = world().hub;
                for (const auto& st : world().stands) if (st.name == e.who) from = {st.x, st.z};
                it = follow_.emplace(e.who, from).first;
            }
            Place& f = it->second;
            float dx = px - f.x, dz = pz - f.z, d = sqrtf(dx * dx + dz * dz);
            if (d > 2.4f && d < 30.0f) {   // they keep up at a walk; too far and they wait for you
                float step = std::min(d - 2.0f, 4.2f * dt);
                f.x += dx / d * step; f.z += dz / d * step;
            }
            if ((f.x - e.x) * (f.x - e.x) + (f.z - e.z) * (f.z - e.z) < 4.5f * 4.5f) {
                qm_->escortArrived(e.who);
                aout << "STORY: " << e.who << " is safe" << std::endl;
                moved = true;
            }
        }
        if (moved) settleLocked();
    }
    // Where an escorted person is now (false: at their stand as usual).
    bool escortPos(const std::string& who, Place& out) const {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = follow_.find(who);
        if (it == follow_.end()) return false;
        out = it->second;
        return true;
    }
    void resetEscorts() { std::lock_guard<std::mutex> lock(mutex_); follow_.clear(); }

    // The field is clear: the encounter's next wave, or false once it's won
    // (the cleared beats queue and the quests hear about it).
    bool nextWave(EncounterWave& out, int& waveIndex) {
        std::lock_guard<std::mutex> lock(mutex_);
        const Encounter* e = encounterLocked();
        if (!e) return false;
        if (wave_ < (int)e->waves.size()) { waveIndex = wave_; out = e->waves[wave_++]; return true; }
        for (const auto& b : e->cleared) queue_.push_back(b);
        std::string id = encounter_;
        encounter_.clear();
        qm_->setFlag("cleared_" + id);
        qm_->onClearEncounter(id);
        settleLocked();
        return false;
    }
    // How many of the open encounter's waves have come on.
    int waveIndex() const { std::lock_guard<std::mutex> lock(mutex_); return wave_; }
    // Is this wave the encounter's last (a raid's boss)?
    bool lastWave() const {
        std::lock_guard<std::mutex> lock(mutex_);
        const Encounter* e = encounterLocked();
        return e && wave_ >= (int)e->waves.size();
    }

    // A raid boss's health: the phases at two-thirds and one-third queue
    // their lines and return the adds to send in.
    std::vector<EncounterWave> bossHealth(float fraction) {
        std::lock_guard<std::mutex> lock(mutex_);
        const Encounter* e = encounterLocked();
        if (!e || e->kind != EncounterKind::RAID) return {};
        if ((phase_ == 1 && fraction <= 0.66f) || (phase_ == 2 && fraction <= 0.33f)) {
            ++phase_;
            for (const auto& b : phase_ == 2 ? e->phase2 : e->phase3) queue_.push_back(b);
            return e->phaseAdds;
        }
        return {};
    }
    int phase() const { std::lock_guard<std::mutex> lock(mutex_); return phase_; }

    // The player fell: the encounter can be tried again from the start.
    void abandonEncounter() { std::lock_guard<std::mutex> lock(mutex_); encounter_.clear(); }

    // Ore mined (Simulation::updateMining): gather objectives count it.
    void onGather(int kind, int count) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return;
        qm_->onGather(kind, count);
        settleLocked();
    }
    // A quest has been taken (or finished): what the story has handed you.
    bool questTaken(const std::string& id) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return qm_ && qm_->getQuestStatus(id) != QuestStatus::NOT_STARTED;
    }
    // The story flags and every completed quest id, copied under the lock
    // (the territory map reads them on the UI thread).
    std::set<std::string> flagsSnapshot() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::set<std::string> out;
        if (!qm_) return out;
        out = qm_->flags();
        for (const auto& id : qm_->order())
            if (qm_->getQuestStatus(id) == QuestStatus::COMPLETED) out.insert(id);
        return out;
    }
    // Debug toggles for flags the story will set later (tobin_revealed, player_heart).
    bool toggleFlag(const std::string& f) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return false;
        if (qm_->hasFlag(f)) { qm_->clearFlag(f); return false; }
        qm_->setFlag(f);
        return true;
    }
    // A quest nobody offers (the territory map's unseating quests).
    bool startQuest(const std::string& id) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_ || !qm_->start(id)) return false;
        settleLocked();
        return true;
    }
    void onKill(int race, const std::string& name) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return;
        qm_->onKill(race, name);
        settleLocked();
    }

private:
    void enterZoneLocked(int z) {
        zone_ = z;
        const StoryZone* data = zoneData();
        if (data && !(visited_ & (1 << z))) {
            visited_ |= 1 << z;
            for (const auto& b : data->arrival) queue_.push_back(b);
        }
        qm_->onVisitZone(z);
        events_.push_back({Event::TRAVEL, z});
        settleLocked();
        if (data) aout << "STORY: " << data->act << " - " << data->name << std::endl;
    }

    // Finish quests that end by themselves and start the next scenes, until nothing moves.
    void settleLocked() {
        for (bool moved = true; moved;) {
            moved = false;
            for (const Quest* q : qm_->takeAutoCompleted()) {
                for (const auto& b : q->complete) queue_.push_back(b);
                completedLocked(*q);
                moved = true;
            }
            for (const Quest* q : qm_->takeAutoStarted(zone_)) {
                for (const auto& b : q->offer) queue_.push_back(b);
                moved = true;
            }
        }
    }

    void completedLocked(const Quest& q) {
        if (q.id.rfind("favour:", 0) == 0) {   // §10: a favour done, +2 with whoever asked
            std::vector<Standing::Notice> n;
            qm_->standing.favourDone(q.turnIn, &n);
            addNotices(n);
        }
        if (q.rewardXP > 0 || q.rewardGold > 0) events_.push_back({Event::REWARD, q.rewardXP, q.rewardGold, q.title});
        for (const auto& it : q.rewardItems) events_.push_back({Event::ITEM, it.first, it.second, q.title});
        // A side quest says what it paid.
        if (q.type == QuestType::SIDE && !q.hidden) {
            std::string s = "Reward: " + rewardText(q);
            queue_.push_back({"", s + "."});
        }
        if (q.travelToZone >= 0) pendingTravel_ = q.travelToZone;
        // Its lines come first; then it counts as played.
        if (std::all_of(queue_.begin(), queue_.end(), isMarker)) playedOutLocked(q.id);
        else queue_.push_back({kMarker, q.id});
    }

    // A quest's last line has been read.
    void playedOutLocked(const std::string& id) {
        // The zone's opening is over: the beasts carry you to the hub.
        if (id == world().startUntil) events_.push_back({Event::TO_HUB});
    }
    static constexpr const char* kMarker = "@played";
    static bool isMarker(const StoryBeat& b) { return b.speaker == kMarker; }
    bool playedLocked(const std::string& id) const {
        if (!qm_ || qm_->getQuestStatus(id) != QuestStatus::COMPLETED) return false;
        return std::none_of(queue_.begin(), queue_.end(), [&](const StoryBeat& b) { return isMarker(b) && b.line == id; });
    }

    bool openingLocked() const {
        const auto& w = world();
        return !w.startUntil.empty() && qm_ && !playedLocked(w.startUntil);
    }

    bool visibleLocked(const StoryBeat& b) const {
        return (b.ifFlag.empty() || qm_->holds(b.ifFlag)) && (b.unlessFlag.empty() || !qm_->holds(b.unlessFlag));
    }

    const Encounter* encounterLocked() const {
        return encounter_.empty() ? nullptr : StoryData::encounter(zone_, encounter_);
    }

    std::string zoneTitle() const {
        const StoryZone* z = zoneData();
        return z ? z->act : "";
    }

    static std::string idleLine(const std::string& npc, Standing::Band band) {
        if (band == Standing::Band::Displeased) return "What.";   // DRAFT: curt (§3 Amber)
        if (npc == "Sister Mary") return "Goodnight.";
        if (npc == "Pvt. Hale") return "Don't look at me, Farmer. I just work here.";
        if (band == Standing::Band::Friendly) return "Good to see you. Sit a while.";   // DRAFT
        return "Nothing more for now.";
    }

    // --- Standing: the dialogue's side ---
    static constexpr const char* kSep = "\x1f";
    struct Shown { int index; bool locked; };   // the buttons on screen -> the beat's choices

    static std::string npcOrEmpty(const std::string& speaker) { return Standing::npc(speaker) ? speaker : std::string(); }
    static std::string choiceIdOf(const StoryBeat& b) {
        return b.choiceId.empty() ? Standing::autoChoiceId(b.speaker, b.line) : b.choiceId;
    }
    long long dayLocked() const { return host_.day ? host_.day() : 0; }

    void addNotices(const std::vector<Standing::Notice>& n) {
        for (const auto& x : n) {
            notices_.push_back(x);
            aout << "STANDING: " << x.text() << " (" << Standing::bandName(x.band) << ")" << std::endl;
        }
    }
    // An answer's effect, said: who approves, then your Mercy or Iron.
    void respondLocked(const std::string& id, const Standing::Reaction& r, const StoryBeat& front) {
        auto& L = qm_->standing;
        int m = L.mercy(), i = L.iron();
        auto said = L.respond(id, r, npcOrEmpty(front.speaker), front.witnesses);
        auto meter = [&](const char* name, char letter, int by) {
            if (by <= 0) return;
            Standing::Notice n; n.who = std::string(name) + " +" + std::to_string(by); n.meter = letter; said.push_back(n);
        };
        meter("Mercy", 'M', L.mercy() - m);
        meter("Iron", 'I', L.iron() - i);
        addNotices(said);
    }
    std::string takeNoticesLocked() {
        std::string s;
        for (const auto& n : notices_) s += std::string(kSep) + "ok=" + n.text() + ":" + (n.meter ? n.meter : Standing::bandLetter(n.band));
        notices_.clear();
        return s;
    }

    // A tag the player holds (§7): their order, background and rank (the Host), or a faction's
    // band, "Council: Green" (at least that band).
    bool tagHeldLocked(const std::string& tag) const {
        auto colon = tag.find(':');
        if (colon != std::string::npos) {
            std::string name = tag.substr(0, colon), band = tag.substr(colon + 1);
            while (!band.empty() && band[0] == ' ') band.erase(0, 1);
            for (const auto& f : Standing::factions()) {
                if (std::string(f.name).find(name) == std::string::npos) continue;
                for (int b = 0; b < 4; b++)
                    if (band == Standing::bandName((Standing::Band) b)) return (int) qm_->standing.factionBand(f.id) >= b;
            }
            return false;
        }
        return host_.tag && host_.tag(tag);
    }
    bool choiceAllowedLocked(const StoryChoice& c) const {
        return (c.ifFlag.empty() || qm_->hasFlag(c.ifFlag)) && (c.unlessFlag.empty() || !qm_->hasFlag(c.unlessFlag)) &&
               (c.tag.empty() || tagHeldLocked(c.tag));
    }
    bool interruptOpenLocked(const StoryBeat& b) const {
        if (b.interrupt.empty() || !b.interrupt[0].on) return false;
        const StoryInterrupt& it = b.interrupt[0];
        return qm_->standing.mercy() >= it.needsMercy && qm_->standing.iron() >= it.needsIron &&
               !qm_->standing.made("irq:" + choiceIdOf(b));
    }

    // An NPC's menu (§10): a gift (once a day, if you carry something), a favour (White and up,
    // once a day). Only the NPCs Standing.h knows; never enemies. Empty when there's nothing.
    std::vector<StoryChoice> menuLocked(const std::string& npc) {
        std::vector<StoryChoice> out;
        const Standing::NpcDef* def = Standing::npc(npc);
        if (!def || def->enemy) return out;
        // (Not while the opening's still teaching: Rewi handing over the potions ended on "Give a gift".)
        if (zone_ == StoryData::kSiloLine && !playedLocked("p_wolves")) return out;
        auto& L = qm_->standing;
        long long day = dayLocked();
        bool anyGift = false;
        for (int g = 0; g < (int) Standing::Gift::COUNT; g++)
            anyGift |= Standing::giftObtainable((Standing::Gift) g) && host_.giftCount && host_.giftCount((Standing::Gift) g) > 0;
        if (anyGift && !L.giftedToday(npc, day) && L.npcBand(npc) != Standing::Band::Hated) out.push_back(action("Give a gift", "@gift"));
        const Quest* fav = qm_->find("favour:" + npc);
        if (fav && fav->status == QuestStatus::NOT_STARTED && L.favourOpen(npc, day))
            out.push_back(action("Any small jobs?", "@favour"));
        if (!out.empty()) out.push_back(action("Farewell", "@bye"));
        return out;
    }
    StoryBeat idleBeatLocked(const std::string& npc) {
        const Standing::NpcDef* def = Standing::npc(npc);
        StoryBeat b = story::say(npc, idleLine(npc, def ? qm_->standing.npcBand(npc) : Standing::Band::Neutral));
        b.choices = menuLocked(npc);
        return b;
    }
    // The menu on the last line `npc` says in this conversation, if that line asks nothing itself.
    void attachMenuLocked(const std::string& npc) {
        for (auto it = queue_.rbegin(); it != queue_.rend(); ++it) {
            if (isMarker(*it)) continue;
            if (it->speaker == npc && it->choices.empty() && it->interrupt.empty()) it->choices = menuLocked(npc);
            return;
        }
    }
    // §3 Red: the only option is "Why don't you like me?"; then the amends task.
    StoryBeat redBeatLocked(const std::string& npc) {
        const Standing::NpcDef* def = Standing::npc(npc);
        StoryBeat b = story::say(npc, "I've nothing to say to you.");   // DRAFT
        if (qm_->hasFlag("amends:" + npc)) {
            b.line = "Well?";   // DRAFT
            if (def && def->amends != Standing::kNoGift && host_.giftCount && host_.giftCount(def->amends) >= def->amendsCount)
                b.choices.push_back(action("I brought what you asked for.", "@amends"));
            b.choices.push_back(action("Not yet.", "@bye"));
        } else b.choices.push_back(action("Why don't you like me?", "@why"));
        return b;
    }
    static StoryChoice action(const std::string& label, const std::string& act) { StoryChoice c; c.label = label; c.action = act; return c; }

    static std::string countOf(Standing::Gift g, int n) {
        if (g == Standing::Gift::Mana) return n == 1 ? "a mana stone" : std::to_string(n) + " mana stones";
        return std::to_string(n) + " " + Standing::giftName(g);
    }

    void runActionLocked(const StoryBeat& from, const StoryChoice& c) {
        const std::string npc = from.speaker;
        const Standing::NpcDef* def = Standing::npc(npc);
        auto& L = qm_->standing;
        long long day = dayLocked();
        if (c.action == "@bye") return;
        if (c.action == "@gift") {
            StoryBeat ask = story::say(npc, "For me?");   // DRAFT
            for (int g = 0; g < (int) Standing::Gift::COUNT; g++) {
                auto gift = (Standing::Gift) g;
                if (Standing::giftObtainable(gift) && host_.giftCount && host_.giftCount(gift) > 0)
                    ask.choices.push_back(action(std::string("Give ") + Standing::giftName(gift), "@give:" + std::to_string(g)));
            }
            ask.choices.push_back(action("Never mind", "@bye"));
            queue_.push_front(ask);
        } else if (c.action.rfind("@give:", 0) == 0) {
            auto gift = (Standing::Gift) std::atoi(c.action.c_str() + 6);
            if (!host_.takeGift || !host_.takeGift(gift, 1)) return;
            std::vector<Standing::Notice> n;
            auto r = L.give(npc, gift, day, &n);
            addNotices(n);
            using GR = Standing::Ledger::GiftResult;
            std::string line = r == GR::Loved ? npc + " is delighted." : r == GR::Liked ? npc + " thanks you for it."
                                                                                       : npc + " takes it, politely.";   // DRAFT
            queue_.push_front(story::tell(line));
        } else if (c.action == "@favour") {
            if (!qm_->start("favour:" + npc)) return;
            L.markFavourTaken(npc, day);
            queue_.push_front(story::say(npc, "There's always something on the roads. Clear three of them off for me."));   // DRAFT
        } else if (c.action == "@why") {
            qm_->setFlag("amends:" + npc);
            if (def && def->amends != Standing::kNoGift)
                queue_.push_front(story::say(npc, "Bring me " + countOf(def->amends, def->amendsCount) + ". Then we'll talk."));   // DRAFT
            if (def) queue_.push_front(story::say(npc, def->whyRed));
        } else if (c.action == "@amends") {
            if (!def || !host_.takeGift || !host_.takeGift(def->amends, def->amendsCount)) return;
            L.finishAmends(npc);
            qm_->clearFlag("amends:" + npc);
            notices_.push_back({npc, true, L.npcBand(npc), false});
            aout << "STANDING: amends made with " << npc << std::endl;
            queue_.push_front(story::say(npc, "...Fine. We start again. Don't make me regret it."));   // DRAFT
        }
    }

    // §10 Favours: a small repeatable job for each named NPC in the story's zones (White and up, once a day).
    static const std::vector<Quest>& favourQuests() {
        static const std::vector<Quest> k = [] {
            std::vector<Quest> v;
            for (int zi = 0; zi < (int) StoryData::zones().size(); zi++)
                for (const auto& npc : StoryData::zones()[zi].npcs) {
                    const Standing::NpcDef* d = Standing::npc(npc);
                    if (!d || d->enemy) continue;
                    Quest q;
                    q.id = "favour:" + npc; q.title = "A Favour for " + npc; q.type = QuestType::RADIANT; q.zone = zi;
                    q.turnIn = npc; q.repeatable = true;
                    QuestObjective o{ObjectiveType::KILL_RACE, ""}; o.value = -1; o.required = 3; o.label = "Clear three creatures off the roads";
                    q.objectives = {o};
                    q.complete = {story::say(npc, "That's a help. Thank you.")};   // DRAFT
                    q.rewardXP = 20; q.rewardGold = 10;
                    v.push_back(q);
                }
            return v;
        }();
        return k;
    }

    mutable std::mutex mutex_;
    QuestManager* qm_ = nullptr;
    int zone_ = 0;
    std::map<std::string, Place> follow_;   // people being escorted, where they are
    int visited_ = 0;
    std::deque<StoryBeat> queue_;
    CamShot shot_;               // the cutscene shot on screen
    std::string lastSpeaker_;    // the last story person framed speaking (your lines are shot from them)
    int shotSerial_ = 0;
    bool open_ = false;
    int pendingTravel_ = -1;
    std::string encounter_;
    int wave_ = 0;
    int phase_ = 1;
    std::vector<Event> events_;
    Host host_;
    std::vector<Shown> shown_;                // the buttons of the line on screen
    std::vector<Standing::Notice> notices_;   // approval lines waiting for the next reply
};

#endif //RIFTS_STORYDIRECTOR_H
