// Noclip, jump hack, speedhack, frame stepper, respawn time, mirror portals, startpos
// switching, hotkeys, and the safe mode that keeps cheated attempts from being saved.

#include "Config.hpp"
#include "Replay.hpp"
#include "Session.hpp"

#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;

namespace {
    // The game gives its "respawn after death" action this tag
    constexpr int RESPAWN_ACTION_TAG = 0x10;

    void syncAudioSpeed(float speed) {
        static float applied = 1.f;
        if (applied == speed) return;

        auto engine = FMODAudioEngine::sharedEngine();
        if (!engine || !engine->m_system) return;

        FMOD::ChannelGroup* master = nullptr;
        if (engine->m_system->getMasterChannelGroup(&master) != FMOD_OK || !master) return;
        if (master->setPitch(speed) == FMOD_OK) applied = speed;
    }
}

namespace {
    // Steps the frame stepper still has to take
    int s_steps = 0;
    bool s_musicFrozen = false;

    void freezeMusic(bool freeze) {
        if (freeze == s_musicFrozen) return;
        auto engine = FMODAudioEngine::sharedEngine();
        if (!engine || !engine->m_backgroundMusicChannel) return;
        engine->m_backgroundMusicChannel->setPaused(freeze);
        s_musicFrozen = freeze;
    }
}

class $modify(CCScheduler) {
    void update(float dt) {
        auto& cfg = Config::get();
        auto const speed = cfg.currentSpeed();
        syncAudioSpeed(cfg.speedAudio ? speed : 1.f);
        CCScheduler::update(dt * speed);
    }
};

class $modify(ODPlayLayer, PlayLayer) {
    struct Fields {
        CCLayerColor* tint = nullptr;
        // Noclip steps aside for this death
        bool letDie = false;
    };

    // The game never saves progress in test mode (playing from a start position),
    // so a cheated attempt is simply treated as one.
    void taintAttempt() {
        Session::get().tainted = true;
        m_isTestMode = true;
    }

    void taintIfCheating() {
        if (Config::get().cheating() || Session::get().assisted) this->taintAttempt();
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        Session::get() = Session();
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        auto tint = CCLayerColor::create({ 255, 0, 0, 0 });
        tint->setID("noclip-tint"_spr);
        this->addChild(tint, 1000);
        m_fields->tint = tint;
        return true;
    }

