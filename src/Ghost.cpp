#include "Ghost.hpp"

#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/EnhancedGameObject.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/RingObject.hpp>

using namespace geode::prelude;

namespace {
    // The step sizes the game last used for the real player
    struct StepSizes {
        float update = 0.f;
        float collide = 0.f;
        float rotate = 0.f;

        // Settles on the full step even if another mod sometimes splits steps up
        static void note(float& size, float dt) { size = std::max(dt, size * 0.9f); }
    } s_steps;

    // Everything that decides how a player moves. Sprites, particles and trails are left out.
    void copyMovement(PlayerObject* to, PlayerObject* from) {
        to->setPosition(from->getPosition());
        to->setRotation(from->getRotation());

        #define COPY(field) to->field = from->field
        COPY(m_position); COPY(m_positionX); COPY(m_positionY); COPY(m_lastPosition);
        COPY(m_width); COPY(m_height); COPY(m_vehicleSize); COPY(m_playerSpeed); COPY(m_speedMultiplier);

        COPY(m_isShip); COPY(m_isBird); COPY(m_isBall); COPY(m_isDart); COPY(m_isRobot); COPY(m_isSpider); COPY(m_isSwing);
        COPY(m_isUpsideDown); COPY(m_isDead); COPY(m_isOnGround); COPY(m_isGoingLeft); COPY(m_isSideways);
        COPY(m_isPlatformer); COPY(m_isLocked); COPY(m_controlsDisabled); COPY(m_inputsLocked); COPY(m_isOutOfBounds);

        COPY(m_yVelocity); COPY(m_yVelocityRelated); COPY(m_yVelocityBeforeSlope); COPY(m_groundYVelocity);
        COPY(m_fallSpeed); COPY(m_fallStartY); COPY(m_yStart); COPY(m_gravity); COPY(m_gravityMod);
        COPY(m_accelerationOrSpeed); COPY(m_snapDistance); COPY(m_isAccelerating); COPY(m_isRising); COPY(m_hasStartedFalling);
        COPY(m_totalTime); COPY(m_gameModeChangedTime); COPY(m_lastJumpTime); COPY(m_lastFlipTime); COPY(m_lastSpiderFlipTime);
        COPY(m_lastLandTime); COPY(m_lastMovedTime); COPY(m_lastPlayerPos); COPY(m_lastPortalPos); COPY(m_lastRotation);
        COPY(m_lastGroundedPos); COPY(m_lastGroundXDeltaTime); COPY(m_lastActivatedPortal);

        COPY(m_jumpBuffered); COPY(m_wasJumpBuffered); COPY(m_wasRobotJump); COPY(m_stateRingJump); COPY(m_stateJumpBuffered);
        COPY(m_statePreJump); COPY(m_touchedRing); COPY(m_touchedCustomRing); COPY(m_touchedGravityPortal); COPY(m_touchedPad);
        COPY(m_brokeBlockSincePress); COPY(m_ringJumpedSincePress); COPY(m_usedRingThisStep); COPY(m_usedRings);
        COPY(m_touchedRings); COPY(m_holdingButtons); COPY(m_landedSinceFlip); COPY(m_fixRobotJump);
        COPY(m_hasEverJumped); COPY(m_hasEverHitRing); COPY(m_specialGroundHit); COPY(m_maybeCanRunIntoBlocks);

        COPY(m_touchingGround); COPY(m_wasTouchingGround); COPY(m_wasCollidingTopOrBottom); COPY(m_maybeIsColliding);
        COPY(m_collidingBetweenSteps); COPY(m_groundObjectMaterial); COPY(m_objectSnappedTo);
        COPY(m_lastGroundObject); COPY(m_preLastGroundObject); COPY(m_maybeLastGroundObject); COPY(m_collidedObject);
        COPY(m_collidingWithLeft); COPY(m_collidingWithRight);
        COPY(m_lastCollisionBottom); COPY(m_lastCollisionTop); COPY(m_lastCollisionLeft); COPY(m_lastCollisionRight);
        COPY(m_prevCollisionBottom); COPY(m_prevCollisionTop);
        COPY(m_collidedTopMinY); COPY(m_collidedBottomMaxY); COPY(m_collidedLeftMaxX); COPY(m_collidedRightMinX);
        COPY(m_scaleXRelated2); COPY(m_scaleXRelated3); COPY(m_scaleXRelated4); COPY(m_scaleXRelated5);

        COPY(m_isOnSlope); COPY(m_wasOnSlope); COPY(m_currentSlope); COPY(m_currentSlope2); COPY(m_currentPotentialSlope);
        COPY(m_potentialSlopeMap); COPY(m_rotateObjectsRelated); COPY(m_noPotentialSlope); COPY(m_isCollidingWithSlope);
        COPY(m_collidingWithSlopeId); COPY(m_slopeStartTime); COPY(m_slopeEndTime); COPY(m_slopeAngle); COPY(m_slopeAngleRadians);
        COPY(m_slopeIsDownhill); COPY(m_slopeCenterOffset); COPY(m_slopeRotation); COPY(m_slopeVelocity); COPY(m_slopeResnapped);
        COPY(m_slopeSlidingMaybeRotated); COPY(m_currentSlopeYVelocity); COPY(m_isCurrentSlopeTop); COPY(m_slopeSpeedBonus);
        COPY(m_slopeJumpCount); COPY(m_slopeJumpResetTime); COPY(m_slideSlopeAngle); COPY(m_isSliding); COPY(m_forcedSlopeSlide);
        COPY(m_lastSlopeSnapY); COPY(m_lastSlopeSnapOffset); COPY(m_lastSlopeSnapAtFarEdge); COPY(m_lastSlopeSnapAtNearEdge);

        COPY(m_rotationSpeed); COPY(m_rotateSpeed); COPY(m_isRotating); COPY(m_isBallRotating); COPY(m_ballSpinning);
        COPY(m_ballRollSpeed); COPY(m_reverseSync); COPY(m_reverseSyncStep); COPY(m_reverseCooldown); COPY(m_maybeReverseSpeed);
        COPY(m_wasTeleported); COPY(m_fixGravityBug); COPY(m_decelerationRamp); COPY(m_decreaseBoostSlide); COPY(m_diagonalYStep);

        COPY(m_stateOnGround); COPY(m_stateBoostX); COPY(m_stateBoostY); COPY(m_stateNoWallPush); COPY(m_stateScale);
        COPY(m_stateNoAutoJump); COPY(m_stateDartSlide); COPY(m_stateHitHead); COPY(m_stateFlipGravity);
        COPY(m_stateForce); COPY(m_stateForceVector); COPY(m_affectedByForces); COPY(m_touchedForceIds);
        COPY(m_platformerXVelocity); COPY(m_platformXMove); COPY(m_hasPlatformMomentum); COPY(m_platformMomentum);
        COPY(m_platformRideTime); COPY(m_holdingLeft); COPY(m_holdingRight); COPY(m_leftPressedFirst); COPY(m_isOnIce); COPY(m_isMoving);
        COPY(m_disablePlayerSqueeze); COPY(m_enable22Changes); COPY(m_enableImpulseFix); COPY(m_gv0123);
        #undef COPY

        to->m_touchingRings->removeAllObjects();
        to->m_touchingRings->addObjectsFromArray(from->m_touchingRings);
        to->m_isObjectRectDirty = true;
        to->m_isOrientedBoxDirty = true;
    }

