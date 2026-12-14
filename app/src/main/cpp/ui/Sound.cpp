// Sfx.kt and Music.kt, ported: see Sound.h.
#include "Sound.h"
#include "Shell.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <set>

#include "AndroidOut.h"
#include "Renderer.h"

namespace ui {

namespace {

// Simulation::Sfx order (Sfx.kt engineIds).
const char* const kEngineIds[] = {"swing", "swing_heavy", "hit", "hit_heavy", "enemy_die", "hurt", "block", "parry",
    "dodge", "spell", "level_up", "quest", "coin",
    "swing_light", "swing_blunt", "swing_axe", "impact_blade", "impact_blunt", "impact_axe",
    "clang", "bow_release", "carbine", "carbine_charged", "chest_open", "door", "gate", "pick_rock",
    "harvest", "blip", "pickup", "menu_open", "menu_close", "error", "wolf_growl",
    "wolf_howl", "wolf_yelp", "dogs_bark", "kobold", "lizard_hiss", "orc_grunt", "beast_roar", "rift_open",
    "rift_close", "step_stubble", "step_grass", "step_dirt", "step_stone", "step_wood", "step_metal",
    "crumble", "body_thud"};

float levelOf(const std::string& kind) {
    static const std::map<std::string, float> kLevels = {{"swing", 0.55f}, {"swing_heavy", 0.65f}, {"dodge", 0.5f}, {"tap", 0.4f},
        {"quench", 0.8f}, {"swing_light", 0.5f}, {"swing_blunt", 0.6f}, {"swing_axe", 0.6f}, {"impact_blade", 0.6f},
        {"impact_blunt", 0.7f}, {"impact_axe", 0.65f}, {"blip", 0.35f}, {"menu_open", 0.35f}, {"menu_close", 0.3f},
        {"error", 0.45f}, {"step", 0.32f}, {"dogs_bark", 0.5f}, {"wolf_howl", 0.7f}, {"rift_open", 1.0f}, {"rift_close", 1.0f}};
    auto it = kLevels.find(kind);
    return it == kLevels.end() ? 0.8f : it->second;
}

bool varied(const std::string& kind) {
    static const std::set<std::string> kVaried = {"swing", "swing_heavy", "hit", "hit_heavy", "enemy_die", "hurt", "block",
        "parry", "dodge", "anvil", "anvil_dull", "swing_light", "swing_blunt", "swing_axe", "impact_blade", "impact_blunt",
        "impact_axe", "clang", "pick_rock", "wolf_growl", "wolf_yelp", "kobold", "lizard_hiss", "orc_grunt", "step", "body_thud"};
    return kVaried.count(kind) > 0;
}

std::mt19937& rng() {
    static std::mt19937 g((unsigned) std::chrono::steady_clock::now().time_since_epoch().count());
    return g;
}
float rand01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng()); }

// Equal-power pan (Sfx.kt): -1 left .. 1 right.
void earGains(float v, float pan, float& l, float& r) {
    l = std::clamp(v * std::sqrt((1.0f - pan) / 2.0f) * 1.414f, 0.0f, 1.0f);
    r = std::clamp(v * std::sqrt((1.0f + pan) / 2.0f) * 1.414f, 0.0f, 1.0f);
}

double nowSec() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

}  // namespace

Sound::Sound(Shell& sh, AudioOut* out) : sh_(sh), out_(out) {}

Sound::~Sound() {
    if (!out_) return;
    for (auto& v : voices_) out_->stop(v.voice);
    for (auto& [n, v] : loopVoices_) out_->stop(v);
    if (ambientVoice_) out_->stop(ambientVoice_);
}

int Sound::takesOf(const std::string& name) {
    auto it = takes_.find(name);
    if (it != takes_.end()) return it->second;
    int n = 1;
    for (int k = 2; k <= 3; k++) if (out_->sound("sfx_" + name + "_" + std::to_string(k)) >= 0) n = k;
    return takes_[name] = n;
}

void Sound::play(const std::string& name, float gain, float pan) {
    if (!out_ || sfxVol_ <= 0.0f) return;
    bool step = name.rfind("step_", 0) == 0;
    std::string file;
    if (step) file = name + std::to_string((int) (rand01() * 2) % 2);   // footsteps: one of two takes
    else {
        int takes = takesOf(name);
        int take = takes > 1 ? 1 + (int) (rand01() * takes) % takes : 1;
        file = take > 1 ? name + "_" + std::to_string(take) : name;
    }
    int s = out_->sound("sfx_" + file);
    if (s < 0) return;
    std::string kind = step ? "step" : name;
    float l, r;
    earGains(levelOf(kind) * gain * sfxVol_, pan, l, r);
    float rate = varied(kind) ? 0.93f + rand01() * 0.14f : 1.0f;   // repeats not stamped out
    out_->play(s, l, r, rate, false);
}

// An engine entry: id | gain << 8 | pan << 16 (Simulation::pushSfx).
void Sound::playEngine(int packed) {
    int id = packed & 255;
    if (id >= (int) (sizeof kEngineIds / sizeof kEngineIds[0])) return;
    if ((packed >> 8) == 0) { play(kEngineIds[id]); return; }
    float gain = ((packed >> 8) & 255) / 255.0f;
    float pan = ((packed >> 16) & 255) / 127.5f - 1.0f;
    play(kEngineIds[id], gain, pan);
}

