// Connects a shared Room to the level editor: finds out what you changed, and shows what others did.
//
// It compares the level with how it looked a moment ago instead of hooking every button that can
// change something, so undo, paste, and tools from other mods are picked up too.
//
// How colours and settings are read and applied is based on ZyyeDev's Multiplayer Editor (MIT).
// See online/THIRD-PARTY.md.

#include "Collab.hpp"
#include "Menu.hpp"

#include <Room.hpp>
#include <Transport.hpp>

#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <charconv>
#include <chrono>
#include <deque>
#include <map>
#include <unordered_map>
#include <unordered_set>

using namespace geode::prelude;
using namespace std::chrono_literals;
using online::NetEvent;
using online::Notice;
using online::Room;

namespace {
    using Clock = std::chrono::steady_clock;

    // Items that aren't objects
    constexpr uint64_t SETTINGS = 1;
    constexpr uint64_t SONG = 2;
    constexpr uint64_t COLORS = 0x1000; // plus the channel

    constexpr std::array PLAYER_COLORS {
        ccColor3B { 217, 119, 87 }, ccColor3B { 80, 160, 255 }, ccColor3B { 110, 210, 120 }, ccColor3B { 255, 200, 60 },
        ccColor3B { 230, 120, 230 }, ccColor3B { 70, 215, 200 }, ccColor3B { 255, 110, 110 }, ccColor3B { 175, 145, 255 },
    };
    ccColor3B colorOf(uint32_t player) { return PLAYER_COLORS[player % PLAYER_COLORS.size()]; }

    std::string_view cut(std::string_view& text, char separator) {
        auto const end = text.find(separator);
        auto const part = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        return part;
    }

    template <class T>
    T number(std::string_view text, T fallback = {}) {
        T value = fallback;
        auto const result = std::from_chars(text.data(), text.data() + text.size(), value);
        return result.ec == std::errc() ? value : fallback;
    }

    // How far an object moved, if moving is the only thing that happened to it
    std::optional<CCPoint> onlyMoved(std::string_view from, std::string_view to) {
        CCPoint by { 0.f, 0.f };
        while (!from.empty() && !to.empty()) {
            auto const key = cut(from, ',');
            if (key != cut(to, ',')) return std::nullopt;
            auto const before = cut(from, ',');
            auto const after = cut(to, ',');
            if (before == after) continue;
            float const distance = number<float>(after) - number<float>(before);
            if (key == "2") by.x = distance;
            else if (key == "3") by.y = distance;
            else return std::nullopt;
        }
        if (!from.empty() || !to.empty()) return std::nullopt;
        return by;
    }

    // Channels that belong to the level. The others follow each player's own icon, or never change.
    bool isLevelColor(int channel) {
        return (channel >= 1 && channel <= 999) || (channel >= 1000 && channel <= 1004) || channel == 1009 || channel == 1013 || channel == 1014;
    }

    std::string colorText(ColorAction* action) {
        auto const& from = action->m_fromColor;
        auto const& to = action->m_toColor;
        auto const& hsv = action->m_copyHSV;
        return fmt::format(
            "{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}",
            from.r, from.g, from.b, to.r, to.g, to.b, action->m_fromOpacity, action->m_toOpacity,
            int(action->m_blending), int(action->m_copyOpacity), int(action->m_legacyHSV),
            int(hsv.absoluteSaturation), int(hsv.absoluteBrightness), hsv.h, hsv.s, hsv.v, action->m_copyID, action->m_playerColor
        );
    }

    void applyColor(ColorAction* action, std::string_view text) {
        auto const byte = [&] { return static_cast<GLubyte>(std::clamp(number<int>(cut(text, ',')), 0, 255)); };
        auto const flag = [&] { return number<int>(cut(text, ',')) != 0; };
        auto const real = [&](float min, float max) { return std::clamp(number<float>(cut(text, ',')), min, max); };
        auto& from = action->m_fromColor;
        auto& to = action->m_toColor;
        from.r = byte(); from.g = byte(); from.b = byte();
        to.r = byte(); to.g = byte(); to.b = byte();
        action->m_fromOpacity = real(0.f, 1.f);
        action->m_toOpacity = real(0.f, 1.f);
        action->m_blending = flag();
        action->m_copyOpacity = flag();
        action->m_legacyHSV = flag();
        auto& hsv = action->m_copyHSV;
        hsv.absoluteSaturation = flag();
        hsv.absoluteBrightness = flag();
        hsv.h = real(-360.f, 360.f);
        hsv.s = real(-10.f, 10.f);
        hsv.v = real(-10.f, 10.f);
        action->m_copyID = std::clamp(number<int>(cut(text, ',')), 0, 1101);
        action->m_playerColor = std::clamp(number<int>(cut(text, ',')), -1, 2);
        action->m_color = to;
        action->m_currentOpacity = action->m_toOpacity;
    }

