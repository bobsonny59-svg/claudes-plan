#include "Ui.hpp"
#include "Config.hpp"
#include "Replay.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <string>
#include <vector>

namespace {
    constexpr ImU32 hex(unsigned int rgb, unsigned int alpha = 255) {
        return IM_COL32((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, alpha);
    }

    constexpr ImU32 PAPER     = hex(0xFAF9F5);
    constexpr ImU32 SIDEBAR   = hex(0xF0EEE6);
    constexpr ImU32 CARD      = hex(0xFFFFFF);
    constexpr ImU32 LINE      = hex(0xE8E5DB);
    constexpr ImU32 SELECTED  = hex(0xE1DDCF);
    constexpr ImU32 HOVER     = hex(0xE9E6DB);
    constexpr ImU32 TRACK     = hex(0xCBC7BA);
    constexpr ImU32 INK       = hex(0x1F1E1D);
    constexpr ImU32 MUTED     = hex(0x6E6D66);
    constexpr ImU32 CLAY      = hex(0xD97757);
    constexpr ImU32 CLAY_DEEP = hex(0xB9552F);
    constexpr ImU32 CLAY_SOFT = hex(0xF8E7DF);

    struct PageInfo { char const* name; char const* about; };
    constexpr std::array<PageInfo, static_cast<size_t>(ui::Page::Count)> PAGES {{
        { "Player", "Dying, jumping and respawning." },
        { "Speed", "How fast the game runs." },
        { "Level", "Start positions, mirrors and decoration." },
        { "Visual", "Hitboxes, and effects you can turn off." },
        { "Icons", "Icons and colours." },
        { "HUD", "Text shown on screen while you play." },
        { "Replay", "Record a run and play it back." },
    }};

    float s_scale = 1.f;
    ImFont* s_body = nullptr;
    ImFont* s_strong = nullptr;
    ImFont* s_serif = nullptr;
    ui::Page s_page = ui::Page::Player;
    bool s_firstRow = true;
    std::string s_replayName;
    std::string s_replayStatus;
    std::vector<std::string> s_replayFiles;

    float px(float value) { return std::round(value * s_scale); }

    ImFont* loadFont(char const* file, float size) {
        auto const path = std::filesystem::path("C:/Windows/Fonts") / file;
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) return nullptr;
        return ImGui::GetIO().Fonts->AddFontFromFileTTF(path.string().c_str(), size);
    }

    void drawText(ImFont* font, float size, ImVec2 pos, ImU32 color, char const* text, float wrap = 0.f) {
        ImGui::GetWindowDrawList()->AddText(
            font ? font : ImGui::GetFont(), px(size), { std::round(pos.x), std::round(pos.y) }, color, text, nullptr, wrap
        );
    }

    ImVec2 textSize(ImFont* font, float size, char const* text, float wrap = 0.f) {
        return (font ? font : ImGui::GetFont())->CalcTextSizeA(px(size), FLT_MAX, wrap, text);
    }

    void label(ImFont* font, float size, ImU32 color, char const* text) {
        ImGui::PushFont(font, px(size));
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }

    void gap(float height) { ImGui::Dummy({ 0.f, px(height) }); }

    // Cards: white rounded boxes that hold rows separated by thin lines

