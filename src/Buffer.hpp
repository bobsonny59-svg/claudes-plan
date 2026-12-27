#pragma once

#include <Geode/Geode.hpp>
#include <chrono>
#include <deque>
#include <string>

// Holds a click back for a few steps when clicking right now would kill you and
// clicking slightly later would not. Ghosts are used to find out.
class Buffer {
public:
    static Buffer& get();

    // A real click or release of the jump button. True means the buffer kept it, and
    // will press it later.
    bool take(GJBaseGameLayer* layer, bool down, bool isPlayer1);
    // Called at the start of every physics step, and at the end of its input phase
    void beginStep(PlayLayer* layer);
    void endInputs() { m_tick++; }
    // Called for every jump input that reaches the game
    void delivered(bool down);
    // Presses everything that is still waiting right away
    void flush(GJBaseGameLayer* layer);

    void onReset(PlayLayer* layer);
    void onOpen();
    void onClose();

    bool isDelivering() const { return m_delivering; }
    bool isHolding() const { return m_isDown; }
    int moved() const { return m_moved; }
    // One line about how it's going, for the menu
    std::string status() const;

private:
    struct Pending {
        bool down;
        bool player1;
        int due;
    };
    using Clock = std::chrono::steady_clock;

    bool canPredict(PlayLayer* layer) const;
    bool trusted() const { return m_trust >= 0.5f; }
    int search(PlayLayer* layer, bool down);
    // Whether the probe lives if the button changes now, and changes back after `hold` steps
    enum class Outcome { Lives, Dies, OutOfTime };
    Outcome tryInput(bool down, int hold, int horizon, bool grounded);
    bool survives(bool down, bool& outOfTime);
    void deliver(GJBaseGameLayer* layer, Pending const& input);
    void checkPredictions(PlayLayer* layer);

    std::deque<Pending> m_pending;
    int m_tick = 0;
    int m_lastInputTick = 0;
    bool m_isDown = false;
    bool m_delivering = false;
    Clock::time_point m_deadline;

    // Your own clicking rhythm, in steps
    float m_holdLength = 24.f;
    float m_gapLength = 24.f;

    // The self-check: a ghost runs along with the real player and is compared to it
    bool m_checking = false;
    bool m_ready = false;
    int m_checkSteps = 0;
    int m_checkInputs = 0;
    int m_nextCheck = 0;
    float m_trust = 1.f;
    int m_checks = 0;
    float m_errorSum = 0.f;
    float m_errorMax = 0.f;

    int m_moved = 0;
    int m_passed = 0;
    int m_hopeless = 0;
    float m_slowest = 0.f;
};
