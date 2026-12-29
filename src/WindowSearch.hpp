#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>

// Finds out how much room a click had: on how many steps in a row the same click would have worked.
// It plays the moment again with the click earlier and later, while every other input stays the same.
//
// Knows nothing about the game, so tools/windowtest can check it with a made-up one.
class WindowSearch {
public:
    // A window this big is easy, so it doesn't matter how big it is exactly
    static constexpr int LIMIT = 24;
    static constexpr int STEPS_PER_SECOND = 240;

    struct Input {
        int tick;
        bool down;
    };

    // `input` is the click or release to look at. Playing again starts at tick `from`, where the next
    // input is number `fromInput`, and stops at tick `end`.
    constexpr WindowSearch(size_t input, int from, size_t fromInput, int end)
        : m_input(input), m_from(from), m_fromInput(fromInput), m_end(end) {}

    // Tries one more moment, and returns true once there is nothing left to try. The player needs:
    //   bool rewind()           go back to tick `from`, or false if that isn't possible
    //   void press(bool down)
    //   void step()
    //   bool dead(), lost()     lost means that what happens next can't be predicted
    //   bool landed()           stands safely on the ground, and can do so for as long as it likes
    //   bool matches(int tick)  is where the real player was at the start of this tick
    template <class Player>
    constexpr bool work(Player& player, std::span<Input const> inputs) {
        if (m_stage == Stage::Done) return true;
        if (m_stage == Stage::Check) {
            // If playing it again without changes goes differently, the rest can't be trusted either
            bool const right = this->attempt(player, inputs, 0) == Try::Works;
            m_stage = right ? Stage::Earlier : Stage::Done;
            return !right;
        }

        bool const earlier = m_stage == Stage::Earlier;
        int& room = earlier ? m_earlier : m_later;
        int const shift = earlier ? -(room + 1) : room + 1;
        auto const result = this->possible(inputs, shift) ? this->attempt(player, inputs, shift) : Try::CantTell;
        if (result == Try::Works) {
            room++;
            if (m_earlier + m_later + 1 < LIMIT) return false;
            m_steps = LIMIT;
            m_stage = Stage::Done;
            return true;
        }
        if (result == Try::CantTell) m_open = true;
        if (earlier) {
            m_stage = Stage::Later;
            return false;
        }
        // Only a window with an edge on both sides has a size
        if (!m_open) m_steps = m_earlier + m_later + 1;
        m_stage = Stage::Done;
        return true;
    }

    // The size of the window, where LIMIT means that or more. Empty if it couldn't be found out.
    constexpr std::optional<int> steps() const { return m_steps; }

    constexpr int end() const { return m_end; }
    constexpr void endBy(int tick) { m_end = std::min(m_end, tick); }

    // How many frames that is at a certain frame rate
    static constexpr int frames(int steps, int fps) {
        return std::max(1, (steps * fps + STEPS_PER_SECOND / 2) / STEPS_PER_SECOND);
    }

private:
    enum class Stage { Check, Earlier, Later, Done };
    enum class Try { Works, Fails, CantTell };

    // A click takes its release along, so a tap stays a tap
    constexpr bool moves(std::span<Input const> inputs, size_t i) const {
        return i == m_input || (i == m_input + 1 && i < inputs.size() && inputs[m_input].down && !inputs[i].down);
    }

    // Inputs can't swap places
    constexpr bool possible(std::span<Input const> inputs, int shift) const {
        int const moment = inputs[m_input].tick + shift;
        if (moment < m_from || moment >= m_end) return false;
        if (m_input > 0 && moment <= inputs[m_input - 1].tick) return false;
        size_t const last = this->moves(inputs, m_input + 1) ? m_input + 1 : m_input;
        int const lastMoment = inputs[last].tick + shift;
        return last + 1 >= inputs.size() || lastMoment >= m_end || lastMoment < inputs[last + 1].tick;
    }

    template <class Player>
    constexpr Try attempt(Player& player, std::span<Input const> inputs, int shift) const {
        if (!player.rewind()) return Try::CantTell;
        int const moment = inputs[m_input].tick + shift;
        bool clickedAgain = false;
        size_t next = m_fromInput;
        for (int tick = m_from; tick < m_end; tick++) {
            for (; next < inputs.size() && inputs[next].tick + (this->moves(inputs, next) ? shift : 0) <= tick; next++) {
                player.press(inputs[next].down);
                if (next > m_input && inputs[next].down) clickedAgain = true;
            }
            player.step();
            if (player.dead()) return Try::Fails;
            if (player.lost()) {
                bool const fine = tick >= moment && (shift != 0 || player.matches(tick + 1));
                return fine ? Try::Works : Try::CantTell;
            }
            // Your later clicks were timed for where you really were. Once this one has landed after
            // such a click, the next one could be timed differently as well.
            if (shift != 0 && clickedAgain && player.landed()) return Try::Works;
        }
        return shift != 0 || player.matches(m_end) ? Try::Works : Try::CantTell;
    }

    size_t m_input;
    int m_from;
    size_t m_fromInput;
    int m_end;

    Stage m_stage = Stage::Check;
    int m_earlier = 0;
    int m_later = 0;
    bool m_open = false;
    std::optional<int> m_steps;
};