    void copySettings(LevelSettingsObject* to, LevelSettingsObject* from) {
        #define COPY(name) to->name = from->name
        COPY(m_startMode); COPY(m_startSpeed); COPY(m_startMini); COPY(m_startDual); COPY(m_mirrorMode);
        COPY(m_rotateGameplay); COPY(m_twoPlayerMode); COPY(m_platformerMode); COPY(m_songOffset); COPY(m_fadeIn);
        COPY(m_fadeOut); COPY(m_backgroundIndex); COPY(m_groundIndex); COPY(m_middleGroundIndex); COPY(m_fontIndex);
        COPY(m_groundLineIndex); COPY(m_isFlipped); COPY(m_reverseGameplay); COPY(m_guidelineString);
        COPY(m_propertykA23); COPY(m_propertykA24); COPY(m_noTimePenalty); COPY(m_propertykA44); COPY(m_resetCamera);
        COPY(m_spawnGroup); COPY(m_player2SpawnGroup); COPY(m_allowMultiRotation); COPY(m_enablePlayerSqueeze);
        COPY(m_fixGravityBug); COPY(m_fixNegativeScale); COPY(m_fixRobotJump); COPY(m_dynamicLevelHeight);
        COPY(m_sortGroups); COPY(m_fixRadiusCollision); COPY(m_enable22Changes); COPY(m_allowStaticRotate);
        COPY(m_reverseSync); COPY(m_decreaseBoostSlide); COPY(m_enableImpulseFix); COPY(m_freeMode);
        #undef COPY
    }

    // Every object starts with its type. Anything else would only confuse the game.
    bool looksLikeObject(std::string_view text) {
        if (!std::ranges::all_of(text, [](char c) { return c >= ' ' && c <= '~'; })) return false;
        if (cut(text, ',') != "1") return false;
        int const type = number<int>(cut(text, ','));
        return type > 0 && type < 10'000;
    }

    bool inTransition() { return typeinfo_cast<CCTransitionScene*>(CCDirector::get()->getRunningScene()) != nullptr; }

    // The same way the game does it when you save
    std::string packLevel(std::string const& text) { return ZipUtils::compressString(text, false, -1, 11); }

    void notify(std::string const& text, NotificationIcon icon = NotificationIcon::Info) {
        Notification::create(text, icon, 2.f)->show();
    }

    // Sits in the editor and tells us when the editor goes away
    struct EditorAnchor : CCNode {
        void cleanup() override;
        static EditorAnchor* create() {
            auto node = new EditorAnchor();
            node->init();
            node->autorelease();
            return node;
        }
    };

    class Collab final : public CCObject {
    public:
        static Collab& get() {
            // Never destroyed, because the network can still be busy while the game closes
            static auto* const instance = new Collab();
            return *instance;
        }

        void openRoom() {
            if (m_state != State::Idle) return;
            auto editor = LevelEditorLayer::get();
            if (!editor || inTransition()) return this->say("Open one of your levels in the editor first.", true);
            this->backUp(editor);

            m_code = online::makeCode();
            auto keys = online::deriveKeys(m_code);
            m_room.host(this->link(), keys.proof, myName(), myLook(), [this] {
                auto const level = m_editor ? m_editor->m_level : nullptr;
                return online::LevelInfo {
                    level ? std::string(level->m_levelName) : "Level",
                    m_editor ? std::string(m_editor->m_levelSettings->getSaveString()) : "",
                };
            });
            this->begin(State::Active);
            this->attach(editor);
            m_net.host(std::move(keys));
        }

        void joinRoom(std::string const& typed, std::string address) {
            if (m_state != State::Idle) return;
            if (LevelEditorLayer::get() || PlayLayer::get()) return this->say("Leave this level first, then join.", true);
            auto const code = online::cleanCode(typed);
            if (code.empty()) return this->say("A room code has 8 letters and numbers, like ABCD-EFGH.", true);
            std::erase(address, ' ');

            m_code = code;
            auto keys = online::deriveKeys(code);
            m_room.join(this->link(), keys.proof, myName(), myLook());
            this->begin(State::Joining);
            if (address.empty()) m_net.join(std::move(keys));
            else m_net.joinAddress(std::move(address));
        }

        // Safe to call at any time
        void leave(std::string text, bool problem = false) {
            m_net.stop();
            m_room.close();
            m_state = State::Idle;
            m_code.clear();
            m_openEditor = false;
            this->detach();
            this->say(std::move(text), problem);
        }

        void copyCode() {
            if (!m_code.empty()) geode::utils::clipboard::write(online::prettyCode(m_code));
        }
        bool copyAddress() {
            auto const address = m_net.publicAddress();
            if (!address.empty()) geode::utils::clipboard::write(address);
            return !address.empty();
        }

        // You pressed a button that leaves the editor. The game may take objects away before the
        // screen changes, and nobody else should see that.
        void onEditorLeaving() { m_quietUntil = Clock::now() + 3s; }