    // Switching these swaps sprites and hitboxes, so the game's own functions have to do it
    bool sameForm(PlayerObject* a, PlayerObject* b) {
        return a->m_isShip == b->m_isShip && a->m_isBird == b->m_isBird && a->m_isBall == b->m_isBall
            && a->m_isDart == b->m_isDart && a->m_isRobot == b->m_isRobot && a->m_isSpider == b->m_isSpider
            && a->m_isSwing == b->m_isSwing && a->m_vehicleSize == b->m_vehicleSize;
    }

    enum class Rule { Keep, Skip, Stop };

    // Decides what a ghost does with an object: collide for real, ignore it, or stop
    // predicting once it touches it
    Rule ruleFor(GameObject* object, PlayerObject* player) {
        bool const cube = !player->m_isShip && !player->m_isBird && !player->m_isBall && !player->m_isDart
            && !player->m_isRobot && !player->m_isSpider && !player->m_isSwing;
        auto const unless = [](bool harmless) { return harmless ? Rule::Skip : Rule::Stop; };

        using T = GameObjectType;
        switch (object->m_objectType) {
            case T::Solid: case T::Slope: case T::Hazard: case T::AnimatedHazard: case T::Breakable: case T::Special:
            case T::YellowJumpPad: case T::PinkJumpPad: case T::RedJumpPad: case T::GravityPad:
            case T::YellowJumpRing: case T::PinkJumpRing: case T::RedJumpRing: case T::GravityRing: case T::GreenRing:
            case T::DropRing: case T::DashRing: case T::GravityDashRing: case T::SpiderOrb: case T::TeleportOrb:
            case T::InverseGravityPortal: case T::NormalGravityPortal: case T::GravityTogglePortal:
                return Rule::Keep;

            // Going through the portal of the mode you're already in changes nothing
            case T::CubePortal:   return unless(cube);
            case T::ShipPortal:   return unless(player->m_isShip);
            case T::BallPortal:   return unless(player->m_isBall);
            case T::UfoPortal:    return unless(player->m_isBird);
            case T::WavePortal:   return unless(player->m_isDart);
            case T::RobotPortal:  return unless(player->m_isRobot);
            case T::SpiderPortal: return unless(player->m_isSpider);
            case T::SwingPortal:  return unless(player->m_isSwing);
            case T::RegularSizePortal: return unless(player->m_vehicleSize == 1.f);
            case T::MiniSizePortal:    return unless(player->m_vehicleSize != 1.f);
            case T::DualPortal: case T::TeleportPortal: case T::SpiderPad:
                return Rule::Stop;

            case T::Modifier:
                switch (object->m_objectID) {
                    // Speed portals
                    case 200: case 201: case 202: case 203: case 1334: return Rule::Stop;
                    default: return Rule::Skip;
                }
            default:
                return Rule::Skip;
        }
    }

