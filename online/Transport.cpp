// How two games find each other:
//  1. Each asks a public STUN server which address the internet sees it as.
//  2. They swap those addresses through encrypted notes on the room board.
//  3. Both send small packets to the other, so both routers let the other one in.
//  4. ENet connects over the path that opened, and carries everything from there.

#include "Transport.hpp"
#include "Signal.hpp"
#include "Wire.hpp"

#include <enet/enet.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <set>
#include <thread>

using namespace online;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

namespace {
    constexpr size_t MOST_PEERS = 16;
    constexpr uint8_t NOTE_VERSION = 1;
    constexpr uint32_t STUN_COOKIE = 0x2112A442;
    constexpr std::string_view PUNCH = "CPpunch1";
    constexpr std::pair<char const*, uint16_t> STUN_SERVERS[] {
        { "stun.cloudflare.com", 3478 }, { "stun.l.google.com", 19302 },
    };

    std::string text(ENetAddress const& address) {
        char ip[64] {};
        enet_address_get_host_ip(&address, ip, sizeof(ip));
        return std::string(ip) + ":" + std::to_string(address.port);
    }

    bool startEnet() {
        static bool const started = enet_initialize() == 0;
        return started;
    }

    // The address this computer has inside its own network
    std::optional<uint32_t> localIp() {
        auto const probe = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
        if (probe == ENET_SOCKET_NULL) return std::nullopt;
        // Connecting a UDP socket sends nothing, it only picks a route
        ENetAddress target { 0, 53 };
        enet_address_set_host_ip(&target, "1.1.1.1");
        ENetAddress mine {};
        bool const ok = enet_socket_connect(probe, &target) == 0 && enet_socket_get_address(probe, &mine) == 0;
        enet_socket_destroy(probe);
        return ok && mine.host ? std::optional(mine.host) : std::nullopt;
    }
}

struct Transport::Worker {
    struct Outgoing { uint32_t peer; std::string data; bool reliable; bool disconnect; };
    struct Target { ENetAddress address; Clock::time_point until; };
    struct Note { bool fromHost; std::string id; std::vector<ENetAddress> addresses; };

    // Shared with the game's thread
    std::mutex mutex;
    std::vector<NetEvent> events;
    std::vector<Outgoing> outgoing;
    std::vector<std::string> notes;
    std::string shownAddress;
    std::atomic<bool> stopping = false;

    // Only touched by the network thread
    RoomKeys keys;
    ENetHost* host = nullptr;
    std::unique_ptr<Signal> signal;
    bool isHost = false;
    std::map<uint32_t, ENetPeer*> peers;
    uint32_t nextPeer = HOST + 1;
    std::vector<ENetAddress> stunServers;
    std::string stunId;
    std::optional<ENetAddress> mapped;
    std::vector<Target> targets;
    std::set<std::string> answered;
    std::optional<ENetAddress> opened;
    Clock::time_point started = Clock::now();
    Clock::time_point nextStun = started;
    Clock::time_point nextPunch = started;

    static thread_local Worker* current;

    ~Worker() {
        signal.reset();
        if (host) enet_host_destroy(host);
    }

    void emit(NetEvent::Type type, uint32_t peer = 0, std::string text = {}) {
        std::lock_guard const lock(mutex);
        events.push_back({ type, peer, std::move(text) });
    }
    void status(std::string text) { this->emit(NetEvent::Type::Status, 0, std::move(text)); }
    void fail(std::string text) { this->emit(NetEvent::Type::Failed, 0, std::move(text)); }

    bool openSocket(size_t peerCount, uint16_t port) {
        if (!startEnet()) return false;
        ENetAddress address { ENET_HOST_ANY, port };
        host = enet_host_create(&address, peerCount, 2, 0, 0);
        if (!host && port) {
            address.port = 0;
            host = enet_host_create(&address, peerCount, 2, 0, 0);
        }
        if (!host) return false;
        host->maximumPacketSize = 1024 * 1024;
        enet_host_compress_with_range_coder(host);
        current = this;
        host->intercept = [](ENetHost*, ENetEvent*) { return current->intercept() ? 1 : 0; };
        return true;
    }

    void sendRaw(ENetAddress const& to, std::string_view data) {
        ENetBuffer buffer;
        buffer.data = const_cast<char*>(data.data());
        buffer.dataLength = data.size();
        enet_socket_send(host->socket, &to, &buffer, 1);
    }

    // STUN: "which address do you see me as?"

