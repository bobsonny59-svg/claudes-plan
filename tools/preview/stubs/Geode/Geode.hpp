#pragma once
// Just enough of the Geode SDK to compile the menu without the game.
#include <string>
#include <string_view>

struct GJBaseGameLayer;
namespace asp::fs { struct Path {}; }

namespace geode {
    template <class T = void>
    struct Result {
        std::string error;
        explicit operator bool() const { return error.empty(); }
        std::string unwrapErr() const { return error; }
    };

    struct Mod {
        static Mod* get() { static Mod mod; return &mod; }
        template <class T> T getSavedValue(std::string_view, T const& fallback) { return fallback; }
        template <class T> void setSavedValue(std::string_view, T const&) {}
    };

    namespace prelude { using namespace geode; }
}

#define $on_mod(event) [[maybe_unused]] static void onMod##event()