        void onEditorClosed(EditorAnchor* anchor) {
            if (anchor != m_anchor) return;
            // The editor cleans up the nodes in it by itself
            m_anchor = nullptr;
            m_editor = nullptr;
            this->leave(m_room.isHost() ? "The room closed, because you left the editor." : "You left the room.");
        }

        ui::Online view() const {
            ui::Online out;
            out.inEditor = LevelEditorLayer::get() != nullptr;
            out.inLevel = PlayLayer::get() != nullptr;
            out.status = m_status;
            out.problem = m_problem;
            if (m_state == State::Idle) return out;

            out.state = m_state == State::Joining ? ui::Online::State::Joining
                : m_room.isHost() ? ui::Online::State::Hosting : ui::Online::State::Guest;
            out.code = online::prettyCode(m_code);
            if (m_state == State::Active) {
                out.people.push_back({ myName() + " (you)", toHex(colorOf(m_room.me())), m_room.isHost() ? "Host" : "" });
                for (auto const& [id, player] : m_room.others()) {
                    bool const testing = player.pointer && player.pointer->playing;
                    out.people.push_back({ player.name, toHex(colorOf(id)), testing ? "Playtesting" : id == Room::HOST ? "Host" : "" });
                }
            }
            return out;
        }

        void update(float dt) override {
            if (m_state == State::Idle) return;
            this->readNetwork();
            if (m_state == State::Idle) return;
            if (m_openEditor && !inTransition()) this->openGuestEditor();
            if (m_state == State::Active && m_editor) this->updateEditor(dt);
            m_room.update(this->seconds());
        }

    private:
        enum class State { Idle, Joining, Active };

        struct Tracked {
            uint64_t id;
            std::string saved; // how the object looked when we last checked
            uint32_t seen = 0;
        };
        struct Avatar {
            CCNode* root = nullptr;
            CCNode* arrow = nullptr;
            CCNode* icon = nullptr;
            CCLabelBMFont* name = nullptr;
            CCPoint shown;
        };

        State m_state = State::Idle;
        std::string m_status;
        bool m_problem = false;
        std::string m_code;
        std::string m_refusal;
        online::Transport m_net;
        Room m_room;
        Clock::time_point const m_epoch = Clock::now();
        bool m_openEditor = false;

        LevelEditorLayer* m_editor = nullptr;
        EditorAnchor* m_anchor = nullptr;
        CCDrawNode* m_marks = nullptr;
        CCLabelBMFont* m_loadingLabel = nullptr;
        std::map<uint32_t, Avatar> m_avatars;
        bool m_loaded = false;

        std::unordered_map<uint64_t, Ref<GameObject>> m_objects;
        std::unordered_map<GameObject*, Tracked> m_tracked;
        std::map<uint64_t, std::string> m_settings; // like Tracked::saved, for everything that isn't an object
        std::vector<Ref<GameObject>> m_lastSelected;
        std::unordered_set<uint64_t> m_held;
        // Removed objects stay alive for a while, in case an open popup still uses one
        std::deque<Ref<GameObject>> m_retired;
        std::unordered_set<CCObject*> m_stale;

        uint32_t m_pass = 0;
        size_t m_sweep = 0;
        size_t m_selectionSweep = 0;
        unsigned m_lastCount = 0;
        std::optional<Clock::time_point> m_emptySince;
        Clock::time_point m_quietUntil;
        Clock::time_point m_lastTest;
        Clock::time_point m_nextScan;
        Clock::time_point m_nextFullPass;
        Clock::time_point m_nextSettings;
        Clock::time_point m_nextPointer;
        Clock::time_point m_nextMarks;
        Clock::time_point m_nextWarning;

        static std::string myName() {
            std::string const account = GJAccountManager::get()->m_username;
            if (!account.empty()) return account;
            std::string const name = GameManager::get()->m_playerName;
            return name.empty() ? "Player" : name;
        }
        static online::Look myLook() {
            auto gm = GameManager::get();
            return { gm->getPlayerFrame(), gm->getPlayerColor(), gm->getPlayerColor2() };
        }
        static unsigned toHex(ccColor3B c) { return c.r << 16 | c.g << 8 | c.b; }

        double seconds() const { return std::chrono::duration<double>(Clock::now() - m_epoch).count(); }

        void say(std::string text, bool problem = false) {
            m_status = std::move(text);
            m_problem = problem;
        }

        Room::Link link() {
            return {
                .send = [this](uint32_t peer, std::string data, bool reliable) { m_net.send(peer, std::move(data), reliable); },
                .disconnect = [this](uint32_t peer) { m_net.disconnect(peer); },
                .random = online::randomBytes,
                .sign = online::hmac,
            };
        }

        void begin(State state) {
            m_state = state;
            m_refusal.clear();
            this->say("");
            // Does nothing if it is already running
            CCScheduler::get()->scheduleUpdateForTarget(this, 0, false);
        }