    bool isSimpleRing(RingObject* ring) {
        using T = GameObjectType;
        switch (ring->m_objectType) {
            case T::YellowJumpRing: case T::PinkJumpRing: case T::RedJumpRing:
            case T::GravityRing: case T::GreenRing: case T::DropRing:
                return true;
            default:
                return false;
        }
    }
}

// Marks this ghost as the one moving for as long as it exists
struct Ghost::Moving {
    Ghost* previous;
    explicit Moving(Ghost* ghost) : previous(s_current) { s_current = ghost; }
    ~Moving() { s_current = previous; }
};

Ghost& Ghost::base() { static Ghost ghost; return ghost; }
Ghost& Ghost::probe() { static Ghost ghost; return ghost; }
Ghost& Ghost::checker() { static Ghost ghost; return ghost; }

void Ghost::forgetAll() {
    for (auto* ghost : { &base(), &probe(), &checker() }) *ghost = Ghost();
    s_steps = {};
}

bool Ghost::canPredict() {
    return s_steps.update > 0.f && s_steps.collide > 0.f && s_steps.rotate > 0.f;
}

void Ghost::hide() {
    m_player->setVisible(false);
    m_player->m_playEffects = false;
    for (CCNode* trail : std::initializer_list<CCNode*> { m_player->m_regularTrail, m_player->m_shipStreak, m_player->m_waveTrail }) {
        if (trail) trail->setVisible(false);
    }
    for (auto particles : CCArrayExt<CCNode*>(m_player->m_particleSystems)) particles->setVisible(false);
}

