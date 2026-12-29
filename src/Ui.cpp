#include "Ui.hpp"
#include "Config.hpp"
#include "Replay.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <string>
#include <vector>

namespace {
    constexpr ImU32 hex(unsigned int rgb, unsigned int alpha = 255) {
        return IM_COL32((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, alpha);
    }

    struct Theme {
        ImU32 paper, sidebar, card, line, border, selected, hover;
        ImU32 track, trackHover, knob, scroll;
        ImU32 ink, muted, faint;
        ImU32 accent, accentSoft, accentText;
        ImU32 primary, primaryHover, primaryActive, onPrimary;
        ImU32 textSelection;
    };

    constexpr Theme LIGHT {
        hex(0xFAF9F5), hex(0xF0EEE6), hex(0xFFFFFF), hex(0xE8E5DB), hex(0xD9D5C8), hex(0xE1DDCF), hex(0xE9E6DB),
        hex(0xCBC7BA), hex(0xB9B4A5), hex(0xFFFFFF), hex(0xD5D1C3),
        hex(0x1F1E1D), hex(0x6E6D66), hex(0xA9A69A),
        hex(0xD97757), hex(0xF8E7DF), hex(0xB9552F),
        hex(0xB9552F), hex(0xA34926), hex(0x8F3F20), hex(0xFFFFFF),
        hex(0xF2C9B8),
    };
    constexpr Theme DARK {
        hex(0x262624), hex(0x1F1E1D), hex(0x30302E), hex(0x403F3B), hex(0x504E49), hex(0x3F3E3A), hex(0x363532),
        hex(0x5C5A54), hex(0x6D6B64), hex(0xFAF9F5), hex(0x504E49),
        hex(0xFAF9F5), hex(0xB4B2A9), hex(0x7C7A72),
        hex(0xD97757), hex(0x4B3026), hex(0xF0B09A),
        hex(0xB9552F), hex(0xC8623B), hex(0xA34926), hex(0xFFFFFF),
        hex(0x6B4131),
    };
    Theme theme = LIGHT;
    bool s_dark = false;

    struct PageInfo { char const* name; char const* about; };
    constexpr std::array<PageInfo, static_cast<size_t>(ui::Page::Count)> PAGES {{
        { "Player", "Dying, jumping, clicking and respawning." },
        { "Buffer", "Saves clicks that come a little too early." },
        { "Speed", "How fast the game runs." },
        { "Level", "Start positions, decoration and popups." },
        { "Visual", "Trajectory, hitboxes, and effects you can turn off." },
        { "Icons", "Icons and colours." },
        { "HUD", "Text shown on screen while you play." },
        { "Replay", "Record a run and play it back." },
        { "Online", "Build a level together with friends, live." },
        { "Settings", "This menu, and its hotkeys." },
    }};

    float s_scale = 1.f;
    ImFont* s_body = nullptr;
    ImFont* s_strong = nullptr;
    ImFont* s_serif = nullptr;
    ui::Page s_page = ui::Page::Player;
    bool s_firstRow = true;
    std::string s_search;
    std::string s_replayName;
    std::string s_replayStatus;
    std::vector<std::string> s_replayFiles;
    std::string s_joinCode;
    std::string s_joinAddress;
    bool s_byAddress = false;

    // Loads the light or dark colours, whichever is chosen in the menu
    void applyTheme() {
        s_dark = Config::get().darkMenu.on;
        theme = s_dark ? DARK : LIGHT;
        auto& style = ImGui::GetStyle();
        auto const set = [&style](ImGuiCol slot, ImU32 color) {
            style.Colors[slot] = ImGui::ColorConvertU32ToFloat4(color);
        };
        set(ImGuiCol_Text, theme.ink);
        set(ImGuiCol_TextDisabled, theme.faint);
        set(ImGuiCol_WindowBg, theme.paper);
        set(ImGuiCol_ChildBg, hex(0, 0));
        set(ImGuiCol_Border, theme.border);
        set(ImGuiCol_FrameBg, theme.card);
        set(ImGuiCol_FrameBgHovered, theme.card);
        set(ImGuiCol_FrameBgActive, theme.card);
        set(ImGuiCol_Header, theme.selected);
        set(ImGuiCol_HeaderHovered, theme.hover);
        set(ImGuiCol_HeaderActive, theme.selected);
        set(ImGuiCol_ScrollbarBg, hex(0, 0));
        set(ImGuiCol_ScrollbarGrab, theme.scroll);
        set(ImGuiCol_ScrollbarGrabHovered, theme.track);
        set(ImGuiCol_ScrollbarGrabActive, theme.trackHover);
        set(ImGuiCol_TextSelectedBg, theme.textSelection);
    }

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
        ImGui::PushStyleColor(ImGuiCol_ChildBg, theme.card);
        ImGui::PushStyleColor(ImGuiCol_Border, theme.line);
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
            ImGui::GetWindowDrawList()->AddLine({ p.x + indent, p.y }, { right, p.y }, theme.line);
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
        drawText(s_strong, 16, { x, p.y + pad }, theme.ink, f.name);
        drawText(s_body, 14, { x, p.y + pad + nameHeight + px(2) }, theme.muted, f.desc, wrap);

        auto* draw = ImGui::GetWindowDrawList();
        if (f.cheat) {
            float const nameWidth = textSize(s_strong, 16, f.name).x;
            auto const tag = textSize(s_strong, 12, "cheat");
            ImVec2 const a { x + nameWidth + px(9), p.y + pad + (nameHeight - tag.y) / 2.f - px(1) };
            ImVec2 const b { a.x + tag.x + px(14), a.y + tag.y + px(3) };
            draw->AddRectFilled(a, b, theme.accentSoft, px(9));
            drawText(s_strong, 12, { a.x + px(7), a.y + px(1) }, theme.accentText, "cheat");
        }

        ImVec2 const a { p.x + width - knobArea.x, std::round(p.y + (height - knobArea.y) / 2.f) };
        ImVec2 const b { a.x + knobArea.x, a.y + knobArea.y };
        float const radius = knobArea.y / 2.f;
        draw->AddRectFilled(a, b, f.on ? theme.accent : hovered ? theme.trackHover : theme.track, radius);
        draw->AddCircleFilled(
            { a.x + radius + *slide * (knobArea.x - knobArea.y), a.y + radius }, radius - px(3), theme.knob, 24
        );
    }

