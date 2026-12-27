// Draws the path you're about to take, using a ghost for each choice you have.

#include "Buffer.hpp"
#include "Config.hpp"
#include "Ghost.hpp"

#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

namespace {
    // Drawing may not take longer than this for each path and frame
    constexpr auto PATH_BUDGET = std::chrono::microseconds(1500);

    void drawPath(CCDrawNode* node, PlayLayer* layer, bool hold, ccColor4F color) {
        using Clock = std::chrono::steady_clock;
        auto const deadline = Clock::now() + PATH_BUDGET;

        auto& ghost = Ghost::probe();
        if (!ghost.copyFrom(layer, layer->m_player1)) return;
        if (Buffer::get().isHolding() != hold) ghost.press(hold);

        int const steps = static_cast<int>(Config::get().trajectoryLength);
        auto from = ghost.player()->getPosition();
        for (int i = 1; i <= steps && ghost.state() == Ghost::State::Alive; i++) {
            ghost.step();
            bool const last = i == steps || ghost.state() != Ghost::State::Alive;
            if (i % 3 != 0 && !last) continue;
            auto const to = ghost.player()->getPosition();
            node->drawSegment(from, to, 0.6f, color);
            from = to;
            if (Clock::now() > deadline) break;
        }
        if (ghost.state() == Ghost::State::Dead) {
            auto const rect = ghost.player()->getObjectRect();
            CCPoint const corners[] {
                { rect.getMinX(), rect.getMinY() }, { rect.getMaxX(), rect.getMinY() },
                { rect.getMaxX(), rect.getMaxY() }, { rect.getMinX(), rect.getMaxY() },
            };
            for (int i = 0; i < 4; i++) node->drawSegment(corners[i], corners[(i + 1) % 4], 0.5f, color);
        }
    }
}

class $modify(PlayLayer) {
    struct Fields {
        CCDrawNode* path = nullptr;
    };

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto& path = m_fields->path;
        auto const p = m_player1;
        bool const show = Config::get().trajectory && p && !p->m_isDead && !p->m_isLocked && !m_isPlatformer
            && !m_hasCompletedLevel && !m_levelEndAnimationStarted && Ghost::canPredict();
        if (!show) {
            if (path) path->setVisible(false);
            return;
        }
        if (!path) {
            path = CCDrawNode::create();
            path->setID("trajectory"_spr);
            path->setBlendFunc({ GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA });
            m_objectLayer->addChild(path, 1500);
        }
        path->setVisible(true);
        path->clear();
        drawPath(path, this, false, { 0.36f, 0.62f, 0.95f, 0.9f });
        drawPath(path, this, true, { 0.85f, 0.47f, 0.34f, 0.95f });
    }
};