bool Ghost::create(PlayLayer* layer) {
    Moving const moving(this);
    auto player = PlayerObject::create(1, 1, layer, layer->m_objectLayer, true);
    if (!player) return false;
    player->setID("ghost"_spr);
    layer->m_objectLayer->addChild(player);
    player->addAllParticles();
    m_layer = layer;
    m_player = player;
    this->hide();
    return true;
}

bool Ghost::copyFrom(PlayLayer* layer, PlayerObject* real) {
    if (!layer || !real) return false;
    if (m_layer != layer || !m_player) {
        *this = Ghost();
        if (!this->create(layer)) return false;
    }

    Moving const moving(this);
    if (!sameForm(m_player, real)) {
        m_player->copyAttributes(real);
        this->hide();
    }
    for (auto log : { m_player->m_collisionLogTop, m_player->m_collisionLogBottom, m_player->m_collisionLogLeft, m_player->m_collisionLogRight }) {
        log->removeAllObjects();
    }
    copyMovement(m_player, real);
    m_real = real;
    m_state = State::Alive;
    m_groundTicks = 0;
    m_used.clear();
    return true;
}

void Ghost::copyFrom(Ghost& other) {
    if (!this->copyFrom(other.m_layer, other.m_player)) return;
    m_real = other.m_real;
    m_state = other.m_state;
    m_used = other.m_used;
}

void Ghost::press(bool down) {
    if (m_state != State::Alive) return;
    Moving const moving(this);
    if (down) m_player->pushButton(PlayerButton::Jump);
    else m_player->releaseButton(PlayerButton::Jump);
}

// The same order as one physics step in GJBaseGameLayer::update
void Ghost::step() {
    if (m_state != State::Alive) return;
    Moving const moving(this);

    // Collision checks leave notes on the level itself, so put those back afterwards
    auto const solids = m_layer->m_solidCollisionObjectsCount;
    auto const solidIndex = m_layer->m_solidCollisionObjectsIndex;
    auto const hazards = m_layer->m_hazardCollisionObjectsCount;
    auto const hazardIndex = m_layer->m_hazardCollisionObjectsIndex;
    auto const portal1 = m_layer->m_gameState.m_lastActivatedPortal1;
    auto const portal2 = m_layer->m_gameState.m_lastActivatedPortal2;

    m_player->resetTouchedRings(false);
    m_player->resetCollisionLog(false);
    m_player->update(s_steps.update);
    m_layer->checkCollisions(m_player, s_steps.collide, false);
    m_player->m_lastRotation = m_player->getRotation();
    m_player->updateRotation(s_steps.rotate);
    m_player->m_lastPlayerPos = m_player->getPosition();

    m_layer->m_solidCollisionObjectsCount = solids;
    m_layer->m_solidCollisionObjectsIndex = solidIndex;
    m_layer->m_hazardCollisionObjectsCount = hazards;
    m_layer->m_hazardCollisionObjectsIndex = hazardIndex;
    m_layer->m_gameState.m_lastActivatedPortal1 = portal1;
    m_layer->m_gameState.m_lastActivatedPortal2 = portal2;

    m_groundTicks = m_player->m_isOnGround ? m_groundTicks + 1 : 0;
}

// Everything below keeps ghosts from touching the real level. These run before the hooks
// of other mods, so that those never see a ghost die, jump or collect something.

class $modify(PlayLayer) {
    static void onModify(auto& self) {
        (void)self.setHookPriorityPre("PlayLayer::destroyPlayer", Priority::First);
        (void)self.setHookPriorityPre("PlayLayer::playGravityEffect", Priority::First);
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        Ghost::forgetAll();
        return PlayLayer::init(level, dontCreateObjects);
    }

