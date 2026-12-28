#pragma once

#include "Crypto.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace online {
    struct NetEvent {
        enum class Type {
            Status,       // text says what is going on
            Connected,    // someone connected, or you connected to the host
            Disconnected,
            Message,
            Failed,       // text says why, and nothing more will happen
        };
        Type type;
        uint32_t peer = 0;
        std::string text;
    };

    // Carries messages between games. All the work happens on a thread of its own, so the game never waits.
    // The host is always peer 1. Guests get 2 and up, and numbers are never used twice.
    class Transport {
    public:
        static constexpr uint16_t DEFAULT_PORT = 24747;
        static constexpr uint32_t HOST = 1;

        Transport();
        ~Transport();
        Transport(Transport const&) = delete;

        // Without a room board, guests can only join by address
        void host(RoomKeys keys, bool useBoard = true, uint16_t port = DEFAULT_PORT);
        void join(RoomKeys keys);
        void joinAddress(std::string address);
        // Says goodbye in the background and returns right away
        void stop();

        void send(uint32_t peer, std::string data, bool reliable = true);
        // Lets messages that were already sent arrive first
        void disconnect(uint32_t peer);
        std::vector<NetEvent> poll();

        // How the internet sees this game, once known. Something like 203.0.113.7:24747.
        std::string publicAddress() const;

    private:
        struct Worker;
        std::shared_ptr<Worker> m_worker;
    };
}
