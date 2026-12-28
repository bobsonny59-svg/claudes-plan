#pragma once

#include <optional>
#include <string>
#include <string_view>

// Room codes, and the keys that are made from them.
namespace online {
    // Everything that follows from a room code. Only people who know the code can work these out.
    struct RoomKeys {
        std::string topic;  // where the two sides find each other
        std::string seal;   // encrypts what they write there
        std::string proof;  // shows the host that a guest knows the code
        std::string tag;    // marks the packets that open a path between two networks
    };

    std::string randomBytes(size_t count);

    std::string makeCode();
    // Accepts any case, spaces and dashes. Empty if it can't be a room code.
    std::string cleanCode(std::string_view typed);
    // ABCD-EFGH
    std::string prettyCode(std::string_view code);

    // Slow on purpose (tens of milliseconds), so codes can't be guessed in bulk
    RoomKeys deriveKeys(std::string_view code);

    std::string hmac(std::string_view key, std::string_view message);
    bool sameSecret(std::string_view a, std::string_view b);

    // Encrypts into plain letters and digits, and back
    std::string sealText(std::string_view key, std::string_view plain);
    std::optional<std::string> openText(std::string_view key, std::string_view sealed);
}
