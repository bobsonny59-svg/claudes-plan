// Renders every page of the menu to a PNG, so its look can be checked without the game.
// Usage: preview <output folder>

#include "Config.hpp"
#include "Replay.hpp"
#include "Ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>
#include <imgui_internal.h>
#include <string>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

// Stand-ins for the parts of Replay that need the game
Replay& Replay::get() { static Replay replay; return replay; }
void Replay::setMode(Mode mode) { m_mode = mode; }
geode::Result<> Replay::save(std::string const&) const { return {}; }
geode::Result<> Replay::load(std::string const&) { return {}; }
std::vector<std::string> Replay::list() { return { "back on track", "stereo madness coins" }; }

namespace {
    struct Canvas {
        int w, h;
        std::vector<float> rgb;
        Canvas(int w, int h) : w(w), h(h), rgb(size_t(w) * h * 3) {
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                float const t = float(y) / h;
                float* p = &rgb[(size_t(y) * w + x) * 3];
                p[0] = 30 + 20 * t; p[1] = 90 + 60 * (1 - t); p[2] = 220 - 60 * t;
            }
        }
    };

    float edge(ImVec2 a, ImVec2 b, float x, float y) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); }

    void triangle(Canvas& out, ImDrawVert a, ImDrawVert b, ImDrawVert c, ImVec4 clip, ImTextureData const* tex) {
        float area = edge(a.pos, b.pos, c.pos.x, c.pos.y);
        if (area == 0) return;
        if (area < 0) { std::swap(b, c); area = -area; }
        // Pixels on a shared edge belong to one triangle only, or see-through shapes get seams
        auto const owns = [](ImVec2 p, ImVec2 q) { return (p.y == q.y && q.x > p.x) || q.y < p.y; };
        bool const ab = owns(a.pos, b.pos), bc = owns(b.pos, c.pos), ca = owns(c.pos, a.pos);

        int const x0 = std::max({ 0, int(clip.x), int(std::floor(std::min({ a.pos.x, b.pos.x, c.pos.x }))) });
        int const y0 = std::max({ 0, int(clip.y), int(std::floor(std::min({ a.pos.y, b.pos.y, c.pos.y }))) });
        int const x1 = std::min({ out.w, int(clip.z), int(std::ceil(std::max({ a.pos.x, b.pos.x, c.pos.x }))) });
        int const y1 = std::min({ out.h, int(clip.w), int(std::ceil(std::max({ a.pos.y, b.pos.y, c.pos.y }))) });

        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
            float const u = edge(b.pos, c.pos, x + .5f, y + .5f), v = edge(c.pos, a.pos, x + .5f, y + .5f), w = edge(a.pos, b.pos, x + .5f, y + .5f);
            if (u < 0 || v < 0 || w < 0 || (u == 0 && !bc) || (v == 0 && !ca) || (w == 0 && !ab)) continue;
            float const wa = u / area, wb = v / area, wc = w / area;
            float col[4];
            for (int i = 0; i < 4; i++) {
                int const s = i * 8;
                col[i] = wa * ((a.col >> s) & 255) + wb * ((b.col >> s) & 255) + wc * ((c.col >> s) & 255);
            }
            int const tx = std::clamp(int((wa * a.uv.x + wb * b.uv.x + wc * c.uv.x) * tex->Width), 0, tex->Width - 1);
            int const ty = std::clamp(int((wa * a.uv.y + wb * b.uv.y + wc * c.uv.y) * tex->Height), 0, tex->Height - 1);
            unsigned char const* t = tex->Pixels + (size_t(ty) * tex->Width + tx) * tex->BytesPerPixel;
            float const alpha = col[3] / 255.f * (tex->BytesPerPixel == 4 ? t[3] : t[0]) / 255.f;
            float* p = &out.rgb[(size_t(y) * out.w + x) * 3];
            for (int i = 0; i < 3; i++) p[i] = p[i] * (1 - alpha) + col[i] * alpha;
        }
    }

    void render(Canvas& out, ImDrawData const* data) {
        for (auto const* list : data->CmdLists) for (auto const& cmd : list->CmdBuffer) {
            auto const* tex = cmd.TexRef._TexData;
            if (cmd.UserCallback || !tex) continue;
            for (unsigned i = 0; i < cmd.ElemCount; i += 3) {
                auto const at = [&](unsigned n) { return list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[cmd.IdxOffset + i + n]]; };
                triangle(out, at(0), at(1), at(2), cmd.ClipRect, tex);
            }
        }
    }
}

