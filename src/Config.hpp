#pragma once

#include <array>
#include <span>
#include <string>

// One on/off entry in the menu.
struct Feature {
    enum class Window { Player, Buffer, Speed, Level, Visual, Icons, Frames, Hud, Settings };

    char const* id;
    char const* name;
    char const* desc;
    Window window;
    // Cheats mark the attempt, and marked attempts never save progress.
    bool cheat = false;
    bool on = false;
    bool const standard = on;

    explicit operator bool() const { return on; }
};

// The frame rates that frame windows can be counted in
inline constexpr std::array WINDOW_FPS { 60, 120, 144, 240 };

struct Config {
    using W = Feature::Window;

    // Player
    Feature noclip      { "noclip", "Noclip", "You can't die.", W::Player, true };
    Feature noclipP1    { "noclip-p1", "Affect Player 1", "Noclip applies to player 1.", W::Player, false, true };
    Feature noclipP2    { "noclip-p2", "Affect Player 2", "Noclip applies to player 2.", W::Player, false, true };
    Feature noclipTint  { "noclip-tint", "Tint On Hit", "Flashes the screen red when noclip saves you.", W::Player, false, true };
    Feature noclipLimit { "noclip-limit", "Accuracy Limit", "You die anyway once your noclip accuracy drops below this.", W::Player };
    Feature jumpHack    { "jump-hack", "Jump Hack", "Jump in mid-air, as often as you like.", W::Player, true };
    Feature autoClick   { "auto-click", "Auto Clicker", "Clicks for you at a steady speed.", W::Player, true };
    Feature autoClickHold { "auto-click-hold", "Only While Holding", "Clicks only while you hold the jump button.", W::Player, false, true };
    Feature respawn     { "respawn", "Custom Respawn Time", "Changes how long the game waits after you die.", W::Player };

    // Click buffer
    Feature buffer      { "buffer", "Click Buffer", "If clicking now would kill you but clicking a moment later wouldn't, your click is held back until it's safe.", W::Buffer, true };
    Feature bufferPress { "buffer-press", "Buffer Clicks", "Holds back clicks that are too early.", W::Buffer, false, true };
    Feature bufferRelease { "buffer-release", "Buffer Releases", "Holds back letting go too early. Matters most for ship and wave.", W::Buffer, false, true };
    Feature bufferWave  { "buffer-wave", "Gentler On Wave", "Uses half the size while you're a wave.", W::Buffer, false, true };

    // Speed
    Feature speedhack   { "speedhack", "Speedhack", "Changes the speed of the whole game.", W::Speed, true };
    Feature speedAudio  { "speed-audio", "Speed Up Audio", "Makes music and sounds match the game speed.", W::Speed, false, true };
    Feature frameStep   { "frame-step", "Frame Stepper", "Freezes the level. Press C to move forward one step at a time.", W::Speed, true };

    // Level
    Feature startpos    { "startpos", "Startpos Switcher", "Switch start positions with Q and E while playing.", W::Level };
    Feature noMirror    { "no-mirror", "No Mirror Portals", "Mirror portals do nothing.", W::Level, true };
    Feature instMirror  { "instant-mirror", "Instant Mirror", "Mirror portals flip without the animation.", W::Level };
    Feature layout      { "layout", "Layout Mode", "Hides decoration and shows every block in plain white, even invisible ones.", W::Level, true };
    Feature noGlow      { "no-glow", "No Object Glow", "Removes the glow around blocks. Applies the next time you open a level.", W::Level };
    Feature noNewBest   { "no-new-best", "No New Best Popup", "Skips the \"New Best\" text. It still shows when you earn something.", W::Level };
    Feature fastFade    { "fast-fade", "Instant Transitions", "Removes the fade between menus.", W::Level };

    // Visual
    Feature trajectory  { "trajectory", "Show Trajectory", "Draws where you'll go if you hold (orange) and if you let go (blue).", W::Visual, true };
    Feature hitboxes    { "hitboxes", "Show Hitboxes", "Draws hitboxes in normal mode too.", W::Visual, true };
    Feature hitboxDeath { "hitboxes-death", "Hitboxes On Death", "Only shows hitboxes once you have died.", W::Visual };
    Feature hitboxTrail { "hitbox-trail", "Hitbox Trail", "Leaves a trail of the player's hitboxes. Needs one of the hitbox options above.", W::Visual };
    Feature noShake     { "no-shake", "No Camera Shake", "Removes screen shake.", W::Visual };
    Feature noDeathFx   { "no-death-effect", "No Death Effect", "Removes the explosion when you die.", W::Visual };
    Feature noSpawnFx   { "no-spawn-flash", "No Respawn Flash", "Removes the blinking when you respawn.", W::Visual };
    Feature noParticles { "no-particles", "No Particles", "Hides every particle effect.", W::Visual };
    Feature noCircles   { "no-circles", "No Orb And Portal Rings", "Removes the circles that orbs, pads and portals send out.", W::Visual };
    Feature noTrail     { "no-trail", "No Trail", "Hides the regular player trail.", W::Visual };
    Feature alwaysTrail { "always-trail", "Always Show Trail", "Keeps the regular trail on all the time.", W::Visual };
    Feature solidWave   { "solid-wave", "Solid Wave Trail", "Removes the glow and pulse from the wave trail.", W::Visual };
    Feature waveSize    { "wave-size", "Wave Trail Size", "Makes the wave trail thinner or thicker.", W::Visual };
    Feature noAttempt   { "no-attempt", "Hide Attempt Text", "Hides the \"Attempt 1\" text in the level.", W::Visual };
    Feature noPauseBtn  { "no-pause-button", "Hide Pause Button", "Hides the pause button in the corner. Escape still works.", W::Visual };

