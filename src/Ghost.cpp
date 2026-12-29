#include "Ghost.hpp"

#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/EnhancedGameObject.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/RingObject.hpp>
#include <limits>
#include <unordered_map>

using namespace geode::prelude;

// Everything that decides how a player moves. Sprites, particles and trails are left out.
#define MOVEMENT_FIELDS(X) \
    X(m_position) X(m_positionX) X(m_positionY) X(m_lastPosition) \
    X(m_width) X(m_height) X(m_vehicleSize) X(m_playerSpeed) X(m_speedMultiplier) \
    X(m_isShip) X(m_isBird) X(m_isBall) X(m_isDart) X(m_isRobot) X(m_isSpider) X(m_isSwing) \
    X(m_isUpsideDown) X(m_isDead) X(m_isOnGround) X(m_isGoingLeft) X(m_isSideways) \
    X(m_isPlatformer) X(m_isLocked) X(m_controlsDisabled) X(m_inputsLocked) X(m_isOutOfBounds) \
    X(m_yVelocity) X(m_yVelocityRelated) X(m_yVelocityBeforeSlope) X(m_groundYVelocity) \
    X(m_fallSpeed) X(m_fallStartY) X(m_yStart) X(m_gravity) X(m_gravityMod) \
    X(m_accelerationOrSpeed) X(m_snapDistance) X(m_isAccelerating) X(m_isRising) X(m_hasStartedFalling) \
    X(m_totalTime) X(m_gameModeChangedTime) X(m_lastJumpTime) X(m_lastFlipTime) X(m_lastSpiderFlipTime) \
    X(m_lastLandTime) X(m_lastMovedTime) X(m_lastPlayerPos) X(m_lastPortalPos) X(m_lastRotation) \
    X(m_lastGroundedPos) X(m_lastGroundXDeltaTime) X(m_lastActivatedPortal) \
    X(m_jumpBuffered) X(m_wasJumpBuffered) X(m_wasRobotJump) X(m_stateRingJump) X(m_stateJumpBuffered) \
    X(m_statePreJump) X(m_touchedRing) X(m_touchedCustomRing) X(m_touchedGravityPortal) X(m_touchedPad) \
    X(m_brokeBlockSincePress) X(m_ringJumpedSincePress) X(m_usedRingThisStep) X(m_usedRings) \
    X(m_touchedRings) X(m_holdingButtons) X(m_landedSinceFlip) X(m_fixRobotJump) \
    X(m_hasEverJumped) X(m_hasEverHitRing) X(m_specialGroundHit) X(m_maybeCanRunIntoBlocks) \
    X(m_touchingGround) X(m_wasTouchingGround) X(m_wasCollidingTopOrBottom) X(m_maybeIsColliding) \
    X(m_collidingBetweenSteps) X(m_groundObjectMaterial) X(m_objectSnappedTo) \
    X(m_lastGroundObject) X(m_preLastGroundObject) X(m_maybeLastGroundObject) X(m_collidedObject) \
    X(m_collidingWithLeft) X(m_collidingWithRight) \
    X(m_lastCollisionBottom) X(m_lastCollisionTop) X(m_lastCollisionLeft) X(m_lastCollisionRight) \
    X(m_prevCollisionBottom) X(m_prevCollisionTop) \
    X(m_collidedTopMinY) X(m_collidedBottomMaxY) X(m_collidedLeftMaxX) X(m_collidedRightMinX) \
    X(m_scaleXRelated2) X(m_scaleXRelated3) X(m_scaleXRelated4) X(m_scaleXRelated5) \
    X(m_isOnSlope) X(m_wasOnSlope) X(m_currentSlope) X(m_currentSlope2) X(m_currentPotentialSlope) \
    X(m_potentialSlopeMap) X(m_rotateObjectsRelated) X(m_noPotentialSlope) X(m_isCollidingWithSlope) \
    X(m_collidingWithSlopeId) X(m_slopeStartTime) X(m_slopeEndTime) X(m_slopeAngle) X(m_slopeAngleRadians) \
    X(m_slopeIsDownhill) X(m_slopeCenterOffset) X(m_slopeRotation) X(m_slopeVelocity) X(m_slopeResnapped) \
    X(m_slopeSlidingMaybeRotated) X(m_currentSlopeYVelocity) X(m_isCurrentSlopeTop) X(m_slopeSpeedBonus) \
    X(m_slopeJumpCount) X(m_slopeJumpResetTime) X(m_slideSlopeAngle) X(m_isSliding) X(m_forcedSlopeSlide) \
    X(m_lastSlopeSnapY) X(m_lastSlopeSnapOffset) X(m_lastSlopeSnapAtFarEdge) X(m_lastSlopeSnapAtNearEdge) \
    X(m_rotationSpeed) X(m_rotateSpeed) X(m_isRotating) X(m_isBallRotating) X(m_ballSpinning) \
    X(m_ballRollSpeed) X(m_reverseSync) X(m_reverseSyncStep) X(m_reverseCooldown) X(m_maybeReverseSpeed) \
    X(m_wasTeleported) X(m_fixGravityBug) X(m_decelerationRamp) X(m_decreaseBoostSlide) X(m_diagonalYStep) \
    X(m_stateOnGround) X(m_stateBoostX) X(m_stateBoostY) X(m_stateNoWallPush) X(m_stateScale) \
    X(m_stateNoAutoJump) X(m_stateDartSlide) X(m_stateHitHead) X(m_stateFlipGravity) \
    X(m_stateForce) X(m_stateForceVector) X(m_affectedByForces) X(m_touchedForceIds) \
    X(m_platformerXVelocity) X(m_platformXMove) X(m_hasPlatformMomentum) X(m_platformMomentum) \
    X(m_platformRideTime) X(m_holdingLeft) X(m_holdingRight) X(m_leftPressedFirst) X(m_isOnIce) X(m_isMoving) \
    X(m_disablePlayerSqueeze) X(m_enable22Changes) X(m_enableImpulseFix) X(m_gv0123)