    void resetLevel() {
        auto& session = Session::get();

        // Respawning at a checkpoint continues the same run, so it stays marked
        bool const continuesRun = m_checkpointArray && m_checkpointArray->count() > 0;
        if ((session.tainted || session.assisted) && !continuesRun) {
            session.tainted = false;
            session.assisted = false;
            m_isTestMode = m_startPosObject != nullptr;
        }

        PlayLayer::resetLevel();

        if (!continuesRun) session.resetNoclipStats();
        if (session.tainted) m_isTestMode = true;
        this->taintIfCheating();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        this->taintIfCheating();

        auto& cfg = Config::get();
        auto& session = Session::get();

        if (m_player1 && !m_player1->m_isDead && !m_hasCompletedLevel) {
            session.ticks++;
            if (session.hitThisTick) {
                session.deadTicks++;
                if (!session.hitLastTick) session.deaths++;
            }
            if (!m_isPlatformer && !m_isPracticeMode && !m_startPosObject) {
                session.best = std::max(session.best, this->getCurrentPercent());
            }
        }

        if (auto tint = m_fields->tint) {
            if (session.hitThisTick && cfg.noclipTint) {
                tint->setOpacity(70);
            }
            else if (tint->getOpacity() > 0) {
                tint->setOpacity(static_cast<GLubyte>(std::max(0, tint->getOpacity() - 5)));
            }
        }

        session.hitLastTick = session.hitThisTick;
        session.hitThisTick = false;

        // Too many mistakes under noclip, so this one counts
        if (cfg.noclip && cfg.noclipLimit && m_player1 && !m_player1->m_isDead && session.deadTicks > 0
            && session.ticks > 60 && session.accuracy() < cfg.noclipMinimum) {
            m_fields->letDie = true;
            this->destroyPlayer(m_player1, nullptr);
            m_fields->letDie = false;
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        // The game kills the player with this object once at the start of a level to
        // check that dying works. Blocking it would break the level.
        if (object && object == m_anticheatSpike) {
            return PlayLayer::destroyPlayer(player, object);
        }
        // Other mods simulate extra players too. Those are none of our business.
        if (player != m_player1 && player != m_player2) {
            return PlayLayer::destroyPlayer(player, object);
        }

        this->taintIfCheating();

        auto& cfg = Config::get();
        bool const protectedPlayer = player == m_player2 ? cfg.noclipP2.on : cfg.noclipP1.on;
        if (cfg.noclip && protectedPlayer && !m_fields->letDie) {
            Session::get().hitThisTick = true;
            return;
        }

        bool const wasDead = player && player->m_isDead;
        PlayLayer::destroyPlayer(player, object);

        if (player && player == m_player1 && !wasDead && player->m_isDead && !m_isPlatformer) {
            Session::get().lastDeath = this->getCurrentPercent();
        }
        if (cfg.respawn && player && !wasDead && player->m_isDead && this->getActionByTag(RESPAWN_ACTION_TAG)) {
            this->stopActionByTag(RESPAWN_ACTION_TAG);
            auto action = CCSequence::create(
                CCDelayTime::create(cfg.respawnTime),
                CCCallFunc::create(this, callfunc_selector(PlayLayer::delayedResetLevel)),
                nullptr
            );
            action->setTag(RESPAWN_ACTION_TAG);
            this->runAction(action);
        }
    }

    void levelComplete() {
        this->taintIfCheating();
        PlayLayer::levelComplete();
    }

    void onQuit() {
        freezeMusic(false);
        PlayLayer::onQuit();
    }

    void writePersistentSave() {
        // Don't let a cheated platformer run be stored as a resumable save
        if (Session::get().tainted) return;
        PlayLayer::writePersistentSave();
    }
};

class $modify(GJGameLevel) {
    void savePercentage(int percent, bool isPracticeMode, int clicks, int attempts, bool isChkValid) {
        // Second line of defence, in case test mode alone doesn't stop a save
        auto layer = PlayLayer::get();
        if (layer && layer->m_level == this && Session::get().tainted) return;
        GJGameLevel::savePercentage(percent, isPracticeMode, clicks, attempts, isChkValid);
    }
};

class $modify(GJBaseGameLayer) {
    void update(float dt) {
        auto const layer = PlayLayer::get();
        bool const frozen = Config::get().frameStep && layer && layer == static_cast<CCNode*>(this) && layer->m_started
            && m_player1 && !m_player1->m_isDead && !layer->m_hasCompletedLevel && !m_levelEndAnimationStarted;
        if (!frozen) {
            s_steps = 0;
            freezeMusic(false);
            return GJBaseGameLayer::update(dt);
        }
        freezeMusic(true);
        if (s_steps > 0) {
            s_steps--;
            GJBaseGameLayer::update(1.f / 240.f);
        }
    }

    // The game kicks you out of a level when its clock looks wrong, which speedhack
    // triggers. Only skipped for attempts that are already barred from saving.
    bool shouldExitHackedLevel() {
        if (Session::get().tainted) return false;
        return GJBaseGameLayer::shouldExitHackedLevel();
    }

