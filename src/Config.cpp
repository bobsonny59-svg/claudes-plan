#include "Config.hpp"
#include "Replay.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>
#include <array>
#include <cmath>

using namespace geode::prelude;

Config& Config::get() {
    static Config instance;
    return instance;
}

std::span<Feature* const> Config::features() {
    static std::array const list {
        &noclip, &noclipP1, &noclipP2, &noclipTint, &noclipLimit, &jumpHack, &autoClick, &autoClickHold, &respawn,
        &buffer, &bufferPress, &bufferRelease, &bufferWave,
        &speedhack, &speedAudio, &frameStep,
        &startpos, &noMirror, &instMirror, &layout, &noGlow, &noNewBest, &fastFade,
        &trajectory, &hitboxes, &hitboxDeath, &hitboxTrail, &noShake, &noDeathFx, &noSpawnFx, &noParticles, &noCircles,
        &noTrail, &alwaysTrail, &solidWave, &waveSize, &noAttempt, &noPauseBtn,
        &unlockIcons, &rainbow, &rainbow1, &rainbow2, &rainbowWave,
        &hudWindow, &hudWindowCount, &windowReleases,
        &hudCheat, &hudFps, &hudCps, &hudPercent, &hudAttempt, &hudNoclip, &hudBuffer, &hudBest, &hudDeath, &hudTime, &hudClock,
        &hudLevel, &hudPosition, &hudFrame, &hudText,
        &darkMenu,
    };
    return list;
}

namespace {
    // Every number that is remembered, with the range it has to stay in
    struct Number { char const* key; float Config::* value; float min; float max; };
    constexpr std::array NUMBERS {
        Number { "speed", &Config::speed, 0.05f, 10.f },
        Number { "respawn-time", &Config::respawnTime, 0.f, 5.f },
        Number { "noclip-minimum", &Config::noclipMinimum, 1.f, 100.f },
        Number { "auto-click-rate", &Config::autoClickRate, 1.f, 60.f },
        Number { "buffer-size", &Config::bufferSize, 1.f, 60.f },
        Number { "trajectory-length", &Config::trajectoryLength, 30.f, 400.f },
        Number { "wave-scale", &Config::waveScale, 0.1f, 5.f },
        Number { "rainbow-speed", &Config::rainbowSpeed, 0.01f, 3.f },
        Number { "hud-scale", &Config::hudScale, 0.1f, 1.f },
    };
}

void Config::load() {
    auto mod = Mod::get();
    for (auto* f : this->features()) {
        f->on = mod->getSavedValue<bool>(f->id, f->on);
    }
    for (auto const& n : NUMBERS) {
        this->*n.value = std::clamp(mod->getSavedValue<float>(n.key, this->*n.value), n.min, n.max);
    }
    hudOpacity = std::clamp(mod->getSavedValue<int>("hud-opacity", hudOpacity), 20, 255);
    hudCorner  = std::clamp(mod->getSavedValue<int>("hud-corner", hudCorner), 0, 3);
    windowFps  = mod->getSavedValue<int>("window-fps", windowFps);
    if (std::ranges::find(WINDOW_FPS, windowFps) == WINDOW_FPS.end()) windowFps = WINDOW_FPS.front();
    hudMessage = mod->getSavedValue<std::string>("hud-message", hudMessage);
}

void Config::save() {
    auto mod = Mod::get();
    for (auto* f : this->features()) {
        mod->setSavedValue<bool>(f->id, f->on);
    }
    for (auto const& n : NUMBERS) {
        mod->setSavedValue<float>(n.key, this->*n.value);
    }
    mod->setSavedValue<int>("hud-opacity", hudOpacity);
    mod->setSavedValue<int>("hud-corner", hudCorner);
    mod->setSavedValue<int>("window-fps", windowFps);
    mod->setSavedValue<std::string>("hud-message", hudMessage);
}

float Config::currentSpeed() const {
    return speedhack ? speed : 1.f;
}

bool Config::cheating() const {
    if (Replay::get().isPlaying()) return true;
    if (this->currentSpeed() != 1.f) return true;
    if (noclip && (noclipP1 || noclipP2)) return true;
    // Hitboxes that only appear after death don't help you
    return jumpHack || autoClick || frameStep || noMirror || layout || hitboxes || trajectory;
}

int Config::bufferLimit(bool wave) const {
    float const size = wave && bufferWave ? bufferSize / 2.f : bufferSize;
    return std::max(1, static_cast<int>(std::lround(size)));
}

void Config::nextBufferSize() {
    constexpr std::array sizes { 2.f, 4.f, 8.f, 16.f, 24.f, 32.f, 40.f };
    auto const next = std::ranges::upper_bound(sizes, bufferSize);
    bufferSize = next == sizes.end() ? sizes.front() : *next;
    this->save();
}

$on_mod(Loaded) {
    Config::get().load();
}
