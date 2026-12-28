#include "Room.hpp"
#include "Wire.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace online;

namespace {
    // Raise this when the messages change, so different versions refuse each other politely
    constexpr uint16_t PROTOCOL = 1;
    constexpr size_t BATCH = 32 * 1024;
    constexpr size_t LONGEST_NAME = 24;
    constexpr size_t LONGEST_HEADER = 900 * 1024;
    constexpr double TIME_TO_INTRODUCE = 10.0;

    enum class Message : uint8_t { Challenge = 1, Hello, Refused, Welcome, Edits, Ready, Joined, Left, Selection, Pointer };
    enum Kind : uint8_t { Set, Erase, Confirmed, Gone };

    Writer begin(Message type) { return Writer().num(type); }

    // Names end up on screen, so only plain characters get through
    std::string cleanName(std::string_view raw) {
        std::string name;
        for (char const c : raw.substr(0, LONGEST_NAME)) if (c >= ' ' && c <= '~') name += c;
        while (!name.empty() && name.back() == ' ') name.pop_back();
        return name.empty() ? "Player" : name;
    }

    // Two objects in one item would break the numbering
    bool validValue(std::string_view value) {
        auto const end = value.find(';');
        return value.size() <= Room::LONGEST_VALUE && (end == std::string_view::npos || end + 1 == value.size());
    }

    void writePlayer(Writer& out, uint32_t id, std::string_view name, Look look) {
        out.num(id).str(name).num(look);
    }
    Player readPlayer(Reader& in) {
        Player player;
        player.id = in.num<uint32_t>();
        player.name = cleanName(in.str(256));
        player.look = in.num<Look>();
        return player;
    }

    void writePointer(Writer& out, Pointer const& p) { out.num(p.x).num(p.y).num(p.rotation).num(uint8_t(p.playing)); }
    std::optional<Pointer> readPointer(Reader& in) {
        Pointer p;
        p.x = in.num<float>();
        p.y = in.num<float>();
        p.rotation = in.num<float>();
        p.playing = in.num<uint8_t>() != 0;
        bool const sane = std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.rotation);
        return in.ok() && sane ? std::optional(p) : std::nullopt;
    }

    template <class List>
    void writeSelection(Writer& out, List const& ids) {
        out.num(uint32_t(ids.size()));
        for (uint64_t const id : ids) out.num(id);
    }
    std::optional<std::unordered_set<uint64_t>> readSelection(Reader& in) {
        auto const count = in.num<uint32_t>();
        if (count > Room::MOST_SELECTED) return std::nullopt;
        std::unordered_set<uint64_t> ids;
        for (uint32_t i = 0; i < count && in.ok(); i++) ids.insert(in.num<uint64_t>());
        return in.ok() ? std::optional(std::move(ids)) : std::nullopt;
    }
}

void Room::reset() {
    m_role = Role::None;
    m_describe = nullptr;
    m_level = {};
    m_me = HOST;
    m_nextItem = 1;
    m_ready = false;
    m_expected = 0;
    m_items.clear();
    m_guests.clear();
    m_outbox.clear();
    m_players.clear();
    m_selection.clear();
    m_pointer.reset();
    m_changed.clear();
    m_changeOrder.clear();
    m_notices.clear();
}

void Room::host(Link link, std::string secret, std::string name, Look look, std::function<LevelInfo()> level) {
    this->reset();
    m_role = Role::Host;
    m_link = std::move(link);
    m_secret = std::move(secret);
    m_name = cleanName(name);
    m_look = look;
    m_describe = std::move(level);
}

void Room::join(Link link, std::string secret, std::string name, Look look) {
    this->reset();
    m_role = Role::Guest;
    m_link = std::move(link);
    m_secret = std::move(secret);
    m_name = cleanName(name);
    m_look = look;
}

void Room::close() { this->reset(); }

// Sending

void Room::flush(std::string& outbox, uint32_t peer) {
    if (outbox.empty()) return;
    m_link.send(peer, std::move(outbox), true);
    outbox.clear();
}

// Edits and confirmations share one list, because their order means something
void Room::put(std::string& outbox, uint32_t peer, uint8_t kind, uint64_t id, std::string_view value) {
    Writer out;
    if (outbox.empty()) out.num(Message::Edits);
    out.num(kind).num(id);
    if (kind == Set) out.str(value);
    outbox += out.out;
    if (outbox.size() >= BATCH) this->flush(outbox, peer);
}

void Room::sendAll(std::string const& message, bool reliable, uint32_t except) {
    for (auto& [peer, guest] : m_guests) {
        if (!guest.welcome || peer == except) continue;
        // Keeps this message behind the edits that came before it
        if (reliable) this->flush(guest.outbox, peer);
        m_link.send(peer, message, reliable);
    }
}