    void onQuit() {
        Ghost::forgetAll();
        PlayLayer::onQuit();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (auto ghost = Ghost::current()) {
            // Not a real spike, just the game checking that dying works
            if (!object || object != m_anticheatSpike) ghost->die();
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void playGravityEffect(bool flip) {
        if (!Ghost::current()) PlayLayer::playGravityEffect(flip);
    }
};

class $modify(GJBaseGameLayer) {
    static void onModify(auto& self) {
        for (auto name : {
            "GJBaseGameLayer::collisionCheckObjects", "GJBaseGameLayer::canBeActivatedByPlayer", "GJBaseGameLayer::playerTouchedRing",
            "GJBaseGameLayer::playerTouchedTrigger", "GJBaseGameLayer::gameEventTriggered", "GJBaseGameLayer::destroyObject",
            "GJBaseGameLayer::checkCameraLimitAfterTeleport",
        }) {
            (void)self.setHookPriorityPre(name, Priority::First);
        }
    }

    int checkCollisions(PlayerObject* player, float dt, bool ignoreDamage) {
        if (!Ghost::current() && player == m_player1) StepSizes::note(s_steps.collide, dt);
        return GJBaseGameLayer::checkCollisions(player, dt, ignoreDamage);
    }

    void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int count, float dt) {
        auto ghost = Ghost::current();
        if (!ghost) return GJBaseGameLayer::collisionCheckObjects(player, objects, count, dt);

        static std::vector<GameObject*> kept;
        kept.clear();
        for (int i = 0; i < count; i++) {
            auto object = (*objects)[i];
            if (!object) continue;
            switch (ruleFor(object, player)) {
                case Rule::Keep:
                    kept.push_back(object);
                    break;
                case Rule::Stop:
                    if (!object->m_isDisabled && !object->m_isDisabled2 && player->getObjectRect().intersectsRect(object->getObjectRect())) {
                        // A portal that has already been used does nothing the second time
                        auto portal = typeinfo_cast<EnhancedGameObject*>(object);
                        if (!portal || !portal->hasBeenActivatedByPlayer(player)) ghost->giveUp();
                    }
                    break;
                case Rule::Skip:
                    break;
            }
        }
        if (!kept.empty()) GJBaseGameLayer::collisionCheckObjects(player, &kept, static_cast<int>(kept.size()), dt);
    }

    bool canBeActivatedByPlayer(PlayerObject* player, EffectGameObject* object) {
        auto ghost = Ghost::current();
        if (!ghost) return GJBaseGameLayer::canBeActivatedByPlayer(player, object);
        if (object->hasBeenActivatedByPlayer(player)) return false;
        ghost->use(object);
        return true;
    }

    void playerTouchedRing(PlayerObject* player, RingObject* ring) {
        if (!Ghost::current()) return GJBaseGameLayer::playerTouchedRing(player, ring);
        // Orbs that only run triggers don't move the player
        if (ring->m_objectType == GameObjectType::CustomRing) return;

        if (!player->m_touchingRings->containsObject(ring)) player->m_touchingRings->addObject(ring);
        player->m_touchedRings.insert(ring->m_uniqueID);
        bool const needsNewClick = player->m_isShip || player->m_isBird || player->m_isDart || player->m_isSwing;
        if (!needsNewClick && !ring->m_claimTouch) player->ringJump(ring, false);
    }

    void playerTouchedTrigger(PlayerObject* player, EffectGameObject* object) {
        if (!Ghost::current()) GJBaseGameLayer::playerTouchedTrigger(player, object);
    }

    void gameEventTriggered(GJGameEvent event, int material, int playerID) {
        if (!Ghost::current()) GJBaseGameLayer::gameEventTriggered(event, material, playerID);
    }

    void destroyObject(GameObject* object) {
        if (!Ghost::current()) GJBaseGameLayer::destroyObject(object);
    }

    // Spider jumps recentre the camera when they move the player far enough
    void checkCameraLimitAfterTeleport(PlayerObject* player, float yOffset) {
        if (!Ghost::current()) GJBaseGameLayer::checkCameraLimitAfterTeleport(player, yOffset);
    }
};

class $modify(PlayerObject) {
    static void onModify(auto& self) {
        for (auto name : {
            "PlayerObject::ringJump", "PlayerObject::incrementJumps", "PlayerObject::playBumpEffect", "PlayerObject::playSpiderDashEffect",
            "PlayerObject::spawnCircle", "PlayerObject::spawnPortalCircle", "PlayerObject::spawnScaleCircle",
            "PlayerObject::activateStreak", "PlayerObject::fadeOutStreak2", "PlayerObject::placeStreakPoint",
        }) {
            (void)self.setHookPriorityPre(name, Priority::First);
        }
    }

