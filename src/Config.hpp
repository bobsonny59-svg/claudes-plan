#pragma once

#include <Geode/Geode.hpp>
#include <span>

// One on/off entry in the menu.
struct Feature {
    enum class Window { Player, Level, Visual, Icons, Hud };

    char const* id;
    char const* name;
    char const* desc;
    Window window;
    // Cheats mark the attempt, and marked attempts never save progress.
    bool cheat = false;
    bool on = false;

    explicit operator bool() const { return on; }
};

struct Config {
    using W = Feature::Window;

    // Player
    Feature noclip      { "noclip", "Noclip", "You can't die.", W::Player, true };
    Feature noclipP1    { "noclip-p1", "Affect Player 1", "Noclip applies to player 1.", W::Player, false, true };
    Feature noclipP2    { "noclip-p2", "Affect Player 2", "Noclip applies to player 2.", W::Player, false, true };
    Feature noclipTint  { "noclip-tint", "Tint On Hit", "Flashes the screen red when noclip saves you.", W::Player, false, true };
    Feature jumpHack    { "jump-hack", "Jump Hack", "Jump in mid-air, as often as you like.", W::Player, true };
    Feature respawn     { "respawn", "Custom Respawn Time", "Changes how long the game waits after you die.", W::Player };

    // Level
    Feature startpos    { "startpos", "Startpos Switcher", "Switch start positions with Q and E while playing.", W::Level };
    Feature noMirror    { "no-mirror", "No Mirror Portals", "Mirror portals do nothing.", W::Level, true };
    Feature instMirror  { "instant-mirror", "Instant Mirror", "Mirror portals flip without the animation.", W::Level };
    Feature layout      { "layout", "Layout Mode", "Hides decoration. Applies the next time you open a level.", W::Level, true };

    // Visual
    Feature hitboxes    { "hitboxes", "Show Hitboxes", "Draws hitboxes in normal mode too.", W::Visual, true };
    Feature hitboxDeath { "hitboxes-death", "Hitboxes On Death", "Only shows hitboxes once you have died.", W::Visual };
    Feature hitboxTrail { "hitbox-trail", "Hitbox Trail", "Leaves a trail of the player's hitboxes. Needs one of the hitbox options above.", W::Visual };
    Feature noShake     { "no-shake", "No Camera Shake", "Removes screen shake.", W::Visual };
    Feature noDeathFx   { "no-death-effect", "No Death Effect", "Removes the explosion when you die.", W::Visual };
    Feature noSpawnFx   { "no-spawn-flash", "No Respawn Flash", "Removes the blinking when you respawn.", W::Visual };
    Feature noParticles { "no-particles", "No Particles", "Hides every particle effect.", W::Visual };
    Feature noTrail     { "no-trail", "No Trail", "Hides the regular player trail.", W::Visual };
    Feature solidWave   { "solid-wave", "Solid Wave Trail", "Removes the glow and pulse from the wave trail.", W::Visual };

    // Icons
    Feature unlockIcons { "unlock-icons", "Unlock All Icons", "Lets you pick any icon, colour or effect.", W::Icons };
    Feature rainbow     { "rainbow", "Rainbow Icon", "Cycles your icon through every colour.", W::Icons };
    Feature rainbow1    { "rainbow-1", "Primary Colour", "Rainbow applies to the primary colour.", W::Icons, false, true };
    Feature rainbow2    { "rainbow-2", "Secondary Colour", "Rainbow applies to the secondary colour.", W::Icons, false, true };
    Feature rainbowWave { "rainbow-wave", "Wave Trail", "Rainbow applies to the wave trail.", W::Icons, false, true };

    // HUD
    Feature hudCheat    { "hud-cheat", "Cheat Indicator", "Shows when this attempt won't be saved.", W::Hud, false, true };
    Feature hudFps      { "hud-fps", "FPS", "Frames per second.", W::Hud };
    Feature hudCps      { "hud-cps", "CPS", "Clicks in the last second, and total clicks.", W::Hud };
    Feature hudAttempt  { "hud-attempt", "Attempt", "Current attempt number.", W::Hud };
    Feature hudNoclip   { "hud-noclip", "Noclip Accuracy", "Accuracy and deaths. Only shown while noclip is on.", W::Hud, false, true };
    Feature hudBest     { "hud-best", "Best This Session", "Furthest percentage reached since you opened the level.", W::Hud };
    Feature hudTime     { "hud-time", "Session Time", "Time since you opened the level.", W::Hud };
    Feature hudClock    { "hud-clock", "Clock", "The real-life time.", W::Hud };

    // Speedhack has its own window, because it has a slider
    Feature speedhack   { "speedhack", "Speedhack", "Changes the speed of the whole game.", W::Player, true };
    Feature speedAudio  { "speed-audio", "Speed Up Audio", "Makes music and sounds match the game speed.", W::Player, false, true };

    float speed = 1.f;
    float respawnTime = 1.f;
    float rainbowSpeed = 0.25f;
    float hudScale = 0.35f;
    int hudOpacity = 160;
    int hudCorner = 0; // 0 top left, 1 top right, 2 bottom left, 3 bottom right

    static Config& get();

    std::span<Feature* const> features();
    void load();
    void save();

    // The speed the game should run at right now
    float currentSpeed() const;
    // True if something is on that should stop this attempt from being saved
    bool cheating() const;
};