    void toggleFlipped(bool flip, bool noEffects) {
        auto& cfg = Config::get();
        if (cfg.noMirror && flip) return;
        GJBaseGameLayer::toggleFlipped(flip, noEffects || cfg.instMirror);
    }
};

class $modify(PlayerObject) {
    bool pushButton(PlayerButton button) {
        auto const layer = PlayLayer::get();
        bool const real = layer && (this == layer->m_player1 || this == layer->m_player2);
        if (Config::get().jumpHack && button == PlayerButton::Jump && real) {
            m_isOnGround = true;
        }
        return PlayerObject::pushButton(button);
    }
};

namespace {
    void switchStartPos(int direction) {
        auto layer = PlayLayer::get();
        if (!layer || !Config::get().startpos || !layer->m_startPosObjects) return;

        // Sorted from the start of the level, with "no start position" first
        std::vector<StartPosObject*> list { nullptr };
        for (auto obj : CCArrayExt<StartPosObject*>(layer->m_startPosObjects)) {
            list.push_back(obj);
        }
        if (list.size() < 2) return;
        std::stable_sort(list.begin() + 1, list.end(), [](auto a, auto b) {
            return a->getPositionX() < b->getPositionX();
        });

        auto const current = std::ranges::find(list, layer->m_startPosObject);
        int const count = static_cast<int>(list.size());
        int const index = current == list.end() ? 0 : static_cast<int>(current - list.begin());
        int const next = (index + direction + count) % count;

        layer->switchToStartPosObject(list[next]);
        Notification::create(
            next == 0 ? std::string("Start of level") : fmt::format("Start position {}/{}", next, count - 1),
            NotificationIcon::None, 0.6f
        )->show();
    }

    void bindToggle(char const* key, Feature Config::* feature) {
        listenForKeybindSettingPresses(key, [feature](Keybind const&, bool down, bool repeat, double) {
            if (!down || repeat) return false;
            auto& cfg = Config::get();
            auto& f = cfg.*feature;
            f.on = !f.on;
            cfg.save();
            Notification::create(
                fmt::format("{} {}", f.name, f.on ? "on" : "off"), NotificationIcon::None, 0.6f
            )->show();
            return true;
        });
    }

    // A hotkey that does something in a level. Returns false to leave the key to the game.
    void bindAction(char const* key, bool repeats, std::function<bool(PlayLayer*)> action) {
        listenForKeybindSettingPresses(key, [repeats, action = std::move(action)](Keybind const&, bool down, bool repeat, double) {
            auto const layer = PlayLayer::get();
            if (!down || (repeat && !repeats) || !layer || layer->m_isPaused) return false;
            return action(layer);
        });
    }

    void bindStartPos(char const* key, int direction) {
        listenForKeybindSettingPresses(key, [direction](Keybind const&, bool down, bool repeat, double) {
            if (!down || repeat || !Config::get().startpos || !PlayLayer::get()) return false;
            switchStartPos(direction);
            return true;
        });
    }
}

$on_mod(Loaded) {
    bindToggle("noclip-key", &Config::noclip);
    bindToggle("speed-key", &Config::speedhack);
    bindToggle("hitbox-key", &Config::hitboxes);
    bindToggle("trajectory-key", &Config::trajectory);
    bindToggle("auto-click-key", &Config::autoClick);
    bindToggle("frame-step-key", &Config::frameStep);
    bindToggle("buffer-key", &Config::buffer);
    bindStartPos("startpos-prev-key", -1);
    bindStartPos("startpos-next-key", 1);

    bindAction("step-key", true, [](PlayLayer*) {
        if (!Config::get().frameStep) return false;
        s_steps++;
        return true;
    });
    bindAction("buffer-size-key", false, [](PlayLayer*) {
        auto& cfg = Config::get();
        if (!cfg.buffer) return false;
        cfg.nextBufferSize();
        Notification::create(
            fmt::format("Buffer: {:.0f} steps ({:.0f} ms)", cfg.bufferSize, cfg.bufferSize / 0.24f), NotificationIcon::None, 0.6f
        )->show();
        return true;
    });
    bindAction("restart-key", false, [](PlayLayer* layer) {
        if (layer->m_hasCompletedLevel) return false;
        layer->resetLevel();
        return true;
    });
    bindAction("practice-key", false, [](PlayLayer* layer) {
        if (layer->m_hasCompletedLevel) return false;
        layer->togglePracticeMode(!layer->m_isPracticeMode);
        return true;
    });
}