    void findStunServers() {
        for (auto const& [name, port] : STUN_SERVERS) {
            ENetAddress address { 0, port };
            if (enet_address_set_host(&address, name) == 0) stunServers.push_back(address);
        }
        stunId = randomBytes(12);
    }

    void askStun() {
        Writer request;
        request.num(ENET_HOST_TO_NET_16(uint16_t(0x0001))).num(uint16_t(0)).num(ENET_HOST_TO_NET_32(STUN_COOKIE)).raw(stunId);
        for (auto const& server : stunServers) this->sendRaw(server, request.out);
    }

    bool readStun(std::string_view packet) {
        Reader in(packet);
        auto const type = ENET_NET_TO_HOST_16(in.num<uint16_t>());
        in.num<uint16_t>();
        auto const cookie = ENET_NET_TO_HOST_32(in.num<uint32_t>());
        auto const id = in.raw(12);
        if (!in.ok() || cookie != STUN_COOKIE || stunId.empty() || id != stunId) return false;
        while (type == 0x0101 && !in.done()) {
            auto const attribute = ENET_NET_TO_HOST_16(in.num<uint16_t>());
            auto const size = ENET_NET_TO_HOST_16(in.num<uint16_t>());
            Reader value(in.raw((size + 3u) & ~3u));
            if (attribute != 0x0020) continue;
            value.num<uint8_t>();
            bool const v4 = value.num<uint8_t>() == 1;
            auto const port = ENET_NET_TO_HOST_16(value.num<uint16_t>()) ^ (STUN_COOKIE >> 16);
            auto const ip = value.num<uint32_t>() ^ ENET_HOST_TO_NET_32(STUN_COOKIE);
            if (!value.ok() || !v4) break;
            mapped = ENetAddress { ip, static_cast<enet_uint16>(port) };
            std::lock_guard const lock(mutex);
            shownAddress = text(*mapped);
            break;
        }
        return true;
    }

    // Punching: both sides send first, so both routers expect the other

    void punch(ENetAddress const& to, bool reply) {
        this->sendRaw(to, Writer().raw(PUNCH).raw(keys.tag).num(uint8_t(reply)).out);
    }

    bool intercept() {
        std::string_view const packet(reinterpret_cast<char const*>(host->receivedData), host->receivedDataLength);
        if (packet.starts_with(PUNCH)) {
            Reader in(packet.substr(PUNCH.size()));
            auto const tag = in.raw(8);
            bool const reply = in.num<uint8_t>() != 0;
            if (in.ok() && !keys.tag.empty() && sameSecret(tag, keys.tag)) {
                if (!reply) this->punch(host->receivedAddress, true);
                if (!opened) opened = host->receivedAddress;
            }
            return true;
        }
        return this->readStun(packet);
    }

    void punchTargets() {
        auto const now = Clock::now();
        if (now < nextPunch) return;
        nextPunch = now + 150ms;
        std::erase_if(targets, [&](Target const& t) { return now > t.until; });
        for (auto const& target : targets) this->punch(target.address, false);
    }

    void aimAt(std::vector<ENetAddress> const& addresses) {
        for (auto const& address : addresses) {
            if (targets.size() >= 64) break;
            targets.push_back({ address, Clock::now() + 12s });
        }
    }

    // Notes on the room board

    std::string writeNote(std::string_view id, bool fromHost) {
        std::vector<ENetAddress> mine;
        if (mapped) mine.push_back(*mapped);
        if (auto const ip = localIp()) mine.push_back({ *ip, host->address.port });
        Writer out;
        out.num(NOTE_VERSION).num(uint8_t(fromHost)).raw(id).num(uint8_t(mine.size()));
        for (auto const& address : mine) out.num(address.host).num(address.port);
        return sealText(keys.seal, out.out);
    }

    std::optional<Note> readNote(std::string const& sealed) {
        auto const plain = openText(keys.seal, sealed);
        if (!plain) return std::nullopt;
        Reader in(*plain);
        if (in.num<uint8_t>() != NOTE_VERSION) return std::nullopt;
        Note note;
        note.fromHost = in.num<uint8_t>() != 0;
        note.id = in.raw(16);
        auto const count = std::min<int>(in.num<uint8_t>(), 8);
        for (int i = 0; i < count; i++) {
            ENetAddress address {};
            address.host = in.num<enet_uint32>();
            address.port = in.num<enet_uint16>();
            if (address.host && address.port) note.addresses.push_back(address);
        }
        return in.ok() ? std::optional(note) : std::nullopt;
    }

