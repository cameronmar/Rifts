#include <jni.h>
#include <game-activity/native_app_glue/android_native_app_glue.h>
#include "Renderer.h"
#include "SkeletalModel.h"
#include <android/asset_manager_jni.h>
#include "AndroidOut.h"
#include <cmath>

static jobjectArray toStringArray(JNIEnv *env, const std::vector<std::string> &rows);

extern "C" {

struct android_app *g_pApp = nullptr;

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onInitializeCharacter(JNIEnv *env, jobject thiz, jint order, jint gender) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->initializeCharacter(order, gender);
    }
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onPortalClicked(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->enterStage(1);
    }
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onGauntletClicked(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->startHordeMode();
    }
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onChoiceClicked(JNIEnv *env, jobject thiz, jint choice) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->handleChoiceRequest(choice);
    }
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onNPCTalk(JNIEnv *env, jobject thiz, jint index) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        // handleNPCTalk may call back into Java (openShopUI/openForgeUI) via the cached
        // env_, which must belong to the calling thread — this JNI entry runs on the UI
        // thread, not the render thread that normally owns env_, so re-point it first.
        pRenderer->setJNIEnv(env);
        pRenderer->handleNPCTalk(index);
    }
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_onForgeClicked(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->handleForgeRequest();
    }
    return false;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_joinTestGuild(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->joinTestGuild();
    }
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getGuildName(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getGuildName().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getGuildTitle(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getGuildTitleName().c_str());
    }
    return env->NewStringUTF("NONE");
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getInventoryItems(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> items = pRenderer->getPlayerInventoryNames();
        jobjectArray ret = (jobjectArray)env->NewObjectArray(items.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < items.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(items[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getSerializedCharacterData(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getSerializedCharacterData().c_str());
    }
    return env->NewStringUTF("");
}

// The account (Account.h): shared by every character on the install, saved
// beside the slots. Needs no engine, so the title screen can load it first.
JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getAccountData(JNIEnv *env, jobject thiz) {
    std::string s;
    { std::lock_guard<std::mutex> g(accountMutex()); s = account().serialize(); }
    return env->NewStringUTF(s.c_str());
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_loadAccountData(JNIEnv *env, jobject thiz, jstring data) {
    const char *text = env->GetStringUTFChars(data, 0);
    {
        std::lock_guard<std::mutex> g(accountMutex());
        account().deserialize(text);
        aout << "ACCOUNT: loaded, " << account().shards << " shards, " << account().titles.size() << " titles, forge "
             << account().forgeLevel << ", audit #" << localAuthority().auditCount() << std::endl;
    }
    env->ReleaseStringUTFChars(data, text);
}

// The territory map (TerritoryMapScreen.kt): rows, and actions on one territory.
JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getTerritoryRows(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->getTerritoryRows();
    return toStringArray(env, rows);
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getResearchRows(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->getResearchRows();
    return toStringArray(env, rows);
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_researchAction(JNIEnv *env, jobject thiz, jstring jaction, jstring jid, jint slot) {
    const char *a = env->GetStringUTFChars(jaction, 0), *i = env->GetStringUTFChars(jid, 0);
    std::string action = a, id = i;
    env->ReleaseStringUTFChars(jaction, a); env->ReleaseStringUTFChars(jid, i);
    std::string out = g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->researchAction(action, id, slot) : std::string("0|Engine not ready");
    return env->NewStringUTF(out.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_pendingFate(JNIEnv *env, jobject thiz) {
    std::string s = g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->pendingFate() : std::string();
    return env->NewStringUTF(s.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_chooseFate(JNIEnv *env, jobject thiz, jstring jchoice) {
    const char *c = env->GetStringUTFChars(jchoice, 0);
    std::string choice = c;
    env->ReleaseStringUTFChars(jchoice, c);
    std::string out = g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->chooseFate(choice) : std::string("0|Engine not ready");
    return env->NewStringUTF(out.c_str());
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_territoryPoll(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->territoryPoll();
    return toStringArray(env, rows);
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_territoryAction(JNIEnv *env, jobject thiz, jint index, jstring jaction, jint a, jint b) {
    const char *c = env->GetStringUTFChars(jaction, 0);
    std::string action = c;
    env->ReleaseStringUTFChars(jaction, c);
    std::string out = g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->territoryAction(index, action, a, b)
                                                 : std::string("0|Engine not ready");
    return env->NewStringUTF(out.c_str());
}

// The debug panel's live-systems commands: "hour", "day" (fast-forward the
// authority's clock), "gold" (+1000), "shards" (+10), "dump" (state to logcat).
// Returns a line for the panel to show.
JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_debugLive(JNIEnv *env, jobject thiz, jstring jcmd) {
    const char *c = env->GetStringUTFChars(jcmd, 0);
    std::string cmd = c;
    env->ReleaseStringUTFChars(jcmd, c);
    Renderer *r = g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData) : nullptr;
    std::string out = r ? r->debugLive(cmd) : std::string("Engine not ready");
    return env->NewStringUTF(out.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getSaveSummary(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData)
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->getSaveSummary().c_str());
    return env->NewStringUTF("");
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getGearRows(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->gearRows();
    return toStringArray(env, rows);
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getDerivedStats(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->derivedStats();
    return toStringArray(env, rows);
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_unequipSlot(JNIEnv *env, jobject thiz, jint slot) {
    return g_pApp && g_pApp->userData && reinterpret_cast<Renderer *>(g_pApp->userData)->unequipSlot(slot) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_getWorldZone(JNIEnv *env, jobject thiz) {
    return g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->worldZone() : -1;
}

// The music's cue: Simulation::kMusic* (0 the ground's own, 1 battle, 2 boss, 3 underground, 4 camp).
JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_getMusicCue(JNIEnv *env, jobject thiz) {
    return g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->musicCue() : 0;
}

JNIEXPORT jintArray JNICALL
Java_com_example_rifts_MainActivity_takeSfx(JNIEnv *env, jobject thiz) {
    std::vector<int> ids;
    if (g_pApp && g_pApp->userData) ids = reinterpret_cast<Renderer *>(g_pApp->userData)->takeSfx();
    jintArray out = env->NewIntArray((jsize) ids.size());
    if (!ids.empty()) env->SetIntArrayRegion(out, 0, (jsize) ids.size(), reinterpret_cast<const jint *>(ids.data()));
    return out;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_pollAutosave(JNIEnv *env, jobject thiz) {
    return g_pApp && g_pApp->userData && reinterpret_cast<Renderer *>(g_pApp->userData)->pollAutosave() ? JNI_TRUE : JNI_FALSE;
}

// As the app opens (MainActivity.onCreate, before there's a surface): the biggest model files start
// parsing on worker threads, so the engine's load (about 2 s of parsing on the GL thread) overlaps
// the menus being built. In the order the engine loads them; the player bodies are most of it.
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_prefetchModels(JNIEnv *env, jobject thiz, jobject assets) {
    static jobject keep = env->NewGlobalRef(assets);   // the native manager lives as long as this
    AAssetManager *am = AAssetManager_fromJava(env, keep);
    if (!am) return;
    SkeletalModel::prefetch(am, SkeletalModel::startupModels(), 3);
}

// True once the engine (the Renderer) exists: calls before then are dropped.
JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_isEngineReady(JNIEnv *env, jobject thiz) {
    return g_pApp && g_pApp->userData ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_loadSerializedCharacterData(JNIEnv *env, jobject thiz, jstring data) {
    if (g_pApp && g_pApp->userData) {
        const char *nativeData = env->GetStringUTFChars(data, 0);
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->loadSerializedCharacterData(nativeData);
        env->ReleaseStringUTFChars(data, nativeData);
    }
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onMove(JNIEnv *env, jobject thiz, jfloat dx, jfloat dy) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->handleMove(dx, dy);
    }
}

// A finger on the open screen the HUD passed on (HudRoot): the close view's look drag.
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onLookTouch(JNIEnv *env, jobject thiz, jint action, jint id, jfloat x, jfloat y) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->queueLook(action, id, x, y);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onAttack(JNIEnv *env, jobject thiz, jboolean is_heavy, jlong duration_ms) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->handleAttack(is_heavy, duration_ms);
    }
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onAttackHold(JNIEnv *env, jobject thiz, jboolean down) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->handleAttackHold(down);
}

// The greatsword's fighting style (0 montante, 1 zweihander, 2 spadone).
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_setGreatswordStyle(JNIEnv *env, jobject thiz, jint style) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->setGreatswordStyle(style);
}

// The weapon in hand (WeaponKind) and its fighting style.
JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_getHeldWeaponKind(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) return reinterpret_cast<Renderer *>(g_pApp->userData)->heldWeaponKind();
    return 0;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_setFightingStyle(JNIEnv *env, jobject thiz, jint kind, jint style) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->setFightingStyle(kind, style);
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_getFightingStyle(JNIEnv *env, jobject thiz, jint kind) {
    if (g_pApp && g_pApp->userData) return reinterpret_cast<Renderer *>(g_pApp->userData)->fightingStyle(kind);
    return 0;
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_getGreatswordStyle(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) return reinterpret_cast<Renderer *>(g_pApp->userData)->greatswordStyle();
    return 0;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onSpellClicked(JNIEnv *env, jobject thiz, jint index) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->handleSpell(index);
    }
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onDodgeClicked(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->handleDodge();
    }
}

static jobjectArray toStrings(JNIEnv *env, const std::vector<std::string>& rows) {
    jobjectArray a = env->NewObjectArray((jsize) rows.size(), env->FindClass("java/lang/String"), nullptr);
    for (jsize i = 0; i < (jsize) rows.size(); i++) {
        jstring s = env->NewStringUTF(rows[i].c_str());
        env->SetObjectArrayElement(a, i, s);
        env->DeleteLocalRef(s);
    }
    return a;
}
static Renderer* engine() { return g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData) : nullptr; }

// The guard, held while the button is (Simulation::guardTakes: pressed just before a blow it's a perfect parry), and
// the healing potion (Simulation::updateFlasks).
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onGuard(JNIEnv *env, jobject thiz, jboolean down) { Renderer::pressGuard(down); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onHealClicked(JNIEnv *env, jobject thiz) { if (auto* r = engine()) r->handleHeal(); }

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_flasksShown(JNIEnv *env, jobject thiz) { auto* r = engine(); return r ? r->flasksShown() : 0; }

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_conditionsShown(JNIEnv *env, jobject thiz) { auto* r = engine(); return env->NewStringUTF(r ? r->conditionsShown().c_str() : ""); }

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_storyFight(JNIEnv *env, jobject thiz) { auto* r = engine(); return env->NewStringUTF(r ? r->storyFight().c_str() : ""); }

// What felled the player: "kind|by|race|level|damage|share %|hits|foes|seconds|in all|stamina spent|your level".
JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_lastBlow(JNIEnv *env, jobject thiz) {
    auto* r = engine();
    if (!r) return env->NewStringUTF("");
    const auto& b = r->lastBlow();
    char line[256];
    snprintf(line, sizeof line, "%d|%s|%s|%d|%.0f|%.0f|%d|%d|%.1f|%.0f|%d|%d", (int) b.kind, b.by.c_str(), b.race.c_str(), b.level, b.damage, b.share * 100.0f,
             b.blows, b.foes, b.over, b.total, b.spent ? 1 : 0, r->playerLevel());
    return env->NewStringUTF(line);
}

// The rank of each piece of gear in the loot window, by its rows' key.
JNIEXPORT jintArray JNICALL
Java_com_example_rifts_MainActivity_lootGearRanks(JNIEnv *env, jobject thiz) {
    std::vector<int> v;
    if (auto* r = engine()) v = r->lootGearRanks();
    jintArray a = env->NewIntArray((jsize) v.size());
    if (!v.empty()) env->SetIntArrayRegion(a, 0, (jsize) v.size(), v.data());
    return a;
}

// Pack pieces not looked at yet, by pack index; seen: one of them, or every one (-1).
JNIEXPORT jbooleanArray JNICALL
Java_com_example_rifts_MainActivity_packFresh(JNIEnv *env, jobject thiz) {
    std::vector<jboolean> v;
    if (auto* r = engine()) for (const auto& m : r->packMarks()) v.push_back(m.fresh);
    jbooleanArray a = env->NewBooleanArray((jsize) v.size());
    if (!v.empty()) env->SetBooleanArrayRegion(a, 0, (jsize) v.size(), v.data());
    return a;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_seenInPack(JNIEnv *env, jobject thiz, jint index) {
    auto* r = engine();
    if (!r) return;
    auto marks = r->packMarks();
    for (int i = 0; i < (int) marks.size(); i++) if (index < 0 || i == index) r->seenInPack(marks[i].id);
}

// Keen Edge at the smithy (Renderer::critEdgeSmith, critEdgeRows, critEdgeAdd).
JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_critEdgeSmith(JNIEnv *env, jobject thiz) { auto* r = engine(); return toStrings(env, r ? r->critEdgeSmith() : std::vector<std::string>{}); }

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_critEdgeRows(JNIEnv *env, jobject thiz, jint stone) { auto* r = engine(); return toStrings(env, r ? r->critEdgeRows(stone) : std::vector<std::string>{}); }

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_critEdgeAdd(JNIEnv *env, jobject thiz, jint index, jint stone) {
    auto* r = engine();
    return env->NewStringUTF(r ? r->critEdgeAdd(index, stone).c_str() : "-1|");
}

// A named legendary's weapon kind (WeaponKind), for its picture; 0 if it isn't one.
JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_legendKind(JNIEnv *env, jobject thiz, jstring name) {
    const char* c = env->GetStringUTFChars(name, nullptr);
    std::string n = c ? c : "";
    env->ReleaseStringUTFChars(name, c);
    for (int i = 1; i < (int) Legend::COUNT; i++) if (n == Legend::def(i).name) return (jint) Legend::def(i).kind;
    return 0;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onUnlockTarget(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->handleUnlockTarget();
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onSwitchTargetClicked(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->handleSwitchTarget();
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onRollClicked(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->handleRoll();
    }
}

JNIEXPORT jfloatArray JNICALL
Java_com_example_rifts_MainActivity_getDamagePopups(JNIEnv *env, jobject thiz) {
    std::vector<float> data;
    if (g_pApp && g_pApp->userData) data = reinterpret_cast<Renderer *>(g_pApp->userData)->getDamagePopups();
    jfloatArray out = env->NewFloatArray((jsize) data.size());
    if (!data.empty()) env->SetFloatArrayRegion(out, 0, (jsize) data.size(), data.data());
    return out;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_setWorldPaused(JNIEnv *env, jobject thiz, jboolean paused) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->setWorldPaused(paused);
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_setSpellSlot(JNIEnv *env, jobject thiz, jint slot, jstring spell_name) {
    bool ok = false;
    if (g_pApp && g_pApp->userData) {
        const char *nativeName = env->GetStringUTFChars(spell_name, 0);
        ok = reinterpret_cast<Renderer *>(g_pApp->userData)->setSpellSlot(slot, nativeName);
        env->ReleaseStringUTFChars(spell_name, nativeName);
    }
    return ok;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_setQuickSpell(JNIEnv *env, jobject thiz, jstring spell_name) {
    if (!g_pApp || !g_pApp->userData) return false;
    const char *n = env->GetStringUTFChars(spell_name, 0);
    bool ok = reinterpret_cast<Renderer *>(g_pApp->userData)->setQuickSpell(n);
    env->ReleaseStringUTFChars(spell_name, n);
    return ok;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_quickSpellBars(JNIEnv *env, jobject thiz, jint index) {
    return g_pApp && g_pApp->userData && reinterpret_cast<Renderer *>(g_pApp->userData)->quickSpellBars(index);
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getQuickChoice(JNIEnv *env, jobject thiz) {
    std::string s = g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->getQuickChoice() : "";
    return env->NewStringUTF(s.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getQuickSpell(JNIEnv *env, jobject thiz) {
    std::string s = g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->getQuickSpell() : "";
    return env->NewStringUTF(s.c_str());
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_toggleSpellEquip(JNIEnv *env, jobject thiz, jstring skill_name) {
    if (g_pApp && g_pApp->userData) {
        const char *nativeName = env->GetStringUTFChars(skill_name, 0);
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->toggleSpellEquip(nativeName);
        env->ReleaseStringUTFChars(skill_name, nativeName);
    }
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getEquippedSpells(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> spells = pRenderer->getEquippedSpells();
        jobjectArray ret = (jobjectArray)env->NewObjectArray(spells.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < spells.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(spells[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_areSpellSlotsFull(JNIEnv *env, jobject thiz, jstring name) {
    if (!g_pApp || !g_pApp->userData) return false;
    const char *n = env->GetStringUTFChars(name, 0);
    bool full = reinterpret_cast<Renderer *>(g_pApp->userData)->areSpellSlotsFull(n);
    env->ReleaseStringUTFChars(name, n);
    return full;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_blockWard(JNIEnv *env, jobject thiz) {
    std::string n = g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->blockWardName() : std::string();
    return env->NewStringUTF(n.c_str());
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_setBlockWard(JNIEnv *env, jobject thiz, jstring name) {
    if (!g_pApp || !g_pApp->userData) return;
    const char *n = env->GetStringUTFChars(name, 0);
    reinterpret_cast<Renderer *>(g_pApp->userData)->setBlockWard(n);
    env->ReleaseStringUTFChars(name, n);
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_isWardSpell(JNIEnv *env, jobject thiz, jstring name) {
    if (!g_pApp || !g_pApp->userData) return false;
    const char *n = env->GetStringUTFChars(name, 0);
    bool w = reinterpret_cast<Renderer *>(g_pApp->userData)->isWardSpell(n);
    env->ReleaseStringUTFChars(name, n);
    return w;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_isUltimate(JNIEnv *env, jobject thiz, jstring name) {
    if (!g_pApp || !g_pApp->userData) return false;
    const char *n = env->GetStringUTFChars(name, 0);
    bool ult = reinterpret_cast<Renderer *>(g_pApp->userData)->isUltimate(n);
    env->ReleaseStringUTFChars(name, n);
    return ult;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_slotReady(JNIEnv *env, jobject thiz, jint slot) {
    return g_pApp && g_pApp->userData && reinterpret_cast<Renderer *>(g_pApp->userData)->slotReady(slot);
}

JNIEXPORT jbooleanArray JNICALL
Java_com_example_rifts_MainActivity_getFogOfWar(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->getFogOfWar(env);
    }
    return nullptr;
}

// The map: [version, half extent, centre x] (x100) then the ARGB pixels (Terrain::kMapRes^2);
// null until the ground exists or when `known` is already the version.
JNIEXPORT jintArray JNICALL
Java_com_example_rifts_MainActivity_getMapImage(JNIEnv *env, jobject thiz, jint known) {
    if (!g_pApp || !g_pApp->userData) return nullptr;
    auto *r = reinterpret_cast<Renderer *>(g_pApp->userData);
    if (known != 0 && known == Terrain::mapVersion()) return nullptr;
    std::vector<int32_t> px;
    float half = 0, centreX = 0; int version = 0;
    if (!r->mapImage(px, half, centreX, version)) return nullptr;
    jintArray out = env->NewIntArray((jsize) px.size() + 3);
    jint head[3] = {version, (jint) lroundf(half * 100.0f), (jint) lroundf(centreX * 100.0f)};
    env->SetIntArrayRegion(out, 0, 3, head);
    env->SetIntArrayRegion(out, 3, (jsize) px.size(), reinterpret_cast<const jint *>(px.data()));
    return out;
}

JNIEXPORT jbyteArray JNICALL
Java_com_example_rifts_MainActivity_getMapFog(JNIEnv *env, jobject thiz) {
    std::vector<uint8_t> fog;
    if (g_pApp && g_pApp->userData) fog = reinterpret_cast<Renderer *>(g_pApp->userData)->mapFog();
    jbyteArray out = env->NewByteArray((jsize) fog.size());
    if (!fog.empty()) env->SetByteArrayRegion(out, 0, (jsize) fog.size(), reinterpret_cast<const jbyte *>(fog.data()));
    return out;
}

static jobjectArray toStringArray(JNIEnv *env, const std::vector<std::string> &rows) {
    jobjectArray out = env->NewObjectArray((jsize) rows.size(), env->FindClass("java/lang/String"), nullptr);
    for (size_t i = 0; i < rows.size(); i++) {
        jstring js = env->NewStringUTF(rows[i].c_str());
        env->SetObjectArrayElement(out, (jsize) i, js);
        env->DeleteLocalRef(js);
    }
    return out;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_forgeOptions(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->forgeOptions();
    return toStringArray(env, rows);
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_forgePreview(JNIEnv *env, jobject thiz, jint technique, jint blueprint, jint metal,
                                                 jint stone, jint stones, jint mask, jint weight) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData)
        rows = reinterpret_cast<Renderer *>(g_pApp->userData)->forgePreview(technique, blueprint, metal, stone, stones, mask, weight);
    return toStringArray(env, rows);
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_forgeMake(JNIEnv *env, jobject thiz, jint technique, jint blueprint, jint metal,
                                              jint stone, jint stones, jint mask, jint weight, jfloatArray strikes) {
    std::vector<std::string> rows;
    std::vector<float> s;
    if (strikes) {
        jsize n = env->GetArrayLength(strikes);
        s.resize(n);
        if (n > 0) env->GetFloatArrayRegion(strikes, 0, n, s.data());
    }
    if (g_pApp && g_pApp->userData)
        rows = reinterpret_cast<Renderer *>(g_pApp->userData)->forgeMake(technique, blueprint, metal, stone, stones, mask, weight, s);
    return toStringArray(env, rows);
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getMapMarkers(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->mapMarkers();
    return toStringArray(env, rows);
}

JNIEXPORT jfloatArray JNICALL
Java_com_example_rifts_MainActivity_getCompass(JNIEnv *env, jobject thiz) {
    std::vector<float> v = {0, 0, 0, 0, 0};
    if (g_pApp && g_pApp->userData) v = reinterpret_cast<Renderer *>(g_pApp->userData)->compass();
    jfloatArray out = env->NewFloatArray((jsize) v.size());
    env->SetFloatArrayRegion(out, 0, (jsize) v.size(), v.data());
    return out;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getQuestJournal(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->questJournal();
    return toStringArray(env, rows);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_trackQuest(JNIEnv *env, jobject thiz, jstring id) {
    if (!g_pApp || !g_pApp->userData) return;
    const char *c = env->GetStringUTFChars(id, nullptr);
    reinterpret_cast<Renderer *>(g_pApp->userData)->trackQuest(c);
    env->ReleaseStringUTFChars(id, c);
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getMapEntities(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->getMapEntities(env);
    }
    return nullptr;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getTargetCard(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->targetCard().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getEnemyCards(JNIEnv *env, jobject thiz, jint level, jint enemyClass) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->enemyCardRows(env, level, enemyClass);
    }
    return nullptr;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onBuyMapClicked(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->buyMap();
    }
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getKnownSpells(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> names = pRenderer->getKnownSpellNames();
        jobjectArray ret = (jobjectArray)env->NewObjectArray(names.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < names.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(names[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getShopItems(JNIEnv *env, jobject thiz, jint kind) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> items = pRenderer->getShopItems(kind);
        jobjectArray ret = (jobjectArray)env->NewObjectArray(items.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < items.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(items[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_buyShopItem(JNIEnv *env, jobject thiz, jint kind, jint index) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->buyShopItem(kind, index);
    }
    return 3;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getShopHeader(JNIEnv *env, jobject thiz, jint kind) {
    if (g_pApp && g_pApp->userData)
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->getShopHeader(kind).c_str());
    return env->NewStringUTF("");
}

// --- The player's settlement (Renderer's settlement section / TownSystem.h) ---

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getSettlementSummary(JNIEnv *env, jobject thiz, jint plot) {
    if (g_pApp && g_pApp->userData) {
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->getSettlementSummary(plot).c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getSettlementTitle(JNIEnv *env, jobject thiz, jint plot) {
    if (g_pApp && g_pApp->userData) {
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->getSettlementTitle(plot).c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getSettlementRows(JNIEnv *env, jobject thiz, jint plot) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->getSettlementRows(plot);
    return toStringArray(env, rows);
}

// The Collar Room, a room of the Hall (CollarRoomScreen.kt).
JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getCollarRoom(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->getCollarRoom();
    return toStringArray(env, rows);
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_travelToSettlement(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->travelToSettlement().c_str());
    }
    return env->NewStringUTF("The world isn't ready");
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_nearbyTownPlotLabel(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->nearbyTownPlotLabel().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_settlementAction(JNIEnv *env, jobject thiz, jint action, jint arg) {
    if (g_pApp && g_pApp->userData) {
        return reinterpret_cast<Renderer *>(g_pApp->userData)->settlementAction(action, arg);
    }
    return false;
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_nearbyTownPlot(JNIEnv *env, jobject thiz) {
    if (!g_pApp || !g_pApp->userData) return -1;
    return reinterpret_cast<Renderer *>(g_pApp->userData)->nearbyTownPlot();
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getRankUpWeapons(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->getRankUpWeapons();
    jobjectArray ret = env->NewObjectArray((jsize) rows.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
    for (size_t i = 0; i < rows.size(); i++) env->SetObjectArrayElement(ret, (jsize) i, env->NewStringUTF(rows[i].c_str()));
    return ret;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getRankUpBars(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->getRankUpBars();
    jobjectArray ret = env->NewObjectArray((jsize) rows.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
    for (size_t i = 0; i < rows.size(); i++) env->SetObjectArrayElement(ret, (jsize) i, env->NewStringUTF(rows[i].c_str()));
    return ret;
}

namespace {
    jobjectArray counterStrings(JNIEnv *env, const std::vector<std::string>& rows) {
        jobjectArray ret = env->NewObjectArray((jsize) rows.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (size_t i = 0; i < rows.size(); i++) env->SetObjectArrayElement(ret, (jsize) i, env->NewStringUTF(rows[i].c_str()));
        return ret;
    }
    Renderer* counterRenderer() { return g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData) : nullptr; }
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getCounterSellRows(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    return counterStrings(env, r ? r->getCounterSellRows() : std::vector<std::string>{});
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_counterSell(JNIEnv *env, jobject thiz, jint kind, jint id, jint count) {
    Renderer* r = counterRenderer();
    return r ? r->counterSell(kind, id, count) : 0;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getCounterGoods(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    return counterStrings(env, r ? r->getCounterGoods() : std::vector<std::string>{});
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_counterTrade(JNIEnv *env, jobject thiz, jstring offer, jint wantKind, jint wantId, jint wantCount, jboolean commit) {
    Renderer* r = counterRenderer();
    const char* chars = env->GetStringUTFChars(offer, nullptr);
    std::string text = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(offer, chars);
    return env->NewStringUTF(r ? r->counterTrade(text, wantKind, wantId, wantCount, commit).c_str() : "0|0|0|0||0");
}

// --- Dungeon stages and the daily board (DungeonScreen.kt, BoardScreen.kt, QuestRewards.kt) ---

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getDungeonRows(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    return counterStrings(env, r ? r->getDungeonRows() : std::vector<std::string>{});
}

// Test modes: a territory battle (the first territory, stage 1) with a full band of
// hired fighters, the battles where allies fight beside the player. Test runs only.
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugBandBattle(JNIEnv *env, jobject thiz) {
    if (Renderer* r = counterRenderer()) r->requestTerritoryBattle(0, false, 0, 1, 0.0f, 5, 2);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_startDungeonStage(JNIEnv *env, jobject thiz, jint dungeon, jint stage, jint tier, jboolean band) {
    if (Renderer* r = counterRenderer()) r->requestDungeonStage(dungeon, stage, tier, band);
}

// Rift runs (RiftRuns.h, BUILD_ORDER step 11): a run at an open level; salvage fused into a mana stone.
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_startRift(JNIEnv *env, jobject thiz, jint level) {
    if (Renderer* r = counterRenderer()) r->requestRift(level);
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_fuseRiftSalvage(JNIEnv *env, jobject thiz, jint rank) {
    Renderer* r = counterRenderer();
    return env->NewStringUTF(r ? r->fuseRiftSalvage(rank).c_str() : "");
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_leaveDungeon(JNIEnv *env, jobject thiz) {
    if (Renderer* r = counterRenderer()) r->requestLeaveDungeon();
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_isInDungeon(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    return r && r->inDungeon();
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_takeStageResult(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    return env->NewStringUTF(r ? r->takeStageResult().c_str() : "");
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getBoardRows(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    return counterStrings(env, r ? r->getBoardRows() : std::vector<std::string>{});
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_takeBoardCelebrations(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    return counterStrings(env, r ? r->takeBoardCelebrations() : std::vector<std::string>{});
}

// --- Auto-track (the HUD's AUTO button) ---

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_setAutoTrack(JNIEnv *env, jobject thiz, jboolean on) {
    Renderer* r = counterRenderer();
    if (!r) return false;
    if (on && !r->hasAutoTarget()) return false;   // nothing to follow
    r->setAutoTrack(on);
    return true;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_isAutoTracking(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    return r && r->autoTracking();
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_takeAutoArrived(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    return r && r->takeAutoArrived();
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugBoardNextDay(JNIEnv *env, jobject thiz) {
    Renderer* r = counterRenderer();
    if (r && r->playerForDebug()) r->playerForDebug()->debugNextBoardDay();
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getSmithPerks(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->getSmithPerks();
    jobjectArray ret = env->NewObjectArray((jsize) rows.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
    for (size_t i = 0; i < rows.size(); i++) env->SetObjectArrayElement(ret, (jsize) i, env->NewStringUTF(rows[i].c_str()));
    return ret;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getRankUpSmith(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData)
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->getRankUpSmith().c_str());
    return env->NewStringUTF("0|0");
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getRankUpInfo(JNIEnv *env, jobject thiz, jint weaponIndex, jint stoneRankIndex) {
    if (g_pApp && g_pApp->userData)
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->getRankUpInfo(weaponIndex, stoneRankIndex).c_str());
    return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_temperWeapon(JNIEnv *env, jobject thiz, jint weaponIndex, jint stoneRankIndex, jfloat accuracy) {
    if (g_pApp && g_pApp->userData)
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->temperWeapon(weaponIndex, stoneRankIndex, accuracy).c_str());
    return env->NewStringUTF("0|");
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getBuildingCard(JNIEnv *env, jobject thiz, jint plot) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->getBuildingCard(plot);
    jobjectArray ret = env->NewObjectArray((jsize) rows.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
    for (size_t i = 0; i < rows.size(); i++) env->SetObjectArrayElement(ret, (jsize) i, env->NewStringUTF(rows[i].c_str()));
    return ret;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getSmelterRows(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->getSmelterRows();
    jobjectArray ret = env->NewObjectArray((jsize) rows.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
    for (size_t i = 0; i < rows.size(); i++) env->SetObjectArrayElement(ret, (jsize) i, env->NewStringUTF(rows[i].c_str()));
    return ret;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_temperEquippedWeapon(JNIEnv *env, jobject thiz, jint stoneRankIndex, jfloat accuracy) {
    if (g_pApp && g_pApp->userData) {
        return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->temperEquippedWeapon(stoneRankIndex, accuracy).c_str());
    }
    return env->NewStringUTF("0|");
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getMinesInfoText(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getMinesInfoText().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getMissionsInfoText(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getMissionsInfoText().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_hireIronMiner(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->hireIronMiner();
    }
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_dispatchFirstMission(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->dispatchFirstMission();
    }
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_getPlayerGold(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->getPlayerGold();
    }
    return 0;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getRankInfoText(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getRankInfoText().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_isRankTrialUnlocked(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) return reinterpret_cast<Renderer *>(g_pApp->userData)->isRankTrialUnlocked();
    return false;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_onRankTrialClicked(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->startRankTrial();
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getSquadInfoText(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getSquadInfoText().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_recruitTestSquadMember(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->recruitTestSquadMember();
    }
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getSkillTreeHeaderText(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getSkillTreeHeaderText().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getSkillsInfo(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> lines = pRenderer->getSkillsInfo();
        jobjectArray ret = (jobjectArray)env->NewObjectArray(lines.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < lines.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(lines[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getTreeInfo(JNIEnv *env, jobject thiz, jstring tree_id) {
    if (g_pApp && g_pApp->userData) {
        const char *nativeTreeId = env->GetStringUTFChars(tree_id, 0);
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> lines = pRenderer->getTreeInfo(nativeTreeId);
        env->ReleaseStringUTFChars(tree_id, nativeTreeId);
        jobjectArray ret = (jobjectArray)env->NewObjectArray(lines.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < lines.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(lines[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_investSkillPoint(JNIEnv *env, jobject thiz, jstring skill_name) {
    if (g_pApp && g_pApp->userData) {
        const char *nativeName = env->GetStringUTFChars(skill_name, 0);
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->investSkillPoint(nativeName);
        env->ReleaseStringUTFChars(skill_name, nativeName);
    }
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_getAttributePoints(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->getAttributePoints();
    }
    return 0;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getAttributesInfo(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> lines = pRenderer->getAttributesInfo();
        jobjectArray ret = (jobjectArray)env->NewObjectArray(lines.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < lines.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(lines[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_investAttributePoint(JNIEnv *env, jobject thiz, jstring attr_name) {
    if (g_pApp && g_pApp->userData) {
        const char *nativeName = env->GetStringUTFChars(attr_name, 0);
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        pRenderer->investAttributePoint(nativeName);
        env->ReleaseStringUTFChars(attr_name, nativeName);
    }
}

static std::string jstr(JNIEnv *env, jstring s) {
    const char *c = env->GetStringUTFChars(s, 0); std::string out(c); env->ReleaseStringUTFChars(s, c); return out;
}
static Renderer *rendererOrNull() { return g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData) : nullptr; }
JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_refundAttributePoint(JNIEnv *env, jobject, jstring name) {
    auto *r = rendererOrNull(); return r && r->refundAttributePoint(jstr(env, name));
}
JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_refundSkillPoint(JNIEnv *env, jobject, jstring name) {
    auto *r = rendererOrNull(); return r && r->refundSkillPoint(jstr(env, name));
}
JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_spendFreeXp(JNIEnv *env, jobject, jstring name) {
    auto *r = rendererOrNull(); return r && r->spendFreeXp(jstr(env, name));
}
JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_getFreeXp(JNIEnv *, jobject) { auto *r = rendererOrNull(); return r ? r->freeXp() : 0; }
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_commitPoints(JNIEnv *, jobject) { if (auto *r = rendererOrNull()) r->commitPoints(); }
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_revertPoints(JNIEnv *, jobject) { if (auto *r = rendererOrNull()) r->revertPoints(); }
JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_draftPoints(JNIEnv *, jobject) { auto *r = rendererOrNull(); return r ? r->draftPoints() : 0; }
JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_draftCount(JNIEnv *env, jobject, jstring name) {
    auto *r = rendererOrNull(); return r ? r->draftCount(jstr(env, name)) : 0;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getEquipmentSlotsInfo(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> lines = pRenderer->getEquipmentSlotsInfo();
        jobjectArray ret = (jobjectArray)env->NewObjectArray(lines.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < lines.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(lines[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getClassSummaryText(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getClassSummaryText().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getForgeMaterialsInfo(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> lines = pRenderer->getForgeMaterialsInfo();
        jobjectArray ret = (jobjectArray)env->NewObjectArray(lines.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < lines.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(lines[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getForgeStonesInfo(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        std::vector<std::string> lines = pRenderer->getForgeStonesInfo();
        jobjectArray ret = (jobjectArray)env->NewObjectArray(lines.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
        for (int i = 0; i < lines.size(); i++) {
            env->SetObjectArrayElement(ret, i, env->NewStringUTF(lines[i].c_str()));
        }
        return ret;
    }
    return nullptr;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getForgeWeaponInfo(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return env->NewStringUTF(pRenderer->getForgeWeaponInfo().c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_craftWeapon(JNIEnv *env, jobject thiz, jint metalIndex, jint stoneRankIndex, jint weaponTypeIndex) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->craftWeapon(metalIndex, stoneRankIndex, weaponTypeIndex);
    }
    return false;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_upgradeEquippedWeapon(JNIEnv *env, jobject thiz, jint stoneRankIndex) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->upgradeEquippedWeapon(stoneRankIndex);
    }
    return false;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_equipInventoryItem(JNIEnv *env, jobject thiz, jint index) {
    if (g_pApp && g_pApp->userData) {
        auto *pRenderer = reinterpret_cast<Renderer *>(g_pApp->userData);
        return pRenderer->equipInventoryItem(index);
    }
    return false;
}

void handle_cmd(android_app *pApp, int32_t cmd) {
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (pApp->userData) {
                // A Renderer already exists from before (APP_CMD_TERM_WINDOW
                // only tore down its EGL surface, not the object itself -
                // see onSurfaceDestroyed()) - rebuild just the surface/GL
                // resources on the new window and keep every bit of existing
                // game state (player_, currentMonster_, quest progress...)
                // instead of starting over from a blank Renderer. This used
                // to unconditionally `new Renderer(pApp)` here, which wiped
                // all game state on *any* window recreate - including the
                // harmless ones Android does during normal startup/insets/
                // IME churn - and produced a black screen with a stale HUD
                // whenever that raced against a JNI call already in flight
                // (e.g. initializeCharacter() landing on the old Renderer
                // just before it got deleted and replaced).
                reinterpret_cast<Renderer *>(pApp->userData)->onSurfaceCreated();
            } else {
                pApp->userData = new Renderer(pApp);
                SkeletalModel::endPrefetch();   // anything parsed ahead and never asked for goes
            }
            break;
        case APP_CMD_TERM_WINDOW:
            if (pApp->userData) {
                reinterpret_cast<Renderer *>(pApp->userData)->onSurfaceDestroyed();
            }
            break;
        default: break;
    }
}

bool motion_event_filter_func(const GameActivityMotionEvent *motionEvent) {
    auto sourceClass = motionEvent->source & AINPUT_SOURCE_CLASS_MASK;
    return (sourceClass == AINPUT_SOURCE_CLASS_POINTER || sourceClass == AINPUT_SOURCE_CLASS_JOYSTICK);
}

void android_main(struct android_app *pApp) {
    g_pApp = pApp;
    pApp->onAppCmd = handle_cmd;
    android_app_set_motion_event_filter(pApp, motion_event_filter_func);

    while (true) {
        int events;
        struct android_poll_source *pSource;
        while (ALooper_pollOnce(0, nullptr, &events, (void **) &pSource) >= 0) {
            if (pSource) pSource->process(pApp, pSource);
            if (pApp->destroyRequested) return;
        }
        if (pApp->userData) {
            auto *pRenderer = reinterpret_cast<Renderer *>(pApp->userData);
            // Between APP_CMD_TERM_WINDOW and the next APP_CMD_INIT_WINDOW
            // (or before the very first one), there's a live Renderer but no
            // EGL surface to draw into - skip the frame rather than issuing
            // GL calls with no current context.
            if (pRenderer->hasValidSurface()) {
                pRenderer->handleInput();
                pRenderer->render();
            }
        }
    }
}

// --- Character creator (see Renderer::beginCreator) ---
// Static on Renderer: these work before the renderer has finished loading.
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_creatorBegin(JNIEnv *env, jobject thiz) {
    Renderer::beginCreator();
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_creatorCancel(JNIEnv *env, jobject thiz) {
    Renderer::cancelCreator();
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_creatorUpdate(JNIEnv *env, jobject thiz, jint order, jint kit, jint gender,
                                                 jint skin, jint hair, jint eyes, jint face, jint hairStyle,
                                                 jfloat height, jfloat build, jfloat muscle, jboolean bareBody, jboolean armed) {
    Appearance a;
    a.gender = gender == 1 ? Gender::FEMALE : Gender::MALE;
    a.skin = (uint32_t) skin & 0xFFFFFF;
    a.hair = (uint32_t) hair & 0xFFFFFF;
    a.eyes = (uint32_t) eyes & 0xFFFFFF;
    // Since the body types (18 Dec 2026) the creator sends the body type in face's place and the tattoo in
    // hairStyle's (the same call, so no Kotlin/JNI signature change).
    a.face = 0;
    a.hairStyle = 0;
    a.bodyType = std::clamp((int) face, -1, 3);   // -1: the Warden (the test modes, as on PC)
    a.tattoo = std::max(0, (int) hairStyle);
    a.height = std::clamp((float) height, 0.85f, 1.15f);
    a.build = std::clamp((float) build, 0.85f, 1.15f);
    a.muscle = std::clamp((float) muscle, -0.5f, 1.0f);
    Renderer::updateCreator(order, kit, a, bareBody, armed);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_creatorRotate(JNIEnv *env, jobject thiz, jfloat degrees) {
    Renderer::rotateCreator(degrees);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_creatorCloseUp(JNIEnv *env, jobject thiz, jboolean closeUp) {
    Renderer::setCreatorCloseUp(closeUp);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_creatorFinish(JNIEnv *env, jobject thiz, jstring name, jint origin,
                                                 jintArray attributes, jobjectArray skillNames,
                                                 jintArray skillLevels) {
    CreationChoices c;
    const char *utf = env->GetStringUTFChars(name, nullptr);
    c.name = utf ? utf : "";
    if (utf) env->ReleaseStringUTFChars(name, utf);
    c.origin = (Origin) std::clamp((int) origin, 0, (int) Origin::COUNT - 1);
    jsize n = std::min<jsize>(env->GetArrayLength(attributes), 6);
    env->GetIntArrayRegion(attributes, 0, n, c.attributes);
    jsize skillCount = std::min(env->GetArrayLength(skillNames), env->GetArrayLength(skillLevels));
    std::vector<jint> levels(skillCount);
    if (skillCount > 0) env->GetIntArrayRegion(skillLevels, 0, skillCount, levels.data());
    for (jsize i = 0; i < skillCount; ++i) {
        auto js = (jstring) env->GetObjectArrayElement(skillNames, i);
        const char *skill = env->GetStringUTFChars(js, nullptr);
        if (skill) {
            c.skills.emplace_back(skill, levels[i]);
            env->ReleaseStringUTFChars(js, skill);
        }
        env->DeleteLocalRef(js);
    }
    Renderer::finishCreator(c);
}
}

extern "C" {
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_creatorSkipLessons(JNIEnv *env, jobject thiz, jboolean skip) {
    Renderer::setSkipLessons(skip);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugTeleport(JNIEnv *env, jobject thiz, jfloat x, jfloat z) {
    Renderer::debugTeleport(x, z);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugZone(JNIEnv *env, jobject thiz, jint zone) {
    Renderer::debugZone(zone);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugDump(JNIEnv *env, jobject thiz) {
    Renderer::debugDump();
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugForgeKit(JNIEnv *env, jobject thiz) { Renderer::debugForgeKit(); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugForgeFate(JNIEnv *env, jobject thiz, jint fate) { Renderer::debugForgeFate(fate); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugTownKit(JNIEnv *env, jobject thiz) { Renderer::debugTownKit(); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugTownStart(JNIEnv *env, jobject thiz) { Renderer::debugTownStart(); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugTownFound(JNIEnv *env, jobject thiz) { Renderer::debugTownFound(); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugTownFree(JNIEnv *env, jobject thiz, jboolean on) { Town::gFreeBuilds = on; }

// The town's clock, for test runs (Town::gTimeScale): 1 is real time.
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugTownSpeed(JNIEnv *env, jobject thiz, jfloat scale) { Town::gTimeScale = scale < 1.0f ? 1.0f : scale; }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugSpend(JNIEnv *env, jobject thiz) { Renderer::debugSpend(); }

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getCinematicFor(JNIEnv *env, jobject thiz, jstring node) {
    std::string out;
    const char* n = env->GetStringUTFChars(node, nullptr);
    if (g_pApp && g_pApp->userData && n) out = reinterpret_cast<Renderer *>(g_pApp->userData)->cinematicFor(n);
    if (n) env->ReleaseStringUTFChars(node, n);
    return env->NewStringUTF(out.c_str());
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_takeCineCues(JNIEnv *env, jobject thiz) {
    std::vector<std::string> cues;
    if (g_pApp && g_pApp->userData) cues = reinterpret_cast<Renderer *>(g_pApp->userData)->takeCineCues();
    jobjectArray arr = env->NewObjectArray((jsize) cues.size(), env->FindClass("java/lang/String"), nullptr);
    for (size_t i = 0; i < cues.size(); i++) {
        jstring s = env->NewStringUTF(cues[i].c_str());
        env->SetObjectArrayElement(arr, (jsize) i, s);
        env->DeleteLocalRef(s);
    }
    return arr;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugCineSkills(JNIEnv *env, jobject thiz) { Renderer::debugCineSkills(); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugAwaken(JNIEnv *env, jobject thiz) { Renderer::debugAwaken(); }

// --ez savecheck true: each save slot run through the real load (old saves'
// upgrades included) into a throwaway character, never written back. Logs
// the save's gear version and whether every weapon sample is there after.
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugSaveCheck(JNIEnv *env, jobject thiz, jint slot, jstring data) {
    const char *raw = env->GetStringUTFChars(data, 0);
    std::string s = raw;
    env->ReleaseStringUTFChars(data, raw);
    int before = -1;
    if (size_t g = s.find("|gear"); g != std::string::npos) before = atoi(s.c_str() + g + 5);
    Character c;
    c.loadData(s);
    std::string kinds;
    int weapons = 0;
    auto note = [&](const std::shared_ptr<Item>& it) {
        if (!it || (it->getWeaponType() == WeaponType::NONE && it->getWeaponKind() != WeaponKind::SHIELD)) return;
        weapons++;
        kinds += " " + it->getName() + "=" + std::to_string((int) it->getWeaponKind());
    };
    for (const auto& [slotId, it] : c.getEquipment()) note(it);
    for (const auto& it : c.getInventory()) note(it);
    static const char* kNew[] = {"Ash Spear", "Arming Longsword", "Round Shield", "Buckler", "Scutum", "Twin Blades",
                                 "Fighting Knife", "Caestus", "Focus Gauntlets", "Oak Staff", "Dane Axe", "Bearded Axe",
                                 "Flanged Mace", "Pollaxe", "Great Hammer", "Katana", "Chakram"};
    std::string missing;
    for (const char* n : kNew) {
        bool has = false;
        for (const auto& it : c.getInventory()) if (it && it->getName() == n) has = true;
        for (const auto& [slotId, it] : c.getEquipment()) if (it && it->getName() == n) has = true;
        if (!has) missing += std::string(" ") + n;
    }
    std::string again = c.saveData();
    aout << "DEBUG: savecheck slot " << slot << " gear " << before << " -> " << (again.find("|gear8") != std::string::npos ? 8 : -1)
         << ", level " << c.getLevel() << ", " << weapons << " weapons, missing:" << (missing.empty() ? " none" : missing) << std::endl;
    aout << "DEBUG: savecheck kinds" << kinds << std::endl;
    std::string smith;
    for (const auto& node : SkillTreeData::kSmithingTree) smith += " " + std::to_string(c.getSkillLevel(node.name));
    aout << "DEBUG: savecheck smithing ranks" << smith << ", skill points " << c.getSkillPoints() << std::endl;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugCamZoom(JNIEnv *env, jobject thiz, jfloat z) { Renderer::debugCamZoom_.store(std::clamp((float) z, 0.1f, 1.0f)); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_setCameraBob(JNIEnv *env, jobject thiz, jboolean on) { Renderer::cameraBob_.store(on); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_setCameraView(JNIEnv *env, jobject thiz, jint view) { Renderer::cameraView_.store(std::clamp((int) view, 0, 2)); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugTough(JNIEnv *env, jobject thiz, jboolean on) { Renderer::debugTough(on); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugGauntlet(JNIEnv *env, jobject thiz) { Renderer::debugGauntlet(); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugGfx(JNIEnv *env, jobject thiz, jint off) { Renderer::debugGfxOff_.store(off); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugRenderScale(JNIEnv *env, jobject thiz, jfloat s) { Renderer::settingRenderScale_.store(s); }
extern "C" JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugCreatorScale(JNIEnv *env, jobject thiz, jfloat s) { Renderer::creatorScale_.store(s); }

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_setQuality(JNIEnv *env, jobject thiz, jint q) {
    Renderer::settingQuality_.store(std::clamp((int) q, 0, 3));
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_setGraphics(JNIEnv *env, jobject thiz, jboolean shadows, jboolean fps60, jboolean lowRes) {
    Renderer::settingShadows_.store(shadows);
    Renderer::settingSwapInterval_.store(fps60 ? 1 : 2);
    Renderer::settingRenderScale_.store(lowRes ? 0.75f : 1.0f);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugEquip(JNIEnv *env, jobject thiz, jstring name) {
    const char* s = env->GetStringUTFChars(name, nullptr);
    Renderer::debugEquip(s ? s : "");
    if (s) env->ReleaseStringUTFChars(name, s);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugSkip(JNIEnv *env, jobject thiz, jstring quest) {
    const char* s = env->GetStringUTFChars(quest, nullptr);
    Renderer::debugSkip(s ? s : "");
    if (s) env->ReleaseStringUTFChars(quest, s);
}

// TEST MODES (Renderer::TestStart): called before the test character is made.
JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_testStart(JNIEnv *env, jobject thiz, jstring skip, jstring quest, jint place, jfloat x, jfloat z) {
    Renderer::TestStart t{};
    const char* s = env->GetStringUTFChars(skip, nullptr);
    t.skip = s ? s : "";
    if (s) env->ReleaseStringUTFChars(skip, s);
    const char* q = env->GetStringUTFChars(quest, nullptr);
    t.quest = q ? q : "";
    if (q) env->ReleaseStringUTFChars(quest, q);
    t.place = place; t.x = x; t.z = z;
    Renderer::testStart(t);
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_testReady(JNIEnv *env, jobject thiz) { return Renderer::testReady(); }

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_nearbyVein(JNIEnv *env, jobject thiz) {
    if (!g_pApp || !g_pApp->userData) return -1;
    return reinterpret_cast<Renderer *>(g_pApp->userData)->nearbyVein();
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_mineVein(JNIEnv *env, jobject thiz) {
    if (!g_pApp || !g_pApp->userData) return;
    reinterpret_cast<Renderer *>(g_pApp->userData)->requestMine();
}

// The world's looped sounds: {fire gain, pan, engine gain, pan, chute gain, pan, insects}.
JNIEXPORT jfloatArray JNICALL
Java_com_example_rifts_MainActivity_soundLoops(JNIEnv *env, jobject thiz) {
    std::vector<float> v(7, 0.0f);
    if (g_pApp && g_pApp->userData) v = reinterpret_cast<Renderer *>(g_pApp->userData)->soundLoops();
    jfloatArray out = env->NewFloatArray((jsize) v.size());
    env->SetFloatArrayRegion(out, 0, (jsize) v.size(), v.data());
    return out;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_npcInRange(JNIEnv *env, jobject thiz, jint npc) {
    if (!g_pApp || !g_pApp->userData) return JNI_FALSE;
    return reinterpret_cast<Renderer *>(g_pApp->userData)->npcInRange(npc) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_useWorldObject(JNIEnv *env, jobject thiz, jint id) {
    if (!g_pApp || !g_pApp->userData) return;
    reinterpret_cast<Renderer *>(g_pApp->userData)->requestUseObject(id);
}

// The loot window (docs/LOOT.md): opened by the action button's LOOT; not during a fight.
JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_openLoot(JNIEnv *env, jobject thiz, jint serial) {
    return g_pApp && g_pApp->userData && reinterpret_cast<Renderer *>(g_pApp->userData)->openLoot(serial);
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_lootRows(JNIEnv *env, jobject thiz) {
    std::vector<std::string> rows;
    if (g_pApp && g_pApp->userData) rows = reinterpret_cast<Renderer *>(g_pApp->userData)->lootRows();
    jclass str = env->FindClass("java/lang/String");
    jobjectArray a = env->NewObjectArray((jsize) rows.size(), str, nullptr);
    for (jsize i = 0; i < (jsize) rows.size(); i++) {
        jstring s = env->NewStringUTF(rows[i].c_str());
        env->SetObjectArrayElement(a, i, s);
        env->DeleteLocalRef(s);
    }
    return a;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_takeLoot(JNIEnv *env, jobject thiz, jint kind, jint key) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->takeLoot(kind, key);
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_closeLoot(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->closeLoot();
}

// What the HUD may show (HudUnlock), the lesson on now (Tutorial.h) and the ultimate's charge (UltCharge.h).
JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_hudUnlocks(JNIEnv *env, jobject thiz) {
    return g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->hudUnlocks() : 0;
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_wardShown(JNIEnv *env, jobject thiz) {
    return g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->wardShown() : 0;
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_tutorialShown(JNIEnv *env, jobject thiz) {
    return g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->tutorialShown() : 0;
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_ultShown(JNIEnv *env, jobject thiz) {
    return g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->ultShown() : 0;
}

JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_magicNote(JNIEnv *env, jobject thiz) {
    std::string s = g_pApp && g_pApp->userData ? reinterpret_cast<Renderer *>(g_pApp->userData)->magicNote() : "";
    return env->NewStringUTF(s.c_str());
}

// The one action button (Interact.h): "kind|source|id|name".
JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_interactTarget(JNIEnv *env, jobject thiz) {
    if (!g_pApp || !g_pApp->userData) return env->NewStringUTF("0|0|-1|");
    return env->NewStringUTF(reinterpret_cast<Renderer *>(g_pApp->userData)->interactTarget().c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_gatherHerb(JNIEnv *env, jobject thiz, jint patch) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->requestGather(patch);
}

JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_campNearbyNpc(JNIEnv *env, jobject thiz) {
    if (!g_pApp || !g_pApp->userData) return -1;
    return reinterpret_cast<Renderer *>(g_pApp->userData)->campNearbyNpc();
}

JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_campDialogue(JNIEnv *env, jobject thiz, jint npc, jint option) {
    std::vector<std::string> lines = {"@close"};
    if (g_pApp && g_pApp->userData) lines = reinterpret_cast<Renderer *>(g_pApp->userData)->campDialogue(npc, option);
    jobjectArray out = env->NewObjectArray((jsize) lines.size(), env->FindClass("java/lang/String"), nullptr);
    for (jsize i = 0; i < (jsize) lines.size(); i++) {
        jstring s = env->NewStringUTF(lines[i].c_str());
        env->SetObjectArrayElement(out, i, s);
        env->DeleteLocalRef(s);
    }
    return out;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_storySceneWaiting(JNIEnv *env, jobject thiz) {
    if (!g_pApp || !g_pApp->userData) return JNI_FALSE;
    return reinterpret_cast<Renderer *>(g_pApp->userData)->storySceneWaiting() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_storyDemoEnded(JNIEnv *env, jobject thiz) {
    if (!g_pApp || !g_pApp->userData) return JNI_FALSE;
    return reinterpret_cast<Renderer *>(g_pApp->userData)->takeDemoEnded() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_storyPanelClosed(JNIEnv *env, jobject thiz) {
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->storyPanelClosed();
}
}

extern "C" JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugCine(JNIEnv *env, jobject thiz, jboolean on) { gCineOn.store(on); }

// Cutscenes for the overlay (Cinematic.kt): {letterbox 0/1, fade 0..1, fade is white 0/1}.
extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_example_rifts_MainActivity_cinematicState(JNIEnv *env, jobject thiz) {
    float v[3] = {0.0f, 0.0f, 0.0f};
    if (g_pApp && g_pApp->userData) reinterpret_cast<Renderer *>(g_pApp->userData)->cinematicState(v);
    jfloatArray out = env->NewFloatArray(3);
    env->SetFloatArrayRegion(out, 0, 3, v);
    return out;
}

extern "C" JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_debugRace(JNIEnv *env, jobject thiz, jint race) { gDebugRace.store(race); }

// --- The title tree (TitleTree.h, TitleTreeView.kt) ---
extern "C" JNIEXPORT jobjectArray JNICALL
Java_com_example_rifts_MainActivity_getTitleTree(JNIEnv *env, jobject) {
    auto *r = rendererOrNull();
    return toStringArray(env, r ? r->getTitleTree() : std::vector<std::string>());
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_titleAdd(JNIEnv *env, jobject, jstring fam, jint parent, jint slot, jfloat x, jfloat y, jfloat ang) {
    auto *r = rendererOrNull();
    return env->NewStringUTF(r ? r->titleAdd(jstr(env, fam), parent, slot, x, y, ang).c_str() : "no|-1|");
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_titleTrain(JNIEnv *env, jobject, jint circle, jint slot) {
    auto *r = rendererOrNull();
    return env->NewStringUTF(r ? r->titleTrain(circle, slot).c_str() : "no|0|");
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_titleUnlearn(JNIEnv *env, jobject, jint circle) {
    auto *r = rendererOrNull();
    return env->NewStringUTF(r ? r->titleUnlearn(circle).c_str() : "no|-1|");
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_titleWear(JNIEnv *env, jobject, jint circle) {
    auto *r = rendererOrNull();
    return env->NewStringUTF(r ? r->titleWear(circle).c_str() : "no|");
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_example_rifts_MainActivity_getNameplate(JNIEnv *env, jobject) {
    auto *r = rendererOrNull();
    return env->NewStringUTF(r ? r->getNameplate().c_str() : "");
}

// The settlement's town view (docs/SETTLEMENT.md, "The town view"): from above to build,
// third person to walk. Turning it on lets go of the stick.
extern "C" JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_setTownView(JNIEnv *, jobject, jboolean on) {
    Renderer::townView_.store(on);
    if (auto *r = rendererOrNull(); r && on) r->handleMove(0.0f, 0.0f);
}
extern "C" JNIEXPORT void JNICALL
Java_com_example_rifts_MainActivity_turnTownView(JNIEnv *, jobject, jint quarters) {
    Renderer::townTurns_.fetch_add(quarters);
}
extern "C" JNIEXPORT jboolean JNICALL
Java_com_example_rifts_MainActivity_townViewAvailable(JNIEnv *, jobject) {
    auto *r = rendererOrNull();
    return r && r->townViewAvailable();
}
extern "C" JNIEXPORT jint JNICALL
Java_com_example_rifts_MainActivity_takeTownPick(JNIEnv *, jobject) {
    auto *r = rendererOrNull();
    return r ? r->takeTownPick() : -1;
}
