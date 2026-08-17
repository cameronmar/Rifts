#ifndef RIFTS_QUESTTRACKER_H
#define RIFTS_QUESTTRACKER_H

#include <string>
#include <vector>
#include <map>
#include "AndroidOut.h"

enum class QuestStatus { NOT_STARTED, IN_PROGRESS, READY_TO_TURN_IN, COMPLETED };

struct Quest {
    std::string id;
    std::string title;
    std::string description;
    std::string requiredItemId = "";
    bool bossKillRequired = false;
    QuestStatus status = QuestStatus::NOT_STARTED;
};

class QuestManager {
public:
    QuestManager() {
        addQuest({"q_plains_01", "The Missing Locket", "Find the heirloom in the old cellar.", "locket_01"});
        addQuest({"q_desert_01", "Scorpion Menace", "Slay the Desert King.", "", true});
    }

    void addQuest(Quest q) { quests_[q.id] = q; }

    QuestStatus getQuestStatus(const std::string& id) const {
        if (quests_.count(id)) return quests_.at(id).status;
        return QuestStatus::NOT_STARTED;
    }

    void onPlayerObtainedItem(const std::string& itemId) {
        for (auto& [id, q] : quests_) {
            if (q.requiredItemId == itemId && q.status != QuestStatus::COMPLETED) {
                q.status = QuestStatus::READY_TO_TURN_IN;
                aout << "QUEST LOG: " << q.title << " is ready to turn in (Item Found)!" << std::endl;
            }
        }
    }

    void onPlayerKilledBoss(const std::string& bossName) {
        for (auto& [id, q] : quests_) {
            if (q.bossKillRequired && q.status != QuestStatus::COMPLETED) {
                q.status = QuestStatus::READY_TO_TURN_IN;
                aout << "QUEST LOG: " << q.title << " is ready to turn in (Boss Slain)!" << std::endl;
            }
        }
    }

    std::string getNPCDialogue(const std::string& questId) {
        if (!quests_.count(questId)) return "Hello traveller.";
        Quest& q = quests_[questId];
        switch (q.status) {
            case QuestStatus::NOT_STARTED:
                return "I have a task for you: " + q.description + " Will you help?";
            case QuestStatus::IN_PROGRESS:
                return "Any luck with the " + q.title + "? I am still waiting.";
            case QuestStatus::READY_TO_TURN_IN:
                return "Ah, you've already done it! Splendid! Here is your reward.";
            case QuestStatus::COMPLETED:
                return "The people of this zone thank you for your service.";
        }
        return "...";
    }

    void advanceQuest(const std::string& questId) {
        if (!quests_.count(questId)) return;
        Quest& q = quests_[questId];
        if (q.status == QuestStatus::NOT_STARTED) q.status = QuestStatus::IN_PROGRESS;
        else if (q.status == QuestStatus::READY_TO_TURN_IN) q.status = QuestStatus::COMPLETED;
    }

    std::string getActiveObjectiveText() const {
        for (auto const& [id, q] : quests_) {
            if (q.status == QuestStatus::IN_PROGRESS) return q.title + ": " + q.description;
            if (q.status == QuestStatus::READY_TO_TURN_IN) return q.title + ": Ready to turn in!";
        }
        return "Explore the Rifts.";
    }

    // Compat for old code if any
    bool isObjectiveComplete(const std::string& id) const {
        return getQuestStatus(id) == QuestStatus::COMPLETED;
    }

private:
    std::map<std::string, Quest> quests_;
};

#endif //RIFTS_QUESTTRACKER_H