    bool isRealPlayer1() {
        return !Ghost::current() && m_gameLayer && m_gameLayer->m_player1 == this;
    }

    void update(float dt) {
        if (this->isRealPlayer1()) StepSizes::note(s_steps.update, dt);
        PlayerObject::update(dt);
    }

    void updateRotation(float dt) {
        if (this->isRealPlayer1()) StepSizes::note(s_steps.rotate, dt);
        PlayerObject::updateRotation(dt);
    }

    void ringJump(RingObject* ring, bool skipCheck) {
        auto ghost = Ghost::current();
        if (ghost && ring) {
            if (ring->hasBeenActivatedByPlayer(this)) return;
            if (!isSimpleRing(ring)) {
                // Dashes, teleports and spider orbs only matter when the button is down
                if (m_jumpBuffered) ghost->giveUp();
                return;
            }
        }
        PlayerObject::ringJump(ring, skipCheck);
    }

    void incrementJumps() { if (!Ghost::current()) PlayerObject::incrementJumps(); }
    void playBumpEffect(int type, GameObject* object) { if (!Ghost::current()) PlayerObject::playBumpEffect(type, object); }
    void playSpiderDashEffect(CCPoint from, CCPoint to) { if (!Ghost::current()) PlayerObject::playSpiderDashEffect(from, to); }
    void spawnCircle() { if (!Ghost::current()) PlayerObject::spawnCircle(); }
    void spawnPortalCircle(ccColor3B color, float radius) { if (!Ghost::current()) PlayerObject::spawnPortalCircle(color, radius); }
    void spawnScaleCircle() { if (!Ghost::current()) PlayerObject::spawnScaleCircle(); }
    void activateStreak() { if (!Ghost::current()) PlayerObject::activateStreak(); }
    void fadeOutStreak2(float duration) { if (!Ghost::current()) PlayerObject::fadeOutStreak2(duration); }
    void placeStreakPoint(CCPoint point) { if (!Ghost::current()) PlayerObject::placeStreakPoint(point); }
};

class $modify(EnhancedGameObject) {
    void activatedByPlayer(PlayerObject* player) {
        if (auto ghost = Ghost::current()) return ghost->use(this);
        EnhancedGameObject::activatedByPlayer(player);
    }

    bool hasBeenActivatedByPlayer(PlayerObject* player) {
        auto ghost = Ghost::current();
        if (!ghost) return EnhancedGameObject::hasBeenActivatedByPlayer(player);
        return ghost->hasUsed(this) || EnhancedGameObject::hasBeenActivatedByPlayer(ghost->original());
    }
};

class $modify(EffectGameObject) {
    void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {
        if (!Ghost::current()) EffectGameObject::triggerObject(layer, uniqueID, remapKeys);
    }
    void playTriggerEffect() { if (!Ghost::current()) EffectGameObject::playTriggerEffect(); }
};

class $modify(RingObject) {
    void spawnCircle() { if (!Ghost::current()) RingObject::spawnCircle(); }
};

class $modify(GameObject) {
    void playShineEffect() { if (!Ghost::current()) GameObject::playShineEffect(); }
};
