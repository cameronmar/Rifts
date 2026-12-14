// See pc_audio.h.
#include "pc_audio.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "AndroidOut.h"

#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"

namespace pcaudio {

namespace {

constexpr int kRate = 48000;

struct Clip {
    std::vector<int16_t> pcm;   // interleaved
    int channels = 1, rate = kRate;
    size_t frames() const { return pcm.size() / channels; }
};

struct Voice {
    int id = 0;
    const Clip* clip = nullptr;   // a short sound, or
    stb_vorbis* vorbis = nullptr;  // a stream
    std::vector<float> buf;        // the stream's decoded frames (stereo), from bufStart
    double pos = 0, step = 1;      // in source frames (a stream's: within buf)
    float l = 0, r = 0, curL = 0, curR = 0;
    bool loop = false, done = false;

    ~Voice() { if (vorbis) stb_vorbis_close(vorbis); }

    // A stream's next frames, after the ones already used (one kept for the blend).
    bool refill() {
        size_t have = buf.size() / 2;
        size_t keep = (size_t) pos;   // frames wholly behind
        if (keep > 0 && keep <= have) { buf.erase(buf.begin(), buf.begin() + keep * 2); pos -= keep; }
        float tmp[4096 * 2];
        int got = stb_vorbis_get_samples_float_interleaved(vorbis, 2, tmp, 4096 * 2);
        if (got <= 0) {
            stb_vorbis_seek_start(vorbis);   // looped
            got = stb_vorbis_get_samples_float_interleaved(vorbis, 2, tmp, 4096 * 2);
            if (got <= 0) return false;
        }
        buf.insert(buf.end(), tmp, tmp + got * 2);
        return true;
    }
};

class Mixer : public ui::AudioOut {
public:
    std::string dir;
    SDL_AudioStream* device = nullptr;
    std::mutex m;
    std::map<std::string, int> names;   // file -> clip index (-1: none)
    std::vector<std::unique_ptr<Clip>> clips;
    std::vector<std::unique_ptr<Voice>> voices;
    int nextId = 1;
    std::vector<float> mix;

    int sound(const std::string& name) override {
        auto it = names.find(name);
        if (it != names.end()) return it->second;
        SDL_AudioSpec spec{}; Uint8* data = nullptr; Uint32 len = 0;
        int index = -1;
        if (SDL_LoadWAV((dir + "/" + name + ".wav").c_str(), &spec, &data, &len)) {
            auto c = std::make_unique<Clip>();
            c->channels = std::clamp(spec.channels, 1, 2);
            c->rate = spec.freq;
            if (spec.format == SDL_AUDIO_S16 && spec.channels <= 2) {
                c->pcm.assign((int16_t*) data, (int16_t*) (data + len));
            } else {   // anything else: to 16-bit at its own rate
                SDL_AudioSpec to{SDL_AUDIO_S16, c->channels, spec.freq};
                Uint8* conv = nullptr; int clen = 0;
                if (SDL_ConvertAudioSamples(&spec, data, (int) len, &to, &conv, &clen)) {
                    c->pcm.assign((int16_t*) conv, (int16_t*) (conv + clen));
                    SDL_free(conv);
                }
            }
            SDL_free(data);
            if (!c->pcm.empty()) {
                std::lock_guard<std::mutex> g(m);
                clips.push_back(std::move(c));
                index = (int) clips.size() - 1;
            }
        }
        if (index < 0 && name.find("_2") == std::string::npos && name.find("_3") == std::string::npos) aout << "AUDIO: no " << name << ".wav" << std::endl;
        return names[name] = index;
    }

    int play(int s, float left, float right, float rate, bool loop) override {
        if (s < 0 || s >= (int) clips.size()) return 0;
        auto v = std::make_unique<Voice>();
        v->clip = clips[s].get();
        v->step = (double) v->clip->rate / kRate * rate;
        v->l = v->curL = left; v->r = v->curR = right;
        v->loop = loop;
        std::lock_guard<std::mutex> g(m);
        if (voices.size() >= 40) {   // the oldest one-shot makes room (SoundPool's 16 streams, more generous)
            for (size_t i = 0; i < voices.size(); i++) if (!voices[i]->loop) { voices.erase(voices.begin() + i); break; }
        }
        v->id = nextId++;
        int id = v->id;
        voices.push_back(std::move(v));
        return id;
    }

    int stream(const std::string& name, float gain) override {
        int err = 0;
        stb_vorbis* vb = stb_vorbis_open_filename((dir + "/" + name + ".ogg").c_str(), &err, nullptr);
        if (!vb) { aout << "AUDIO: no " << name << ".ogg (" << err << ")" << std::endl; return 0; }
        auto v = std::make_unique<Voice>();
        v->vorbis = vb;
        v->step = (double) stb_vorbis_get_info(vb).sample_rate / kRate;
        v->l = v->curL = v->r = v->curR = gain;
        v->loop = true;
        v->refill();   // (here, not in the mixer: the first chunk's decode is the slow one)
        std::lock_guard<std::mutex> g(m);
        v->id = nextId++;
        int id = v->id;
        voices.push_back(std::move(v));
        return id;
    }

