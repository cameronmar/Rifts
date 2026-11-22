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

    // Ties the story to a character's quests. Registers the quests the first
    // time, applies saved progress, and enters the saved zone.
    void bind(QuestManager& qm, int zone, int visited, const std::string& savedQuests, const std::string& savedFlags) {
        std::lock_guard<std::mutex> lock(mutex_);
        qm_ = &qm;
        qm = QuestManager();
        for (const auto& q : StoryData::quests()) qm.addQuest(q);
        for (const auto& q : Territory::unseatQuests()) qm.addQuest(q);   // started from the territory map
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
    // button pressed on the line showing.
    std::vector<std::string> dialogue(int who, int option) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!qm_) return {"@close"};
        if (option < 0) {
            open_ = true;
            const StoryZone* z = zoneData();
            int k = who - kNpcBase;
            if (who != kScene && queue_.empty() && z && k >= 0 && k < (int)z->npcs.size()) {
                const std::string& npc = z->npcs[k];
                TalkResult r = qm_->talk(npc);
                for (auto& b : r.beats) queue_.push_back(b);
                if (r.completed) completedLocked(*r.completed);
                settleLocked();
                if (queue_.empty()) queue_.push_back(story::say(npc, idleLine(npc)));
            }
        } else if (!queue_.empty()) {
            StoryBeat front = queue_.front();
            queue_.pop_front();
            if (!front.choices.empty()) {
                const StoryChoice& c = front.choices[std::clamp(option, 0, (int)front.choices.size() - 1)];
                if (c.tone != ChoiceTone::NONE) events_.push_back({Event::TONE, (int)c.tone});
                auto reply = qm_->choose(c);
                for (auto it = reply.rbegin(); it != reply.rend(); ++it) queue_.push_front(*it);
            }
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
            if (pendingTravel_ >= 0) { int z = pendingTravel_; pendingTravel_ = -1; enterZoneLocked(z); }
            return {"@close"};
        }
        const StoryBeat& b = queue_.front();
        if (b.shot.on) { shot_ = b.shot; shotSerial_++; }
        std::vector<std::string> out = {b.speaker.empty() ? zoneTitle() : b.speaker, b.line};
        bool more = std::any_of(queue_.begin() + 1, queue_.end(), [&](const StoryBeat& n) { return !isMarker(n) && visibleLocked(n); });
        if (b.choices.empty()) out.push_back(more ? "Continue" : "Close");
        else for (const auto& c : b.choices) out.push_back(c.label);
        return out;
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
    // No magic of your own until the collar breaks (Act 1, Break Your
    // Collar): on Earth you've never cast; in Eden the collar drinks it.
    bool collared() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return qm_ && !qm_->hasFlag("collar_broken");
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
        return (b.ifFlag.empty() || qm_->hasFlag(b.ifFlag)) && (b.unlessFlag.empty() || !qm_->hasFlag(b.unlessFlag));
    }

    const Encounter* encounterLocked() const {
        return encounter_.empty() ? nullptr : StoryData::encounter(zone_, encounter_);
    }

    std::string zoneTitle() const {
        const StoryZone* z = zoneData();
        return z ? z->act : "";
    }

    static std::string idleLine(const std::string& npc) {
        if (npc == "Sister Mary") return "Goodnight.";
        if (npc == "Pvt. Hale") return "Don't look at me, Farmer. I just work here.";
        return "Nothing more for now.";
    }

    mutable std::mutex mutex_;
    QuestManager* qm_ = nullptr;
    int zone_ = 0;
    std::map<std::string, Place> follow_;   // people being escorted, where they are
    int visited_ = 0;
    std::deque<StoryBeat> queue_;
    CamShot shot_;               // the cutscene shot on screen
    int shotSerial_ = 0;
    bool open_ = false;
    int pendingTravel_ = -1;
    std::string encounter_;
    int wave_ = 0;
    int phase_ = 1;
    std::vector<Event> events_;
};

#endif //RIFTS_STORYDIRECTOR_H
