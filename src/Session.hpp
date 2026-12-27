#pragma once

#include <Geode/Geode.hpp>
#include <chrono>
#include <deque>

// State of the level being played right now. Reset every time a level opens.
struct Session {
    using Clock = std::chrono::steady_clock;

    // A cheat was used in this attempt, so nothing from it may be saved
    bool tainted = false;
    // The click buffer moved a click in this attempt, which also counts as a cheat
    bool assisted = false;

    int ticks = 0;
    int deadTicks = 0;
    int deaths = 0;
    bool hitThisTick = false;
    bool hitLastTick = false;

    std::deque<Clock::time_point> clicks;
    int totalClicks = 0;
    float best = 0.f;
    float lastDeath = -1.f;
    Clock::time_point opened = Clock::now();

    static Session& get() {
        static Session instance;
        return instance;
    }

    void resetNoclipStats() {
        ticks = deadTicks = deaths = 0;
        hitThisTick = hitLastTick = false;
    }

    float accuracy() const {
        return ticks ? 100.f * (1.f - static_cast<float>(deadTicks) / ticks) : 100.f;
    }
};
