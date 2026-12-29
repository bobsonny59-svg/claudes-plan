// Checks WindowSearch with a tiny made-up game. Everything here runs while compiling, so if this
// file compiles, every check passed. PART picks one of the slow checks, so they can run side by side.

#include "WindowSearch.hpp"

#include <vector>

namespace {
    using Input = WindowSearch::Input;
    using Inputs = std::vector<Input>;

    // The runner moves one place each step, and jumps while the button is held on the ground. When
    // flying it goes up while the button is held, and down when it isn't.
    struct World {
        struct Gate { int x, low, high; };

        std::vector<int> spikes;
        std::vector<Gate> gates;
        bool flying = false;
        int portal = -1;      // what comes after this can't be predicted
        bool strange = false; // plays differently the second time
    };

    struct Runner {
        static constexpr int JUMP = 20; // steps in the air

        World const* world;
        std::vector<int> const* heights; // where the real player was
        int from;
        int x = 0, air = 0, ground = 0, fly = 0;
        bool held = false, isDead = false, isLost = false;

        constexpr bool rewind() {
            x = from;
            air = ground = 0;
            fly = heights ? (*heights)[from] : 0;
            held = isDead = isLost = false;
            return true;
        }
        constexpr int height() const { return world->flying ? fly : air ? 1 + std::min(air - 1, JUMP - air) : 0; }
        constexpr void press(bool down) { held = down; }
        constexpr void step() {
            x++;
            if (world->flying) fly += held ? 1 : -1;
            else if (air == 0 && held) air = 1;
            else if (air > 0 && ++air > JUMP) air = 0;
            ground = air ? 0 : ground + 1;
            for (int const spike : world->spikes) if (x == spike && this->height() < 5) isDead = true;
            for (auto const& gate : world->gates) {
                if (x == gate.x && (this->height() < gate.low || this->height() > gate.high)) isDead = true;
            }
            if (x == world->portal) isLost = true;
        }
        constexpr bool dead() const { return isDead; }
        constexpr bool lost() const { return isLost; }
        constexpr bool landed() const { return !world->flying && ground >= 3; }
        constexpr bool matches(int tick) const { return !world->strange && (*heights)[tick] == this->height(); }
    };

    // Plays for real from the start. False if that kills you.
    constexpr bool play(World const& world, Inputs const& inputs, int length, std::vector<int>* heights = nullptr) {
        Runner runner { &world, nullptr, 0 };
        size_t next = 0;
        for (int tick = 0; tick < length; tick++) {
            if (heights) heights->push_back(runner.height());
            while (next < inputs.size() && inputs[next].tick <= tick) runner.press(inputs[next++].down);
            runner.step();
            if (runner.dead()) return false;
        }
        if (heights) heights->push_back(runner.height());
        return true;
    }

    // `from` has to be a moment with the button up, and on the ground unless flying. 0 means it
    // couldn't be found out, and -1 that something is wrong with the check itself.
    constexpr int window(World const& world, Inputs const& inputs, size_t input, int from, int end) {
        std::vector<int> heights;
        if (!play(world, inputs, end, &heights)) return -1;
        size_t first = 0;
        while (first < inputs.size() && inputs[first].tick < from) first++;
        Runner runner { &world, &heights, from };
        WindowSearch search(input, from, first, end);
        for (int i = 0; i < 100; i++) if (search.work(runner, inputs)) return search.steps().value_or(0);
        return -1;
    }

    // The slow and simple way: move it, play the whole level again, and count
    template <class Change>
    constexpr int slowWindow(World const& world, int at, int end, Change change) {
        int size = 1;
        for (int t = at - 1; t > 0 && play(world, change(t), end); t--) size++;
        for (int t = at + 1; t < end && play(world, change(t), end); t++) size++;
        return std::min(size, WindowSearch::LIMIT);
    }
    constexpr int slowTap(World const& world, int at, int hold, int end) {
        return slowWindow(world, at, end, [=](int t) { return Inputs { { t, true }, { t + hold, false } }; });
    }