// One ambient bed at a time, quiet under everything.
void Sound::ambient(const char* name) {
    std::string n = name ? name : "";
    if (n == ambientName_) return;
    if (ambientVoice_) out_->stop(ambientVoice_);
    ambientVoice_ = 0;
    ambientName_ = n;
    if (n.empty()) return;
    int s = out_->sound("sfx_" + n);
    float v = 0.22f * sfxVol_;
    if (s >= 0) ambientVoice_ = out_->play(s, v, v, 1.0f, true);
}

// Looped sounds in the world (Renderer::updateSoundWorld): the nearest fire, the header's engine, silo seven's
// chute (gain, pan each), and the night insects.
void Sound::loops(const std::vector<float>& v, bool on) {
    if (v.size() < 7) return;
    static const char* const kNames[3] = {"loop_fire", "loop_engine", "loop_chute"};
    for (int i = 0; i < 3; i++) setLoop(kNames[i], on ? v[i * 2] : 0.0f, v[i * 2 + 1]);
    setLoop("amb_insects", on ? v[6] : 0.0f, 0.0f);
}

void Sound::setLoop(const std::string& name, float gain, float pan) {
    auto it = loopVoices_.find(name);
    if (gain < 0.01f) {
        if (it != loopVoices_.end()) { out_->stop(it->second); loopVoices_.erase(it); }
        return;
    }
    static const std::map<std::string, float> kLevel = {{"loop_fire", 0.45f}, {"loop_engine", 0.5f}, {"loop_chute", 0.35f}, {"amb_insects", 0.18f}};
    auto lv = kLevel.find(name);
    float l, r;
    earGains((lv == kLevel.end() ? 0.4f : lv->second) * gain * sfxVol_, pan, l, r);
    if (it == loopVoices_.end()) {
        int s = out_->sound("sfx_" + name);
        if (s < 0) return;
        int voice = out_->play(s, l, r, 1.0f, true);
        if (voice) loopVoices_[name] = voice;
    } else out_->gains(it->second, l, r);
}

// What fits now (MainActivity.musicFor).
const char* Sound::musicFor() {
    if (!sh_.inGame()) return "title";
    switch (sh_.r.musicCue()) {
        case 1: return "battle";
        case 2: return "boss";
        case 3: return "dungeon";
        case 4: return "camp";
        default: break;
    }
    int zone = sh_.r.worldZone();
    if (zone == 0) return "night";
    if (zone == 90) return "dungeon";
    if (zone == -1) return nullptr;
    return "steppe";
}

void Sound::want(const char* nameC) {
    double now = nowSec();
    std::string name = nameC ? nameC : "";
    bool fight = name == "battle" || name == "boss";
    std::string current = wanted_;
    if (fight) holdUntil_ = now + 6.0;
    // Hold a fight's music through short lulls (but a boss may replace a battle at once).
    if (!fight && (current == "battle" || current == "boss") && now < holdUntil_ && !name.empty()) return;
    if (name == current) { pending_.clear(); return; }
    // Anything but a fight must be wanted for a moment first (a zone loading, walking the camp's edge).
    if (!fight && !name.empty() && !current.empty()) {
        if (pending_ != name) { pending_ = name; pendingSince_ = now; return; }
        if (now - pendingSince_ < 1.5) return;
    }
    pending_.clear();
    wanted_ = name;
    aout << "MUSIC: " << (current.empty() ? "-" : current) << " -> " << (name.empty() ? "-" : name) << std::endl;
    for (auto& v : voices_) v.target = 0.0f;
    if (name.empty()) return;
    for (auto& v : voices_) if (v.name == name) { v.target = 1.0f; return; }   // still fading out: bring it back
    int voice = out_->stream("music_" + name, 0.0f);
    if (voice) voices_.push_back({name, voice, 0.0f, 1.0f});
}

// Fights fade in fast; everything else takes its time. A squared fade sounds even to the ear.
void Sound::tickMusic(float dt) {
    for (size_t i = 0; i < voices_.size();) {
        auto& v = voices_[i];
        bool fight = v.name == "battle" || v.name == "boss";
        float rate = v.target > v.level ? dt / (fight ? 0.8f : 2.5f) : dt / 2.0f;
        v.level = v.target > v.level ? std::min(v.target, v.level + rate) : std::max(v.target, v.level - rate);
        if (v.level <= 0.0f && v.target <= 0.0f) { out_->stop(v.voice); voices_.erase(voices_.begin() + i); continue; }
        float g = musicVol_ * v.level * v.level;
        out_->gains(v.voice, g, g);
        i++;
    }
}

void Sound::frame(float dt) {
    if (!out_) return;
    if (sh_.time - settingsAt_ > 0.5) {   // the Sound settings (Pause's Settings card)
        settingsAt_ = sh_.time;
        sfxVol_ = sh_.setting("sfx_vol", 100) / 100.0f;
        musicVol_ = sh_.setting("music_vol", 60) / 100.0f;
        if (ambientVoice_) out_->gains(ambientVoice_, 0.22f * sfxVol_, 0.22f * sfxVol_);   // the bed follows the slider
    }
    bool inWorld = sh_.inGame();
    if (inWorld) for (int id : sh_.r.takeSfx()) playEngine(id);
    // The world's loops, a few times a second; the ambience follows the ground: night on the farm, wind elsewhere.
    if (sh_.time - loopsAt_ > 0.09) {
        loopsAt_ = sh_.time;
        if (inWorld) loops(sh_.r.soundLoops(), true);
        else loops(std::vector<float>(7, 0.0f), false);
    }
    int zone = inWorld ? sh_.r.worldZone() : -1;
    ambient(!inWorld ? nullptr : zone == 0 ? "amb_night" : zone >= 0 ? "amb_wind" : nullptr);
    want(musicFor());
    tickMusic(dt);
}

}  // namespace ui
