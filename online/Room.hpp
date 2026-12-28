#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace online {
    // How a player looks to everyone else
    struct Look {
        int32_t icon = 1;
        int32_t color1 = 0;
        int32_t color2 = 3;
    };

    struct Pointer {
        float x = 0.f;
        float y = 0.f;
        float rotation = 0.f;
        bool playing = false; // testing the level, so x and y are where their icon is
        bool operator==(Pointer const&) const = default;
    };

    struct Player {
        uint32_t id = 0;
        std::string name;
        Look look;
        std::optional<Pointer> pointer;
        std::unordered_set<uint64_t> selection;
    };

    struct LevelInfo {
        std::string name;
        std::string header; // the level's settings and colours, in the game's own format
    };

    struct Notice {
        enum class Type { Welcome, Joined, Left, Refused };
        Type type;
        std::string text; // a player's name, or why the host refused
    };

    // One level that several people edit. The level is a list of numbered items, each with some
    // text, and this class makes sure everyone ends up with exactly the same list.
    //
    // The host decides the order of all edits. A guest shows its own edit right away, and ignores
    // edits by others to that item until the host confirms: everything the host sent before the
    // confirmation is older than the guest's edit, so it would only undo it.
    class Room {
    public:
        static constexpr uint32_t HOST = 1;
        static constexpr size_t MOST_PLAYERS = 8;
        static constexpr size_t MOST_ITEMS = 1'000'000;
        static constexpr size_t LONGEST_VALUE = 256 * 1024;
        static constexpr size_t MOST_SELECTED = 2000;

        // Items below this number always exist (settings, colours) and can't be removed
        static constexpr uint64_t FIRST_OBJECT = uint64_t(1) << 32;

        struct Link {
            std::function<void(uint32_t peer, std::string data, bool reliable)> send;
            std::function<void(uint32_t peer)> disconnect;
            std::function<std::string(size_t count)> random;
            std::function<std::string(std::string_view key, std::string_view message)> sign;
        };

        void host(Link link, std::string secret, std::string name, Look look, std::function<LevelInfo()> level);
        void join(Link link, std::string secret, std::string name, Look look);
        void close();

        // From the network
        void onConnected(uint32_t peer, double now);
        void onDisconnected(uint32_t peer);
        void onMessage(uint32_t peer, std::string_view data);
        // Sends what has piled up, and drops strangers who don't introduce themselves
        void update(double now);

        // Your own edits
        uint64_t newId() { return uint64_t(m_me) << 32 | m_nextItem++; }
        void set(uint64_t id, std::string value);
        void erase(uint64_t id);
        void select(std::vector<uint64_t> ids);
        void point(Pointer pointer);

        // Edits by others that the game still has to show. Look up value() for what it is now.
        std::optional<uint64_t> nextChange();
        void postpone(uint64_t id);
        size_t changesLeft() const { return m_changed.size(); }
        // Nothing if the item is gone
        std::string const* value(uint64_t id) const;

        bool isOpen() const { return m_role != Role::None; }
        bool isHost() const { return m_role == Role::Host; }
        // The whole level has arrived
        bool isReady() const { return m_role == Role::Host || m_ready; }
        size_t itemsExpected() const { return m_expected; }
        size_t itemCount() const { return m_items.size(); }
        uint32_t me() const { return m_me; }
        LevelInfo const& level() const { return m_level; }
        std::map<uint32_t, Player> const& others() const { return m_players; }
        // Someone else who has this item selected
        Player const* holder(uint64_t id) const;

        std::vector<Notice> takeNotices();

    private:
        enum class Role { None, Host, Guest };

        struct Item {
            std::string value;
            uint32_t unconfirmed = 0; // edits of yours that the host hasn't confirmed yet
            bool erased = false;      // you removed it, but the host hasn't confirmed that yet
        };

        // Someone who is connected to the host
        struct Guest {
            std::string challenge;
            double since = 0.0;
            bool welcome = false;
            bool leaving = false;
            uint32_t lastItem = 0;
            std::string outbox;
        };

        void reset();
        void markChanged(uint64_t id);
        void put(std::string& outbox, uint32_t peer, uint8_t kind, uint64_t id, std::string_view value = {});
        void flush(std::string& outbox, uint32_t peer);
        void sendAll(std::string const& message, bool reliable, uint32_t except = 0);
        void refuse(uint32_t peer, Guest& guest, std::string_view why);
        void dropPlayer(uint32_t id);

        void onGuestMessage(uint32_t peer, Guest& guest, std::string_view data);
        void onHello(uint32_t peer, Guest& guest, std::string_view data);
        bool onGuestEdits(uint32_t peer, Guest& guest, std::string_view data);
        bool onHostMessage(std::string_view data);
        bool onHostEdits(std::string_view data);

        Role m_role = Role::None;
        Link m_link;
        std::string m_secret;
        std::string m_name;
        Look m_look;
        std::function<LevelInfo()> m_describe;
        LevelInfo m_level;
        uint32_t m_me = HOST;
        uint32_t m_nextItem = 1;
        bool m_ready = false;
        size_t m_expected = 0;

        std::map<uint64_t, Item> m_items;
        std::map<uint32_t, Guest> m_guests; // host only
        std::string m_outbox;               // guest only
        std::map<uint32_t, Player> m_players;
        std::vector<uint64_t> m_selection;
        std::optional<Pointer> m_pointer;

        std::unordered_set<uint64_t> m_changed;
        std::deque<uint64_t> m_changeOrder;
        std::vector<Notice> m_notices;
    };
}
