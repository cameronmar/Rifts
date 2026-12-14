#pragma once
// The game's sound on the PC: Sfx.kt (effects, the world's loops, the ambient bed) and Music.kt (one looped
// track, crossfaded) ported over AudioOut, which the platform gives (pc/pc_audio.cpp: an SDL3 device and a
// small mixer). Sounds are named as the phone's res/raw files: "sfx_hit", "music_battle".
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ui {

class Shell;

// The platform's mixer. Voices are numbers (0: none); every call is safe from the main thread.
class AudioOut {
public:
    virtual ~AudioOut() = default;
    // A short sound (res/raw/<name>.wav), loaded on first use; -1 if there's no such file.
    virtual int sound(const std::string& name) = 0;
    // Plays it: per-ear gains, a playback rate (1 = as recorded), looped or once.
    virtual int play(int sound, float left, float right, float rate, bool loop) = 0;
    // A long sound read as it plays (res/raw/<name>.ogg), looped.
    virtual int stream(const std::string& name, float gain) = 0;
    virtual void gains(int voice, float left, float right) = 0;   // eased over a few ms (no clicks)
    virtual void stop(int voice) = 0;
};

class Sound {
public:
    Sound(Shell& sh, AudioOut* out);
    ~Sound();
    // A named effect (Sfx.play): gain 0..1, pan -1 left .. 1 right.
    void play(const std::string& name, float gain = 1.0f, float pan = 0.0f);
    // Each frame: the engine's queued effects, the world's loops, the ambience, the music.
    void frame(float dt);

private:
    void playEngine(int packed);
    void ambient(const char* name);
    void loops(const std::vector<float>& v, bool on);
    void setLoop(const std::string& name, float gain, float pan);
    void want(const char* name);
    void tickMusic(float dt);
    const char* musicFor();
    int takesOf(const std::string& name);

    Shell& sh_;
    AudioOut* out_;
    float sfxVol_ = 1.0f, musicVol_ = 0.6f;
    double settingsAt_ = -1, loopsAt_ = 0;
    std::map<std::string, int> takes_;   // name -> how many takes (sfx_<name>, _2, _3)
    std::string ambientName_; int ambientVoice_ = 0;
    std::map<std::string, int> loopVoices_;
    // Music.kt: voices fading in and out; the wanted track; a fight's hold; a change that must last.
    struct Voice { std::string name; int voice = 0; float level = 0, target = 1; };
    std::vector<Voice> voices_;
    std::string wanted_, pending_;
    double holdUntil_ = 0, pendingSince_ = 0;
};

}  // namespace ui