    // Label, a box to type an exact number, and a thin slider underneath
    void sliderRow(char const* name, float* value, float min, float max, float typedMax, char const* format, bool nested = false, float step = 0.01f) {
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

        drawText(s_strong, 16, { p.x + indent, p.y + top + (boxHeight - px(16) * 1.3f) / 2.f }, theme.ink, name);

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
            *value = min + t * (max - min);
        }
        save |= ImGui::IsItemDeactivated();
        *value = std::clamp(std::round(*value / step) * step, min, typedMax);

        float const y = std::round(p.y + top + boxHeight + trackHeight / 2.f);
        float const at = left + std::clamp((*value - min) / (max - min), 0.f, 1.f) * (right - left);
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled({ left - knob, y - px(2) }, { right + knob, y + px(2) }, theme.selected, px(2));
        draw->AddRectFilled({ left - knob, y - px(2) }, { at, y + px(2) }, theme.accent, px(2));
        draw->AddCircleFilled({ at, y }, knob, held || ImGui::IsItemHovered() ? theme.accentText : theme.accent, 24);
        draw->AddCircleFilled({ at, y }, knob - px(2), theme.knob, 24);

        ImGui::SetCursorPos({ local.x, local.y + total });
        ImGui::Dummy({ 0.f, 0.f });
        ImGui::PopID();
        if (save) Config::get().save();
    }

    bool button(char const* text, float width, bool primary = false) {
        ImGui::PushStyleColor(ImGuiCol_Button, primary ? theme.primary : theme.card);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, primary ? theme.primaryHover : theme.hover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, primary ? theme.primaryActive : theme.selected);
        ImGui::PushStyleColor(ImGuiCol_Text, primary ? theme.onPrimary : theme.ink);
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
        draw->AddRectFilled(p, { p.x + width, p.y + height }, theme.sidebar, px(10));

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
                draw->AddRectFilled(a, b, theme.card, px(8));
                draw->AddRect(a, b, theme.line, px(8));
            }
            else if (ImGui::IsItemHovered()) {
                draw->AddRectFilled(a, b, theme.hover, px(8));
            }
            auto const size = textSize(s_strong, 15, choices[i]);
            drawText(
                s_strong, 15, { (a.x + b.x - size.x) / 2.f, (a.y + b.y - size.y) / 2.f },
                *value == i ? theme.ink : i >= usable ? theme.faint : theme.muted, choices[i]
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
        // Sub-options go back to their defaults, so features work when turned on again
        for (auto* f : cfg.features()) {
            if (f != &cfg.darkMenu) f->on = f->standard;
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
        label(s_body, 14, theme.muted, status.c_str());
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
            label(s_body, 14, theme.accentText, s_replayStatus.c_str());
        }
        if (!s_replayFiles.empty()) {
            gap(12);
            label(s_strong, 14, theme.muted, "Saved replays");
            gap(4);
            for (auto const& file : s_replayFiles) {
                if (ImGui::Selectable(file.c_str(), file == s_replayName, 0, { 0.f, px(26) })) s_replayName = file;
            }
        }
        gap(12);
        endCard();
    }

    void bufferPage(ui::Host const& host) {
        auto& cfg = Config::get();
        beginCard("buffer");
        toggleRow(cfg.buffer);
        std::string status = host.bufferStatus;
        if (!host.otherBuffer.empty()) {
            status = host.otherBuffer + " delays clicks too. Turn one of them off, or your clicks get held back twice.";
        }
        if (cfg.buffer && !status.empty()) {
            label(s_body, 14, theme.accentText, status.c_str());
            gap(12);
        }
        endCard();

        beginCard("size");
        sliderRow("Size in steps", &cfg.bufferSize, 1.f, 60.f, 60.f, "%.0f", false, 1.f);
        std::array<char const*, 7> const names { "2", "4", "8", "16", "24", "32", "40" };
        std::array<float, 7> const sizes { 2.f, 4.f, 8.f, 16.f, 24.f, 32.f, 40.f };
        auto const match = std::ranges::find(sizes, cfg.bufferSize);
        int picked = match == sizes.end() ? -1 : static_cast<int>(match - sizes.begin());
        if (segmented("sizes", names, &picked, 7)) {
            cfg.bufferSize = sizes[picked];
            cfg.save();
        }
        gap(9);
        int const ms = static_cast<int>(std::lround(cfg.bufferSize / 0.24f));
        auto const about = "A click is held back for at most " + std::to_string(ms) + " ms. Bigger saves more clicks, but feels less exact.";
        label(s_body, 14, theme.muted, about.c_str());
        gap(12);
        endCard();

        beginCard("parts");
        toggleRow(cfg.bufferPress);
        toggleRow(cfg.bufferRelease);
        toggleRow(cfg.bufferWave);
        endCard();
    }

    void onlineStatus(ui::Online const& online) {
        if (online.status.empty()) return;
        gap(10);
        label(s_body, 14, online.problem ? theme.accentText : theme.muted, online.status.c_str());
    }

    // Everyone in the room, with the colour of their pointer in the editor
    void peopleCard(ui::Online const& online) {
        beginCard("people");
        for (auto const& person : online.people) {
            rowLine(0.f);
            auto const p = ImGui::GetCursorScreenPos();
            float const width = ImGui::GetContentRegionAvail().x;
            float const height = px(40);
            float const middle = p.y + height / 2.f;
            ImGui::GetWindowDrawList()->AddCircleFilled({ p.x + px(6), middle }, px(6), hex(person.color), 24);
            drawText(s_strong, 16, { p.x + px(24), middle - textSize(s_strong, 16, "A").y / 2.f }, theme.ink, person.name.c_str());
            auto const note = textSize(s_body, 14, person.note.c_str());
            drawText(s_body, 14, { p.x + width - note.x, middle - note.y / 2.f }, theme.muted, person.note.c_str());
            ImGui::Dummy({ width, height });
        }
        endCard();
    }

    void hostingPage(ui::Host const& host) {
        auto const& online = host.online;
        beginCard("room");
        gap(14);
        label(s_strong, 14, theme.muted, "Room code");
        gap(2);
        auto const p = ImGui::GetCursorScreenPos();
        drawText(s_strong, 32, p, theme.ink, online.code.c_str());
        gap(48);
        label(s_body, 14, theme.muted, "Your friend opens this page in their game and types the code. They need this mod too, in the same version.");
        onlineStatus(online);
        gap(12);
        float const half = (ImGui::GetContentRegionAvail().x - px(10)) / 2.f;
        if (button("Copy code", half, true) && host.copyCode) host.copyCode();
        ImGui::SameLine(0.f, px(10));
        if (button("Close room", half) && host.leaveRoom) host.leaveRoom();
        gap(12);
        endCard();

        peopleCard(online);

        beginCard("notes");
        gap(12);
        label(s_body, 14, theme.muted, "The room stays open while you're in the editor. Save like you always do. A copy from before you opened the room is in your levels, with \"backup\" in its name.");
        gap(8);
        label(s_body, 14, theme.muted, "Only give the code to people you trust. They can change anything in this level, and your games connect directly, so they could see your IP address.");
        gap(12);
        if (button("Copy my address", ImGui::GetContentRegionAvail().x) && host.copyAddress) host.copyAddress();
        gap(8);
        label(s_body, 14, theme.muted, "Only needed if the code alone can't connect. Your friend uses it together with the code, and your router has to forward UDP port 24747 to this PC.");
        gap(12);
        endCard();
    }

    void onlinePage(ui::Host const& host) {
        auto const& online = host.online;
        using State = ui::Online::State;
        if (online.state == State::Hosting) return hostingPage(host);

        if (online.state != State::Idle) {
            bool const joining = online.state == State::Joining;
            beginCard("room");
            gap(14);
            label(s_strong, 16, theme.ink, joining ? ("Joining " + online.code).c_str() : "You're in the room");
            if (!joining) {
                gap(4);
                label(s_body, 14, theme.muted, "Save the level if you want to keep your own copy.");
            }
            onlineStatus(online);
            gap(12);
            if (button(joining ? "Cancel" : "Leave room", ImGui::GetContentRegionAvail().x) && host.leaveRoom) host.leaveRoom();
            gap(12);
            endCard();
            if (!joining) peopleCard(online);
            return;
        }

        if (!online.otherMod.empty()) {
            beginCard("other");
            gap(12);
            auto const text = online.otherMod + " shares levels too. Turn one of them off, or they will get in each other's way.";
            label(s_body, 14, theme.accentText, text.c_str());
            gap(12);
            endCard();
        }

        beginCard("host");
        gap(14);
        label(s_strong, 16, theme.ink, "Share your level");
        gap(4);
        label(s_body, 14, theme.muted, online.inEditor
            ? "Friends who join can see and edit this level with you, all at the same time."
            : "Open one of your levels in the editor first, then come back to this page.");
        gap(12);
        ImGui::BeginDisabled(!online.inEditor);
        if (button("Open a room", ImGui::GetContentRegionAvail().x, true) && host.openRoom) host.openRoom();
        ImGui::EndDisabled();
        gap(12);
        endCard();

        beginCard("join");
        gap(14);
        bool const busy = online.inEditor || online.inLevel;
        label(s_strong, 16, theme.ink, "Join a friend");
        gap(4);
        label(s_body, 14, theme.muted, busy ? "Leave this level first, then join from the main menu." : "Type the room code your friend sent you.");
        gap(12);
        ImGui::BeginDisabled(busy);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##code", "ABCD-EFGH", &s_joinCode, ImGuiInputTextFlags_CharsUppercase);
        if (s_byAddress) {
            gap(8);
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::InputTextWithHint("##address", "Your friend's address, like 203.0.113.7:24747", &s_joinAddress);
        }
        gap(10);
        float const half = (ImGui::GetContentRegionAvail().x - px(10)) / 2.f;
        if (button("Join", half, true) && host.joinRoom) host.joinRoom(s_joinCode, s_byAddress ? s_joinAddress : "");
        ImGui::SameLine(0.f, px(10));
        if (button(s_byAddress ? "Use only the code" : "Use an address too", half)) s_byAddress = !s_byAddress;
        ImGui::EndDisabled();
        onlineStatus(online);
        gap(12);
        endCard();
    }

    std::string lowercase(std::string_view text) {
        std::string out(text);
        std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    // Everything whose name or description contains what was typed
    void searchPage() {
        auto const wanted = lowercase(s_search);
        bool any = false;
        beginCard("results");
        for (auto* f : Config::get().features()) {
            if (!lowercase(f->name).contains(wanted) && !lowercase(f->desc).contains(wanted)) continue;
            toggleRow(*f);
            any = true;
        }
        if (!any) {
            gap(12);
            label(s_body, 15, theme.muted, "Nothing matches that.");
            gap(12);
        }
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
                    toggleRow(cfg.noclipLimit, true);
                    if (cfg.noclipLimit) sliderRow("Lowest accuracy %", &cfg.noclipMinimum, 50.f, 100.f, 100.f, "%.1f", true, 0.1f);
                }
                endCard();
                beginCard("player");
                toggleRow(cfg.jumpHack);
                toggleRow(cfg.autoClick);
                if (cfg.autoClick) {
                    toggleRow(cfg.autoClickHold, true);
                    sliderRow("Clicks per second", &cfg.autoClickRate, 1.f, 30.f, 60.f, "%.0f", true, 1.f);
                }
                toggleRow(cfg.respawn);
                if (cfg.respawn) sliderRow("Seconds", &cfg.respawnTime, 0.f, 3.f, 5.f, "%.2f", true);
                endCard();
                break;

            case ui::Page::Buffer:
                bufferPage(host);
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
                beginCard("frames");
                toggleRow(cfg.frameStep);
                endCard();
                break;
            }

            case ui::Page::Level:
                beginCard("level");
                rows(Feature::Window::Level);
                endCard();
                break;

            case ui::Page::Visual:
                beginCard("trajectory");
                toggleRow(cfg.trajectory);
                if (cfg.trajectory) sliderRow("Length in steps", &cfg.trajectoryLength, 30.f, 400.f, 400.f, "%.0f", true, 1.f);
                endCard();
                beginCard("visual");
                for (auto* f : cfg.features()) {
                    if (f->window != Feature::Window::Visual || f == &cfg.trajectory) continue;
                    toggleRow(*f);
                    if (f == &cfg.waveSize && cfg.waveSize) sliderRow("Size", &cfg.waveScale, 0.1f, 3.f, 5.f, "%.2f", true);
                }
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
                beginCard("windows");
                toggleRow(cfg.hudWindow);
                toggleRow(cfg.hudWindowCount);
                if (cfg.hudWindow || cfg.hudWindowCount) {
                    toggleRow(cfg.windowReleases, true);
                    std::array<char const*, 4> const rates { "60 FPS", "120 FPS", "144 FPS", "240 FPS" };
                    static_assert(rates.size() == WINDOW_FPS.size());
                    int picked = static_cast<int>(std::ranges::find(WINDOW_FPS, cfg.windowFps) - WINDOW_FPS.begin());
                    if (segmented("rates", rates, &picked, 4)) {
                        cfg.windowFps = WINDOW_FPS[picked];
                        cfg.save();
                    }
                    gap(8);
                    char about[96];
                    std::snprintf(about, sizeof(about), "One frame is %.1f ms. It shows up about half a second after you click.", 1000.f / cfg.windowFps);
                    label(s_body, 14, theme.muted, about);
                    gap(12);
                }
                endCard();
                beginCard("hud");
                rows(Feature::Window::Hud);
                if (cfg.hudText) {
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::InputTextWithHint("##message", "Your message", &cfg.hudMessage);
                    if (ImGui::IsItemDeactivatedAfterEdit()) cfg.save();
                    gap(12);
                }
                endCard();
                break;
            }

            case ui::Page::Replay:
                replayPage(host);
                break;

            case ui::Page::Online:
                onlinePage(host);
                break;

            case ui::Page::Settings:
                beginCard("menu");
                toggleRow(cfg.darkMenu);
                gap(6);
                endCard();
                beginCard("actions");
                gap(12);
                if (button("Change hotkeys", ImGui::GetContentRegionAvail().x) && host.openHotkeys) host.openHotkeys();
                gap(10);
                if (button("Turn everything off", ImGui::GetContentRegionAvail().x)) turnEverythingOff();
                gap(12);
                endCard();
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
                p, { p.x + size.x, p.y + size.y }, selected ? theme.selected : theme.hover, px(8)
            );
        }
        auto const text = textSize(selected ? s_strong : s_body, 16, name);
        drawText(selected ? s_strong : s_body, 16, { p.x + px(12), p.y + (size.y - text.y) / 2.f }, theme.ink, name);
        return pressed;
    }

    void drawSidebar(ui::Host const& host, ImVec2 size) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(14), px(20)));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.f, px(3)));
        ImGui::BeginChild("sidebar", size, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        auto const p = ImGui::GetCursorScreenPos();
        drawText(s_serif, 25, { p.x + px(12), p.y }, theme.ink, "Claude's Plan");
        gap(44);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##search", "Search", &s_search);
        gap(5);

        bool const searching = !s_search.empty();
        for (size_t i = 0; i < PAGES.size(); i++) {
            auto const page = static_cast<ui::Page>(i);
            if (navItem(PAGES[i].name, !searching && page == s_page)) {
                s_page = page;
                s_search.clear();
            }
        }

        char const* note = host.notSaving
            ? "You used a cheat, so this attempt won't be saved."
            : "Attempts that use a cheat aren't saved.";
        float const wrap = ImGui::GetContentRegionAvail().x - px(16);
        float const noteHeight = textSize(s_body, 13, note, wrap).y;
        ImGui::SetCursorPosY(size.y - px(18) - noteHeight);
        auto const n = ImGui::GetCursorScreenPos();
        drawText(s_body, 13, { n.x + px(12), n.y }, host.notSaving ? theme.accentText : theme.muted, note, wrap);
        ImGui::Dummy({ 0.f, noteHeight });

        ImGui::EndChild();
        ImGui::PopStyleVar(2);
    }

    void drawContent(ui::Host const& host, ImVec2 size) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(28), px(20)));
        ImGui::BeginChild("content", size, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();

        bool const searching = !s_search.empty();
        PageInfo const info = searching ? PageInfo { "Search", "Every option that matches." } : PAGES[static_cast<size_t>(s_page)];
        auto const p = ImGui::GetCursorScreenPos();
        float const width = ImGui::GetContentRegionAvail().x;
        drawText(s_serif, 31, p, theme.ink, info.name);
        drawText(s_body, 15, { p.x, p.y + px(42) }, theme.muted, info.about);

        // Close button
        float const box = px(32);
        ImGui::SetCursorScreenPos({ p.x + width - box, p.y });
        bool const close = ImGui::InvisibleButton("close", { box, box });
        auto* draw = ImGui::GetWindowDrawList();
        if (ImGui::IsItemHovered()) {
            draw->AddRectFilled({ p.x + width - box, p.y }, { p.x + width, p.y + box }, theme.hover, px(8));
        }
        ImVec2 const c { p.x + width - box / 2.f, p.y + box / 2.f };
        float const arm = px(5);
        draw->AddLine({ c.x - arm, c.y - arm }, { c.x + arm, c.y + arm }, theme.muted, px(2));
        draw->AddLine({ c.x - arm, c.y + arm }, { c.x + arm, c.y - arm }, theme.muted, px(2));

        ImGui::SetCursorScreenPos({ p.x, p.y + px(74) });
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        // A separate id for each page, so every page remembers its own scroll position
        ImGui::BeginChild(info.name, { 0.f, 0.f });
        ImGui::PopStyleVar();
        if (searching) searchPage();
        else drawPage(host);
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

    applyTheme();
}

void ui::setPage(Page page) { s_page = page; }

void ui::setSearch(char const* text) { s_search = text; }

void ui::refresh() { s_replayFiles = Replay::list(); }

void ui::draw(Host const& host) {
    if (s_dark != Config::get().darkMenu.on) applyTheme();
    auto const display = ImGui::GetIO().DisplaySize;
    ImVec2 const size { std::min(px(880), std::round(display.x * 0.94f)), std::min(px(640), std::round(display.y * 0.92f)) };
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
        pos, { pos.x + side, pos.y + size.y }, theme.sidebar, px(16), ImDrawFlags_RoundCornersLeft
    );
    drawSidebar(host, { side, size.y });
    ImGui::SameLine(0.f, 0.f);
    drawContent(host, { size.x - side, size.y });
    ImGui::End();
}
