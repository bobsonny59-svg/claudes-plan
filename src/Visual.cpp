// Hitboxes, effect removal, layout mode and icon cosmetics.

#include "Config.hpp"

#include <Geode/modify/CCMotionStreak.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

using namespace geode::prelude;

namespace {
    ccColor3B hueToColor(float hue) {
        auto const channel = [hue](float offset) {
            float const k = std::fmod(offset + hue * 6.f, 6.f);
            return static_cast<GLubyte>(255.f * (1.f - std::clamp(std::min(k, 4.f - k), 0.f, 1.f)));
        };
        return { channel(5.f), channel(3.f), channel(1.f) };
    }

    void paintPlayer(PlayerObject* player, ccColor3B primary, ccColor3B secondary, bool doPrimary, bool doSecondary, bool doWave) {
        if (!player) return;
        if (doPrimary) player->setColor(primary);
        if (doSecondary) player->setSecondColor(secondary);
        if (doWave && player->m_waveTrail) player->m_waveTrail->setColor(primary);
    }
}

class $modify(PlayLayer) {
    struct Fields {
        float hue = 0.f;
        bool painted = false;
        bool drewHitboxes = false;
    };

    bool wantsHitboxes() {
        auto& cfg = Config::get();
        return cfg.hitboxes || (cfg.hitboxDeath && m_player1 && m_player1->m_isDead);
    }

    bool shouldDrawDebugHitboxes() {
        return this->wantsHitboxes() || PlayLayer::shouldDrawDebugHitboxes();
    }

    bool shouldDrawHitboxTrail() {
        return (this->wantsHitboxes() && Config::get().hitboxTrail) || PlayLayer::shouldDrawHitboxTrail();
    }

    bool shouldRecordHitboxTrail() {
        return Config::get().hitboxTrail || PlayLayer::shouldRecordHitboxTrail();
    }

    void addObject(GameObject* object) {
        if (Config::get().layout && object && object->m_objectType == GameObjectType::Decoration) {
            object->m_isHide = true;
        }
        PlayLayer::addObject(object);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto& cfg = Config::get();

        bool const hitboxes = this->wantsHitboxes();
        if (m_debugDrawNode && (hitboxes || m_fields->drewHitboxes)) {
            m_fields->drewHitboxes = hitboxes;
            if (hitboxes) {
                m_debugDrawNode->setVisible(true);
                this->updateDebugDraw();
            }
            else if (!PlayLayer::shouldDrawDebugHitboxes()) {
                m_debugDrawNode->clear();
                m_debugDrawNode->setVisible(false);
            }
        }

        if (cfg.rainbow) {
            m_fields->painted = true;
            m_fields->hue = std::fmod(m_fields->hue + dt * cfg.rainbowSpeed, 1.f);
            auto const a = hueToColor(m_fields->hue);
            auto const b = hueToColor(std::fmod(m_fields->hue + 0.5f, 1.f));
            paintPlayer(m_player1, a, b, cfg.rainbow1.on, cfg.rainbow2.on, cfg.rainbowWave.on);
            paintPlayer(m_player2, b, a, cfg.rainbow1.on, cfg.rainbow2.on, cfg.rainbowWave.on);
        }
        else if (m_fields->painted) {
            // Turned off mid-level, so put the player's own colours back
            m_fields->painted = false;
            auto gm = GameManager::get();
            auto const a = gm->colorForIdx(gm->getPlayerColor());
            auto const b = gm->colorForIdx(gm->getPlayerColor2());
            paintPlayer(m_player1, a, b, true, true, true);
            paintPlayer(m_player2, b, a, true, true, true);
        }
    }
};

class $modify(GJBaseGameLayer) {
    void shakeCamera(float duration, float strength, float interval) {
        if (Config::get().noShake) return;
        GJBaseGameLayer::shakeCamera(duration, strength, interval);
    }
};

class $modify(PlayerObject) {
    void playDeathEffect() {
        if (Config::get().noDeathFx) return;
        PlayerObject::playDeathEffect();
    }

    void playSpawnEffect() {
        if (Config::get().noSpawnFx) return;
        PlayerObject::playSpawnEffect();
    }
};

class $modify(HardStreak) {
    void updateStroke(float dt) {
        if (Config::get().solidWave) {
            m_isSolid = true;
            m_pulseSize = 1.f;
        }
        HardStreak::updateStroke(dt);
    }
};

class $modify(CCMotionStreak) {
    void draw() {
        if (Config::get().noTrail && PlayLayer::get()) return;
        CCMotionStreak::draw();
    }
};

class $modify(CCParticleSystemQuad) {
    void draw() {
        if (Config::get().noParticles && PlayLayer::get()) return;
        CCParticleSystemQuad::draw();
    }
};

class $modify(GameManager) {
    bool isIconUnlocked(int id, IconType type) {
        return Config::get().unlockIcons || GameManager::isIconUnlocked(id, type);
    }

    bool isColorUnlocked(int id, UnlockType type) {
        return Config::get().unlockIcons || GameManager::isColorUnlocked(id, type);
    }
};
