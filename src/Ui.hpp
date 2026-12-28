#pragma once

#include <functional>
#include <string>
#include <vector>

// Draws the menu. Knows nothing about the game itself, so it can also be rendered
// to an image by tools/preview.
namespace ui {
    enum class Page { Player, Buffer, Speed, Level, Visual, Icons, Hud, Replay, Online, Settings, Count };

    // Building a level together
    struct Online {
        enum class State { Idle, Joining, Hosting, Guest };
        struct Person { std::string name; unsigned color; std::string note; };

        State state = State::Idle;
        std::string code;
        // What is happening, or what went wrong
        std::string status;
        bool problem = false;
        bool inEditor = false;
        bool inLevel = false;
        // Name of another mod that shares levels too, if there is one
        std::string otherMod;
        std::vector<Person> people;
    };

    // What the menu needs to know about the game, and what it can ask it to do
    struct Host {
        bool inLevel = false;
        bool paused = false;
        bool notSaving = false;
        // How the click buffer is doing
        std::string bufferStatus;
        // Name of another mod that also delays clicks, if there is one
        std::string otherBuffer;
        std::function<void()> close;
        std::function<void()> openHotkeys;
        std::function<void()> restartLevel;

        Online online;
        std::function<void()> openRoom;
        std::function<void(std::string code, std::string address)> joinRoom;
        std::function<void()> leaveRoom;
        std::function<void()> copyCode;
        std::function<void()> copyAddress;
    };

    // Loads fonts and colours, sized for a game window this many pixels tall
    void setup(float windowHeight);
    float scale();
    void draw(Host const& host);
    void setPage(Page page);
    void setSearch(char const* text);
    // Call when the menu opens
    void refresh();
}
