#pragma once

#include <Geode/Geode.hpp>
#include <unordered_set>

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

    static Ghost& base();
    static Ghost& probe();
    static Ghost& checker();

    // Creates the hidden player the first time. False if that isn't possible.
    bool copyFrom(PlayLayer* layer, PlayerObject* real);
    void copyFrom(Ghost& other);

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
    bool hasUsed(GameObject* object) const { return m_used.contains(object); }
    PlayerObject* original() const { return m_real; }

private:
    struct Moving;
    static inline Ghost* s_current = nullptr;

    bool create(PlayLayer* layer);
    void hide();

    PlayLayer* m_layer = nullptr;
    PlayerObject* m_player = nullptr;
    PlayerObject* m_real = nullptr;
    State m_state = State::Unknown;
    int m_groundTicks = 0;
    // Orbs, pads and portals this ghost has already used
    std::unordered_set<GameObject*> m_used;
};
