// The menu itself: a set of draggable windows drawn with ImGui.

#include "Config.hpp"
#include "Replay.hpp"
#include "Session.hpp"

#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <imgui-cocos.hpp>
#include <misc/cpp/imgui_stdlib.h>

using namespace geode::prelude;

namespace {
    ImVec4 const ACCENT { 1.00f, 0.42f, 0.21f, 1.f };
    ImVec4 const MUTED { 0.62f, 0.64f, 0.70f, 1.f };
    float s_scale = 1.f;
    std::string s_replayName;
    std::string s_replayStatus;
    std::vector<std::string> s_replayFiles;

    void setMenuVisible(bool visible) {
        auto& imgui = ImGuiCocos::get();
        if (!imgui.isInitialized()) return;
        imgui.setVisible(visible);

        if (visible) {
            s_replayFiles = Replay::list();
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

    void setupStyle() {
        auto& io = ImGui::GetIO();

        auto const frame = CCDirector::get()->getOpenGLView()->getFrameSize();
        s_scale = std::clamp(frame.height / 1080.f, 0.7f, 3.f);

        auto const font = std::filesystem::path("C:/Windows/Fonts/segoeui.ttf");
        std::error_code ec;
        if (std::filesystem::exists(font, ec)) {
            io.Fonts->AddFontFromFileTTF(font.string().c_str(), std::round(19.f * s_scale));
        }

        auto& style = ImGui::GetStyle();
        style = ImGuiStyle();
        ImGui::StyleColorsDark(&style);
        style.WindowRounding = 7.f;
        style.FrameRounding = 4.f;
        style.GrabRounding = 4.f;
        style.PopupRounding = 5.f;
        style.WindowBorderSize = 0.f;
        style.WindowPadding = { 11.f, 10.f };
        style.ItemSpacing = { 8.f, 6.f };
        style.WindowTitleAlign = { 0.5f, 0.5f };
        style.WindowMenuButtonPosition = ImGuiDir_None;

        auto const accent = [](float alpha) { return ImVec4(ACCENT.x, ACCENT.y, ACCENT.z, alpha); };
        auto* c = style.Colors;
        c[ImGuiCol_WindowBg]         = { 0.08f, 0.08f, 0.10f, 0.95f };
        c[ImGuiCol_PopupBg]          = { 0.06f, 0.06f, 0.08f, 0.98f };
        c[ImGuiCol_TitleBg]          = { 0.78f, 0.29f, 0.12f, 1.f };
        c[ImGuiCol_TitleBgActive]    = { 0.86f, 0.33f, 0.14f, 1.f };
        c[ImGuiCol_TitleBgCollapsed] = { 0.60f, 0.22f, 0.09f, 1.f };
        c[ImGuiCol_FrameBg]          = { 0.17f, 0.17f, 0.21f, 1.f };
        c[ImGuiCol_FrameBgHovered]   = { 0.23f, 0.23f, 0.28f, 1.f };
        c[ImGuiCol_FrameBgActive]    = { 0.27f, 0.27f, 0.33f, 1.f };
        c[ImGuiCol_CheckMark]        = ACCENT;
        c[ImGuiCol_SliderGrab]       = ACCENT;
        c[ImGuiCol_SliderGrabActive] = { 1.f, 0.55f, 0.36f, 1.f };
        c[ImGuiCol_Button]           = { 0.20f, 0.20f, 0.25f, 1.f };
        c[ImGuiCol_ButtonHovered]    = accent(0.65f);
        c[ImGuiCol_ButtonActive]     = accent(0.90f);
        c[ImGuiCol_Header]           = accent(0.30f);
        c[ImGuiCol_HeaderHovered]    = accent(0.50f);
        c[ImGuiCol_HeaderActive]     = accent(0.70f);
        style.ScaleAllSizes(s_scale);
    }

    void help(char const* text) {
        if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) return;
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20.f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    void toggle(Feature& f) {
        if (ImGui::Checkbox(f.name, &f.on)) Config::get().save();
        help(f.desc);
        if (f.cheat) {
            ImGui::SameLine();
            ImGui::TextColored(ACCENT, "*");
            help("This is a cheat. Attempts that use it don't save progress.");
        }
    }

    // Options that belong to the feature above them
    template <class F>
    void options(Feature const& parent, F&& body) {
        if (!parent) return;
        ImGui::Indent();
        body();
        ImGui::Unindent();
    }

    void endSlider() {
        if (ImGui::IsItemDeactivatedAfterEdit()) Config::get().save();
    }

    template <class F>
    void window(char const* title, int column, float y, F&& body) {
        float const width = 268.f * s_scale;
        ImGui::SetNextWindowPos(
            { 16.f * s_scale + column * (width + 12.f * s_scale), y * s_scale }, ImGuiCond_FirstUseEver
        );
        ImGui::SetNextWindowSizeConstraints({ width, 0.f }, { width, FLT_MAX });
        if (ImGui::Begin(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing)) {
            ImGui::PushItemWidth(-FLT_MIN);
            body();
            ImGui::PopItemWidth();
        }
        ImGui::End();
    }

    void drawReplay() {
        auto& replay = Replay::get();
        bool const inLevel = PlayLayer::get() != nullptr;
        auto const restart = [] {
            if (auto layer = PlayLayer::get(); layer && !layer->m_isPaused) layer->resetLevelFromStart();
        };

        int mode = static_cast<int>(replay.mode());
        bool changed = ImGui::RadioButton("Off", &mode, 0);
        ImGui::SameLine();
        changed |= ImGui::RadioButton("Record", &mode, 1);
        ImGui::SameLine();
        ImGui::BeginDisabled(replay.inputs().empty());
        changed |= ImGui::RadioButton("Play", &mode, 2);
        ImGui::EndDisabled();
        if (changed) {
            replay.setMode(static_cast<Replay::Mode>(mode));
            s_replayStatus.clear();
            // Recording and playback both have to begin at the start of the level
            if (mode != 0) queueInMainThread(restart);
        }

        ImGui::TextColored(MUTED, "%d inputs", static_cast<int>(replay.inputs().size()));
        if (mode != 0 && !inLevel) ImGui::TextColored(MUTED, "Starts when you open a level.");
        if (mode != 0 && inLevel && PlayLayer::get()->m_isPaused) ImGui::TextColored(MUTED, "Restart the level to begin.");

        ImGui::InputTextWithHint("##name", "Replay name", &s_replayName);
        float const half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.f;
        if (ImGui::Button("Save", { half, 0.f })) {
            auto res = replay.save(s_replayName);
            s_replayStatus = res ? "Saved." : res.unwrapErr();
            s_replayFiles = Replay::list();
        }
        ImGui::SameLine();
        if (ImGui::Button("Load", { half, 0.f })) {
            auto res = replay.load(s_replayName);
            s_replayStatus = res ? "Loaded. Choose Play to run it." : res.unwrapErr();
        }
        if (!s_replayFiles.empty() && ImGui::BeginCombo("##files", "Saved replays")) {
            for (auto const& file : s_replayFiles) {
                if (ImGui::Selectable(file.c_str())) s_replayName = file;
            }
            ImGui::EndCombo();
        }
        if (!s_replayStatus.empty()) ImGui::TextWrapped("%s", s_replayStatus.c_str());
    }

    void drawMenu() {
        auto& cfg = Config::get();

        window("Overdrive", 0, 16.f, [&] {
            ImGui::TextColored(ACCENT, "*");
            ImGui::SameLine();
            ImGui::TextWrapped("= cheat, progress isn't saved");
            if (Session::get().tainted && PlayLayer::get()) {
                ImGui::TextColored(ACCENT, "This attempt won't be saved.");
            }
            if (ImGui::Button("Change hotkeys", { -FLT_MIN, 0.f })) {
                queueInMainThread([] {
                    setMenuVisible(false);
                    openSettingsPopup(Mod::get());
                });
            }
            if (ImGui::Button("Turn everything off", { -FLT_MIN, 0.f })) {
                Config const defaults;
                for (auto* f : cfg.features()) f->on = false;
                // Sub-options go back to their defaults, so features work when turned on again
                for (auto option : {
                    &Config::noclipP1, &Config::noclipP2, &Config::noclipTint, &Config::rainbow1, &Config::rainbow2,
                    &Config::rainbowWave, &Config::hudCheat, &Config::hudNoclip, &Config::speedAudio,
                }) {
                    (cfg.*option).on = (defaults.*option).on;
                }
                if (Replay::get().isPlaying()) Replay::get().setMode(Replay::Mode::Off);
                cfg.save();
            }
        });

        window("Speed", 0, 236.f, [&] {
            toggle(cfg.speedhack);
            ImGui::SliderFloat("##speed", &cfg.speed, 0.1f, 3.f, "%.2fx");
            cfg.speed = std::clamp(cfg.speed, 0.05f, 10.f);
            help("Ctrl+click to type an exact number.");
            endSlider();
            for (float const preset : { 0.25f, 0.5f, 0.75f, 1.f }) {
                if (preset != 0.25f) ImGui::SameLine();
                if (ImGui::Button(fmt::format("{}x", preset).c_str())) {
                    cfg.speed = preset;
                    cfg.save();
                }
            }
            toggle(cfg.speedAudio);
        });

        window("Player", 1, 16.f, [&] {
            toggle(cfg.noclip);
            options(cfg.noclip, [&] {
                toggle(cfg.noclipP1);
                toggle(cfg.noclipP2);
                toggle(cfg.noclipTint);
            });
            toggle(cfg.jumpHack);
            toggle(cfg.respawn);
            options(cfg.respawn, [&] {
                ImGui::SliderFloat("##respawn", &cfg.respawnTime, 0.f, 3.f, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
                endSlider();
            });
        });

        window("Level", 1, 330.f, [&] {
            toggle(cfg.startpos);
            toggle(cfg.noMirror);
            toggle(cfg.instMirror);
            toggle(cfg.layout);
        });

        window("Visual", 2, 16.f, [&] {
            for (auto* f : cfg.features()) {
                if (f->window == Feature::Window::Visual) toggle(*f);
            }
        });

        window("Icons", 3, 16.f, [&] {
            toggle(cfg.unlockIcons);
            toggle(cfg.rainbow);
            options(cfg.rainbow, [&] {
                toggle(cfg.rainbow1);
                toggle(cfg.rainbow2);
                toggle(cfg.rainbowWave);
                ImGui::SliderFloat("##rainbow", &cfg.rainbowSpeed, 0.05f, 2.f, "Speed %.2f", ImGuiSliderFlags_AlwaysClamp);
                endSlider();
            });
        });

        window("Replay", 3, 330.f, drawReplay);

        window("HUD", 4, 16.f, [&] {
            for (auto* f : cfg.features()) {
                if (f->window == Feature::Window::Hud) toggle(*f);
            }
            ImGui::Separator();
            if (ImGui::Combo("##corner", &cfg.hudCorner, "Top left\0Top right\0Bottom left\0Bottom right\0")) cfg.save();
            ImGui::SliderFloat("##hudscale", &cfg.hudScale, 0.15f, 0.8f, "Size %.2f", ImGuiSliderFlags_AlwaysClamp);
            endSlider();
            ImGui::SliderInt("##hudopacity", &cfg.hudOpacity, 20, 255, "Opacity %d", ImGuiSliderFlags_AlwaysClamp);
            endSlider();
        });
    }

    CCMenuItemSpriteExtra* createMenuButton(float scale) {
        auto label = CCLabelBMFont::create("OD", "bigFont.fnt");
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
    ImGuiCocos::get().setup(setupStyle).draw(drawMenu);
    ImGuiCocos::get().setVisible(false);

    listenForKeybindSettingPresses("menu-key", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return false;
        setMenuVisible(!ImGuiCocos::get().isVisible());
        return true;
    });
}
