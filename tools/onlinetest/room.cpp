// Checks that everyone in a room always ends up with the same level, without any network or game.
// Usage: room [number of rounds] [first seed]

#include "Room.hpp"
#include "Wire.hpp"
#include "check.hpp"

#include <algorithm>
#include <chrono>
#include <memory>
#include <random>

using namespace online;

namespace {
    using Random = std::mt19937_64;

    std::string fakeSign(std::string_view key, std::string_view message) {
        uint64_t hash = 14695981039346656037ull;
        for (char const c : std::string(key) + "|" + std::string(message)) hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        std::string out(32, '\0');
        for (char& c : out) { hash = hash * 6364136223846793005ull + 1; c = static_cast<char>(hash >> 56); }
        return out;
    }

    // One person's game: a room, and the objects that are visible in their editor
    struct Game {
        Room room;
        std::map<uint64_t, std::string> shown;

        void applySome(size_t most) {
            std::vector<uint64_t> later;
            for (; most > 0; most--) {
                auto const id = room.nextChange();
                if (!id) break;
                if (most % 7 == 0) { later.push_back(*id); continue; }
                if (auto const value = room.value(*id)) shown[*id] = *value;
                else shown.erase(*id);
            }
            for (auto const id : later) room.postpone(id);
        }
        void edit(Random& random, bool isHost) {
            auto const pick = random() % 10;
            if (pick < 4 || shown.size() < 3) {
                auto const id = room.newId();
                shown[id] = "1,1,2," + std::to_string(random() % 1000);
                room.set(id, shown[id]);
                return;
            }
            auto it = shown.begin();
            std::advance(it, random() % shown.size());
            if (pick < 8 || it->first < Room::FIRST_OBJECT) {
                it->second = "1,1,2," + std::to_string(random() % 1000) + (isHost ? ",3,1" : "");
                room.set(it->first, it->second);
            }
            else {
                room.erase(it->first);
                shown.erase(it);
            }
        }
    };

    // Delivers in order for each direction, but with random delays between people
    struct World {
        struct Packet { uint32_t from, to; std::string data; bool cut; };
        Random random;
        Game host;
        std::map<uint32_t, std::unique_ptr<Game>> guests;
        std::map<std::pair<uint32_t, uint32_t>, std::deque<Packet>> wires;
        uint32_t nextPeer = 2;
        double now = 0;

        explicit World(uint64_t seed) : random(seed) {
            host.room.host(this->link(1), "secret", "Host", {}, [] { return LevelInfo { "My level", "kA2,0" }; });
            for (uint64_t id = 1; id < 5; id++) { host.shown[id] = "setting"; host.room.set(id, "setting"); }
            for (int i = 0; i < 40; i++) host.edit(random, true);
        }

        Room::Link link(uint32_t me) {
            return {
                .send = [this, me](uint32_t to, std::string data, bool) { wires[{ me, me == 1 ? to : 1 }].push_back({ me, to, std::move(data), false }); },
                .disconnect = [this, me](uint32_t to) { wires[{ me, to }].push_back({ me, to, {}, true }); },
                .random = [this](size_t count) { std::string out(count, '\0'); for (char& c : out) c = static_cast<char>(random()); return out; },
                .sign = fakeSign,
            };
        }

        uint32_t join(std::string secret = "secret") {
            auto const peer = nextPeer++;
            auto game = std::make_unique<Game>();
            game->room.join(this->link(peer), std::move(secret), "Guest " + std::to_string(peer), {});
            guests[peer] = std::move(game);
            host.room.onConnected(peer, now);
            return peer;
        }

        void leave(uint32_t peer) {
            guests.erase(peer);
            wires.erase({ 1, peer });
            wires.erase({ peer, 1 });
            host.room.onDisconnected(peer);
        }

        bool deliverOne() {
            std::vector<std::deque<Packet>*> busy;
            for (auto& [_, wire] : wires) if (!wire.empty()) busy.push_back(&wire);
            if (busy.empty()) return false;
            auto& wire = *busy[random() % busy.size()];
            auto const packet = std::move(wire.front());
            wire.pop_front();
            if (packet.cut) { this->leave(packet.to); return true; }
            if (packet.to == 1) host.room.onMessage(packet.from, packet.data);
            else if (auto const it = guests.find(packet.to); it != guests.end()) it->second->room.onMessage(1, packet.data);
            return true;
        }

        void updateAll() {
            host.room.update(now);
            for (auto& [_, guest] : guests) guest->room.update(now);
        }

        void settle() {
            do this->updateAll(); while ([&] { bool any = false; while (this->deliverOne()) any = true; return any; }());
            host.applySome(1'000'000);
            for (auto& [_, guest] : guests) guest->applySome(1'000'000);
            for (int i = 0; i < 40; i++) { host.applySome(100'000); for (auto& [_, guest] : guests) guest->applySome(100'000); }
        }
    };

    void sameForEveryone(World& world) {
        for (auto const& [id, value] : world.host.shown) CHECK(world.host.room.value(id) && *world.host.room.value(id) == value);
        CHECK(world.host.shown.size() == world.host.room.itemCount());
        for (auto& [_, guest] : world.guests) {
            CHECK(guest->room.isReady());
            CHECK(guest->shown == world.host.shown);
            CHECK(guest->room.itemCount() == world.host.room.itemCount());
        }
    }

