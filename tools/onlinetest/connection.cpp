// Checks real connections: several games in one program, talking over the network.
// Usage: connection <offline|board>

#include "Room.hpp"
#include "Signal.hpp"
#include "Transport.hpp"
#include "check.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <memory>
#include <string_view>
#include <thread>

using namespace online;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

namespace {
    double seconds(Clock::time_point since) { return std::chrono::duration<double>(Clock::now() - since).count(); }

    struct Game {
        Transport net;
        Room room;
        std::string failed;
        std::string refused;
        bool connected = false;
        bool lost = false;
        Clock::time_point start = Clock::now();

        Room::Link link() {
            return {
                .send = [this](uint32_t peer, std::string data, bool reliable) { net.send(peer, std::move(data), reliable); },
                .disconnect = [this](uint32_t peer) { net.disconnect(peer); },
                .random = randomBytes,
                .sign = hmac,
            };
        }
        void update() {
            for (auto const& event : net.poll()) {
                using Type = NetEvent::Type;
                if (event.type == Type::Connected) { connected = true; room.onConnected(event.peer, seconds(start)); }
                if (event.type == Type::Disconnected) { lost = true; room.onDisconnected(event.peer); }
                if (event.type == Type::Message) room.onMessage(event.peer, event.text);
                if (event.type == Type::Failed) { failed = event.text; std::printf("  failed: %s\n", event.text.c_str()); }
                if (event.type == Type::Status && !event.text.empty()) std::printf("  %.1f s: %s\n", seconds(start), event.text.c_str());
            }
            for (auto const& notice : room.takeNotices()) if (notice.type == Notice::Type::Refused) refused = notice.text;
            room.update(seconds(start));
        }
    };

    template <class F>
    bool waitFor(std::vector<Game*> games, double limit, F done) {
        auto const start = Clock::now();
        while (seconds(start) < limit) {
            for (auto* game : games) game->update();
            if (done()) return true;
            std::this_thread::sleep_for(2ms);
        }
        return false;
    }

    void crypto() {
        auto const code = makeCode();
        CHECK(code.size() == 8 && makeCode() != code);
        CHECK(cleanCode(prettyCode(code)) == code);
        std::string lower = " " + prettyCode(code) + "\n";
        for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        CHECK(cleanCode(lower) == code);
        CHECK(cleanCode("ABCD").empty() && cleanCode("ABCD-EFG!").empty() && cleanCode("ABCDEFGHJ").empty() && cleanCode("").empty());

        auto const start = Clock::now();
        auto const keys = deriveKeys(code);
        std::printf("  making keys took %.0f ms\n", seconds(start) * 1000);
        CHECK(keys.topic.size() == 34 && keys.seal.size() == 32 && keys.proof.size() == 32 && keys.tag.size() == 8);
        CHECK(deriveKeys(code).topic == keys.topic && deriveKeys(makeCode()).topic != keys.topic);

        for (size_t size : { 0, 1, 2, 3, 40, 1000 }) {
            auto const plain = randomBytes(size);
            auto const sealed = sealText(keys.seal, plain);
            CHECK(openText(keys.seal, sealed) == plain);
            CHECK(!openText(keys.proof, sealed));
            auto broken = sealed;
            broken[broken.size() / 2] = broken[broken.size() / 2] == 'A' ? 'B' : 'A';
            CHECK(!openText(keys.seal, broken));
        }
        CHECK(!openText(keys.seal, "") && !openText(keys.seal, "short") && !openText(keys.seal, std::string(100, '!')));
        // RFC 4231, test case 2
        CHECK(hmac("Jefe", "what do ya want for nothing?").substr(0, 4) == "\x5b\xdc\xc1\x46");
    }

    void openHost(Game& host, RoomKeys const& keys, size_t objects, bool board, uint16_t port) {
        host.room.host(host.link(), keys.proof, "Host", {}, [] { return LevelInfo { "Test level", "kA2,0,kA4,0" }; });
        for (size_t i = 0; i < objects; i++) {
            host.room.set(host.room.newId(), "1,1,2," + std::to_string(i * 30) + ",3,15,57,1.2.3,21,1004,24,5,20,2,64,1,67,1");
        }
        host.net.host(keys, board, port);
    }