    std::vector<Note> takeNotes() {
        std::vector<std::string> raw;
        {
            std::lock_guard const lock(mutex);
            raw.swap(notes);
        }
        std::vector<Note> out;
        for (auto const& sealed : raw) {
            if (auto note = this->readNote(sealed)) out.push_back(std::move(*note));
        }
        return out;
    }

    void openBoard() {
        signal = std::make_unique<Signal>(keys.topic, [this](std::string const& note) {
            std::lock_guard const lock(mutex);
            if (notes.size() < 256) notes.push_back(note);
        });
    }

    // ENet

    void service(int milliseconds) {
        this->sendOutgoing();
        ENetEvent event;
        for (int wait = milliseconds; enet_host_service(host, &event, wait) > 0; wait = 0) {
            auto const id = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(event.peer->data));
            switch (event.type) {
                case ENET_EVENT_TYPE_CONNECT: {
                    auto const peer = isHost ? nextPeer++ : HOST;
                    event.peer->data = reinterpret_cast<void*>(static_cast<uintptr_t>(peer));
                    enet_peer_timeout(event.peer, 0, 8'000, 20'000);
                    peers[peer] = event.peer;
                    this->emit(NetEvent::Type::Connected, peer);
                    break;
                }
                case ENET_EVENT_TYPE_DISCONNECT:
                    event.peer->data = nullptr;
                    if (id) {
                        peers.erase(id);
                        this->emit(NetEvent::Type::Disconnected, id);
                    }
                    break;
                case ENET_EVENT_TYPE_RECEIVE:
                    if (id) {
                        this->emit(NetEvent::Type::Message, id, std::string(reinterpret_cast<char*>(event.packet->data), event.packet->dataLength));
                    }
                    enet_packet_destroy(event.packet);
                    break;
                default:
                    break;
            }
        }
    }

    void sendOutgoing() {
        std::vector<Outgoing> batch;
        {
            std::lock_guard const lock(mutex);
            batch.swap(outgoing);
        }
        for (auto const& out : batch) {
            auto const it = peers.find(out.peer);
            if (it == peers.end()) continue;
            if (out.disconnect) {
                enet_peer_disconnect_later(it->second, 0);
                continue;
            }
            auto const packet = enet_packet_create(out.data.data(), out.data.size(), out.reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
            if (packet && enet_peer_send(it->second, out.reliable ? 0 : 1, packet) < 0) enet_packet_destroy(packet);
        }
    }

    void sayGoodbye() {
        if (!host) return;
        this->sendOutgoing();
        for (auto const& [id, peer] : peers) enet_peer_disconnect_later(peer, 0);
        ENetEvent event;
        auto const until = Clock::now() + 700ms;
        while (!peers.empty() && Clock::now() < until) {
            if (enet_host_service(host, &event, 20) <= 0) continue;
            if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
            if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                std::erase_if(peers, [&](auto const& entry) { return entry.second == event.peer; });
            }
        }
        enet_host_flush(host);
    }

    void runHost(bool useBoard, uint16_t port) {
        isHost = true;
        if (!this->openSocket(MOST_PEERS, port)) return this->fail("Couldn't open a connection on this PC.");
        if (useBoard) {
            this->status("Getting the room ready...");
            this->findStunServers();
            this->openBoard();
        }
        std::vector<std::string> waiting;
        bool announced = false;
        bool wasListening = false;

        while (!stopping) {
            this->service(5);
            if (!useBoard) continue;
            auto const now = Clock::now();
            if (now >= nextStun) {
                // Asking again also keeps the router from closing the path
                this->askStun();
                nextStun = now + (mapped ? 15s : 1s);
            }
            for (auto const& note : this->takeNotes()) {
                if (note.fromHost || answered.contains(note.id)) continue;
                answered.insert(note.id);
                waiting.push_back(note.id);
                this->aimAt(note.addresses);
            }
            bool const ready = mapped || now - started > 4s;
            if (ready && !waiting.empty()) {
                for (auto const& id : waiting) signal->publish(this->writeNote(id, true));
                waiting.clear();
            }
            this->punchTargets();

            bool const listening = signal->listening();
            if (listening != wasListening || (!announced && now - started > 12s)) {
                announced = true;
                wasListening = listening;
                this->status(listening ? "" : "Can't reach ntfy.sh, which looks up room codes. Trying again...");
            }
        }
    }

    // Waits for the connection that was just started
    void finishJoining(ENetAddress const& address, std::string const& problem) {
        if (!enet_host_connect(host, &address, 2, 0)) return this->fail(problem);
        auto const until = Clock::now() + 9s;
        while (!stopping && peers.empty()) {
            this->service(5);
            this->punchTargets();
            if (Clock::now() > until) return this->fail(problem);
        }
        targets.clear();
        signal.reset();
        while (!stopping) this->service(5);
    }

    void runJoin() {
        if (!this->openSocket(1, 0)) return this->fail("Couldn't open a connection on this PC.");
        this->status("Looking for the room...");
        this->findStunServers();
        this->openBoard();

        while (!stopping && !mapped && Clock::now() - started < 4s) {
            if (Clock::now() >= nextStun) {
                this->askStun();
                nextStun = Clock::now() + 700ms;
            }
            this->service(5);
        }
        auto const id = randomBytes(16);
        signal->publish(this->writeNote(id, false));

        auto const asked = Clock::now();
        std::optional<Clock::time_point> found;
        bool everListened = false;
        while (!stopping && !opened) {
            this->service(5);
            this->punchTargets();
            everListened |= signal->listening();
            auto const now = Clock::now();
            for (auto const& note : this->takeNotes()) {
                if (!note.fromHost || note.id != id || found) continue;
                found = now;
                this->status("Found the room. Connecting...");
                this->aimAt(note.addresses);
            }
            if (!found && now - asked > 15s) {
                return this->fail(
                    everListened ? "No open room has that code. Check the code, and that your friend's room is still open."
                                 : "Can't reach ntfy.sh, which looks up room codes. Check your internet connection."
                );
            }
            if (found && now - *found > 12s) {
                return this->fail("Found the room, but your two networks block direct connections. Your friend can copy an address for you to use instead.");
            }
        }
        if (stopping) return;
        this->finishJoining(*opened, "Found the room, but the connection didn't work. Try again.");
    }

    void runJoinAddress(std::string const& address) {
        if (!this->openSocket(1, 0)) return this->fail("Couldn't open a connection on this PC.");
        this->status("Connecting...");
        ENetAddress target { 0, DEFAULT_PORT };
        auto const colon = address.rfind(':');
        std::string const name = address.substr(0, colon);
        if (colon != std::string::npos) target.port = static_cast<enet_uint16>(std::strtoul(address.c_str() + colon + 1, nullptr, 10));
        if (name.empty() || !target.port || enet_address_set_host(&target, name.c_str()) != 0) {
            return this->fail("That address doesn't exist. It should look like 203.0.113.7:24747.");
        }
        this->finishJoining(target, "Nobody answered at that address.");
    }
};

