#pragma once

#include "Ghost.hpp"
#include "WindowSearch.hpp"

#include <Geode/Geode.hpp>
#include <deque>
#include <memory>
#include <optional>
#include <vector>

// Works out how exact each of your clicks had to be. A moment after a click, a ghost plays it again a
// little earlier and a little later, to see how many of those would have worked as well.
class FrameWindow {
public:
    static FrameWindow& get();

    // Called at the start of every physics step, and at the end of its input phase
    void beginStep(PlayLayer* layer);
    void endInputs() { if (m_running) m_tick++; }
    // Called for every jump input that reaches the game
    void delivered(PlayerObject* player, bool down);
    // Works on the clicks that are waiting, for a small part of a frame
    void think(PlayLayer* layer);
    // The attempt starts again, or continues from a checkpoint at this frame
    void onReset(unsigned frame, bool continuesRun);
    void clear();

    // In steps, where WindowSearch::LIMIT means that or more. Empty before the first one.
    std::optional<int> last() const { return m_last; }
    // How many clicks of this attempt had a window of this many frames
    int count(int frames, int fps) const;

private:
    struct Saved {
        int tick;
        size_t inputs; // how many inputs there had been
        std::shared_ptr<Ghost::Moment const> moment;
    };
    struct Job {
        WindowSearch search;
        Saved from;
        unsigned frame;
    };
    struct Result {
        unsigned frame;
        int steps;
    };

    void forgetHistory();

    bool m_running = false;
    int m_tick = 0;
    unsigned m_frame = 0;
    std::vector<WindowSearch::Input> m_inputs;
    // Where the player was at the start of each step
    std::vector<cocos2d::CCPoint> m_path;
    std::deque<Saved> m_saved;
    std::deque<Job> m_jobs;
    std::vector<Result> m_results;
    std::optional<int> m_last;
};
