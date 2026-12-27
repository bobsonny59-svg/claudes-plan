// Layout mode: hides decoration, and shows everything you can touch in plain white on a
// plain background. Can be switched on and off while a level is open.

#include "Config.hpp"

#include <Geode/binding/ColorActionSprite.hpp>
#include <Geode/binding/GJEffectManager.hpp>
#include <Geode/binding/GJMGLayer.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/ParticleGameObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <array>

using namespace geode::prelude;

namespace {
    // The level that is shown as a layout right now
    PlayLayer* s_shown = nullptr;

    enum class Look { Hidden, Plain, Untouched };

    Look lookFor(GameObject* object) {
        using T = GameObjectType;
        switch (object->m_objectType) {
            case T::Decoration:
                return Look::Hidden;
            // Triggers, coins, keys and other special objects
            case T::Modifier: case T::SecretCoin: case T::UserCoin: case T::Collectible: case T::CollisionObject:
            case T::Special: case T::EnterEffectObject:
                return Look::Untouched;
            default:
                return Look::Plain;
        }
    }

    // How an object looked before, to be able to go back
    struct Original {
        GameObject* object;
        int mainColor, detailColor, mainKey, detailKey;
        short opacityGroups, colorGroups;
        bool mainHSV, detailHSV, hide, invisible, dontFade, dontEnter;
    };

    // Takes it off the screen. The game puts it back in the same frame if it belongs there.
    void refresh(GameObject* object) {
        if (object->m_particle) object->unclaimParticle();
        if (object->m_isActivated) object->deactivateObject(true);
    }

    struct FixedColor { int id; ccColor3B color; };
    constexpr std::array FIXED_COLORS {
        FixedColor { 1000, { 40, 125, 255 } },  // background
        FixedColor { 1001, { 0, 102, 255 } },   // ground
        FixedColor { 1009, { 0, 102, 255 } },   // second ground layer
        FixedColor { 1002, { 255, 255, 255 } }, // line on the ground
    };
}

class $modify(PlayLayer) {
    struct Fields {
        std::vector<Original> originals;
        unsigned int done = 0;
        bool loaded = false;
    };

    void showAsLayout(GameObject* object) {
        auto const look = lookFor(object);
        if (look == Look::Untouched) return;

        m_fields->originals.push_back({
            object, object->m_activeMainColorID, object->m_activeDetailColorID, object->m_mainColorKeyIndex, object->m_detailColorKeyIndex,
            object->m_opacityGroupCount, object->m_colorGroupCount, object->m_baseUsesHSV, object->m_detailUsesHSV,
            object->m_isHide, object->m_isInvisible, object->m_isDontFade, object->m_isDontEnter,
        });
        refresh(object);

        if (look == Look::Hidden) {
            object->m_isHide = true;
            object->m_isInvisible = true;
            return;
        }
        // No colour channel means plain white. Without these groups, fades and pulses miss it too.
        object->m_activeMainColorID = -1;
        object->m_activeDetailColorID = -1;
        object->m_mainColorKeyIndex = 0;
        object->m_detailColorKeyIndex = 0;
        object->m_opacityGroupCount = 0;
        object->m_colorGroupCount = 0;
        object->m_baseUsesHSV = false;
        object->m_detailUsesHSV = false;
        object->m_isDontFade = true;
        object->m_isDontEnter = true;
        if (object->m_isHide) {
            object->m_isHide = false;
            object->m_isInvisible = false;
        }
    }

    void showAsUsual() {
        for (auto const& o : m_fields->originals) {
            refresh(o.object);
            o.object->m_activeMainColorID = o.mainColor;
            o.object->m_activeDetailColorID = o.detailColor;
            o.object->m_mainColorKeyIndex = o.mainKey;
            o.object->m_detailColorKeyIndex = o.detailKey;
            o.object->m_opacityGroupCount = o.opacityGroups;
            o.object->m_colorGroupCount = o.colorGroups;
            o.object->m_baseUsesHSV = o.mainHSV;
            o.object->m_detailUsesHSV = o.detailHSV;
            o.object->m_isHide = o.hide;
            o.object->m_isInvisible = o.invisible;
            o.object->m_isDontFade = o.dontFade;
            o.object->m_isDontEnter = o.dontEnter;
        }
        m_fields->originals.clear();
        m_fields->done = 0;
        if (m_middleground) m_middleground->setVisible(true);
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        s_shown = nullptr;
        return PlayLayer::init(level, dontCreateObjects);
    }

    void onQuit() {
        s_shown = nullptr;
        PlayLayer::onQuit();
    }

    // The groups that fades and pulses use are only sorted out while the level loads
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        m_fields->loaded = true;
    }

    void updateVisibility(float dt) {
        bool const wanted = Config::get().layout.on;
        if (!wanted && s_shown == this) {
            s_shown = nullptr;
            this->showAsUsual();
        }
        if (wanted && m_objects && m_fields->loaded) {
            s_shown = this;
            auto& done = m_fields->done;
            for (auto const count = m_objects->count(); done < count; done++) {
                if (auto object = typeinfo_cast<GameObject*>(m_objects->objectAtIndex(done))) this->showAsLayout(object);
            }
        }
        PlayLayer::updateVisibility(dt);
    }
};

class $modify(GJBaseGameLayer) {
    // Paints the background, whatever colours the level asks for
    void updateLevelColors() {
        if (!s_shown || s_shown != static_cast<CCNode*>(this) || !m_effectManager) return GJBaseGameLayer::updateLevelColors();

        std::array<std::pair<ColorActionSprite*, ccColor3B>, FIXED_COLORS.size()> before {};
        for (size_t i = 0; i < FIXED_COLORS.size(); i++) {
            auto sprite = m_effectManager->getColorSprite(FIXED_COLORS[i].id);
            if (!sprite) continue;
            before[i] = { sprite, sprite->m_copyColor };
            sprite->m_copyColor = FIXED_COLORS[i].color;
        }
        GJBaseGameLayer::updateLevelColors();
        for (auto const& [sprite, color] : before) {
            if (sprite) sprite->m_copyColor = color;
        }
        if (m_middleground) m_middleground->setVisible(false);
    }
};

class $modify(ParticleGameObject) {
    void claimParticle() {
        if (s_shown && m_isInvisible) return;
        ParticleGameObject::claimParticle();
    }
};

class $modify(EffectGameObject) {
    void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {
        // Shader triggers: blur, glitch, colour changes and so on
        bool const shader = m_objectID >= 2904 && m_objectID <= 2924;
        if (shader && s_shown && s_shown == static_cast<CCNode*>(layer)) return;
        EffectGameObject::triggerObject(layer, uniqueID, remapKeys);
    }
};
