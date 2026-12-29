// The text labels shown while playing.

#include "Buffer.hpp"
#include "Config.hpp"
#include "FrameWindow.hpp"
#include "Replay.hpp"
#include "Session.hpp"

#include <Geode/modify/PlayLayer.hpp>
#include <ctime>

using namespace geode::prelude;

class $modify(PlayLayer) {
    struct Fields {
        CCNode* hud = nullptr;
        std::vector<CCLabelBMFont*> labels;
        Session::Clock::time_point fpsStart = Session::Clock::now();
        int frames = 0;
        int fps = 0;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        auto hud = CCNode::create();
        hud->setID("hud"_spr);
        if (m_uiLayer) m_uiLayer->addChild(hud, 100);
        else this->addChild(hud, 1001);
        m_fields->hud = hud;
        return true;
    }

    std::vector<std::pair<std::string, ccColor3B>> hudLines() {
        auto& cfg = Config::get();
        auto& session = Session::get();
        auto const now = Session::Clock::now();
        ccColor3B const white { 255, 255, 255 };
        std::vector<std::pair<std::string, ccColor3B>> lines;

        auto const& replay = Replay::get();
        if (replay.isRecording()) lines.emplace_back("Recording", ccColor3B { 255, 90, 90 });
        if (replay.isPlaying()) lines.emplace_back("Playing replay", ccColor3B { 120, 200, 255 });

        if (cfg.hudCheat && session.tainted) lines.emplace_back("Cheats on - not saving", ccColor3B { 255, 170, 60 });
        if (cfg.hudFps) lines.emplace_back(fmt::format("{} FPS", m_fields->fps), white);
        if (cfg.hudCps) {
            while (!session.clicks.empty() && now - session.clicks.front() > std::chrono::seconds(1)) {
                session.clicks.pop_front();
            }
            lines.emplace_back(fmt::format("{} CPS ({} total)", session.clicks.size(), session.totalClicks), white);
        }
        if (cfg.hudPercent && !m_isPlatformer) lines.emplace_back(fmt::format("{:.2f}%", this->getCurrentPercent()), white);
        if (cfg.hudAttempt) lines.emplace_back(fmt::format("Attempt {}", m_attempts), white);
        if (cfg.hudNoclip && cfg.noclip) {
            lines.emplace_back(
                fmt::format("Accuracy {:.2f}% ({} deaths)", session.accuracy(), session.deaths),
                session.hitLastTick ? ccColor3B { 255, 80, 80 } : white
            );
        }
        if (cfg.hudBuffer && cfg.buffer) lines.emplace_back(fmt::format("Buffer {:.0f} ({} moved)", cfg.bufferSize, Buffer::get().moved()), white);
        if (cfg.hudWindow && !m_isPlatformer) {
            auto const steps = FrameWindow::get().last();
            int const frames = steps ? WindowSearch::frames(*steps, cfg.windowFps) : 0;
            if (!steps) lines.emplace_back("Window -", white);
            else if (*steps >= WindowSearch::LIMIT) lines.emplace_back(fmt::format("Window {}+ frames", frames), white);
            else {
                lines.emplace_back(
                    fmt::format("Window {} {} ({:.0f} ms)", frames, frames == 1 ? "frame" : "frames", *steps / 0.24f),
                    frames == 1 ? ccColor3B { 255, 90, 90 } : frames <= 3 ? ccColor3B { 255, 170, 60 } : white
                );
            }
        }
        if (cfg.hudWindowCount && !m_isPlatformer) {
            auto const& windows = FrameWindow::get();
            int const fps = cfg.windowFps;
            lines.emplace_back(
                fmt::format("1f: {}  2f: {}  3f: {}  4f: {}", windows.count(1, fps), windows.count(2, fps), windows.count(3, fps), windows.count(4, fps)), white
            );
        }
        if (cfg.hudBest && !m_isPlatformer) lines.emplace_back(fmt::format("Best {:.2f}%", session.best), white);
        if (cfg.hudDeath && session.lastDeath >= 0.f) lines.emplace_back(fmt::format("Died at {:.2f}%", session.lastDeath), white);
        if (cfg.hudTime) {
            auto const s = std::chrono::duration_cast<std::chrono::seconds>(now - session.opened).count();
            lines.emplace_back(fmt::format("Session {:02}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60), white);
        }
        if (cfg.hudClock) {
            auto const t = std::time(nullptr);
            std::tm local {};
            localtime_s(&local, &t);
            lines.emplace_back(fmt::format("{:02}:{:02}", local.tm_hour, local.tm_min), white);
        }
        if (cfg.hudLevel && m_level) {
            int const id = m_level->m_levelID.value();
            lines.emplace_back(id > 0 ? fmt::format("{} ({})", m_level->m_levelName, id) : std::string(m_level->m_levelName), white);
        }
        if (cfg.hudPosition && m_player1) {
            lines.emplace_back(fmt::format("X {:.2f}  Y {:.2f}  Speed {:.2f}", m_player1->getPositionX(), m_player1->getPositionY(), m_player1->m_yVelocity), white);
        }
        if (cfg.hudFrame) lines.emplace_back(fmt::format("Step {}", m_gameState.m_currentProgress), white);
        if (cfg.hudText && !cfg.hudMessage.empty()) lines.emplace_back(cfg.hudMessage, white);
        return lines;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto fields = m_fields.self();
        if (!fields->hud) return;

        // Real time, so speedhack doesn't change the reading
        fields->frames++;
        auto const now = Session::Clock::now();
        if (auto const elapsed = std::chrono::duration<float>(now - fields->fpsStart).count(); elapsed >= 0.5f) {
            fields->fps = static_cast<int>(std::lround(fields->frames / elapsed));
            fields->frames = 0;
            fields->fpsStart = now;
        }

        auto& cfg = Config::get();
        auto const lines = this->hudLines();
        while (fields->labels.size() < lines.size()) {
            auto label = CCLabelBMFont::create("", "bigFont.fnt");
            fields->hud->addChild(label);
            fields->labels.push_back(label);
        }

        auto const win = CCDirector::get()->getWinSize();
        bool const right = cfg.hudCorner % 2 == 1;
        bool const bottom = cfg.hudCorner >= 2;
        float const step = 34.f * cfg.hudScale;
        float y = bottom ? 4.f + step * (lines.empty() ? 0 : lines.size() - 1) : win.height - 4.f;

        for (size_t i = 0; i < fields->labels.size(); i++) {
            auto label = fields->labels[i];
            bool const used = i < lines.size();
            label->setVisible(used);
            if (!used) continue;

            if (lines[i].first != label->getString()) label->setString(lines[i].first.c_str());
            label->setColor(lines[i].second);
            label->setOpacity(static_cast<GLubyte>(cfg.hudOpacity));
            label->setScale(cfg.hudScale);
            label->setAnchorPoint({ right ? 1.f : 0.f, bottom ? 0.f : 1.f });
            label->setPosition({ right ? win.width - 5.f : 5.f, y });
            y -= step;
        }
    }
};
