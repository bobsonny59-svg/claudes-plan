#include "Replay.hpp"
#include "Config.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

Replay& Replay::get() {
    static Replay instance;
    return instance;
}

void Replay::setMode(Mode mode) {
    if (mode == Mode::Record) m_inputs.clear();
    m_mode = mode;
    m_next = 0;
}

void Replay::clear() {
    m_inputs.clear();
    m_next = 0;
    m_mode = Mode::Off;
}

asp::fs::Path Replay::folder() {
    return Mod::get()->getSaveDir() / "replays";
}

std::string Replay::cleanName(std::string_view name) {
    std::string out;
    for (char const c : name) {
        bool const ok = std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '_';
        if (ok) out += c;
    }
    auto const first = out.find_first_not_of(' ');
    if (first == std::string::npos) return "";
    return out.substr(first, out.find_last_not_of(' ') - first + 1);
}

Result<> Replay::save(std::string const& rawName) const {
    auto const name = cleanName(rawName);
    if (name.empty()) return Err("Enter a name first");
    if (m_inputs.empty()) return Err("There is nothing recorded yet");

    auto inputs = matjson::Value::array();
    for (auto const& in : m_inputs) {
        auto entry = matjson::Value::array();
        entry.push(static_cast<int64_t>(in.frame));
        entry.push(in.button);
        entry.push(in.down);
        entry.push(in.player1);
        inputs.push(std::move(entry));
    }
    auto root = matjson::Value::object();
    root["version"] = 1;
    root["inputs"] = std::move(inputs);

    GEODE_UNWRAP(file::createDirectoryAll(folder()));
    GEODE_UNWRAP(file::writeString(folder() / (name + ".json"), root.dump(matjson::NO_INDENTATION)));
    return Ok();
}

Result<> Replay::load(std::string const& rawName) {
    auto const name = cleanName(rawName);
    if (name.empty()) return Err("Enter a name first");

    GEODE_UNWRAP_INTO(auto root, file::readJson(folder() / (name + ".json")));
    if (!root["inputs"].isArray()) return Err("That file isn't a Claude's Plan replay");

    std::vector<Input> inputs;
    for (auto& entry : root["inputs"]) {
        if (!entry.isArray() || entry.size() != 4) return Err("That replay is damaged");
        GEODE_UNWRAP_INTO(auto frame, entry[0].asInt());
        GEODE_UNWRAP_INTO(auto button, entry[1].asInt());
        GEODE_UNWRAP_INTO(auto down, entry[2].asBool());
        GEODE_UNWRAP_INTO(auto player1, entry[3].asBool());
        if (frame < 0 || button < 1 || button > 3) return Err("That replay is damaged");
        inputs.push_back({ static_cast<unsigned int>(frame), static_cast<int>(button), down, player1 });
    }
    std::ranges::stable_sort(inputs, {}, &Input::frame);

    m_inputs = std::move(inputs);
    m_next = 0;
    m_mode = Mode::Off;
    return Ok();
}

std::vector<std::string> Replay::list() {
    std::vector<std::string> names;
    // Fails when nothing has been saved yet, which just means the list is empty
    if (auto files = file::readDirectory(folder())) {
        for (auto const& path : files.unwrap()) {
            auto const stem = path.stem();
            if (stem && path.extension() == "json") names.emplace_back(*stem);
        }
    }
    std::ranges::sort(names);
    return names;
}

void Replay::onReset(unsigned int frame) {
    if (m_mode == Mode::Play) {
        m_next = std::ranges::lower_bound(m_inputs, frame, {}, &Input::frame) - m_inputs.begin();
    }
    else if (m_mode == Mode::Record) {
        // Drop everything after the point we went back to, which is what makes
        // recording with practice mode checkpoints work
        std::erase_if(m_inputs, [frame](Input const& in) { return in.frame >= frame; });

        // A button that was held when we died must not stay held in the recording
        std::map<std::pair<int, bool>, bool> held;
        for (auto const& in : m_inputs) held[{ in.button, in.player1 }] = in.down;
        for (auto const& [key, down] : held) {
            if (down) m_inputs.push_back({ frame, key.first, false, key.second });
        }
    }
}

void Replay::onInput(unsigned int frame, int button, bool down, bool player1) {
    if (m_mode == Mode::Record) m_inputs.push_back({ frame, button, down, player1 });
}

void Replay::onStep(GJBaseGameLayer* layer, unsigned int frame) {
    if (m_mode != Mode::Play) return;
    m_injecting = true;
    while (m_next < m_inputs.size() && m_inputs[m_next].frame <= frame) {
        auto const& in = m_inputs[m_next++];
        layer->handleButton(in.down, in.button, in.player1);
    }
    m_injecting = false;
}

class $modify(GJBaseGameLayer) {
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (PlayLayer::get() == static_cast<CCNode*>(this)) {
            Replay::get().onStep(this, m_gameState.m_currentProgress);
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto& replay = Replay::get();
        if (PlayLayer::get() == static_cast<CCNode*>(this)) {
            // While a replay is running, only the replay gets to press buttons
            if (replay.isPlaying() && !replay.isInjecting()) return;
            replay.onInput(m_gameState.m_currentProgress, button, down, isPlayer1);
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(PlayLayer) {
    void resetLevel() {
        PlayLayer::resetLevel();
        Replay::get().onReset(m_gameState.m_currentProgress);
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        auto& replay = Replay::get();
        if (replay.isRecording()) {
            replay.setMode(Replay::Mode::Off);
            Notification::create(
                fmt::format("Recorded {} inputs. Save it from the Replay window.", replay.inputs().size()),
                NotificationIcon::Success
            )->show();
        }
    }
};