    // Icons
    Feature unlockIcons { "unlock-icons", "Unlock All Icons", "Lets you pick any icon, colour or effect.", W::Icons };
    Feature rainbow     { "rainbow", "Rainbow Icon", "Cycles your icon through every colour.", W::Icons };
    Feature rainbow1    { "rainbow-1", "Primary Colour", "Rainbow applies to the primary colour.", W::Icons, false, true };
    Feature rainbow2    { "rainbow-2", "Secondary Colour", "Rainbow applies to the secondary colour.", W::Icons, false, true };
    Feature rainbowWave { "rainbow-wave", "Wave Trail", "Rainbow applies to the wave trail.", W::Icons, false, true };

    // Frame windows, which are part of the HUD
    Feature hudWindow   { "hud-window", "Last Frame Window", "How many frames you had for your last click. With 1 it was frame perfect.", W::Frames };
    Feature hudWindowCount { "hud-window-count", "Frame Window Counter", "Counts the clicks in this attempt that had a window of 1, 2, 3 or 4 frames.", W::Frames };
    Feature windowReleases { "window-releases", "Count Letting Go", "Looks at letting go of the button too, as a ship, wave or robot.", W::Frames };

    // HUD
    Feature hudCheat    { "hud-cheat", "Cheat Indicator", "Shows when this attempt won't be saved.", W::Hud, false, true };
    Feature hudFps      { "hud-fps", "FPS", "Frames per second.", W::Hud };
    Feature hudCps      { "hud-cps", "CPS", "Clicks in the last second, and total clicks.", W::Hud };
    Feature hudPercent  { "hud-percent", "Percentage", "How far you are, with two decimals.", W::Hud };
    Feature hudAttempt  { "hud-attempt", "Attempt", "Current attempt number.", W::Hud };
    Feature hudNoclip   { "hud-noclip", "Noclip Accuracy", "Accuracy and deaths. Only shown while noclip is on.", W::Hud, false, true };
    Feature hudBuffer   { "hud-buffer", "Buffered Clicks", "How many clicks the buffer moved. Only shown while it's on.", W::Hud, false, true };
    Feature hudBest     { "hud-best", "Best This Session", "Furthest percentage reached since you opened the level.", W::Hud };
    Feature hudDeath    { "hud-death", "Last Death", "The percentage you last died at.", W::Hud };
    Feature hudTime     { "hud-time", "Session Time", "Time since you opened the level.", W::Hud };
    Feature hudClock    { "hud-clock", "Clock", "The real-life time.", W::Hud };
    Feature hudLevel    { "hud-level", "Level Name", "The level's name and ID.", W::Hud };
    Feature hudPosition { "hud-position", "Position And Speed", "Your exact position and vertical speed.", W::Hud };
    Feature hudFrame    { "hud-frame", "Step Counter", "Physics steps since the start, 240 each second.", W::Hud };
    Feature hudText     { "hud-text", "Custom Text", "Shows a message of your own.", W::Hud };

    // Menu
    Feature darkMenu    { "dark-menu", "Dark Menu", "Uses dark colours for this menu.", W::Settings };

    float speed = 1.f;
    float respawnTime = 1.f;
    float noclipMinimum = 95.f;
    float autoClickRate = 10.f;   // clicks per second
    float bufferSize = 8.f;       // steps
    float trajectoryLength = 180.f; // steps
    float waveScale = 1.f;
    float rainbowSpeed = 0.25f;
    float hudScale = 0.35f;
    int hudOpacity = 160;
    int windowFps = 60; // one of WINDOW_FPS
    int hudCorner = 0; // 0 top left, 1 top right, 2 bottom left, 3 bottom right
    std::string hudMessage;

    static Config& get();

    std::span<Feature* const> features();
    void load();
    void save();

    // The speed the game should run at right now
    float currentSpeed() const;
    // True if something is on that should stop this attempt from being saved. The click
    // buffer isn't here, because it only counts once it has actually moved a click.
    bool cheating() const;
    // The most steps the buffer may hold a click back
    int bufferLimit(bool wave) const;
    // Moves on to the next preset size
    void nextBufferSize();
};