    void gains(int id, float left, float right) override {
        std::lock_guard<std::mutex> g(m);
        for (auto& v : voices) if (v->id == id) { v->l = left; v->r = right; return; }
    }

    void stop(int id) override {
        std::unique_ptr<Voice> gone;   // closed outside the lock
        std::lock_guard<std::mutex> g(m);
        for (size_t i = 0; i < voices.size(); i++)
            if (voices[i]->id == id) { gone = std::move(voices[i]); voices.erase(voices.begin() + i); return; }
    }

    // The device asks for more: `frames` frames of stereo float.
    void render(int frames) {
        mix.assign((size_t) frames * 2, 0.0f);
        {
            std::lock_guard<std::mutex> g(m);
            for (auto& vp : voices) {
                Voice& v = *vp;
                // gains glide across the block (no clicks when a loop or the music moves)
                float dl = (v.l - v.curL) / frames, dr = (v.r - v.curR) / frames;
                for (int f = 0; f < frames && !v.done; f++) {
                    float a, b;
                    if (v.clip) {
                        const Clip& c = *v.clip;
                        size_t n = c.frames();
                        size_t i0 = (size_t) v.pos;
                        if (i0 >= n) { if (v.loop) { v.pos -= n; i0 = (size_t) v.pos; } else { v.done = true; break; } }
                        size_t i1 = i0 + 1 < n ? i0 + 1 : (v.loop ? 0 : i0);
                        float t = (float) (v.pos - i0);
                        if (c.channels == 1) {
                            a = b = (c.pcm[i0] + (c.pcm[i1] - c.pcm[i0]) * t) / 32768.0f;
                        } else {
                            a = (c.pcm[i0 * 2] + (c.pcm[i1 * 2] - c.pcm[i0 * 2]) * t) / 32768.0f;
                            b = (c.pcm[i0 * 2 + 1] + (c.pcm[i1 * 2 + 1] - c.pcm[i0 * 2 + 1]) * t) / 32768.0f;
                        }
                    } else {
                        if ((size_t) v.pos + 1 >= v.buf.size() / 2 && !v.refill()) { v.done = true; break; }
                        size_t i0 = (size_t) v.pos;
                        float t = (float) (v.pos - i0);
                        a = v.buf[i0 * 2] + (v.buf[i0 * 2 + 2] - v.buf[i0 * 2]) * t;
                        b = v.buf[i0 * 2 + 1] + (v.buf[i0 * 2 + 3] - v.buf[i0 * 2 + 1]) * t;
                    }
                    v.curL += dl; v.curR += dr;
                    mix[f * 2] += a * v.curL;
                    mix[f * 2 + 1] += b * v.curR;
                    v.pos += v.step;
                }
                v.curL = v.l; v.curR = v.r;
            }
            voices.erase(std::remove_if(voices.begin(), voices.end(), [](auto& v) { return v->done; }), voices.end());
        }
        // a little headroom, then many blows at once rounded off, never wrapped
        for (auto& s : mix) s = std::tanh(s * 0.7f);
        SDL_PutAudioStreamData(device, mix.data(), (int) (mix.size() * sizeof(float)));
    }
};

Mixer* g_mixer = nullptr;

void SDLCALL feed(void* user, SDL_AudioStream* s, int additional, int total) {
    if (additional > 0) static_cast<Mixer*>(user)->render(additional / (int) (2 * sizeof(float)));
}

}  // namespace

bool start(const std::string& rawDir) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { aout << "AUDIO: no audio (" << SDL_GetError() << ")" << std::endl; return false; }
    auto* mx = new Mixer();
    mx->dir = rawDir;
    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kRate};
    mx->device = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, mx);
    if (!mx->device) {
        // WASAPI can refuse (seen: "the handle is invalid" from a session without its own audio): DirectSound then.
        aout << "AUDIO: " << SDL_GetCurrentAudioDriver() << " refused (" << SDL_GetError() << "), trying directsound" << std::endl;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "directsound");
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) mx->device = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, mx);
    }
    if (!mx->device) { aout << "AUDIO: no device (" << SDL_GetError() << ")" << std::endl; delete mx; return false; }
    SDL_ResumeAudioStreamDevice(mx->device);
    g_mixer = mx;
    aout << "AUDIO: " << SDL_GetCurrentAudioDriver() << " at " << kRate << " Hz, from " << rawDir << std::endl;
    return true;
}

void stop() {
    if (!g_mixer) return;
    SDL_DestroyAudioStream(g_mixer->device);   // stops the callbacks first
    delete g_mixer;
    g_mixer = nullptr;
}

ui::AudioOut* out() { return g_mixer; }

}  // namespace pcaudio
