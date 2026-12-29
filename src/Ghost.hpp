#pragma once

#include <Geode/Geode.hpp>
#include <memory>
#include <unordered_set>
#include <vector>

// A hidden copy of the player that runs the game's own physics ahead of time, to
// answer "what would happen if I clicked now?". Nothing a ghost does may change the
// real level: the hooks in Ghost.cpp swallow every side effect while one is moving.
class Ghost {
public:
    enum class State {
        Alive,
        Dead,
        // Touched something that can't be predicted, such as a portal to another mode
        Unknown,
    };

    // The ghost that is moving right now, or null during normal gameplay
    static Ghost* current() { return s_current; }
    // Drops all ghosts. The level owns the hidden players and frees them itself.
    static void forgetAll();
    // True once the game's step size has been seen, which the ghosts need
    static bool canPredict();
    // True if what player 1 is doing right now can be predicted too
    static bool canPredict(PlayLayer* layer);
    static bool isFlying(PlayerObject* p) { return p->m_isShip || p->m_isBird || p->m_isDart || p->m_isSwing; }

    static Ghost& base();
    static Ghost& probe();
    static Ghost& checker();
    static Ghost& rewinder();

    // Creates the hidden player the first time. False if that isn't possible.
    bool copyFrom(PlayLayer* layer, PlayerObject* real);
    void copyFrom(Ghost& other);

    // Remembers how the player is moving right now, so that a ghost can go back to it later. The
    // level itself doesn't go back, except for the orbs, pads and portals used since then.
    struct Moment;
    static std::shared_ptr<Moment const> save(PlayerObject* real);
    bool rewindTo(PlayLayer* layer, PlayerObject* real, Moment const& moment);

    void press(bool down);
    void step();

    PlayerObject* player() const { return m_player; }
    State state() const { return m_state; }
    // How many steps in a row it has been standing on something
    int groundTicks() const { return m_groundTicks; }

    // Used by the hooks
    void die() { if (m_state == State::Alive) m_state = State::Dead; }
    void giveUp() { if (m_state == State::Alive) m_state = State::Unknown; }
    void use(GameObject* object) { m_used.insert(object); }
    // Whether an orb, pad or portal is used up, if the real player has or hasn't used it by now
    bool isUsed(EnhancedGameObject* object, bool byOriginal) const;
    static void noteUse(GameObject* object);
    PlayerObject* original() const { return m_real; }

private:
    struct Moving;
    static inline Ghost* s_current = nullptr;

    bool create(PlayLayer* layer);
    // Creates the hidden player if it isn't there yet
    bool prepare(PlayLayer* layer);
    void begin(PlayerObject* real, size_t uses);
    void hide();

    PlayLayer* m_layer = nullptr;
    PlayerObject* m_player = nullptr;
    PlayerObject* m_real = nullptr;
    State m_state = State::Unknown;
    int m_groundTicks = 0;
    // Orbs, pads and portals this ghost has already used
    std::unordered_set<GameObject*> m_used;
    // What the real player used after this many others hasn't happened yet for this ghost
    size_t m_uses = 0;
};
