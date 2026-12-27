#pragma once

#include <Geode/Geode.hpp>
#include <string>
#include <vector>

// Records your inputs in a level and plays them back.
class Replay {
public:
    enum class Mode { Off, Record, Play };

    struct Input {
        unsigned int frame;
        int button;
        bool down;
        bool player1;
    };

    static Replay& get();

    bool isRecording() const { return m_mode == Mode::Record; }
    bool isPlaying() const { return m_mode == Mode::Play; }
    Mode mode() const { return m_mode; }
    void setMode(Mode mode);

    std::vector<Input> const& inputs() const { return m_inputs; }
    void clear();

    geode::Result<> save(std::string const& name) const;
    geode::Result<> load(std::string const& name);
    static std::vector<std::string> list();
    static asp::fs::Path folder();
    // Empty when the name can't be used as a file name
    static std::string cleanName(std::string_view name);

    // Called by the hooks
    void onReset(unsigned int frame);
    void onInput(unsigned int frame, int button, bool down, bool player1);
    void onStep(GJBaseGameLayer* layer, unsigned int frame);
    bool isInjecting() const { return m_injecting; }

private:
    Mode m_mode = Mode::Off;
    std::vector<Input> m_inputs;
    size_t m_next = 0;
    bool m_injecting = false;
};
