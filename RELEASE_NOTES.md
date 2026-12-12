## MXB Server Manager 1.4.0 and MXB In-game Plugin 1.4.0

The biggest update so far: an in-game menu for riders and staff, roles and permissions, reports, private messages, track and race stats, and a much clearer account of what these programs do on your PC.

**Install:** download `MXB-Server-Manager-1.4.0.zip`, extract it and run `Setup.exe`. Already on 1.2.1 or newer: Settings → Updates & About → **Update now**. Players who only want the plugin: `MXB-Ingame-Plugin-1.4.0.zip`, or *Plugin only* in the setup.

Check a download: `SHA256SUMS.txt` lists each zip's SHA-256, and `gh attestation verify <zip> --repo portylol/mxbikes-server-no-portforward` shows the commit and workflow that built it.

### In-game plugin (new)
- A menu on its own key (F8 by default) with Home, Riding, Players, Messages, Server, Widgets, Discord, Settings and Admin pages. Works with keyboard, mouse and a controller (Xbox or any pad the game uses), and a controller combo of your choice can open it.
- Make it yours: 6 themes, 8 accent colours plus your own, background opacity and menu size.
- Player cards show tracks, laps and race results. On the server you're on, everyone with the plugin shows up. Riders without it show "No data".
- All-server history is private: you always see your own tracks, laps and race results from every server; other riders see them only if you turn on **Share my all-server stats** (off by default).
- On-track widgets (speed and gear, lap timer, standings, inputs, track map, live delta, gaps, session timer, lap history, telemetry, PC performance), placed and sized on screen.
- Kick and ban notices cover the whole screen in black and lock your controls while they show.
- Reports, private messages, notification sounds (can be turned off).

### Staff tools (in game, with the manager)
- Roles and permissions: any number of roles with their own tag, colour, rank, login (password or linked Discord role) and permissions.
- Role immunity: choose, per role, which other roles can't punish it.
- Staff can't warn, kick or ban themselves unless their role has the "act on themselves" permission.
- Staff tabs: Moderate, Reports (with Watch), Chat (read-only plus Say), Joins, Settings.
- Muting and chat moderation are done from the manager or Discord, not in the game.

### Manager
- Player cards and the Discord `/player` command show tracks, laps and race results for **this server only**. Nothing from other servers is stored.
- Banned players can join, see the ban notice, and are removed when its timer ends.
- The plugin finds your manager from the server list too, and keeps trying if the relay port isn't reachable.

### Safety and transparency
- The plugin's source is in this repository (`ingame-plugin\`), built and released together with the manager.
- Update now and plugin installs check the download against `SHA256SUMS.txt`; the setup installs the plugin only from its own zip.
- No launcher exe, hidden update scripts or temp firewall scripts. The setup adds firewall rules itself after one administrator prompt.
- The plugin has no system-wide keyboard hook. It reads keys only while you type in its menu with the game in front, and the controller only while the menu is open.
- Your internet address (when the router won't say) comes from one STUN request instead of a "what's my IP" website, and can be switched off.
- Automatic update checks can be switched off. Uninstall button in Settings → Updates & About.
- MIT licence, third-party notices, and a README section listing every connection and change the programs make.
