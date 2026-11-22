// Dum - procedural sound effects.
#include "client/sound.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "common/common.h"

namespace {
const char* kSoundNames[SND_COUNT] = {"swing", "hit", "miss", "shoot", "cast", "explode", "hurt", "door",
                                      "pickup", "die", "levelup", "growl", "step", "stairs", "crit", "heal"};
}

bool Sound::init() {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { std::printf("audio disabled: %s\n", SDL_GetError()); return false; }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 44100};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Sound::streamCallback, this);
    if (!stream_) { std::printf("audio disabled: %s\n", SDL_GetError()); return false; }
    rate_ = spec.freq;   // SDL resamples to the device format if necessary
    synth();
    SDL_ResumeAudioDevice(SDL_GetAudioStreamDevice(stream_));
    return true;
}

void Sound::shutdown() {
    // Destroying a device stream also closes its audio device.
    if (stream_) SDL_DestroyAudioStream(stream_);
    stream_ = nullptr;
}

void Sound::play(SoundId id, float volume, float pan) {
    if (!stream_ || id < 0 || id >= SND_COUNT || samples_[id].empty()) return;
    volume *= master_;
    if (volume < 0.01f) return;
    pan = clampf(pan, -1, 1);
    SDL_LockAudioStream(stream_);
    if (voices_.size() < 24) voices_.push_back({id, 0, volume * (1 - std::max(0.0f, pan) * 0.7f), volume * (1 + std::min(0.0f, pan) * 0.7f)});
    SDL_UnlockAudioStream(stream_);
}

void Sound::streamCallback(void* ud, SDL_AudioStream* stream, int additional_amount, int total_amount) {
    (void)total_amount;
    if (additional_amount <= 0) return;
    // The stream lock is held during this callback, so voices_, samples_ and mixBuf_ are safe here.
    Sound* s = (Sound*)ud;
    size_t count = (size_t)additional_amount / sizeof(float);
    if (s->mixBuf_.size() < count) s->mixBuf_.resize(count);
    int frames = (int)(count / 2);
    if (frames <= 0) return;
    s->mix(s->mixBuf_.data(), frames);
    SDL_PutAudioStreamData(stream, s->mixBuf_.data(), frames * 2 * (int)sizeof(float));
}

void Sound::mix(float* out, int frames) {
    std::memset(out, 0, (size_t)frames * 2 * sizeof(float));
    for (auto& v : voices_) {
        const auto& smp = samples_[v.id];
        for (int i = 0; i < frames && v.pos < smp.size(); i++, v.pos++) {
            out[i * 2] += smp[v.pos] * v.l;
            out[i * 2 + 1] += smp[v.pos] * v.r;
        }
    }
    for (int i = 0; i < frames * 2; i++) out[i] = std::tanh(out[i]);  // soft clip
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [this](const Voice& v) { return v.pos >= samples_[v.id].size(); }), voices_.end());
}