int main(int argc, char** argv) {
    std::string const folder = argc > 1 ? argv[1] : ".";
    struct Shot { char const* name; ui::Page page; int w, h; bool options; bool dark = false; char const* search = ""; int online = 0; };
    using P = ui::Page;
    std::vector<Shot> const shots {
        { "01-player", P::Player, 1920, 1080, true }, { "02-buffer", P::Buffer, 1920, 1080, true },
        { "03-speed", P::Speed, 1920, 1080, true }, { "04-level", P::Level, 1920, 1080, false },
        { "05-visual", P::Visual, 1920, 1080, true }, { "06-icons", P::Icons, 1920, 1080, true },
        { "07-hud", P::Hud, 1920, 1080, false }, { "08-replay", P::Replay, 1920, 1080, false },
        { "09-settings-dark", P::Settings, 1920, 1080, false, true }, { "10-buffer-dark", P::Buffer, 1920, 1080, true, true },
        { "11-search", P::Player, 1920, 1080, false, false, "wave" }, { "12-player-small-window", P::Player, 1280, 720, true },
        { "13-online", P::Online, 1920, 1080, false }, { "14-online-hosting", P::Online, 1920, 1080, false, false, "", 1 },
        { "15-online-guest-dark", P::Online, 1920, 1080, false, true, "", 2 }, { "16-online-problem", P::Online, 1280, 720, false, false, "", 3 },
        { "17-online-hosting-small", P::Online, 1280, 720, false, false, "", 1 }, { "18-hud-frame-windows", P::Hud, 1920, 1080, true },
    };
    bool fixed = true;

    for (auto const& shot : shots) {
        ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = { float(shot.w), float(shot.h) };
        io.DeltaTime = 1 / 60.f;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
        Config::get().darkMenu.on = shot.dark;
        ui::setup(float(shot.h));
        ui::setPage(shot.page);
        ui::setSearch(shot.search);
        ui::refresh();

        auto& cfg = Config::get();
        for (auto f : { &cfg.noclip, &cfg.respawn, &cfg.rainbow, &cfg.speedhack, &cfg.buffer, &cfg.trajectory, &cfg.autoClick, &cfg.hudWindow, &cfg.hudWindowCount }) f->on = shot.options;
        cfg.speed = 0.75f;
        ui::Host host { .inLevel = true, .notSaving = shot.options, .bufferStatus = "Moved 14 of 96 clicks since you opened this level." };
        auto& online = host.online;
        online.inEditor = shot.online == 0;
        if (shot.online == 1 || shot.online == 2) {
            online.state = shot.online == 1 ? ui::Online::State::Hosting : ui::Online::State::Guest;
            online.code = "K7PM-3XQW";
            online.people = { { "Sam (you)", 0x50A0FF, "Host" }, { "RobTopFan2013", 0x6ED278, "" }, { "Alex", 0xFFC83C, "Playtesting" } };
        }
        if (shot.online == 3) {
            online.problem = true;
            online.status = "No open room has that code. Check the code, and that your friend's room is still open.";
        }

        auto const frame = [&] {
            ImGui::NewFrame();
            ui::draw(host);
            ImGui::Render();
            for (auto* tex : ImGui::GetPlatformIO().Textures) {
                if (tex->Status == ImTextureStatus_WantCreate) tex->SetTexID(1);
                if (tex->Status != ImTextureStatus_WantDestroy) tex->SetStatus(ImTextureStatus_OK);
            }
        };
        auto const place = [] { auto* w = ImGui::FindWindowByName("claudes-plan"); return w ? w->Pos : ImVec2(); };
        for (int i = 0; i < 20; i++) frame();

        // Try to drag the panel by its sidebar, its heading and its edge
        auto const before = place();
        float const s = ui::scale();
        for (ImVec2 const grab : { ImVec2(60 * s, 35 * s), ImVec2(520 * s, 50 * s), ImVec2(2, 300 * s) }) {
            io.AddMousePosEvent(before.x + grab.x, before.y + grab.y); frame();
            io.AddMouseButtonEvent(0, true); frame();
            io.AddMousePosEvent(before.x + grab.x + 200, before.y + grab.y + 120); frame(); frame();
            auto const now = place();
            if (now.x != before.x || now.y != before.y) fixed = false;
            io.AddMouseButtonEvent(0, false); frame();
        }
        io.AddMousePosEvent(-1000, -1000);
        for (int i = 0; i < 5; i++) frame();

        Canvas canvas(shot.w, shot.h);
        render(canvas, ImGui::GetDrawData());
        int const cw = std::min(shot.w, int(940 * s)), ch = std::min(shot.h, int(700 * s));
        int const ox = (shot.w - cw) / 2, oy = (shot.h - ch) / 2;
        std::vector<unsigned char> png(size_t(cw) * ch * 3);
        for (int y = 0; y < ch; y++) for (int x = 0; x < cw * 3; x++) {
            png[size_t(y) * cw * 3 + x] = (unsigned char)std::clamp(canvas.rgb[(size_t(y + oy) * shot.w + ox) * 3 + x] + .5f, 0.f, 255.f);
        }
        stbi_write_png((folder + "/" + shot.name + ".png").c_str(), cw, ch, 3, png.data(), cw * 3);
        ImGui::DestroyContext();
    }
    std::printf("dragging moved the panel: %s\n", fixed ? "no" : "YES");
    return fixed ? 0 : 1;
}