        // Keeps a copy of your level from before anyone else touched it
        void backUp(LevelEditorLayer* editor) {
            auto const level = editor->m_level;
            if (!level) return;
            std::string const name = std::string(level->m_levelName) + " backup";
            std::string const text = packLevel(editor->getLevelString());
            // Never replaces a level, not even an older backup. That one may be the good one.
            std::unordered_set<std::string> taken;
            for (auto other : CCArrayExt<GJGameLevel*>(LocalLevelManager::get()->m_localLevels)) {
                std::string const theirs = other->m_levelName;
                if (other == level || !theirs.starts_with(name)) continue;
                if (std::string(other->m_levelString) == text) return;
                taken.insert(theirs);
            }
            auto const copy = GameLevelManager::get()->createNewLevel();
            if (!copy) return;
            std::string free = name;
            for (int i = 2; taken.contains(free); i++) free = fmt::format("{} {}", name, i);
            copy->m_levelName = free;
            copy->m_levelString = text;
            copy->m_songID = level->m_songID;
            copy->m_audioTrack = level->m_audioTrack;
            copy->m_songIDs = level->m_songIDs;
            copy->m_sfxIDs = level->m_sfxIDs;
        }

        // Network

        void readNetwork() {
            for (auto const& event : m_net.poll()) {
                switch (event.type) {
                    case NetEvent::Type::Status:
                        this->say(event.text);
                        break;
                    case NetEvent::Type::Connected:
                        m_room.onConnected(event.peer, this->seconds());
                        break;
                    case NetEvent::Type::Message:
                        m_room.onMessage(event.peer, event.text);
                        break;
                    case NetEvent::Type::Failed:
                        return this->lose(event.text);
                    case NetEvent::Type::Disconnected:
                        if (m_room.isHost()) {
                            m_room.onDisconnected(event.peer);
                            break;
                        }
                        this->readNotices();
                        return this->lose(
                            !m_refusal.empty() ? m_refusal : "The room closed, or the connection dropped. You still have your copy of the level."
                        );
                }
            }
            this->readNotices();
        }

        void lose(std::string const& why) {
            // The menu is usually closed by now, so say it on screen too
            if (m_state == State::Active) notify(m_room.isHost() ? "The room closed" : "You're no longer in the room", NotificationIcon::Warning);
            this->leave(why, true);
        }

        void readNotices() {
            for (auto const& notice : m_room.takeNotices()) {
                switch (notice.type) {
                    case Notice::Type::Welcome: m_openEditor = true; break;
                    case Notice::Type::Joined: notify(notice.text + " joined", NotificationIcon::Success); break;
                    case Notice::Type::Left: notify(notice.text + " left"); break;
                    case Notice::Type::Refused: m_refusal = notice.text; break;
                }
            }
        }