    // Every width of obstacle, with every tap that gets over it
    constexpr bool jumpsAgree(int firstWidth, int lastWidth, int& perfect) {
        for (int width = firstWidth; width <= lastWidth; width++) {
            World world;
            for (int i = 0; i <= width; i++) world.spikes.push_back(60 + i);
            for (int hold : { 2, 7 }) for (int at = 36; at < 60; at++) {
                Inputs const tap { { at, true }, { at + hold, false } };
                if (!play(world, tap, 90)) continue;
                int const expected = slowTap(world, at, hold, 90);
                if (window(world, tap, 0, 10, 90) != expected) return false;
                perfect += expected == 1;
            }
        }
        return true;
    }
}

#if !defined(PART) || PART == 1
static_assert([] { int perfect = 0; return jumpsAgree(0, 5, perfect) && perfect == 0; }());
#endif
#if !defined(PART) || PART == 2
// The widest one that can be cleared needs a perfect click, and the one after that is impossible
static_assert([] { int perfect = 0; return jumpsAgree(6, 13, perfect) && perfect == 2; }());
#endif

#if !defined(PART) || PART == 3
// Nothing in the way
static_assert(window({}, { { 40, true }, { 44, false } }, 0, 10, 100) == WindowSearch::LIMIT);

// Two jumps in a row are as hard as each of them alone
static_assert([] {
    World const one { { 60, 61, 62, 63, 64 } };
    World const two { { 60, 61, 62, 63, 64, 100, 101, 102, 103, 104 } };
    Inputs const jumps { { 51, true }, { 54, false }, { 91, true }, { 94, false } };
    int const alone = slowTap(one, 51, 3, 90);
    return alone == 8 && window(two, jumps, 0, 20, 130) == alone && window(two, jumps, 2, 75, 130) == alone;
}());

// The second click comes right after landing, so with a later first jump it would come too early.
// That doesn't make the first one harder, because the second could be later as well.
static_assert([] {
    World const world { { 60, 61, 62 } };
    Inputs const jumps { { 50, true }, { 53, false }, { 71, true }, { 74, false } };
    return window(world, jumps, 0, 20, 120) == slowTap(world, 50, 3, 70);
}());

// The other clicks are too close to find an edge, so there is no answer instead of a wrong one
static_assert([] {
    Inputs const spam { { 30, true }, { 32, false }, { 34, true }, { 36, false }, { 38, true }, { 40, false } };
    return window({}, spam, 2, 5, 120) == 0;
}());

// Reaching something unpredictable is fine after the click, but not before it
static_assert(window({ .spikes = { 60 }, .portal = 75 }, { { 52, true }, { 54, false } }, 0, 10, 120) == slowTap({ { 60 } }, 52, 2, 75));
static_assert(window({ .portal = 45 }, { { 50, true }, { 52, false } }, 0, 20, 120) == 0);

// Playing it again has to go the way it really went
static_assert(window({ .spikes = { 60 }, .strange = true }, { { 52, true }, { 54, false } }, 0, 10, 120) == 0);

// Flying through a gap, where both clicking and letting go have to be timed. How long you hold decides
// how high you end up, so letting go has an edge on both sides.
static_assert([] {
    Inputs const inputs { { 40, true }, { 70, false } };
    std::vector<int> heights;
    play({ .flying = true }, inputs, 100, &heights);
    int const height = heights[80];
    World const gap { .gates = { { 80, height - 4, height + 2 } }, .flying = true };
    int const expected = slowWindow(gap, 70, 100, [](int t) { return Inputs { { 40, true }, { t, false } }; });
    return expected == 4 && window(gap, inputs, 1, 20, 100) == expected;
}());
// Moving the whole tap changes the height only while it lasts
static_assert([] {
    Inputs const inputs { { 50, true }, { 60, false } };
    std::vector<int> heights;
    play({ .flying = true }, inputs, 100, &heights);
    World const gap { .gates = { { 55, heights[55] - 6, heights[55] + 2 }, { 90, heights[90], heights[90] } }, .flying = true };
    int const expected = slowTap(gap, 50, 10, 100);
    return expected == 5 && window(gap, inputs, 0, 20, 100) == expected;
}());

static_assert(WindowSearch::frames(1, 240) == 1 && WindowSearch::frames(24, 240) == 24);
static_assert(WindowSearch::frames(1, 60) == 1 && WindowSearch::frames(4, 60) == 1 && WindowSearch::frames(8, 60) == 2);
static_assert(WindowSearch::frames(5, 144) == 3 && WindowSearch::frames(24, 60) == 6);
#endif

int main() {}
