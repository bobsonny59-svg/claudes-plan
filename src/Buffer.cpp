#include "Buffer.hpp"
#include "Config.hpp"
#include "Ghost.hpp"
#include "Replay.hpp"
#include "Session.hpp"

#include <array>

using namespace geode::prelude;

namespace {
    // Longest time one click may spend on predictions. A frame at 144 FPS is 7 ms.
    constexpr auto SEARCH_BUDGET = std::chrono::microseconds(4500);
    // How far the check ghost runs before it is compared, and how far off it may be
    constexpr int CHECK_STEPS = 24;
    constexpr float CHECK_TOLERANCE = 2.f;
    // A few steps on the ground without dying counts as a safe landing
    constexpr int SAFE_LANDING = 3;

    bool isFlying(PlayerObject* p) { return p->m_isShip || p->m_isBird || p->m_isDart || p->m_isSwing; }

    // How many steps ahead a prediction looks. Flying needs constant input, so looking
    // further than this would call everything deadly.
    int horizonFor(PlayerObject* p) {
        if (p->m_isShip) return 45;
        if (p->m_isDart) return 65;
        if (p->m_isBird || p->m_isSwing) return 60;
        return 140;
    }
}

Buffer& Buffer::get() {
    static Buffer instance;
    return instance;
}

bool Buffer::canPredict(PlayLayer* layer) const {
    auto const p = layer->m_player1;
    return p && Ghost::canPredict() && !p->m_isDead && !p->m_isLocked && !p->m_isDashing && !p->m_controlsDisabled
        && !layer->m_isPlatformer && !layer->m_gameState.m_isDualMode && !layer->m_hasCompletedLevel
        && !layer->m_levelEndAnimationStarted && !layer->m_isPaused;
}

Buffer::Outcome Buffer::tryInput(bool down, int hold, int horizon, bool grounded) {
    auto& probe = Ghost::probe();
    probe.copyFrom(Ghost::base());
    probe.press(down);
    for (int i = 0; i < horizon; i++) {
        if (i == hold) probe.press(!down);
        probe.step();
        if (probe.state() == Ghost::State::Dead) {
            // Dying before the button changes back means longer holds die the same way
            return Outcome::Dies;
        }
        if (probe.state() == Ghost::State::Unknown) return Outcome::Lives;
        if (grounded && i >= SAFE_LANDING && probe.groundTicks() >= SAFE_LANDING) return Outcome::Lives;
        if (i % 8 == 7 && Clock::now() > m_deadline) return Outcome::OutOfTime;
    }
    return Outcome::Lives;
}

// Tries what you usually do next, something slower, and not touching the button again.
// One of them surviving is enough: the rest is up to you.
bool Buffer::survives(bool down, bool& outOfTime) {
    auto const player = Ghost::base().player();
    bool const grounded = !isFlying(player);
    int const horizon = horizonFor(player);
    int const usual = static_cast<int>(std::lround(std::clamp(down ? m_holdLength : m_gapLength, 4.f, 60.f)));

    std::array<int, 3> holds { usual, usual * 2, horizon };
    size_t first = 0;
    // Letting go of a cube or ball ends the jump, and there is no next click to guess
    if (grounded && !down) first = 2;

    for (size_t i = first; i < holds.size(); i++) {
        switch (this->tryInput(down, holds[i], horizon, grounded)) {
            case Outcome::Lives: return true;
            case Outcome::OutOfTime: outOfTime = true; return false;
            case Outcome::Dies: break;
        }
    }
    return false;
}

// The smallest delay that survives, or 0 to click right now
int Buffer::search(PlayLayer* layer, bool down) {
    auto const started = Clock::now();
    m_deadline = started + SEARCH_BUDGET;

    auto const player = layer->m_player1;
    auto& base = Ghost::base();
    if (!base.copyFrom(layer, player)) return 0;

    int const limit = Config::get().bufferLimit(player->m_isDart);
    int const stride = limit > 32 ? 3 : limit > 16 ? 2 : 1;
    bool outOfTime = false;
    int found = -1;

    for (int delay = 0; delay <= limit; delay++) {
        if (delay > 0) {
            base.step();
            // Waiting any longer isn't possible, or can't be predicted
            if (base.state() != Ghost::State::Alive) break;
        }
        if (delay % stride != 0) continue;
        if (this->survives(down, outOfTime)) {
            found = delay;
            break;
        }
        if (outOfTime) break;
    }

    // If predictions have been slightly off here, stay clear of the very edge
    if (found > 0 && found < limit && m_checks > 0 && m_errorSum / m_checks > 0.05f) {
        base.step();
        if (base.state() == Ghost::State::Alive && this->survives(down, outOfTime)) found++;
    }

    float const ms = std::chrono::duration<float, std::milli>(Clock::now() - started).count();
    m_slowest = std::max(m_slowest, ms);
    if (found < 0) m_hopeless++;
    return std::max(found, 0);
}

