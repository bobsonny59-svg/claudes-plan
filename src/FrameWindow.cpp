#include "FrameWindow.hpp"
#include "Config.hpp"

#include <Geode/modify/PlayLayer.hpp>
#include <chrono>

using namespace geode::prelude;

namespace {
    // The most time this may take each frame. A frame at 144 FPS is 7 ms.
    constexpr auto BUDGET = std::chrono::microseconds(1200);
    // How often the player's movement is saved, in steps
    constexpr int SAVE_EVERY = 12;
    // More than this many clicks waiting means the PC can't keep up, so some are left out
    constexpr size_t MOST_JOBS = 32;
    // How far a ghost may be from where the player really was. One step forward is about 1.3.
    constexpr float TOLERANCE = 0.75f;
    // This many steps on the ground counts as landed
    constexpr int SAFE_LANDING = 3;

    // How long a click has to go well before it counts as a good one, in steps. A jump takes about
    // 100. When flying, a small difference grows into a big one if you look much further.
    int horizonFor(PlayerObject* p) { return Ghost::isFlying(p) ? 72 : 130; }

    bool releaseMatters(PlayerObject* p) { return p->m_isShip || p->m_isDart || p->m_isRobot; }

    // The player that WindowSearch plays with
    struct Rewound {
        PlayLayer* layer;
        Ghost::Moment const& moment;
        std::vector<CCPoint> const& path;
        Ghost& ghost = Ghost::rewinder();

        bool rewind() { return ghost.rewindTo(layer, layer->m_player1, moment); }
        void press(bool down) { ghost.press(down); }
        void step() { ghost.step(); }
        bool dead() const { return ghost.state() == Ghost::State::Dead; }
        bool lost() const { return ghost.state() == Ghost::State::Unknown; }
        bool landed() const { return !Ghost::isFlying(ghost.player()) && ghost.groundTicks() >= SAFE_LANDING; }
        bool matches(int tick) const {
            return tick < static_cast<int>(path.size()) && ccpDistance(ghost.player()->getPosition(), path[tick]) < TOLERANCE;
        }
    };
}

FrameWindow& FrameWindow::get() {
    static FrameWindow instance;
    return instance;
}

void FrameWindow::forgetHistory() {
    m_tick = 0;
    m_inputs.clear();
    m_path.clear();
    m_saved.clear();
    m_jobs.clear();
}

void FrameWindow::clear() { *this = FrameWindow(); }

void FrameWindow::onReset(unsigned frame, bool continuesRun) {
    this->forgetHistory();
    // Going back to a checkpoint also takes back what happened after it
    std::erase_if(m_results, [&](Result const& result) { return !continuesRun || result.frame >= frame; });
    if (m_results.empty()) m_last.reset();
    else m_last = m_results.back().steps;
}

void FrameWindow::beginStep(PlayLayer* layer) {
    auto const& cfg = Config::get();
    bool const wanted = (cfg.hudWindow || cfg.hudWindowCount) && !layer->m_isPlatformer;
    if (!wanted) {
        if (m_running) this->clear();
        return;
    }
    m_running = true;
    m_frame = layer->m_gameState.m_currentProgress;

    auto const player = layer->m_player1;
    bool const finished = layer->m_hasCompletedLevel || layer->m_levelEndAnimationStarted;
    if (!player || player->m_isDead || finished) {
        // Nothing useful happens from here on. The last clicks before finishing still count, but the
        // ones right before dying may be what went wrong.
        int const lastTick = static_cast<int>(m_path.size()) - 1;
        if (finished) for (auto& job : m_jobs) job.search.endBy(lastTick);
        else std::erase_if(m_jobs, [&](Job const& job) { return job.search.end() > lastTick; });
        m_saved.clear();
        return;
    }

    // One entry for each tick, also if something else was going on for a while
    m_path.resize(m_tick, player->getPosition());
    m_path.push_back(player->getPosition());

    if (!Ghost::canPredict(layer) || cfg.jumpHack) return m_saved.clear();
    if (!m_saved.empty() && m_tick - m_saved.back().tick < SAVE_EVERY) return;
    // Makes the hidden player before it is needed, and keeps it in the right form
    if (m_jobs.empty()) Ghost::rewinder().copyFrom(layer, player);
    m_saved.push_back({ m_tick, m_inputs.size(), Ghost::save(player) });
    while (m_saved.size() > 1 && m_saved[1].tick <= m_tick - WindowSearch::LIMIT) m_saved.pop_front();
}

void FrameWindow::delivered(PlayerObject* player, bool down) {
    if (!m_running) return;
    size_t const input = m_inputs.size();
    m_inputs.push_back({ m_tick, down });

    if (m_saved.empty() || m_jobs.size() >= MOST_JOBS) return;
    if (!down && (!Config::get().windowReleases || !releaseMatters(player))) return;
    // The oldest one is far enough back to try every earlier moment
    auto const& from = m_saved.front();
    m_jobs.push_back({ WindowSearch(input, from.tick, from.inputs, m_tick + horizonFor(player)), from, m_frame });
}

void FrameWindow::think(PlayLayer* layer) {
    auto const until = std::chrono::steady_clock::now() + BUDGET;
    while (!m_jobs.empty() && m_jobs.front().search.end() < static_cast<int>(m_path.size())) {
        auto& job = m_jobs.front();
        Rewound player { layer, *job.from.moment, m_path };
        if (job.search.work(player, m_inputs)) {
            if (auto const steps = job.search.steps()) {
                m_results.push_back({ job.frame, *steps });
                m_last = steps;
            }
            m_jobs.pop_front();
        }
        if (std::chrono::steady_clock::now() > until) return;
    }
}

int FrameWindow::count(int frames, int fps) const {
    return static_cast<int>(std::ranges::count_if(m_results, [&](Result const& result) {
        return result.steps < WindowSearch::LIMIT && WindowSearch::frames(result.steps, fps) == frames;
    }));
}

class $modify(PlayLayer) {
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        FrameWindow::get().think(this);
    }
};