    void beginCard(char const* id) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, CARD);
        ImGui::PushStyleColor(ImGuiCol_Border, LINE);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(12));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(18), px(5)));
        ImGui::BeginChild(
            id, { 0.f, 0.f },
            ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding
        );
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(2);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(px(8), 0.f));
        s_firstRow = true;
    }

    void endCard() {
        ImGui::PopStyleVar();
        ImGui::EndChild();
        gap(4);
    }

    void rowLine(float indent) {
        if (!s_firstRow) {
            auto const p = ImGui::GetCursorScreenPos();
            float const right = p.x + ImGui::GetContentRegionAvail().x;
            ImGui::GetWindowDrawList()->AddLine({ p.x + indent, p.y }, { right, p.y }, LINE);
        }
        s_firstRow = false;
    }

    // A whole row is clickable, not only the switch
    void toggleRow(Feature& f, bool nested = false) {
        float const indent = nested ? px(18) : 0.f;
        rowLine(indent);

        float const width = ImGui::GetContentRegionAvail().x;
        ImVec2 const knobArea { px(38), px(22) };
        float const wrap = width - indent - knobArea.x - px(24);
        float const nameHeight = textSize(s_strong, 16, f.name).y;
        float const descHeight = textSize(s_body, 14, f.desc, wrap).y;
        float const pad = px(nested ? 8 : 11);
        float const height = pad * 2 + nameHeight + px(2) + descHeight;

        auto const p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton(f.id, { width, height })) {
            f.on = !f.on;
            Config::get().save();
        }
        bool const hovered = ImGui::IsItemHovered();

        // Slides the knob instead of jumping
        float* slide = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetItemID(), f.on ? 1.f : 0.f);
        float const step = ImGui::GetIO().DeltaTime * 9.f;
        *slide = std::clamp(*slide + (f.on ? step : -step), 0.f, 1.f);

        float const x = p.x + indent;
        drawText(s_strong, 16, { x, p.y + pad }, INK, f.name);
        drawText(s_body, 14, { x, p.y + pad + nameHeight + px(2) }, MUTED, f.desc, wrap);

        auto* draw = ImGui::GetWindowDrawList();
        if (f.cheat) {
            float const nameWidth = textSize(s_strong, 16, f.name).x;
            auto const tag = textSize(s_strong, 12, "cheat");
            ImVec2 const a { x + nameWidth + px(9), p.y + pad + (nameHeight - tag.y) / 2.f - px(1) };
            ImVec2 const b { a.x + tag.x + px(14), a.y + tag.y + px(3) };
            draw->AddRectFilled(a, b, CLAY_SOFT, px(9));
            drawText(s_strong, 12, { a.x + px(7), a.y + px(1) }, CLAY_DEEP, "cheat");
        }

        ImVec2 const a { p.x + width - knobArea.x, std::round(p.y + (height - knobArea.y) / 2.f) };
        ImVec2 const b { a.x + knobArea.x, a.y + knobArea.y };
        float const radius = knobArea.y / 2.f;
        draw->AddRectFilled(a, b, f.on ? CLAY : hovered ? hex(0xB9B4A5) : TRACK, radius);
        draw->AddCircleFilled(
            { a.x + radius + *slide * (knobArea.x - knobArea.y), a.y + radius }, radius - px(3), CARD, 24
        );
    }

    // Label, a box to type an exact number, and a thin slider underneath
    void sliderRow(char const* name, float* value, float min, float max, float typedMax, char const* format, bool nested = false) {
        float const indent = nested ? px(18) : 0.f;
        rowLine(indent);
        ImGui::PushID(name);

        auto const p = ImGui::GetCursorScreenPos();
        float const width = ImGui::GetContentRegionAvail().x;
        float const boxWidth = px(76);
        float const boxHeight = ImGui::GetFrameHeight();
        float const top = px(10);
        float const trackHeight = px(24);
        float const total = top + boxHeight + trackHeight + px(9);
        auto const local = ImGui::GetCursorPos();
        bool save = false;

        drawText(s_strong, 16, { p.x + indent, p.y + top + (boxHeight - px(16) * 1.3f) / 2.f }, INK, name);

        ImGui::SetCursorPos({ local.x + width - boxWidth, local.y + top });
        ImGui::SetNextItemWidth(boxWidth);
        ImGui::InputFloat("##value", value, 0.f, 0.f, format);
        save |= ImGui::IsItemDeactivatedAfterEdit();

        ImGui::SetCursorPos({ local.x + indent, local.y + top + boxHeight });
        float const knob = px(8);
        float const left = p.x + indent + knob;
        float const right = p.x + width - knob;
        ImGui::InvisibleButton("##track", { width - indent, trackHeight });
        bool const held = ImGui::IsItemActive();
        if (held) {
            float const t = std::clamp((ImGui::GetIO().MousePos.x - left) / (right - left), 0.f, 1.f);
            *value = std::round((min + t * (max - min)) * 100.f) / 100.f;
        }
        save |= ImGui::IsItemDeactivated();
        *value = std::clamp(*value, min, typedMax);

        float const y = std::round(p.y + top + boxHeight + trackHeight / 2.f);
        float const at = left + std::clamp((*value - min) / (max - min), 0.f, 1.f) * (right - left);
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled({ left - knob, y - px(2) }, { right + knob, y + px(2) }, SELECTED, px(2));
        draw->AddRectFilled({ left - knob, y - px(2) }, { at, y + px(2) }, CLAY, px(2));
        draw->AddCircleFilled({ at, y }, knob, held || ImGui::IsItemHovered() ? CLAY_DEEP : CLAY, 24);
        draw->AddCircleFilled({ at, y }, knob - px(2), CARD, 24);

        ImGui::SetCursorPos({ local.x, local.y + total });
        ImGui::Dummy({ 0.f, 0.f });
        ImGui::PopID();
        if (save) Config::get().save();
    }

    bool button(char const* text, float width, bool primary = false) {
        ImGui::PushStyleColor(ImGuiCol_Button, primary ? CLAY_DEEP : CARD);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, primary ? hex(0xA34926) : HOVER);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, primary ? hex(0x8F3F20) : SELECTED);
        ImGui::PushStyleColor(ImGuiCol_Text, primary ? CARD : INK);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, primary ? 0.f : 1.f);
        bool const pressed = ImGui::Button(text, { width, px(34) });
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
        return pressed;
    }

    // A row of choices where exactly one is picked. Choices from `usable` on are greyed out.
    bool segmented(char const* id, std::span<char const* const> choices, int* value, int usable) {
        ImGui::PushID(id);
        auto const p = ImGui::GetCursorScreenPos();
        float const width = ImGui::GetContentRegionAvail().x;
        float const height = px(36);
        float const each = (width - px(6)) / choices.size();
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(p, { p.x + width, p.y + height }, SIDEBAR, px(10));

        bool changed = false;
        for (int i = 0; i < static_cast<int>(choices.size()); i++) {
            ImVec2 const a { p.x + px(3) + each * i, p.y + px(3) };
            ImVec2 const b { a.x + each, p.y + height - px(3) };
            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(i);
            ImGui::BeginDisabled(i >= usable);
            if (ImGui::InvisibleButton("##choice", { b.x - a.x, b.y - a.y }) && *value != i) {
                *value = i;
                changed = true;
            }
            ImGui::EndDisabled();
            if (*value == i) {
                draw->AddRectFilled(a, b, CARD, px(8));
                draw->AddRect(a, b, LINE, px(8));
            }
            else if (ImGui::IsItemHovered()) {
                draw->AddRectFilled(a, b, HOVER, px(8));
            }
            auto const size = textSize(s_strong, 15, choices[i]);
            drawText(
                s_strong, 15, { (a.x + b.x - size.x) / 2.f, (a.y + b.y - size.y) / 2.f },
                *value == i ? INK : i >= usable ? hex(0xA9A69A) : MUTED, choices[i]
            );
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos({ p.x, p.y + height });
        ImGui::Dummy({ 0.f, 0.f });
        ImGui::PopID();
        return changed;
    }

    void turnEverythingOff() {
        auto& cfg = Config::get();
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

    // Pages

    void replayPage(ui::Host const& host) {
        auto& replay = Replay::get();
        std::array<char const*, 3> const modes { "Off", "Record", "Play" };
        int mode = static_cast<int>(replay.mode());

        beginCard("mode");
        gap(12);
        if (segmented("modes", modes, &mode, replay.inputs().empty() ? 2 : 3)) {
            replay.setMode(static_cast<Replay::Mode>(mode));
            s_replayStatus.clear();
            // Recording and playback both have to begin at the start of the level
            if (mode != 0 && host.restartLevel) host.restartLevel();
        }
        gap(10);
        std::string status = std::to_string(replay.inputs().size()) + (replay.inputs().size() == 1 ? " input." : " inputs.");
        if (mode == 1) status += host.inLevel ? " Recording from the start of the level." : " Recording starts when you open a level.";
        if (mode == 2) status += host.inLevel ? " Your own clicks are ignored while it plays." : " It plays when you open a level.";
        if (mode != 0 && host.inLevel && host.paused) status += " Restart the level to begin.";
        label(s_body, 14, MUTED, status.c_str());
        gap(12);
        endCard();

        beginCard("files");
        gap(12);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##name", "Name this replay", &s_replayName);
        gap(10);
        float const half = (ImGui::GetContentRegionAvail().x - px(10)) / 2.f;
        if (button("Save", half, true)) {
            auto res = replay.save(s_replayName);
            s_replayStatus = res ? "Saved." : res.unwrapErr();
            s_replayFiles = Replay::list();
        }
        ImGui::SameLine(0.f, px(10));
        if (button("Load", half)) {
            auto res = replay.load(s_replayName);
            s_replayStatus = res ? "Loaded. Choose Play to run it." : res.unwrapErr();
        }
        if (!s_replayStatus.empty()) {
            gap(9);
            label(s_body, 14, CLAY_DEEP, s_replayStatus.c_str());
        }
        if (!s_replayFiles.empty()) {
            gap(12);
            label(s_strong, 14, MUTED, "Saved replays");
            gap(4);
            for (auto const& file : s_replayFiles) {
                if (ImGui::Selectable(file.c_str(), file == s_replayName, 0, { 0.f, px(26) })) s_replayName = file;
            }
        }
        gap(12);
        endCard();
    }

    void drawPage(ui::Host const& host) {
        auto& cfg = Config::get();
        auto const rows = [&](Feature::Window window) {
            for (auto* f : cfg.features()) {
                if (f->window == window) toggleRow(*f);
            }
        };

        switch (s_page) {
            case ui::Page::Player:
                beginCard("noclip");
                toggleRow(cfg.noclip);
                if (cfg.noclip) {
                    toggleRow(cfg.noclipP1, true);
                    toggleRow(cfg.noclipP2, true);
                    toggleRow(cfg.noclipTint, true);
                }
                endCard();
                beginCard("player");
                toggleRow(cfg.jumpHack);
                toggleRow(cfg.respawn);
                if (cfg.respawn) sliderRow("Seconds", &cfg.respawnTime, 0.f, 3.f, 5.f, "%.2f", true);
                endCard();
                break;

            case ui::Page::Speed: {
                beginCard("speed");
                toggleRow(cfg.speedhack);
                sliderRow("Game speed", &cfg.speed, 0.05f, 3.f, 10.f, "%.2f");
                std::array<char const*, 5> const names { "0.25x", "0.5x", "0.75x", "1x", "2x" };
                std::array<float, 5> const speeds { 0.25f, 0.5f, 0.75f, 1.f, 2.f };
                auto const match = std::ranges::find(speeds, cfg.speed);
                int picked = match == speeds.end() ? -1 : static_cast<int>(match - speeds.begin());
                if (segmented("presets", names, &picked, 5)) {
                    cfg.speed = speeds[picked];
                    cfg.save();
                }
                gap(12);
                toggleRow(cfg.speedAudio);
                endCard();
                break;
            }

            case ui::Page::Level:
                beginCard("level");
                rows(Feature::Window::Level);
                endCard();
                break;

            case ui::Page::Visual:
                beginCard("visual");
                rows(Feature::Window::Visual);
                endCard();
                break;

            case ui::Page::Icons:
                beginCard("icons");
                toggleRow(cfg.unlockIcons);
                toggleRow(cfg.rainbow);
                if (cfg.rainbow) {
                    toggleRow(cfg.rainbow1, true);
                    toggleRow(cfg.rainbow2, true);
                    toggleRow(cfg.rainbowWave, true);
                    sliderRow("Rainbow speed", &cfg.rainbowSpeed, 0.05f, 2.f, 3.f, "%.2f", true);
                }
                endCard();
                break;

            case ui::Page::Hud: {
                beginCard("place");
                gap(12);
                std::array<char const*, 4> const corners { "Top left", "Top right", "Bottom left", "Bottom right" };
                if (segmented("corner", corners, &cfg.hudCorner, 4)) cfg.save();
                gap(6);
                s_firstRow = true;
                sliderRow("Text size", &cfg.hudScale, 0.15f, 0.8f, 1.f, "%.2f");
                float opacity = std::round(cfg.hudOpacity / 2.55f);
                sliderRow("Opacity %", &opacity, 10.f, 100.f, 100.f, "%.0f");
                cfg.hudOpacity = static_cast<int>(std::lround(opacity * 2.55f));
                endCard();
                beginCard("hud");
                rows(Feature::Window::Hud);
                endCard();
                break;
            }

            case ui::Page::Replay:
                replayPage(host);
                break;

            default:
                break;
        }
    }

    bool navItem(char const* name, bool selected) {
        auto const p = ImGui::GetCursorScreenPos();
        ImVec2 const size { ImGui::GetContentRegionAvail().x, px(35) };
        bool const pressed = ImGui::InvisibleButton(name, size);
        if (selected || ImGui::IsItemHovered()) {
            ImGui::GetWindowDrawList()->AddRectFilled(
                p, { p.x + size.x, p.y + size.y }, selected ? SELECTED : HOVER, px(8)
            );
        }
        auto const text = textSize(selected ? s_strong : s_body, 16, name);
        drawText(selected ? s_strong : s_body, 16, { p.x + px(12), p.y + (size.y - text.y) / 2.f }, INK, name);
        return pressed;
    }

    void drawSidebar(ui::Host const& host, ImVec2 size) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(14), px(20)));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.f, px(3)));
        ImGui::BeginChild("sidebar", size, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        auto const p = ImGui::GetCursorScreenPos();
        drawText(s_serif, 25, { p.x + px(12), p.y }, INK, "Claude's Plan");
        gap(44);

        for (size_t i = 0; i < PAGES.size(); i++) {
            auto const page = static_cast<ui::Page>(i);
            if (navItem(PAGES[i].name, page == s_page)) s_page = page;
        }

        char const* note = host.notSaving
            ? "You used a cheat, so this attempt won't be saved."
            : "Attempts that use a cheat aren't saved.";
        float const wrap = ImGui::GetContentRegionAvail().x - px(16);
        float const noteHeight = textSize(s_body, 13, note, wrap).y;
        ImGui::SetCursorPosY(size.y - px(16) - px(35) * 2 - px(3) * 2 - noteHeight - px(10));
        auto const n = ImGui::GetCursorScreenPos();
        drawText(s_body, 13, { n.x + px(12), n.y }, host.notSaving ? CLAY_DEEP : MUTED, note, wrap);
        ImGui::Dummy({ 0.f, noteHeight + px(7) });
        if (navItem("Change hotkeys", false) && host.openHotkeys) host.openHotkeys();
        if (navItem("Turn everything off", false)) turnEverythingOff();

        ImGui::EndChild();
        ImGui::PopStyleVar(2);
    }

    void drawContent(ui::Host const& host, ImVec2 size) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(28), px(20)));
        ImGui::BeginChild("content", size, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();

        auto const& info = PAGES[static_cast<size_t>(s_page)];
        auto const p = ImGui::GetCursorScreenPos();
        float const width = ImGui::GetContentRegionAvail().x;
        drawText(s_serif, 31, p, INK, info.name);
        drawText(s_body, 15, { p.x, p.y + px(42) }, MUTED, info.about);

        // Close button
        float const box = px(32);
        ImGui::SetCursorScreenPos({ p.x + width - box, p.y });
        bool const close = ImGui::InvisibleButton("close", { box, box });
        auto* draw = ImGui::GetWindowDrawList();
        if (ImGui::IsItemHovered()) {
            draw->AddRectFilled({ p.x + width - box, p.y }, { p.x + width, p.y + box }, HOVER, px(8));
        }
        ImVec2 const c { p.x + width - box / 2.f, p.y + box / 2.f };
        float const arm = px(5);
        draw->AddLine({ c.x - arm, c.y - arm }, { c.x + arm, c.y + arm }, MUTED, px(2));
        draw->AddLine({ c.x - arm, c.y + arm }, { c.x + arm, c.y - arm }, MUTED, px(2));

        ImGui::SetCursorScreenPos({ p.x, p.y + px(74) });
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        // A separate id for each page, so every page remembers its own scroll position
        ImGui::BeginChild(info.name, { 0.f, 0.f });
        ImGui::PopStyleVar();
        drawPage(host);
        ImGui::EndChild();
        ImGui::EndChild();

        if (close && host.close) host.close();
    }
}