bool Buffer::take(GJBaseGameLayer* baseLayer, bool down, bool isPlayer1) {
    auto const layer = static_cast<PlayLayer*>(baseLayer);
    auto const& cfg = Config::get();

    int const sinceLast = std::max(1, m_tick - m_lastInputTick);
    m_lastInputTick = m_tick;
    // Long pauses say nothing about your rhythm
    if (sinceLast < 120) {
        float& length = down ? m_gapLength : m_holdLength;
        length = length * 0.75f + sinceLast * 0.25f;
    }

    // An input behind one that is waiting keeps its distance, so a tap stays a tap
    if (!m_pending.empty()) {
        m_pending.push_back({ down, isPlayer1, m_pending.back().due + sinceLast });
        return true;
    }

    if (!cfg.buffer || !(down ? cfg.bufferPress : cfg.bufferRelease) || cfg.noclip || !this->trusted()) return false;
    if (Replay::get().isPlaying() || !this->canPredict(layer)) return false;
    // Letting go of the button does nothing while a cube, ball or spider is on the ground
    if (!down && !isFlying(layer->m_player1) && !layer->m_player1->m_isRobot && layer->m_player1->m_isOnGround) return false;

    int const delay = this->search(layer, down);
    if (delay == 0) {
        m_passed++;
        return false;
    }
    m_moved++;
    // From here on this attempt had help, so it can't be saved any more
    Session::get().assisted = true;
    m_pending.push_back({ down, isPlayer1, m_tick + delay });
    return true;
}

void Buffer::deliver(GJBaseGameLayer* layer, Pending const& input) {
    m_delivering = true;
    layer->handleButton(input.down, static_cast<int>(PlayerButton::Jump), input.player1);
    m_delivering = false;
}

void Buffer::flush(GJBaseGameLayer* layer) {
    auto const waiting = std::exchange(m_pending, {});
    for (auto const& input : waiting) this->deliver(layer, input);
}

void Buffer::beginStep(PlayLayer* layer) {
    this->checkPredictions(layer);

    if (!m_pending.empty() && (!Config::get().buffer || !this->canPredict(layer))) this->flush(layer);
    while (!m_pending.empty() && m_pending.front().due <= m_tick) {
        auto const input = m_pending.front();
        m_pending.pop_front();
        this->deliver(layer, input);
    }
}

void Buffer::delivered(bool down) {
    m_isDown = down;
    if (m_checking) {
        Ghost::checker().press(down);
        m_checkInputs++;
    }
}

// Compares a ghost that gets the same inputs with where the real player ended up
void Buffer::checkPredictions(PlayLayer* layer) {
    auto const& cfg = Config::get();
    auto& ghost = Ghost::checker();
    auto const real = layer->m_player1;
    bool const possible = (cfg.buffer || cfg.trajectory) && !cfg.noclip && !cfg.jumpHack && this->canPredict(layer);

    if (m_checking) {
        ghost.step();
        m_checkSteps++;
        if (!possible || ghost.state() == Ghost::State::Unknown) {
            m_checking = false;
        }
        else if (ghost.state() == Ghost::State::Dead || m_checkSteps == CHECK_STEPS) {
            // The real player is alive here, so a dead ghost is as wrong as it gets
            bool const dead = ghost.state() == Ghost::State::Dead;
            float const error = dead ? 30.f : ccpDistance(ghost.player()->getPosition(), real->getPosition());
            if (error >= CHECK_TOLERANCE) {
                log::debug(
                    "Prediction was off by {:.2f} after {} steps ({} presses; ghost {} at {:.0f},{:.0f}, player at {:.0f},{:.0f}, ship {} ball {} ufo {} wave {} robot {} spider {} swing {})",
                    error, m_checkSteps, m_checkInputs, dead ? "died" : "alive", ghost.player()->getPositionX(), ghost.player()->getPositionY(),
                    real->getPositionX(), real->getPositionY(), real->m_isShip, real->m_isBall, real->m_isBird,
                    real->m_isDart, real->m_isRobot, real->m_isSpider, real->m_isSwing
                );
            }
            m_checks++;
            m_errorSum += error;
            m_errorMax = std::max(m_errorMax, error);
            m_trust = m_trust * 0.75f + (error < CHECK_TOLERANCE ? 0.25f : 0.f);
            m_checking = false;
        }
        if (!m_checking) m_nextCheck = m_tick + 12;
    }
    if (!m_checking && possible && m_tick >= m_nextCheck) {
        if (!m_ready) {
            // Making a hidden player takes a moment, so do it now and not on your first click
            m_ready = Ghost::base().copyFrom(layer, real) && Ghost::probe().copyFrom(layer, real);
        }
        m_checking = ghost.copyFrom(layer, real);
        m_checkSteps = 0;
        m_checkInputs = 0;
    }
}

void Buffer::onReset(PlayLayer* layer) {
    this->flush(layer);
    m_checking = false;
    m_nextCheck = m_tick + 12;
    m_lastInputTick = m_tick;
}

void Buffer::onOpen() {
    *this = Buffer();
}

void Buffer::onClose() {
    if (m_checks > 0 || m_moved > 0) {
        log::info(
            "Buffer: {} clicks moved, {} fine as they were, {} not savable. Predictions: {} checks, {:.3f} average error, {:.2f} worst, trust {:.2f}. Slowest search {:.1f} ms.",
            m_moved, m_passed, m_hopeless, m_checks, m_checks ? m_errorSum / m_checks : 0.f, m_errorMax, m_trust, m_slowest
        );
    }
    *this = Buffer();
}

std::string Buffer::status() const {
    auto const layer = PlayLayer::get();
    if (!layer) return "Open a level to use it.";
    if (layer->m_isPlatformer) return "It doesn't work in platformer levels.";
    if (Config::get().noclip) return "Paused while noclip is on.";
    if (!this->trusted()) return "Paused, because its predictions don't match this part of the level.";
    if (layer->m_gameState.m_isDualMode) return "Paused during dual mode.";
    return fmt::format("Moved {} of {} clicks since you opened this level.", m_moved, m_moved + m_passed);
}
