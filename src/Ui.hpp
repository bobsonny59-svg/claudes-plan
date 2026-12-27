#pragma once

#include <functional>
#include <string>

// Draws the menu. Knows nothing about the game itself, so it can also be rendered
// to an image by tools/preview.
namespace ui {
    enum class Page { Player, Buffer, Speed, Level, Visual, Icons, Hud, Replay, Settings, Count };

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