void Sound::synth() {
    Rng rng(1234);
    const float R = (float)rate_;
    auto make = [&](float secs) { return std::vector<float>((size_t)(secs * R)); };
    auto noise = [&]() { return rng.frand() * 2 - 1; };
    // Simple one-pole low-pass filtered noise helper.
    auto env = [](float t, float a, float d) { return t < a ? t / a : std::exp(-(t - a) / d); };

    {   // swing: filtered noise whoosh
        auto v = make(0.22f);
        float lp = 0;
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            float k = 0.05f + 0.25f * std::sin(t / 0.22f * PI);
            lp += (noise() - lp) * k;
            v[i] = lp * env(t, 0.05f, 0.06f) * 0.9f;
        }
        samples_[SND_SWING] = v;
    }
    {   // hit: thump + crunch
        auto v = make(0.25f);
        float lp = 0;
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            lp += (noise() - lp) * 0.3f;
            v[i] = (std::sin(2 * PI * (110 - 200 * t) * t) * 0.8f + lp * 0.6f) * env(t, 0.003f, 0.05f);
        }
        samples_[SND_HIT] = v;
    }
    {   // crit: brighter hit
        auto v = make(0.35f);
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            v[i] = (std::sin(2 * PI * (160 - 200 * t) * t) * 0.7f + noise() * 0.4f + std::sin(2 * PI * 880 * t) * 0.2f) * env(t, 0.002f, 0.08f);
        }
        samples_[SND_CRIT] = v;
    }
    {   // miss: short soft whoosh
        auto v = make(0.15f);
        float lp = 0;
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            lp += (noise() - lp) * 0.08f;
            v[i] = lp * env(t, 0.02f, 0.04f) * 0.6f;
        }
        samples_[SND_MISS] = v;
    }
    {   // shoot: bow string twang
        auto v = make(0.3f);
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            float f = 180 + 60 * std::exp(-t * 20);
            v[i] = (std::sin(2 * PI * f * t) > 0 ? 0.5f : -0.5f) * env(t, 0.001f, 0.06f) * 0.6f;
        }
        samples_[SND_SHOOT] = v;
    }
    {   // cast: shimmering rising tone
        auto v = make(0.5f);
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            float f = 400 + 900 * t;
            v[i] = (std::sin(2 * PI * f * t) * 0.5f + std::sin(2 * PI * f * 1.5f * t + std::sin(t * 60)) * 0.3f) * env(t, 0.05f, 0.15f) * 0.5f;
        }
        samples_[SND_CAST] = v;
    }
    {   // explode
        auto v = make(0.9f);
        float lp = 0;
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            lp += (noise() - lp) * (0.25f * std::exp(-t * 3) + 0.02f);
            v[i] = (lp * 1.6f + std::sin(2 * PI * 50 * t) * 0.5f) * env(t, 0.005f, 0.25f);
        }
        samples_[SND_EXPLODE] = v;
    }
    {   // hurt: low grunt
        auto v = make(0.25f);
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            float f = 140 - 60 * t;
            float saw = std::fmod(f * t, 1.0f) * 2 - 1;
            v[i] = saw * env(t, 0.01f, 0.07f) * 0.5f;
        }
        samples_[SND_HURT] = v;
    }
    {   // door: wooden creak + thud
        auto v = make(0.6f);
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            float f = 70 + 30 * std::sin(t * 9);
            float saw = std::fmod(f * t, 1.0f) * 2 - 1;
            v[i] = saw * 0.25f * (t < 0.45f ? 1.0f : 0.0f) * env(t, 0.05f, 0.3f) + (t > 0.45f ? std::sin(2 * PI * 60 * t) * env(t - 0.45f, 0.002f, 0.05f) * 0.6f : 0);
        }
        samples_[SND_DOOR] = v;
    }
    {   // pickup: two blips
        auto v = make(0.18f);
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            float f = t < 0.07f ? 660 : 990;
            v[i] = std::sin(2 * PI * f * t) * 0.35f * env(std::fmod(t, 0.07f), 0.003f, 0.04f);
        }
        samples_[SND_PICKUP] = v;
    }
    {   // monster dies: descending groan
        auto v = make(0.7f);
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            float f = 220 * std::exp(-t * 2.5f);
            float saw = std::fmod(f * t, 1.0f) * 2 - 1;
            v[i] = (saw * 0.4f + noise() * 0.15f) * env(t, 0.02f, 0.25f);
        }
        samples_[SND_DIE] = v;
    }
    {   // level up: arpeggio
        auto v = make(0.8f);
        const float notes[4] = {523, 659, 784, 1046};
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            int n = std::min(3, (int)(t / 0.12f));
            float lt = t - n * 0.12f;
            v[i] = (std::sin(2 * PI * notes[n] * t) * 0.3f + std::sin(2 * PI * notes[n] * 2 * t) * 0.1f) * env(lt, 0.005f, n == 3 ? 0.3f : 0.1f);
        }
        samples_[SND_LEVELUP] = v;
    }
    {   // growl: modulated low noise
        auto v = make(0.8f);
        float lp = 0;
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            lp += (noise() - lp) * 0.04f;
            float am = 0.6f + 0.4f * std::sin(2 * PI * 18 * t);
            v[i] = (lp * 2.5f * am + std::sin(2 * PI * 75 * t) * 0.2f * am) * env(t, 0.1f, 0.25f);
        }
        samples_[SND_GROWL] = v;
    }
    {   // footstep
        auto v = make(0.08f);
        float lp = 0;
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            lp += (noise() - lp) * 0.15f;
            v[i] = lp * env(t, 0.002f, 0.02f) * 0.35f;
        }
        samples_[SND_STEP] = v;
    }
    {   // stairs: descending steps
        auto v = make(1.0f);
        float lp = 0;
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            lp += (noise() - lp) * 0.12f;
            float lt = std::fmod(t, 0.2f);
            v[i] = lp * env(lt, 0.002f, 0.03f) * 0.6f * (1 - t * 0.6f);
        }
        samples_[SND_STAIRS] = v;
    }
    {   // heal: soft chime
        auto v = make(0.6f);
        for (size_t i = 0; i < v.size(); i++) {
            float t = i / R;
            v[i] = (std::sin(2 * PI * 880 * t) + std::sin(2 * PI * 1320 * t) * 0.5f) * 0.2f * env(t, 0.02f, 0.2f);
        }
        samples_[SND_HEAL] = v;
    }
}

void Sound::loadOverrides(const std::string& dataDir) {
    if (!stream_) return;
    for (int i = 0; i < SND_COUNT; i++) {
        std::string path = dataDir + "/sfx/" + kSoundNames[i] + ".wav";
        SDL_AudioSpec spec{};
        Uint8* buf = nullptr;
        Uint32 len = 0;
        if (!SDL_LoadWAV(path.c_str(), &spec, &buf, &len)) continue;
        const SDL_AudioSpec src{spec.format, spec.channels, spec.freq};
        const SDL_AudioSpec dst{SDL_AUDIO_F32, 1, rate_};
        Uint8* out = nullptr;
        int outLen = 0;
        if (SDL_ConvertAudioSamples(&src, buf, (int)len, &dst, &out, &outLen) && out && outLen > 0) {
            const float* first = reinterpret_cast<const float*>(out);
            size_t n = (size_t)outLen / sizeof(float);
            SDL_LockAudioStream(stream_);
            samples_[i].assign(first, first + n);
            SDL_UnlockAudioStream(stream_);
        }
        SDL_free(out);
        SDL_free(buf);
    }
}