float ui::scale() { return s_scale; }

void ui::setup(float windowHeight) {
    // 1 on a 1080p window. Never below 0.8, so text stays readable in small windows.
    s_scale = std::clamp(windowHeight / 1080.f, 0.8f, 3.f);

    auto& io = ImGui::GetIO();
    s_body = loadFont("segoeui.ttf", px(16));
    if (!s_body) s_body = io.Fonts->AddFontDefault();
    s_strong = loadFont("seguisb.ttf", px(16));
    s_serif = loadFont("georgia.ttf", px(28));
    if (!s_strong) s_strong = s_body;
    if (!s_serif) s_serif = s_body;
    io.FontDefault = s_body;

    auto& style = ImGui::GetStyle();
    style = ImGuiStyle();
    ImGui::StyleColorsLight(&style);
    style.FontSizeBase = px(16);
    style.WindowRounding = px(16);
    style.WindowBorderSize = 0.f;
    style.ChildBorderSize = 0.f;
    style.FrameRounding = px(8);
    style.FrameBorderSize = 1.f;
    style.FramePadding = { px(10), px(6) };
    style.ItemSpacing = { px(8), px(8) };
    style.ScrollbarSize = px(9);
    style.ScrollbarRounding = px(5);

    auto const set = [&style](ImGuiCol slot, ImU32 color) {
        style.Colors[slot] = ImGui::ColorConvertU32ToFloat4(color);
    };
    set(ImGuiCol_Text, INK);
    set(ImGuiCol_TextDisabled, hex(0x8C897E));
    set(ImGuiCol_WindowBg, PAPER);
    set(ImGuiCol_ChildBg, hex(0, 0));
    set(ImGuiCol_Border, hex(0xD9D5C8));
    set(ImGuiCol_FrameBg, CARD);
    set(ImGuiCol_FrameBgHovered, CARD);
    set(ImGuiCol_FrameBgActive, CARD);
    set(ImGuiCol_Header, SELECTED);
    set(ImGuiCol_HeaderHovered, HOVER);
    set(ImGuiCol_HeaderActive, SELECTED);
    set(ImGuiCol_ScrollbarBg, hex(0, 0));
    set(ImGuiCol_ScrollbarGrab, hex(0xD5D1C3));
    set(ImGuiCol_ScrollbarGrabHovered, TRACK);
    set(ImGuiCol_ScrollbarGrabActive, hex(0xB9B4A5));
    set(ImGuiCol_TextSelectedBg, hex(0xF2C9B8));
}

void ui::setPage(Page page) { s_page = page; }

void ui::refresh() { s_replayFiles = Replay::list(); }

void ui::draw(Host const& host) {
    auto const display = ImGui::GetIO().DisplaySize;
    ImVec2 const size { std::min(px(880), std::round(display.x * 0.94f)), std::min(px(600), std::round(display.y * 0.92f)) };
    ImVec2 const pos { std::round((display.x - size.x) / 2.f), std::round((display.y - size.y) / 2.f) };

    ImGui::GetBackgroundDrawList()->AddRectFilled({ 0.f, 0.f }, display, hex(0x141413, 120));

    // Placed again every frame, always centred, and impossible to drag or resize
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::Begin(
        "claudes-plan", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse
            | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
    );
    ImGui::PopStyleVar();

    float const side = px(214);
    ImGui::GetWindowDrawList()->AddRectFilled(
        pos, { pos.x + side, pos.y + size.y }, SIDEBAR, px(16), ImDrawFlags_RoundCornersLeft
    );
    drawSidebar(host, { side, size.y });
    ImGui::SameLine(0.f, 0.f);
    drawContent(host, { size.x - side, size.y });
    ImGui::End();
}