void Room::update(double now) {
    if (m_role == Role::Guest) return this->flush(m_outbox, HOST);
    for (auto& [peer, guest] : m_guests) {
        this->flush(guest.outbox, peer);
        if (!guest.welcome && !guest.leaving && now - guest.since > TIME_TO_INTRODUCE) {
            guest.leaving = true;
            m_link.disconnect(peer);
        }
    }
}

// Your own edits

void Room::set(uint64_t id, std::string value) {
    if (m_role == Role::None || !validValue(value)) return;
    // Your edit is newer than anything that was still waiting to be shown
    m_changed.erase(id);
    if (m_role == Role::Host) {
        for (auto& [peer, guest] : m_guests) if (guest.welcome) this->put(guest.outbox, peer, Set, id, value);
        m_items[id].value = std::move(value);
        return;
    }
    this->put(m_outbox, HOST, Set, id, value);
    auto& item = m_items[id];
    item.value = std::move(value);
    item.erased = false;
    item.unconfirmed++;
}

void Room::erase(uint64_t id) {
    auto const it = m_items.find(id);
    if (m_role == Role::None || id < FIRST_OBJECT || it == m_items.end() || it->second.erased) return;
    m_changed.erase(id);
    if (m_role == Role::Host) {
        for (auto& [peer, guest] : m_guests) if (guest.welcome) this->put(guest.outbox, peer, Erase, id);
        m_items.erase(it);
        return;
    }
    this->put(m_outbox, HOST, Erase, id);
    it->second.value.clear();
    it->second.erased = true;
    it->second.unconfirmed++;
}

void Room::select(std::vector<uint64_t> ids) {
    if (m_role == Role::None || !this->isReady()) return;
    std::ranges::sort(ids);
    if (ids.size() > MOST_SELECTED) ids.resize(MOST_SELECTED);
    if (ids == m_selection) return;
    m_selection = std::move(ids);
    if (m_role == Role::Host) {
        auto out = begin(Message::Selection).num(HOST);
        writeSelection(out, m_selection);
        return this->sendAll(out.out, true);
    }
    this->flush(m_outbox, HOST);
    auto out = begin(Message::Selection);
    writeSelection(out, m_selection);
    m_link.send(HOST, std::move(out.out), true);
}

void Room::point(Pointer pointer) {
    if (m_role == Role::None || !this->isReady() || m_pointer == pointer) return;
    m_pointer = pointer;
    auto out = begin(Message::Pointer);
    if (m_role == Role::Host) out.num(HOST);
    writePointer(out, pointer);
    if (m_role == Role::Host) this->sendAll(out.out, false);
    else m_link.send(HOST, std::move(out.out), false);
}

// Edits by others

void Room::markChanged(uint64_t id) {
    if (m_changed.insert(id).second) m_changeOrder.push_back(id);
}

void Room::postpone(uint64_t id) { this->markChanged(id); }

std::optional<uint64_t> Room::nextChange() {
    while (!m_changeOrder.empty()) {
        auto const id = m_changeOrder.front();
        m_changeOrder.pop_front();
        if (m_changed.erase(id)) return id;
    }
    return std::nullopt;
}

std::string const* Room::value(uint64_t id) const {
    auto const it = m_items.find(id);
    return it == m_items.end() || it->second.erased ? nullptr : &it->second.value;
}

Player const* Room::holder(uint64_t id) const {
    for (auto const& [_, player] : m_players) if (player.selection.contains(id)) return &player;
    return nullptr;
}

std::vector<Notice> Room::takeNotices() { return std::exchange(m_notices, {}); }

void Room::dropPlayer(uint32_t id) {
    auto const it = m_players.find(id);
    if (it == m_players.end()) return;
    m_notices.push_back({ Notice::Type::Left, it->second.name });
    m_players.erase(it);
}

// From the network

void Room::onConnected(uint32_t peer, double now) {
    if (m_role != Role::Host) return;
    auto& guest = m_guests[peer];
    guest.challenge = m_link.random(16);
    guest.since = now;
    m_link.send(peer, begin(Message::Challenge).num(PROTOCOL).raw(guest.challenge).out, true);
}

void Room::onDisconnected(uint32_t peer) {
    if (m_role != Role::Host) return;
    auto const it = m_guests.find(peer);
    if (it == m_guests.end()) return;
    bool const known = it->second.welcome;
    m_guests.erase(it);
    if (!known) return;
    this->dropPlayer(peer);
    this->sendAll(begin(Message::Left).num(peer).out, true);
}