struct Ghost::Moment {
    CCPoint position;
    float rotation;
    std::vector<CCObject*> touchingRings;
    // How many orbs, pads and portals the real player had used by then
    size_t uses;
    #define DECLARE(field) decltype(PlayerObject::field) field;
    MOVEMENT_FIELDS(DECLARE)
    #undef DECLARE
};

namespace {
    // The order in which the real player used things, to know what was still unused at a saved moment
    std::unordered_map<GameObject*, size_t> s_uses;
    size_t s_useCount = 0;

    // The step sizes the game last used for the real player
    struct StepSizes {
        float update = 0.f;
        float collide = 0.f;
        float rotate = 0.f;

        // Settles on the full step even if another mod sometimes splits steps up
        static void note(float& size, float dt) { size = std::max(dt, size * 0.9f); }
    } s_steps;

    // To or from a player, or a saved moment
    void copyMovement(auto* to, auto const* from) {
        #define COPY(field) to->field = from->field;
        MOVEMENT_FIELDS(COPY)
        #undef COPY
    }

    // Switching these swaps sprites and hitboxes, so the game's own functions have to do it
    bool sameForm(auto const* a, auto const* b) {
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
Ghost& Ghost::rewinder() { static Ghost ghost; return ghost; }

void Ghost::forgetAll() {
    for (auto* ghost : { &base(), &probe(), &checker(), &rewinder() }) *ghost = Ghost();
    s_steps = {};
    s_uses.clear();
    s_useCount = 0;
}

bool Ghost::canPredict() {
    return s_steps.update > 0.f && s_steps.collide > 0.f && s_steps.rotate > 0.f;
}

bool Ghost::canPredict(PlayLayer* layer) {
    auto const p = layer->m_player1;
    return p && canPredict() && !p->m_isDead && !p->m_isLocked && !p->m_isDashing && !p->m_controlsDisabled
        && !layer->m_isPlatformer && !layer->m_gameState.m_isDualMode && !layer->m_hasCompletedLevel
        && !layer->m_levelEndAnimationStarted && !layer->m_isPaused;
}

void Ghost::noteUse(GameObject* object) { s_uses[object] = s_useCount++; }

bool Ghost::isUsed(EnhancedGameObject* object, bool byOriginal) const {
    if (m_used.contains(object)) return true;
    if (!byOriginal) return false;
    auto const it = s_uses.find(object);
    return it == s_uses.end() || it->second < m_uses;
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

bool Ghost::prepare(PlayLayer* layer) {
    if (m_layer == layer && m_player) return true;
    *this = Ghost();
    return this->create(layer);
}

void Ghost::begin(PlayerObject* real, size_t uses) {
    for (auto log : { m_player->m_collisionLogTop, m_player->m_collisionLogBottom, m_player->m_collisionLogLeft, m_player->m_collisionLogRight }) {
        log->removeAllObjects();
    }
    m_player->m_isObjectRectDirty = true;
    m_player->m_isOrientedBoxDirty = true;
    m_real = real;
    m_state = State::Alive;
    m_groundTicks = 0;
    m_used.clear();
    m_uses = uses;
}

bool Ghost::copyFrom(PlayLayer* layer, PlayerObject* real) {
    if (!layer || !real || !this->prepare(layer)) return false;

    Moving const moving(this);
    if (!sameForm(m_player, real)) {
        m_player->copyAttributes(real);
        this->hide();
    }
    m_player->setPosition(real->getPosition());
    m_player->setRotation(real->getRotation());
    copyMovement(m_player, real);
    m_player->m_touchingRings->removeAllObjects();
    m_player->m_touchingRings->addObjectsFromArray(real->m_touchingRings);
    this->begin(real, std::numeric_limits<size_t>::max());
    return true;
}

std::shared_ptr<Ghost::Moment const> Ghost::save(PlayerObject* real) {
    auto moment = std::make_shared<Moment>();
    moment->position = real->getPosition();
    moment->rotation = real->getRotation();
    copyMovement(moment.get(), real);
    for (auto ring : CCArrayExt<CCObject*>(real->m_touchingRings)) moment->touchingRings.push_back(ring);
    moment->uses = s_useCount;
    return moment;
}

bool Ghost::rewindTo(PlayLayer* layer, PlayerObject* real, Moment const& moment) {
    if (!layer || !real || !this->prepare(layer)) return false;

    Moving const moving(this);
    if (!sameForm(m_player, &moment)) {
        // Only the game can change forms, and it needs a player that already has the right one
        if (!sameForm(real, &moment)) return false;
        m_player->copyAttributes(real);
        this->hide();
    }
    m_player->setPosition(moment.position);
    m_player->setRotation(moment.rotation);
    copyMovement(m_player, &moment);
    m_player->m_touchingRings->removeAllObjects();
    for (auto ring : moment.touchingRings) m_player->m_touchingRings->addObject(ring);
    this->begin(real, moment.uses);
    return true;
}

void Ghost::copyFrom(Ghost& other) {
    if (!this->copyFrom(other.m_layer, other.m_player)) return;
    m_real = other.m_real;
    m_state = other.m_state;
    m_used = other.m_used;
    m_uses = other.m_uses;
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
        if (!ghost) {
            bool const can = GJBaseGameLayer::canBeActivatedByPlayer(player, object);
            if (can && player == m_player1) Ghost::noteUse(object);
            return can;
        }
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
        if (auto const layer = PlayLayer::get(); layer && layer->m_player1 == player) Ghost::noteUse(this);
    }

    bool hasBeenActivatedByPlayer(PlayerObject* player) {
        auto ghost = Ghost::current();
        if (!ghost) return EnhancedGameObject::hasBeenActivatedByPlayer(player);
        return ghost->isUsed(this, EnhancedGameObject::hasBeenActivatedByPlayer(ghost->original()));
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