        void openGuestEditor() {
            m_openEditor = false;
            if (LevelEditorLayer::get() || PlayLayer::get()) return this->leave("You opened a level, so joining was cancelled.", true);

            auto level = GameLevelManager::get()->createNewLevel();
            if (!level) return this->leave("Couldn't make a level for this room.", true);
            level->m_levelName = m_room.level().name + " online";
            level->m_levelString = packLevel(m_room.level().header + ";");

            auto scene = LevelEditorLayer::scene(level, false);
            auto editor = scene ? scene->getChildByType<LevelEditorLayer>(0) : nullptr;
            if (!editor) return this->leave("Couldn't open the editor.", true);
            m_state = State::Active;
            this->say("");
            setMenuVisible(false);
            this->attach(editor);
            CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, scene));
        }

        // Editor

        void attach(LevelEditorLayer* editor) {
            m_editor = editor;
            m_loaded = m_room.isHost();
            m_quietUntil = m_nextScan = m_nextFullPass = m_nextSettings = m_nextPointer = m_nextMarks = m_nextWarning = Clock::now();
            m_anchor = EditorAnchor::create();
            editor->addChild(m_anchor);
            m_marks = CCDrawNode::create();
            editor->m_objectLayer->addChild(m_marks, 99'998);

            m_settings = this->readSettings();
            if (!m_room.isHost()) return;
            for (auto const& [id, text] : m_settings) m_room.set(id, text);
            this->findNewAndGone();
        }

        void detach() {
            // Take the anchor out of our hands first, so its goodbye isn't mistaken for the editor closing
            auto const anchor = std::exchange(m_anchor, nullptr);
            if (std::exchange(m_editor, nullptr)) {
                for (auto const& [_, avatar] : m_avatars) avatar.root->removeFromParent();
                if (m_marks) m_marks->removeFromParent();
                if (m_loadingLabel) m_loadingLabel->removeFromParent();
                if (anchor) anchor->removeFromParent();
            }
            m_marks = nullptr;
            m_loadingLabel = nullptr;
            m_avatars.clear();
            m_objects.clear();
            m_tracked.clear();
            m_settings.clear();
            m_lastSelected.clear();
            m_held.clear();
            m_retired.clear();
            m_stale.clear();
            m_lastCount = 0;
            m_emptySince.reset();
        }

        void updateEditor(float dt) {
            auto const now = Clock::now();
            bool const testing = m_editor->m_playbackMode != PlaybackMode::Not;
            // Gives the game a moment to put everything back
            if (testing) m_lastTest = now;
            bool const quiet = now < m_quietUntil || inTransition();
            bool const settled = now - m_lastTest > 250ms;
            // Triggers move things around during a playtest, and that isn't editing
            if (!quiet && settled && !m_editor->m_editorUI->m_playbackActive) {
                this->applyChanges();
                if (m_loaded && now >= m_nextScan) {
                    m_nextScan = now + 100ms;
                    this->scan();
                }
            }
            if (quiet) return;
            this->updateLoading();
            if (now >= m_nextPointer) {
                m_nextPointer = now + 66ms;
                this->sendPointer(testing);
            }
            this->drawAvatars(dt);
            if (now >= m_nextMarks) {
                m_nextMarks = now + 100ms;
                this->drawMarks();
            }
        }

        bool popupOpen() const {
            auto const holdsPopup = [](CCNode* parent) {
                if (!parent) return false;
                for (auto child : CCArrayExt<CCNode*>(parent->getChildren())) {
                    if (typeinfo_cast<FLAlertLayer*>(child) || typeinfo_cast<GJDropDownLayer*>(child)) return true;
                }
                return false;
            };
            return holdsPopup(CCDirector::get()->getRunningScene()) || holdsPopup(m_editor) || holdsPopup(m_editor->m_editorUI);
        }

        // What others did

        void applyChanges() {
            if (m_room.changesLeft() == 0) return;
            bool const popup = this->popupOpen();
            std::vector<uint64_t> settings;
            std::vector<uint64_t> later;
            auto const until = Clock::now() + (m_loaded ? 4ms : 12ms);
            for (int count = 1; auto const id = m_room.nextChange(); count++) {
                if (*id < Room::FIRST_OBJECT) {
                    // An open popup shows settings that would change under your hands
                    if (popup) later.push_back(*id);
                    else if (this->showSetting(*id)) settings.push_back(*id);
                }
                else if (!this->showObject(*id, popup)) later.push_back(*id);
                if (count % 8 == 0 && Clock::now() > until) break;
            }
            for (auto const id : later) m_room.postpone(id);
            if (!settings.empty()) {
                m_editor->levelSettingsUpdated();
                m_editor->updateObjectColors(m_editor->m_objects);
                // Remember what the game made of it. If that differs a little from what was sent, it isn't
                // an edit of yours, and sending it back would start an endless echo.
                auto now = this->readSettings();
                for (auto const id : settings) m_settings[id] = std::move(now[id]);
            }
            this->forgetUndo();
        }

        // False if it has to wait
        bool showObject(uint64_t id, bool popup) {
            auto const value = m_room.value(id);
            auto const it = m_objects.find(id);
            if (it == m_objects.end()) {
                if (value) this->create(id, *value);
                return true;
            }
            GameObject* const object = it->second;
            auto& tracked = m_tracked.at(object);
            if (value && *value == tracked.saved) return true;
            bool const selected = object->m_isSelected;
            if (selected && popup) return false;

            if (value) {
                // Moving is by far the most common edit, and this keeps the same object
                if (auto const by = onlyMoved(tracked.saved, *value)) {
                    m_editor->m_editorUI->moveObject(object, *by);
                    tracked.saved = object->getSaveString(m_editor);
                    return true;
                }
            }
            // You deleted it a moment ago, and the next scan will tell everyone
            if (!m_editor->m_objects->containsObject(object)) return true;
            this->remove(id);
            if (!value) return true;
            auto const made = this->create(id, *value);
            if (made && selected) m_editor->m_editorUI->selectObject(made, true);
            return true;
        }

        GameObject* create(uint64_t id, std::string const& value) {
            if (!looksLikeObject(value)) return nullptr;
            auto const made = m_editor->createObjectsFromString(value, true, true);
            auto const object = made && made->count() ? typeinfo_cast<GameObject*>(made->objectAtIndex(0)) : nullptr;
            if (!object) return nullptr;
            this->link(object);
            this->track(object, id);
            return object;
        }

        // The game only fills in its lists of linked objects when a level loads
        void link(GameObject* object) {
            int const group = object->m_linkedGroup;
            if (group <= 0) return;
            auto members = m_editor->getStickyGroup(group);
            if (!members) {
                members = CCArray::create();
                m_editor->m_linkedGroupDict->setObject(members, group);
            }
            if (!members->containsObject(object)) members->addObject(object);
        }

        void track(GameObject* object, uint64_t id) {
            m_objects.insert_or_assign(id, Ref(object));
            m_tracked.insert_or_assign(object, Tracked { id, object->getSaveString(m_editor), m_pass });
        }

        void remove(uint64_t id) {
            auto const it = m_objects.find(id);
            Ref<GameObject> const object = it->second;
            m_tracked.erase(object.data());
            m_objects.erase(it);
            if (object->m_isSelected) m_editor->m_editorUI->deselectObject(object);
            m_editor->removeFromStickyGroup(object);
            m_editor->removeObject(object, true);
            m_stale.insert(object.data());
            m_retired.push_back(object);
            if (m_retired.size() > 3000) m_retired.pop_front();
        }

        // Undoing something that involves an object that no longer exists would bring back a ghost of it
        void forgetUndo() {
            if (m_stale.empty()) return;
            auto const involved = [this](UndoObject* undo) {
                if (undo->m_objectCopy && m_stale.contains(undo->m_objectCopy->m_object)) return true;
                for (auto object : CCArrayExt<CCObject*>(undo->m_objects)) {
                    if (undo->m_command == UndoCommand::Transform) object = static_cast<GameObjectCopy*>(object)->m_object;
                    if (m_stale.contains(object)) return true;
                }
                return false;
            };
            for (auto list : { m_editor->m_undoObjects, m_editor->m_redoObjects }) {
                for (int i = list ? static_cast<int>(list->count()) - 1 : -1; i >= 0; i--) {
                    if (involved(static_cast<UndoObject*>(list->objectAtIndex(i)))) list->removeObjectAtIndex(i);
                }
            }
            m_stale.clear();
        }

        // What you did

        void scan() {
            auto const now = Clock::now();
            // Going through everything is quick, but not free
            if (m_editor->m_objects->count() != m_lastCount || now >= m_nextFullPass) {
                m_nextFullPass = now + 500ms;
                this->findNewAndGone();
            }
            this->scanSelection();
            this->sweep(m_editor->m_objects, m_sweep, 2ms);
            if (now >= m_nextSettings) {
                m_nextSettings = now + 300ms;
                for (auto& [id, text] : this->readSettings()) {
                    auto& last = m_settings[id];
                    if (last == text) continue;
                    last = text;
                    m_room.set(id, text);
                }
            }
        }

        void findNewAndGone() {
            // An empty level is more likely to be the editor closing than someone deleting everything
            if (m_editor->m_objects->count() > 0 || m_tracked.empty()) m_emptySince.reset();
            else if (!m_emptySince) m_emptySince = Clock::now();
            if (m_emptySince && Clock::now() - *m_emptySince < 1s) return;

            m_pass++;
            for (auto object : CCArrayExt<GameObject*>(m_editor->m_objects)) {
                auto const it = m_tracked.find(object);
                if (it != m_tracked.end()) {
                    it->second.seen = m_pass;
                    continue;
                }
                auto const id = m_room.newId();
                this->track(object, id);
                m_room.set(id, m_tracked.at(object).saved);
            }
            m_lastCount = m_editor->m_objects->count();
            if (m_tracked.size() == m_lastCount) return;
            std::erase_if(m_tracked, [this](auto const& entry) {
                if (entry.second.seen == m_pass) return false;
                m_room.erase(entry.second.id);
                m_objects.erase(entry.second.id);
                return true;
            });
        }

        void check(GameObject* object) {
            auto const it = m_tracked.find(object);
            if (it == m_tracked.end()) return;
            std::string now = object->getSaveString(m_editor);
            if (now == it->second.saved) return;
            it->second.saved = now;
            m_room.set(it->second.id, std::move(now));
        }

        // Checks as many objects as fit in the time, and continues there next time
        void sweep(CCArray* list, size_t& next, std::chrono::milliseconds limit) {
            size_t const count = list ? list->count() : 0;
            auto const until = Clock::now() + limit;
            for (size_t i = 0; i < count; i++) {
                if (next >= count) next = 0;
                this->check(static_cast<GameObject*>(list->objectAtIndex(next++)));
                if (i % 16 == 15 && Clock::now() > until) return;
            }
        }

        void scanSelection() {
            auto ui = m_editor->m_editorUI;
            // Things you just let go of may have changed right before that
            for (auto const& object : m_lastSelected) this->check(object);
            m_lastSelected.clear();

            auto const selected = ui->getSelectedObjects();
            std::vector<uint64_t> ids;
            std::vector<Ref<GameObject>> taken;
            std::string by;
            for (auto object : CCArrayExt<GameObject*>(selected)) {
                auto const it = m_tracked.find(object);
                if (it == m_tracked.end()) continue;
                auto const id = it->second.id;
                // Whoever selected it first keeps it. If you both did at once, the lower number wins.
                auto const holder = m_room.holder(id);
                if (holder && (!m_held.contains(id) || holder->id < m_room.me())) {
                    taken.push_back(object);
                    by = holder->name;
                    continue;
                }
                ids.push_back(id);
                if (m_lastSelected.size() < 500) m_lastSelected.push_back(object);
            }
            for (auto const& object : taken) ui->deselectObject(object);
            if (!taken.empty() && Clock::now() >= m_nextWarning) {
                m_nextWarning = Clock::now() + 3s;
                notify(by + " is editing that", NotificationIcon::Warning);
            }
            if (ids.size() > m_lastSelected.size()) this->sweep(selected, m_selectionSweep, 3ms);
            m_held = { ids.begin(), ids.end() };
            m_room.select(std::move(ids));
        }

        // Settings, song and colours

        std::map<uint64_t, std::string> readSettings() const {
            std::map<uint64_t, std::string> out;
            std::string settings = m_editor->m_levelSettings->getSaveString();
            // Colours are shared one by one, and the colour page is only about your own menu
            for (std::string_view const key : { "kS38,", "kS39," }) {
                auto const start = settings.find(key);
                if (start == std::string::npos) continue;
                auto const end = settings.find(',', start + key.size());
                settings.erase(start, end == std::string::npos ? end : end + 1 - start);
            }
            out[SETTINGS] = std::move(settings);
            if (auto const level = m_editor->m_level) {
                out[SONG] = fmt::format(
                    "{}|{}|{}|{}", level->m_songID, level->m_audioTrack, std::string(level->m_songIDs), std::string(level->m_sfxIDs)
                );
            }
            if (auto const colors = this->colorManagers(); !colors.empty()) {
                auto const& list = colors[0]->m_colorActionVector;
                for (size_t channel = 0; channel < list.size(); channel++) {
                    if (list[channel] && isLevelColor(static_cast<int>(channel))) out[COLORS + channel] = colorText(list[channel]);
                }
            }
            return out;
        }

        // The settings' own colours come first, because those are what the colour menu changes
        std::vector<GJEffectManager*> colorManagers() const {
            std::vector<GJEffectManager*> out;
            if (auto const first = m_editor->m_levelSettings->m_effectManager) out.push_back(first);
            if (auto const second = m_editor->m_effectManager; second && (out.empty() || out[0] != second)) out.push_back(second);
            return out;
        }

        // True if the game has to redraw its colours and background
        bool showSetting(uint64_t id) {
            auto const value = m_room.value(id);
            if (!value || m_settings[id] == *value) return false;

            if (id == SETTINGS) {
                auto const settings = LevelSettingsObject::objectFromString(*value);
                if (!settings) return false;
                copySettings(m_editor->m_levelSettings, settings);
            }
            else if (id == SONG) {
                auto const level = m_editor->m_level;
                if (!level) return false;
                std::string_view text = *value;
                int const song = number<int>(cut(text, '|'));
                level->m_songID = std::max(song, 0);
                level->m_audioTrack = std::clamp(number<int>(cut(text, '|')), 0, 1000);
                level->m_songIDs = std::string(cut(text, '|'));
                level->m_sfxIDs = std::string(cut(text, '|'));
                auto const music = MusicDownloadManager::sharedState();
                if (song > 0 && !music->isSongDownloaded(song)) {
                    notify("Downloading the level's song");
                    music->downloadCustomSong(song);
                }
            }
            else {
                int const channel = static_cast<int>(id - COLORS);
                if (id < COLORS || !isLevelColor(channel)) return false;
                for (auto const manager : this->colorManagers()) {
                    auto const action = manager->getColorAction(channel);
                    if (!action) continue;
                    applyColor(action, *value);
                    manager->colorActionChanged(action);
                    manager->updateColorAction(action);
                }
            }
            return true;
        }

        // Seeing each other

        void sendPointer(bool testing) {
            online::Pointer pointer;
            if (testing && m_editor->m_player1) {
                auto const player = m_editor->m_player1;
                pointer = { player->getPositionX(), player->getPositionY(), player->getRotation(), true };
            }
            else {
                auto const at = m_editor->m_objectLayer->convertToNodeSpace(geode::cocos::getMousePos());
                pointer = { at.x, at.y, 0.f, false };
            }
            m_room.point(pointer);
        }

        Avatar makeAvatar(online::Player const& player) {
            auto const gm = GameManager::get();
            auto const color = colorOf(player.id);
            Avatar avatar;
            avatar.root = CCNode::create();

            auto arrow = CCDrawNode::create();
            std::array points { ccp(0.f, 0.f), ccp(0.f, -15.f), ccp(10.6f, -10.6f) };
            arrow->drawPolygon(points.data(), points.size(), ccc4FFromccc3B(color), 0.8f, { 1.f, 1.f, 1.f, 1.f });
            avatar.arrow = arrow;
            avatar.root->addChild(arrow);

            auto icon = SimplePlayer::create(std::clamp(player.look.icon, 1, std::max(1, gm->countForType(IconType::Cube))));
            icon->setColor(gm->colorForIdx(std::clamp(player.look.color1, 0, 106)));
            icon->setSecondColor(gm->colorForIdx(std::clamp(player.look.color2, 0, 106)));
            avatar.icon = icon;
            avatar.root->addChild(icon);

            avatar.name = CCLabelBMFont::create(player.name.c_str(), "bigFont.fnt");
            avatar.name->setScale(0.3f);
            avatar.name->setColor(color);
            avatar.root->addChild(avatar.name);

            m_editor->m_objectLayer->addChild(avatar.root, 99'999);
            return avatar;
        }

        void drawAvatars(float dt) {
            auto const& players = m_room.others();
            std::erase_if(m_avatars, [&](auto const& entry) {
                if (players.contains(entry.first)) return false;
                entry.second.root->removeFromParent();
                return true;
            });
            float const zoom = std::max(0.05f, m_editor->m_objectLayer->getScale());
            for (auto const& [id, player] : players) {
                if (!player.pointer) continue;
                auto const& pointer = *player.pointer;
                CCPoint const target { pointer.x, pointer.y };
                auto it = m_avatars.find(id);
                if (it == m_avatars.end()) {
                    it = m_avatars.emplace(id, this->makeAvatar(player)).first;
                    it->second.shown = target;
                }
                auto& avatar = it->second;
                // Glides between updates, which come about 15 times a second
                avatar.shown = avatar.shown + (target - avatar.shown) * std::min(1.f, dt * 18.f);
                avatar.root->setPosition(avatar.shown);
                // Pointers keep their size on screen, icons are as big as they are in the level
                avatar.root->setScale(pointer.playing ? 1.f : 1.f / zoom);
                avatar.arrow->setVisible(!pointer.playing);
                avatar.icon->setVisible(pointer.playing);
                avatar.icon->setRotation(pointer.rotation);
                avatar.name->setPosition(pointer.playing ? ccp(0.f, 26.f) : ccp(8.f, -22.f));
            }
        }

        // A coloured frame around everything someone else has selected
        void drawMarks() {
            m_marks->clear();
            for (auto const& [id, player] : m_room.others()) {
                auto const color = ccc4FFromccc3B(colorOf(id));
                int left = 300;
                for (auto const item : player.selection) {
                    auto const it = m_objects.find(item);
                    if (it == m_objects.end()) continue;
                    if (--left < 0) break;
                    auto const box = it->second->boundingBox();
                    std::array corners {
                        ccp(box.getMinX(), box.getMinY()), ccp(box.getMaxX(), box.getMinY()),
                        ccp(box.getMaxX(), box.getMaxY()), ccp(box.getMinX(), box.getMaxY()),
                    };
                    m_marks->drawPolygon(corners.data(), corners.size(), { color.r, color.g, color.b, 0.15f }, 0.7f, color);
                }
            }
        }

        void updateLoading() {
            if (m_loaded) return;
            auto const done = m_objects.size();
            m_loaded = m_room.isReady() && m_room.changesLeft() == 0;
            if (m_loaded) {
                m_lastCount = m_editor->m_objects->count();
                if (m_loadingLabel) std::exchange(m_loadingLabel, nullptr)->removeFromParent();
                m_editor->m_editorUI->updateButtons();
                return notify("You're in. Everyone sees what you build", NotificationIcon::Success);
            }
            if (!m_loadingLabel) {
                m_loadingLabel = CCLabelBMFont::create("", "bigFont.fnt");
                m_loadingLabel->setScale(0.5f);
                m_loadingLabel->setPosition(CCDirector::get()->getWinSize() / 2.f);
                m_editor->m_editorUI->addChild(m_loadingLabel, 1000);
            }
            m_loadingLabel->setString(fmt::format("Loading level: {} of {}", done, std::max(done, m_room.itemsExpected())).c_str());
        }
    };

    void EditorAnchor::cleanup() {
        CCNode::cleanup();
        Collab::get().onEditorClosed(this);
    }
}

class $modify(EditorPauseLayer) {
    void onExitEditor(CCObject* sender) {
        Collab::get().onEditorLeaving();
        EditorPauseLayer::onExitEditor(sender);
    }
    void onSaveAndPlay(CCObject* sender) {
        Collab::get().onEditorLeaving();
        EditorPauseLayer::onSaveAndPlay(sender);
    }
};

void collab::openRoom() { Collab::get().openRoom(); }
void collab::joinRoom(std::string const& code, std::string const& address) { Collab::get().joinRoom(code, address); }
void collab::leaveRoom() { Collab::get().leave(""); }
void collab::copyCode() {
    Collab::get().copyCode();
    notify("Copied the room code", NotificationIcon::Success);
}
void collab::copyAddress() {
    bool const copied = Collab::get().copyAddress();
    notify(copied ? "Copied your address" : "Your address isn't known yet", copied ? NotificationIcon::Success : NotificationIcon::Warning);
}
ui::Online collab::view() { return Collab::get().view(); }