void Room::onMessage(uint32_t peer, std::string_view data) {
    if (data.empty()) return;
    if (m_role == Role::Host) {
        auto const it = m_guests.find(peer);
        if (it != m_guests.end() && !it->second.leaving) this->onGuestMessage(peer, it->second, data);
    }
    else if (m_role == Role::Guest && peer == HOST) {
        this->onHostMessage(data);
    }
}

void Room::refuse(uint32_t peer, Guest& guest, std::string_view why) {
    guest.leaving = true;
    m_link.send(peer, begin(Message::Refused).str(why).out, true);
    m_link.disconnect(peer);
}

void Room::onHello(uint32_t peer, Guest& guest, std::string_view data) {
    Reader in(data);
    if (in.num<Message>() != Message::Hello) return this->refuse(peer, guest, "That didn't look like Claude's Plan.");
    if (in.num<uint16_t>() != PROTOCOL) {
        return this->refuse(peer, guest, "You and the host have different versions of Claude's Plan. Get the same one.");
    }
    auto const proof = in.raw(32);
    auto player = readPlayer(in);
    if (!in.ok() || proof != m_link.sign(m_secret, guest.challenge)) return this->refuse(peer, guest, "Wrong room code.");
    if (m_players.size() + 1 >= MOST_PLAYERS) return this->refuse(peer, guest, "The room is full.");

    player.id = peer;
    auto joined = begin(Message::Joined);
    writePlayer(joined, player.id, player.name, player.look);
    this->sendAll(joined.out, true);

    auto const level = m_describe();
    auto welcome = begin(Message::Welcome).num(peer).str(level.name).str(level.header).num(uint32_t(m_items.size()));
    welcome.num(uint32_t(m_players.size() + 1));
    writePlayer(welcome, HOST, m_name, m_look);
    for (auto const& [id, other] : m_players) writePlayer(welcome, id, other.name, other.look);
    m_link.send(peer, std::move(welcome.out), true);

    // From here on this guest gets every edit, so nothing falls between the copy and the edits after it
    guest.welcome = true;
    for (auto const& [id, item] : m_items) this->put(guest.outbox, peer, Set, id, item.value);
    this->flush(guest.outbox, peer);
    m_link.send(peer, begin(Message::Ready).out, true);

    auto const tellSelection = [&](uint32_t id, auto const& selection) {
        if (selection.empty()) return;
        auto out = begin(Message::Selection).num(id);
        writeSelection(out, selection);
        m_link.send(peer, std::move(out.out), true);
    };
    tellSelection(HOST, m_selection);
    for (auto const& [id, other] : m_players) tellSelection(id, other.selection);

    m_notices.push_back({ Notice::Type::Joined, player.name });
    m_players[peer] = std::move(player);
}

void Room::onGuestMessage(uint32_t peer, Guest& guest, std::string_view data) {
    if (!guest.welcome) return this->onHello(peer, guest, data);
    Reader in(data);
    auto& player = m_players[peer];
    bool good = false;
    switch (in.num<Message>()) {
        case Message::Edits:
            good = this->onGuestEdits(peer, guest, data.substr(1));
            break;
        case Message::Selection:
            if (auto selection = readSelection(in)) {
                player.selection = std::move(*selection);
                auto out = begin(Message::Selection).num(peer);
                writeSelection(out, player.selection);
                this->sendAll(out.out, true, peer);
                good = true;
            }
            break;
        case Message::Pointer:
            if (auto const pointer = readPointer(in)) {
                player.pointer = pointer;
                auto out = begin(Message::Pointer).num(peer);
                writePointer(out, *pointer);
                this->sendAll(out.out, false, peer);
                good = true;
            }
            break;
        default:
            break;
    }
    if (!good) this->refuse(peer, guest, "The connection got mixed up. Join again.");
}

bool Room::onGuestEdits(uint32_t peer, Guest& guest, std::string_view data) {
    Reader in(data);
    while (!in.done()) {
        auto const kind = in.num<uint8_t>();
        auto const id = in.num<uint64_t>();
        auto const owner = static_cast<uint32_t>(id >> 32);
        if (!in.ok()) return false;

        if (kind == Set) {
            auto const value = in.str(LONGEST_VALUE);
            if (!in.ok() || !validValue(value)) return false;
            auto it = m_items.find(id);
            if (it == m_items.end()) {
                // New numbers only go up, so an old one belongs to something that was removed
                auto const number = static_cast<uint32_t>(id);
                bool const isNew = owner == peer && number > guest.lastItem;
                if (owner != 0 && !isNew) {
                    this->put(guest.outbox, peer, Gone, id);
                    continue;
                }
                if (m_items.size() >= MOST_ITEMS) return false;
                if (isNew) guest.lastItem = number;
                it = m_items.try_emplace(id).first;
            }
            it->second.value = value;
            for (auto& [other, them] : m_guests) if (them.welcome && other != peer) this->put(them.outbox, other, Set, id, value);
        }
        else if (kind == Erase) {
            if (owner == 0) return false;
            if (!m_items.erase(id)) {
                this->put(guest.outbox, peer, Gone, id);
                continue;
            }
            for (auto& [other, them] : m_guests) if (them.welcome && other != peer) this->put(them.outbox, other, Erase, id);
        }
        else return false;

        this->markChanged(id);
        this->put(guest.outbox, peer, Confirmed, id);
    }
    return in.ok();
}

