// Every button press goes through here, in this order: replay, auto clicker, buffer,
// recording, and then the game.

#include "Buffer.hpp"
#include "Config.hpp"
#include "FrameWindow.hpp"
#include "Replay.hpp"
#include "Session.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;

namespace {
    constexpr int JUMP = static_cast<int>(PlayerButton::Jump);
    constexpr float STEPS_PER_SECOND = 240.f;

    // Clicks on its own, either all the time or while you hold the button
    struct AutoClicker {
        bool held = false;
        bool down = false;
        bool pressing = false;
        float progress = 0.f;

        static AutoClicker& get() {
            static AutoClicker instance;
            return instance;
        }

        void set(GJBaseGameLayer* layer, bool value) {
            if (down == value) return;
            down = value;
            pressing = true;
            layer->handleButton(value, JUMP, true);
            pressing = false;
        }

        void step(PlayLayer* layer) {
            auto const& cfg = Config::get();
            bool const active = cfg.autoClick && (!cfg.autoClickHold || held)
                && layer->m_player1 && !layer->m_player1->m_isDead && !layer->m_hasCompletedLevel;
            if (!active) {
                progress = 0.f;
                return this->set(layer, false);
            }
            this->set(layer, progress < 0.5f);
            progress += cfg.autoClickRate / STEPS_PER_SECOND;
            if (progress >= 1.f) progress -= 1.f;
        }
    };

    bool isPlaying(GJBaseGameLayer* layer) { return PlayLayer::get() == static_cast<CCNode*>(layer); }
}

class $modify(GJBaseGameLayer) {
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (!isPlaying(this)) return GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        auto const layer = static_cast<PlayLayer*>(static_cast<GJBaseGameLayer*>(this));

        FrameWindow::get().beginStep(layer);
        Replay::get().onStep(this, m_gameState.m_currentProgress);
        Buffer::get().beginStep(layer);
        AutoClicker::get().step(layer);
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        Buffer::get().endInputs();
        FrameWindow::get().endInputs();
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (!isPlaying(this)) return GJBaseGameLayer::handleButton(down, button, isPlayer1);

        auto& replay = Replay::get();
        auto& buffer = Buffer::get();
        auto& clicker = AutoClicker::get();
        bool const yours = !replay.isInjecting() && !buffer.isDelivering() && !clicker.pressing;

        // While a replay is running, only the replay gets to press buttons
        if (replay.isPlaying() && !replay.isInjecting()) return;

        if (yours && button == JUMP) {
            if (isPlayer1) {
                clicker.held = down;
                if (Config::get().autoClick) return;
            }
            if (buffer.take(this, down, isPlayer1)) return;
        }

        replay.onInput(m_gameState.m_currentProgress, button, down, isPlayer1);
        if (button == JUMP) {
            if (down) {
                auto& session = Session::get();
                session.clicks.push_back(Session::Clock::now());
                session.totalClicks++;
            }
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

// Other mods can hold a button back after us, so what counts is what the player really gets
class $modify(PlayerObject) {
    static bool isPlayer1(PlayerObject* player) {
        auto const layer = PlayLayer::get();
        return layer && layer->m_player1 == player;
    }

    static void delivered(PlayerObject* player, bool down) {
        Buffer::get().delivered(down);
        FrameWindow::get().delivered(player, down);
    }

    bool pushButton(PlayerButton button) {
        bool const result = PlayerObject::pushButton(button);
        if (button == PlayerButton::Jump && isPlayer1(this)) delivered(this, true);
        return result;
    }

    bool releaseButton(PlayerButton button) {
        bool const result = PlayerObject::releaseButton(button);
        if (button == PlayerButton::Jump && isPlayer1(this)) delivered(this, false);
        return result;
    }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        Buffer::get().onOpen();
        FrameWindow::get().clear();
        AutoClicker::get() = {};
        return PlayLayer::init(level, dontCreateObjects);
    }

    void resetLevel() {
        Buffer::get().onReset(this);
        AutoClicker::get().set(this, false);
        PlayLayer::resetLevel();
        Replay::get().onReset(m_gameState.m_currentProgress);
        FrameWindow::get().onReset(m_gameState.m_currentProgress, m_checkpointArray && m_checkpointArray->count() > 0);
    }

    void onQuit() {
        Buffer::get().onClose();
        FrameWindow::get().clear();
        PlayLayer::onQuit();
    }
};
