#pragma once

#include "Ui.hpp"

#include <string>

// Building a level together with friends, live.
namespace collab {
    void openRoom();
    // With an address, the code is only used to prove that you were invited
    void joinRoom(std::string const& code, std::string const& address);
    void leaveRoom();
    void copyCode();
    void copyAddress();

    // What the menu should show
    ui::Online view();
}
