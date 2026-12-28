# Claude's Plan

A Geometry Dash mod menu with a multiplayer level editor, a click buffer, trajectory, noclip, speedhack, a replay bot and more.

Works with Geometry Dash 2.2091 on Windows, and needs [Geode](https://geode-sdk.org) 6.2.0 or newer.

![The Online page while a room is open](docs/online.png)

## Install

1. Install [Geode](https://geode-sdk.org/install).
2. Sign in to GitHub, open the newest successful [build](https://github.com/bobsonny59-svg/claudes-plan/actions/workflows/build.yml), and download `claudes.plan` at the bottom of the page.
3. Unzip it and put `claudes.plan.geode` in the `geode/mods` folder inside your Geometry Dash folder.
4. Start the game and press **Insert** or **F8** to open the menu.

## Build a level together

1. Open one of your levels in the editor.
2. Open the menu, go to **Online** and choose **Open a room**.
3. Send the room code to your friends. Everyone needs the same version of the mod.
4. They type the code on their own Online page, from the main menu.

Up to 8 people can edit at once. You see each other's pointers, selections and playtests. The room stays open while the host is in the editor.

**This part is new and hasn't been used much yet.** Opening a room first saves a copy of your level with "backup" in its name. Please [report](https://github.com/bobsonny59-svg/claudes-plan/issues) anything that goes wrong. Don't use it together with another mod that shares levels.

### What is sent where

- Players connect directly to each other, so people in your room could see your IP address. They can also change anything in the level. Only share a code with people you trust.
- To find each other, the games leave short encrypted notes on [ntfy.sh](https://ntfy.sh), and ask a Cloudflare or Google server for their own public address.
- Nothing is sent until you open or join a room.

## What else is in it

| Page | Options |
| --- | --- |
| Player | Noclip with an accuracy limit, jump hack, auto clicker, respawn time |
| Buffer | Holds a click back for a moment if clicking right now would kill you |
| Speed | Speedhack, frame stepper |
| Level | Start position switcher, layout mode, mirror portal options, no object glow, instant transitions |
| Visual | Trajectory, hitboxes, hitbox trail, and switches for shake, particles, trails and flashes |
| Icons | Unlock all icons, rainbow icon |
| HUD | FPS, CPS, percentage, noclip accuracy, session time, custom text and more |
| Replay | Record a run and play it back |

Options that count as cheating have a "cheat" label. Attempts that use one aren't saved, so they can't give you progress you didn't earn.

![The Buffer page](docs/buffer.png)

## Build it yourself

Every push is built by [GitHub Actions](.github/workflows/build.yml), so the easiest way is to fork this repo and let it run there. To build on your own PC, set up the [Geode SDK](https://docs.geode-sdk.org) and run `geode build`.

- `src/` is the mod.
- `online/` is the networking and the shared level. It doesn't depend on the game, so it can be tested without it.
- `tools/onlinetest/` tests `online/`, and `tools/preview/` draws the menu without the game.

## Credits

- [Multiplayer Editor](https://github.com/ZyyeDev/MultiplayerEditor) by ZyyeDev: how colours and level settings are shared
- [ENet](https://github.com/lsalzman/enet) by Lee Salzman
- [Geode](https://github.com/geode-sdk/geode), [gd-imgui-cocos](https://github.com/matcool/gd-imgui-cocos) and [Dear ImGui](https://github.com/ocornut/imgui)

Licence texts for the multiplayer editor's parts are in [online/THIRD-PARTY.md](online/THIRD-PARTY.md).

## Licence

[MIT](LICENSE). The projects under Credits keep their own licences.

This is a fan project. It isn't made or approved by RobTop Games or Anthropic.