bool Room::onHostMessage(std::string_view data) {
    Reader in(data);
    switch (in.num<Message>()) {
        case Message::Challenge: {
            auto const protocol = in.num<uint16_t>();
            auto const challenge = in.raw(16);
            if (!in.ok()) return false;
            if (protocol != PROTOCOL) {
                m_notices.push_back({ Notice::Type::Refused, "You and the host have different versions of Claude's Plan. Get the same one." });
                return false;
            }
            auto out = begin(Message::Hello).num(PROTOCOL).raw(m_link.sign(m_secret, challenge));
            writePlayer(out, 0, m_name, m_look);
            m_link.send(HOST, std::move(out.out), true);
            return true;
        }
        case Message::Refused: {
            std::string const why(in.str(300));
            m_notices.push_back({ Notice::Type::Refused, in.ok() ? why : "The host refused." });
            return true;
        }
        case Message::Welcome: {
            if (m_me != HOST) return false;
            auto const me = in.num<uint32_t>();
            LevelInfo level { cleanName(in.str(256)), std::string(in.str(LONGEST_HEADER)) };
            auto const expected = in.num<uint32_t>();
            auto const count = in.num<uint32_t>();
            if (!in.ok() || me <= HOST || count > MOST_PLAYERS) return false;
            for (uint32_t i = 0; i < count; i++) {
                auto player = readPlayer(in);
                if (!in.ok()) return false;
                m_players[player.id] = std::move(player);
            }
            m_me = me;
            m_level = std::move(level);
            m_expected = expected;
            m_notices.push_back({ Notice::Type::Welcome, {} });
            return true;
        }
        case Message::Edits:
            return this->onHostEdits(data.substr(1));
        case Message::Ready:
            m_ready = true;
            return true;
        case Message::Joined: {
            auto player = readPlayer(in);
            if (!in.ok()) return false;
            m_notices.push_back({ Notice::Type::Joined, player.name });
            m_players[player.id] = std::move(player);
            return true;
        }
        case Message::Left:
            this->dropPlayer(in.num<uint32_t>());
            return in.ok();
        case Message::Selection: {
            auto const it = m_players.find(in.num<uint32_t>());
            auto selection = readSelection(in);
            if (it == m_players.end() || !selection) return false;
            it->second.selection = std::move(*selection);
            return true;
        }
        case Message::Pointer: {
            auto const it = m_players.find(in.num<uint32_t>());
            auto const pointer = readPointer(in);
            if (it == m_players.end() || !pointer) return false;
            it->second.pointer = pointer;
            return true;
        }
        default:
            return false;
    }
}

bool Room::onHostEdits(std::string_view data) {
    Reader in(data);
    while (!in.done()) {
        auto const kind = in.num<uint8_t>();
        auto const id = in.num<uint64_t>();
        auto const value = kind == Set ? in.str(LONGEST_VALUE) : std::string_view();
        if (!in.ok() || kind > Gone) return false;
        auto const it = m_items.find(id);

        if (kind == Confirmed || kind == Gone) {
            if (it == m_items.end() || it->second.unconfirmed == 0) continue;
            if (--it->second.unconfirmed > 0) continue;
            // Someone removed it before your edit arrived
            if (kind == Gone && !it->second.erased) this->markChanged(id);
            if (kind == Gone || it->second.erased) m_items.erase(it);
            continue;
        }

        // Older than an edit of yours that is still on its way
        if (it != m_items.end() && it->second.unconfirmed > 0) continue;
        if (kind == Set) {
            if (!validValue(value) || (it == m_items.end() && m_items.size() >= MOST_ITEMS)) return false;
            m_items[id].value = value;
            this->markChanged(id);
        }
        else if (it != m_items.end() && id >= FIRST_OBJECT) {
            m_items.erase(it);
            this->markChanged(id);
        }
    }
    return in.ok();
}
