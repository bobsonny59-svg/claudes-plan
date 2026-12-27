#include "Config.hpp"
#include "Replay.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>
#include <array>

using namespace geode::prelude;

Config& Config::get() {
    static Config instance;
    return instance;
}

std::span<Feature* const> Config::features() {
    static std::array const list {
        &noclip, &noclipP1, &noclipP2, &noclipTint, &jumpHack, &respawn,
        &startpos, &noMirror, &instMirror, &layout,
        &hitboxes, &hitboxDeath, &hitboxTrail, &noShake, &noDeathFx, &noSpawnFx, &noParticles, &noTrail, &solidWave,
        &unlockIcons, &rainbow, &rainbow1, &rainbow2, &rainbowWave,
        &hudCheat, &hudFps, &hudCps, &hudAttempt, &hudNoclip, &hudBest, &hudTime, &hudClock,
        &speedhack, &speedAudio,
    };
    return list;
}

void Config::load() {
    auto mod = Mod::get();
    for (auto* f : this->features()) {
        f->on = mod->getSavedValue<bool>(f->id, f->on);
    }
    speed        = std::clamp(mod->getSavedValue<float>("speed", speed), 0.05f, 10.f);
    respawnTime  = std::clamp(mod->getSavedValue<float>("respawn-time", respawnTime), 0.f, 5.f);
    rainbowSpeed = std::clamp(mod->getSavedValue<float>("rainbow-speed", rainbowSpeed), 0.01f, 3.f);
    hudScale     = std::clamp(mod->getSavedValue<float>("hud-scale", hudScale), 0.1f, 1.f);
    hudOpacity   = std::clamp(mod->getSavedValue<int>("hud-opacity", hudOpacity), 20, 255);
    hudCorner    = std::clamp(mod->getSavedValue<int>("hud-corner", hudCorner), 0, 3);
}

void Config::save() {
    auto mod = Mod::get();
    for (auto* f : this->features()) {
        mod->setSavedValue<bool>(f->id, f->on);
    }
    mod->setSavedValue<float>("speed", speed);
    mod->setSavedValue<float>("respawn-time", respawnTime);
    mod->setSavedValue<float>("rainbow-speed", rainbowSpeed);
    mod->setSavedValue<float>("hud-scale", hudScale);
    mod->setSavedValue<int>("hud-opacity", hudOpacity);
    mod->setSavedValue<int>("hud-corner", hudCorner);
}

float Config::currentSpeed() const {
    return speedhack ? speed : 1.f;
}

bool Config::cheating() const {
    if (Replay::get().isPlaying()) return true;
    if (this->currentSpeed() != 1.f) return true;
    if (noclip && (noclipP1 || noclipP2)) return true;
    // Hitboxes that only appear after death don't help you
    return jumpHack || noMirror || layout || hitboxes;
}

$on_mod(Loaded) {
    Config::get().load();
}