thread_local Transport::Worker* Transport::Worker::current = nullptr;

namespace {
    // The thread keeps the worker alive, so stopping never makes the game wait
    template <class F>
    auto launch(auto worker, F run) {
        std::thread([worker, run] {
            try {
                run(*worker);
            }
            catch (std::exception const& error) {
                worker->fail(error.what());
            }
            worker->sayGoodbye();
            worker->signal.reset();
        }).detach();
        return worker;
    }
}

Transport::Transport() = default;
Transport::~Transport() { this->stop(); }

void Transport::host(RoomKeys keys, bool useBoard, uint16_t port) {
    this->stop();
    m_worker = std::make_shared<Worker>();
    m_worker->keys = std::move(keys);
    launch(m_worker, [=](Worker& worker) { worker.runHost(useBoard, port); });
}

void Transport::join(RoomKeys keys) {
    this->stop();
    m_worker = std::make_shared<Worker>();
    m_worker->keys = std::move(keys);
    launch(m_worker, [](Worker& worker) { worker.runJoin(); });
}

void Transport::joinAddress(std::string address) {
    this->stop();
    m_worker = std::make_shared<Worker>();
    launch(m_worker, [=](Worker& worker) { worker.runJoinAddress(address); });
}

void Transport::stop() {
    if (m_worker) m_worker->stopping = true;
    m_worker.reset();
}

void Transport::send(uint32_t peer, std::string data, bool reliable) {
    if (!m_worker) return;
    std::lock_guard const lock(m_worker->mutex);
    m_worker->outgoing.push_back({ peer, std::move(data), reliable, false });
}

void Transport::disconnect(uint32_t peer) {
    if (!m_worker) return;
    std::lock_guard const lock(m_worker->mutex);
    m_worker->outgoing.push_back({ peer, {}, true, true });
}

std::vector<NetEvent> Transport::poll() {
    std::vector<NetEvent> out;
    if (!m_worker) return out;
    std::lock_guard const lock(m_worker->mutex);
    out.swap(m_worker->events);
    return out;
}

std::string Transport::publicAddress() const {
    if (!m_worker) return {};
    std::lock_guard const lock(m_worker->mutex);
    return m_worker->shownAddress;
}
