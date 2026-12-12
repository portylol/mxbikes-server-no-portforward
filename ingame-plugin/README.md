# MXB In-game Plugin for MX Bikes

Made by **Aidyn** · [Discord server](https://discord.gg/vu7sV8kNUc) · Part of the [MXB Server Manager](https://github.com/portylol/mxbikes-server-no-portforward) · Suggestions and bug reports: hvhh121411@gmail.com · Free and open source (MIT licence)

A plugin for MX Bikes that works together with servers run by the MXB Server Manager.

## What it does

Everything is in game: press **F8** on a track (testing, a race or a server) for the **MXB menu**. Use the mouse; F8 or Esc closes it. MX Bikes only draws plugins on a track, so the key does nothing in the game's own menus.

- **Home:** your player card, the server at a glance, quick actions, and this session's laps, best lap and top speed.
- **Players:** who's online. Click a rider for their card. Players can **Report** a rider to the server's admins.
- **Widgets:** on-track widgets you can turn on or off, resize and move: **Server**, **Speed and gear** (with an RPM bar), **Lap timer** (this lap, last, best, split deltas, your position), **Standings** (gaps in races, best laps in practice), **Inputs** (throttle, brakes, clutch, steering) and **Track map** (every rider on it). Click **Move and resize on screen**, then drag a widget to move it or drag its corner to resize it. Options: km/h or mph, the clock, and how see-through they are.
- **Settings:** your plugin settings, saved on your PC. Each one shows where its value comes from:
  1. **forced by the server** you're on (locked while you're there, back to yours when you leave),
  2. **your choice**,
  3. **this PC's default**, if the MXB Server Manager runs here,
  4. the built-in default.
  Settings: the menu key (click it to change, F1 to F12), kick and ban notices, joining through playit from the server list, and the "Press F8" hint when you join.
- **Discord:** your link code, with buttons to copy it or the whole `/link code:` command, for servers whose Discord uses the MXB Server Manager bot. Type it in the server's Discord, then join the server to confirm. Only server admins can remove a link.
- **Server:** what the server you're on forces, its message, and whether notices and in-game admin are on.
- **Admin:** for server admins. Type the server's in-game admin password (it never leaves your PC: only a one-time proof of it is sent). Then pick a player, a preset or typed reason, and **Warn**, **Kick**, **Ban 1 h / 1 day / 7 days** or **Ban forever**. Every action needs a second click to confirm. Admins can also send a **message to everyone** in the server chat. Ctrl+V pastes into the text boxes.

Also in 1.4: **Riding** (your laps and records), **Messages** (private messages to other riders with the plugin, relayed by the server and never stored), a **PC widget** (FPS, frame time, ping, CPU, GPU, memory), notification sounds you can turn off, and for staff the Moderate, Reports (with **Watch**: spectate the reported rider), Chat, Joins and Settings tabs.

On servers running the MXB Server Manager you also get:

- **Kick and ban notices:** before you're removed, a full-screen notice says who did it, why and until when, with a countdown. A banned player who rejoins sees it too. Warnings show as a banner. The server can lock your controls while a notice shows.
- **A pop-up listing the settings the server forces**, when you join.
- **Joining through playit from the server list:** the server tells the plugin its playit address, so clicking it in the in-game server list connects through playit (more reliable for servers without port forwarding). Other servers aren't affected. Turn it off in Settings.

## What it does to your game and PC

Everything below is in the source code (`src\`); nothing is downloaded or run later.

**Inside the game** (MX Bikes loads the plugin itself, through its normal plugin interface; nothing is injected from another program):

- **Drawing the menu**: it wraps the game's `SwapBuffers` call (through the game's import table) to draw the menu and widgets with Dear ImGui after each frame, and watches the game window's messages for the mouse wheel.
- **The game's connection**: it wraps the game's `sendto` and `recvfrom` calls (import table) to see which server address the game is connected to, so it can talk to that server's MXB Server Manager. With *Join through playit from the server list* on, packets to a server's listed address go to the playit address that server announced instead. Nothing in the game's packets is read or changed.
- **Keys and controllers**: keys are read only while you type in one of the menu's text boxes and the game is the window in front; the menu key only while the game is in front; the controller only while the menu is open. There is no system-wide keyboard hook. While you type in a box, and while a kick or ban notice locks the controls (a server setting), the game is told no keys are pressed and the controller is centred: the plugin answers the game's DirectInput calls for it.
- It doesn't read or change the game's memory, other plugins, mods, paints or models, and it doesn't touch any game check or anti-cheat.

**Network**: only UDP to the server you're connected to (and the four ports next to it, to find its MXB Server Manager), plus looking up playit addresses servers announced. What it sends: your rider name and GUID (both already known to that server), your plugin version, and what you do in the menu (reports, messages, admin actions). Nothing goes to any other server or website, and there's no telemetry.

**Files** (all in `Documents\PiBoSo\MX Bikes\mxbmanager\`, see the table below): your settings, routes, session, records, results and a log. On your PC it reads only the clipboard when you press Ctrl+V in a text box, and for the PC widget, Windows' own GPU and memory counters.

**Removing it** deletes nothing else: delete `mxbmanager.dlo` and `mxbmanager_data`, and the `Documents\PiBoSo\MX Bikes\mxbmanager` folder if you want your settings gone too.

## Install

**Easiest:** in the MXB Server Manager, open **Settings → In-game Plugin → Install plugin**. Or run the manager's setup and pick *In-game plugin only* if you don't host.

**By hand:**
1. Close MX Bikes.
2. Copy everything in this zip's `plugins` folder into your MX Bikes `plugins` folder. By default that's `C:\Program Files (x86)\Steam\steamapps\common\MX Bikes\plugins`; in Steam, right-click MX Bikes → Manage → Browse local files.
3. Start MX Bikes.

You need Windows 10 or 11 (64-bit). Nothing else to install.

**Remove it:** delete `mxbmanager.dlo` and the `mxbmanager_data` folder from the plugins folder, or click **Remove plugin** in the manager.

## Files

| Where | What |
|---|---|
| `MX Bikes\plugins\mxbmanager.dlo` | The plugin MX Bikes loads |
| `MX Bikes\plugins\mxbmanager_data\` | The in-game menu fonts |
| `Documents\PiBoSo\MX Bikes\mxbmanager\player.ini` | Your settings |
| `Documents\PiBoSo\MX Bikes\mxbmanager\plugin.ini` | Written by the MXB Server Manager on a hosting PC |
| `Documents\PiBoSo\MX Bikes\mxbmanager\routes.ini` | playit addresses servers told the plugin about |
| `Documents\PiBoSo\MX Bikes\mxbmanager\session.ini` | Your rider name, GUID and last server |
| `Documents\PiBoSo\MX Bikes\mxbmanager\plugin.log` | What the plugin did, for bug reports |

## Building from source

`build.bat` builds `build\mxbmanager.dlo`. It needs Visual Studio 2019 or 2022 with *Desktop development with C++*. `package.bat` makes the release zip.

Third-party code and fonts: [Dear ImGui](https://github.com/ocornut/imgui) 1.91.9b (MIT licence, `third_party\imgui\LICENSE.txt`), and the Inter font (SIL Open Font License, `assets\fonts\OFL.txt`), converted to MX Bikes' font format by the MXBMRP3 project. The plugin uses PiBoSo's MX Bikes plugin interface.

Releases are built from this source by GitHub Actions together with the MXB Server Manager, with SHA-256 checksums and GitHub build provenance.

Not affiliated with PiBoSo or MX Bikes.