    void randomEdits(uint64_t seed) {
        World world(seed);
        for (int i = 0; i < 2; i++) world.join();
        for (int step = 0; step < 1500; step++) {
            auto const what = world.random() % 100;
            if (what < 20) world.host.edit(world.random, true);
            else if (what < 50) { for (auto& [_, guest] : world.guests) if (guest->room.isReady() && world.random() % 2) guest->edit(world.random, false); }
            else if (what < 85) { for (int i = 0; i < 4; i++) world.deliverOne(); }
            else if (what < 95) { world.host.applySome(5); for (auto& [_, guest] : world.guests) if (world.random() % 2) guest->applySome(5); }
            else if (what < 98) world.updateAll();
            else if (what == 98 && world.guests.size() < 6) world.join();
            else if (what == 99 && world.guests.size() > 1 && world.random() % 3 == 0) world.leave(std::next(world.guests.begin(), world.random() % world.guests.size())->first);
        }
        world.settle();
        sameForEveryone(world);
    }

    void peopleAndSelections() {
        World world(1);
        auto const a = world.join();
        auto const b = world.join();
        world.settle();
        auto& alice = world.guests[a]->room;
        auto& bob = world.guests[b]->room;
        CHECK(world.host.room.others().size() == 2 && alice.others().size() == 2 && bob.others().size() == 2);
        CHECK(alice.others().at(b).name == "Guest 3" && alice.others().at(1).name == "Host");
        CHECK(alice.level().name == "My level" && alice.level().header == "kA2,0");
        CHECK(alice.me() == a && bob.me() == b);

        auto const item = world.host.shown.rbegin()->first;
        alice.select({ item });
        alice.point({ 10.f, 20.f, 0.f, false });
        world.settle();
        CHECK(world.host.room.holder(item) && world.host.room.holder(item)->id == a);
        CHECK(bob.holder(item) && bob.holder(item)->id == a);
        CHECK(!alice.holder(item));
        CHECK(bob.others().at(a).pointer && bob.others().at(a).pointer->x == 10.f);

        // Someone who joins later sees it too
        auto const c = world.join();
        world.settle();
        CHECK(world.guests[c]->room.holder(item));

        world.leave(a);
        world.settle();
        CHECK(!bob.holder(item) && !world.host.room.holder(item));
        bool left = false;
        for (auto const& notice : bob.takeNotices()) left |= notice.type == Notice::Type::Left && notice.text == "Guest 2";
        CHECK(left);
    }

    void doorIsLocked() {
        World world(2);
        auto const wrong = world.join("guess");
        bool refused = false;
        // Looks after every single packet, because the guest is gone as soon as the host hangs up
        for (int i = 0; i < 50 && world.guests.contains(wrong); i++) {
            for (auto const& notice : world.guests[wrong]->room.takeNotices()) {
                refused |= notice.type == Notice::Type::Refused && notice.text == "Wrong room code.";
            }
            if (!world.deliverOne()) world.updateAll();
        }
        CHECK(refused);
        CHECK(!world.guests.contains(wrong));
        CHECK(world.host.room.others().empty());

        // Someone who connects and says nothing gets dropped
        auto const silent = world.join();
        world.wires.clear();
        world.now = 11;
        world.settle();
        CHECK(!world.guests.contains(silent));

        for (int i = 0; i < 12; i++) world.join();
        world.settle();
        CHECK(world.host.room.others().size() == Room::MOST_PLAYERS - 1);
        CHECK(world.guests.size() == Room::MOST_PLAYERS - 1);
    }

    // Broken and hostile messages must never crash anyone or change the host's level in odd ways
    void garbage(uint64_t seed) {
        World world(seed);
        auto const peer = world.join();
        world.settle();
        for (int i = 0; i < 400; i++) {
            std::string message;
            if (i % 2) {
                message.resize(world.random() % 80);
                for (char& c : message) c = static_cast<char>(world.random());
                if (!message.empty()) message[0] = static_cast<char>(world.random() % 12);
            }
            else {
                // A real message with a few bytes flipped, or cut short
                Writer out;
                out.num(uint8_t(5)).num(uint8_t(0)).num(uint64_t(peer) << 32 | (1000 + i)).str("1,1,2,5");
                message = out.out;
                message[world.random() % message.size()] ^= static_cast<char>(1 << world.random() % 8);
                if (world.random() % 3 == 0) message.resize(world.random() % message.size());
            }
            if (world.guests.contains(peer)) world.guests[peer]->room.onMessage(1, message);
            auto const other = world.join();
            for (int n = 0; n < 4; n++) world.deliverOne();
            world.host.room.onMessage(other, message);
            world.host.room.onMessage(peer, message);
            world.leave(other);
        }
        for (auto const& [id, _] : world.host.shown) if (id < Room::FIRST_OBJECT) CHECK(world.host.room.value(id));
        std::string const two = "1,1,2,5;1,1,2,6;";
        auto const before = world.host.room.itemCount();
        world.host.room.set(world.host.room.newId(), two);
        CHECK(world.host.room.itemCount() == before);
    }
}

int main(int argc, char** argv) {
    int const rounds = argc > 1 ? std::atoi(argv[1]) : 200;
    uint64_t const first = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 1;
    auto const start = std::chrono::steady_clock::now();
    peopleAndSelections();
    doorIsLocked();
    for (int i = 0; i < rounds; i++) randomEdits(first + i);
    for (int i = 0; i < rounds / 4 + 1; i++) garbage(first + i);
    std::printf("room: %d checks passed in %.1f s, %d rounds from seed %llu\n", s_checks,
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), rounds, static_cast<unsigned long long>(first));
}
