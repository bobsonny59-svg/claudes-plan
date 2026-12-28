// Opens and closes the menu, and connects it to the game.

#include "Buffer.hpp"
#include "Collab.hpp"
#include "Config.hpp"
#include "Menu.hpp"
#include "Replay.hpp"
#include "Session.hpp"
#include "Ui.hpp"

#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <imgui-cocos.hpp>

using namespace geode::prelude;

void setMenuVisible(bool visible) {
    auto& imgui = ImGuiCocos::get();
    if (!imgui.isInitialized()) return;
    imgui.setVisible(visible);

    if (visible) {
        ui::refresh();
        PlatformToolbox::showCursor();
        return;
    }

    Config::get().save();
    // The cursor is normally hidden during a level, unless "Show Cursor" is on
    auto layer = PlayLayer::get();
    if (layer && !layer->m_isPaused && !layer->m_hasCompletedLevel && !GameManager::get()->getGameVariable("0024")) {
        PlatformToolbox::hideCursor();
    }
}

namespace {
    ui::Online onlineView() {
        auto view = collab::view();
        constexpr std::pair<char const*, char const*> others[] {
            { "alk.editor-collab", "Editor Collab" }, { "d050.multiplayeredit", "Multiplayer Edit" },
            { "zyyedev.multiplayereditor", "Multiplayer Editor" },
        };
        for (auto const& [id, name] : others) if (Loader::get()->isModLoaded(id)) view.otherMod = name;
        return view;
    }

    void setupMenu() {
        auto const frame = CCDirector::get()->getOpenGLView()->getFrameSize() * geode::utils::getDisplayFactor();
        ui::setup(frame.height);
    }

    void drawMenu() {
        auto layer = PlayLayer::get();
        // Everything here changes the game, so it waits until the menu has finished drawing
        ui::draw({
            .inLevel = layer != nullptr,
            .paused = layer && layer->m_isPaused,
            .notSaving = layer && Session::get().tainted,
            .bufferStatus = Buffer::get().status(),
            .otherBuffer = Loader::get()->isModLoaded("afterflow.prsevend") ? "Afterflow" : "",
            .close = [] { queueInMainThread([] { setMenuVisible(false); }); },
            .openHotkeys = [] {
                queueInMainThread([] {
                    setMenuVisible(false);
                    openSettingsPopup(Mod::get());
                });
            },
            .restartLevel = [] {
                queueInMainThread([] {
                    if (auto layer = PlayLayer::get(); layer && !layer->m_isPaused) layer->resetLevelFromStart();
                });
            },
            .online = onlineView(),
            .openRoom = [] { queueInMainThread(collab::openRoom); },
            .joinRoom = [](std::string code, std::string address) {
                queueInMainThread([=] { collab::joinRoom(code, address); });
            },
            .leaveRoom = [] { queueInMainThread(collab::leaveRoom); },
            .copyCode = [] { queueInMainThread(collab::copyCode); },
            .copyAddress = [] { queueInMainThread(collab::copyAddress); },
        });
    }

    CCMenuItemSpriteExtra* createMenuButton(float scale) {
        auto label = CCLabelBMFont::create("CP", "bigFont.fnt");
        auto sprite = CircleButtonSprite::create(label, CircleBaseColor::Pink, CircleBaseSize::Small);
        sprite->setScale(scale);
        auto button = CCMenuItemExt::createSpriteExtra(sprite, [](auto) {
            setMenuVisible(!ImGuiCocos::get().isVisible());
        });
        button->setID("open-menu"_spr);
        return button;
    }
}

class $modify(MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        if (auto menu = this->getChildByID("bottom-menu")) {
            menu->addChild(createMenuButton(1.f));
            menu->updateLayout();
        }
        return true;
    }
};

class $modify(PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if (auto menu = this->getChildByID("left-button-menu")) {
            menu->addChild(createMenuButton(0.8f));
            menu->updateLayout();
        }
    }
};

$on_mod(Loaded) {
    ImGuiCocos::get().setup(setupMenu).draw(drawMenu);
    ImGuiCocos::get().setVisible(false);

    listenForKeybindSettingPresses("menu-key", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return false;
        setMenuVisible(!ImGuiCocos::get().isVisible());
        return true;
    });
}
