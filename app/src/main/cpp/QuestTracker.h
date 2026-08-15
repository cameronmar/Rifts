#ifndef RIFTS_QUESTTRACKER_H
#define RIFTS_QUESTTRACKER_H

#include <string>
#include <vector>

enum class QuestObjective {
    FORGE_SWORD,
    CLEAR_ORC_FOREST_WAVE_1,
    DEFEAT_ORC_CAPTAIN,
    NONE
};

struct Quest {
    std::string title;
    QuestObjective objective;
    bool completed = false;
};

class QuestManager {
public:
    QuestManager() {
        quests_.push_back({"A Smith's First Step", QuestObjective::FORGE_SWORD});
        quests_.push_back({"Entering the Rift", QuestObjective::CLEAR_ORC_FOREST_WAVE_1});
    }

    void completeObjective(QuestObjective obj) {
        for (auto& q : quests_) {
            if (q.objective == obj && !q.completed) {
                q.completed = true;
                aout << "QUEST COMPLETED: " << q.title << std::endl;
            }
        }
    }

    bool isObjectiveComplete(QuestObjective obj) const {
        for (const auto& q : quests_) {
            if (q.objective == obj) return q.completed;
        }
        return false;
    }

    std::string getActiveObjectiveText() const {
        for (const auto& q : quests_) {
            if (!q.completed) return q.title;
        }
        return "No active quests";
    }

private:
    std::vector<Quest> quests_;
};

#endif //RIFTS_QUESTTRACKER_H