    void byAddress() {
        auto const keys = deriveKeys(makeCode());
        Game host;
        constexpr size_t OBJECTS = 40'000;
        openHost(host, keys, OBJECTS, false, 24801);
        std::vector<std::unique_ptr<Game>> guests;
        std::vector<Game*> all { &host };
        for (int i = 0; i < 3; i++) {
            auto& guest = *guests.emplace_back(std::make_unique<Game>());
            guest.room.join(guest.link(), keys.proof, "Guest", {});
            guest.net.joinAddress("127.0.0.1:24801");
            all.push_back(&guest);
        }
        auto const start = Clock::now();
        CHECK(waitFor(all, 30, [&] { return std::ranges::all_of(guests, [](auto& g) { return g->room.isReady(); }); }));
        std::printf("  %zu objects reached 3 guests in %.1f s\n", OBJECTS, seconds(start));
        for (auto& guest : guests) CHECK(guest->room.itemCount() == OBJECTS);

        // An edit reaches everyone quickly
        auto const id = guests[0]->room.newId();
        auto const sent = Clock::now();
        guests[0]->room.set(id, "1,8,2,45,3,15");
        CHECK(waitFor(all, 5, [&] { return host.room.value(id) && guests[1]->room.value(id) && guests[2]->room.value(id); }));
        std::printf("  an edit reached everyone in %.0f ms\n", seconds(sent) * 1000);
        guests[1]->room.point({ 5.f, 6.f, 0.f, true });
        CHECK(waitFor(all, 5, [&] { auto& p = host.room.others().at(guests[1]->room.me()).pointer; return p && p->y == 6.f; }));

        // Wrong code
        Game stranger;
        stranger.room.join(stranger.link(), "wrong", "Stranger", {});
        stranger.net.joinAddress("127.0.0.1:24801");
        all.push_back(&stranger);
        CHECK(waitFor(all, 10, [&] { return stranger.lost; }));
        CHECK(stranger.refused == "Wrong room code." && !stranger.room.isReady());
        all.pop_back();

        // Leaving, and closing the room
        auto const left = Clock::now();
        guests[2]->net.stop();
        CHECK(seconds(left) < 0.05);
        all.pop_back();
        CHECK(waitFor(all, 5, [&] { return host.room.others().size() == 2; }));
        host.net.stop();
        CHECK(waitFor({ guests[0].get(), guests[1].get() }, 5, [&] { return guests[0]->lost && guests[1]->lost; }));
        std::printf("  leaving and closing were noticed\n");
    }

    void nobodyHome() {
        Game a, b;
        a.net.joinAddress("127.0.0.1:24899");
        b.net.joinAddress("not an address:::");
        CHECK(waitFor({ &a, &b }, 14, [&] { return !a.failed.empty() && !b.failed.empty(); }));
        CHECK(!a.connected && !b.connected);
    }

    // Everything a real pair of players would do, including the public room board
    void byCode() {
        auto const code = makeCode();
        Game host, guest;
        openHost(host, deriveKeys(code), 2000, true, Transport::DEFAULT_PORT);
        waitFor({ &host }, 3, [] { return false; });
        std::printf("  the internet's view of the host is %s\n", host.net.publicAddress().empty() ? "unknown" : "known");
        auto const keys = deriveKeys(cleanCode(prettyCode(code)));
        guest.room.join(guest.link(), keys.proof, "Guest", {});
        guest.net.join(keys);
        auto const start = Clock::now();
        CHECK(waitFor({ &host, &guest }, 40, [&] { return guest.room.isReady() || !guest.failed.empty(); }));
        CHECK(guest.failed.empty() && guest.room.itemCount() == 2000);
        std::printf("  joined by room code in %.1f s\n", seconds(start));
    }

    void wrongCode() {
        Game guest;
        guest.net.join(deriveKeys(makeCode()));
        CHECK(waitFor({ &guest }, 30, [&] { return !guest.failed.empty(); }));
        CHECK(guest.failed.starts_with("No open room has that code."));
    }

    void boardClosesQuickly() {
        for (auto const wait : { 0ms, 300ms, 3000ms }) {
            auto signal = std::make_unique<Signal>(deriveKeys(makeCode()).topic, [](std::string const&) {});
            std::this_thread::sleep_for(wait);
            auto const start = Clock::now();
            signal.reset();
            std::printf("  closing the board after %lld ms took %.0f ms\n", static_cast<long long>(wait.count()), seconds(start) * 1000);
            CHECK(seconds(start) < 9);
        }
    }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    bool const board = argc > 1 && std::string_view(argv[1]) == "board";
    auto const run = [](char const* name, void (*test)()) { std::printf("%s\n", name); test(); };
    if (board) {
        run("join by room code", byCode);
        run("a code nobody uses", wrongCode);
        run("closing the board", boardClosesQuickly);
    }
    else {
        run("codes and encryption", crypto);
        run("join by address", byAddress);
        run("nobody there", nobodyHome);
    }
    std::printf("connection: %d checks passed\n", s_checks);
}
