# dinput8 - BF4 LAN Bot Mod

A proxy `dinput8.dll` for Battlefield 4 that enhances LAN bot behavior. It intercepts the game's aim profile and chat systems so you can tune bot aim, chat, names, and tags through an INI config file.

## Features

- **Aim tuning** — Override the game's aim profile values per field:
  - `fov_degrees` — Target acquisition field of view
  - `response_seconds` — Aim smoothing / response time (lower = snappier)
  - `reaction_seconds` — Reaction delay before engaging
  - `yaw_rate` — Horizontal aim speed
  - `pitch_rate` — Vertical aim speed
  - `lock_bias` — Target lock stickiness / scoring bias
  - `fire_tolerance` — Angular error tolerance before firing
  - `fire_radius` — Aim radius around target to allow firing
- **Patch mask** — A bitmask (`patch_mask`) controls which of the 8 aim fields are actually overridden (255 = all fields).
- **Custom bot names & tags** — Define your own bot names and clan tags, with identity modes:
  - `0` = native (game defaults)
  - `1` = custom only
  - `2` = custom and native
- **Custom chat** — Replace per-topic bot chat lines (10 topics × 6 slots). Chat can rotate through extra lines when a topic has more than 6 entries, controlled by `rotate_interval_ms`.
- **Auto-reload** — The INI is watched for changes and reloaded automatically while the game is running.
- **Default INI generated on first run** — If `BotSettingsEnhanced.ini` is missing, a default configuration is written automatically the first time the DLL loads.
- **Logging** — Logs are written to `logs\BotsSettingsEnhanced\` next to the game executable.
- **Transparent proxy** — All original `dinput8` exports are forwarded to `dinput8_orig.dll`, so the game behaves normally apart from the bot patches.

## Installation

1. Build the project (or obtain a prebuilt `dinput8.dll`) for your target platform (x64 Release).
2. In the server folder where the bot mod is installed (wherever the server loads `dinput8.dll` from), rename the original `dinput8.dll` to `dinput8_orig.dll`. The proxy DLL loads this original DLL and forwards all exports to it.
3. Place the proxy `dinput8.dll` in that same folder, taking the spot the original used to occupy.
4. Launch the server. On first run, a default `BotSettingsEnhanced.ini` will be generated automatically next to the server executable.
5. Edit `BotSettingsEnhanced.ini` to tune aim values, chat lines, bot names/tags, and other settings. Changes are picked up automatically while the game is running.
6. Check `logs\BotsSettingsEnhanced\BotSettingsEnhanced_<date>.log` for load and patch status.

## Configuration

The generated `BotSettingsEnhanced.ini` contains these sections:

- `[BotAim]` — The 8 aim fields plus `patch_mask` bitmask.
- `[BotNames]` — `names_mode`, `tags_mode`, and `name1`, `name2`, … / `tag1`, `tag2`, … entries.
- `[BotChat]` — `enable_custom_chat` and `rotate_interval_ms`.
- `[BotChat.<topic>]` — One section per chat topic with `line1`, `line2`, … entries.

Missing or invalid settings are auto-filled with defaults and the file is rewritten on load.

## In-Game Chat Commands

Players can change bot aim settings from in-game chat.
Type any of the following commands in chat (all start with !):

| Command | Description |
|---------|-------------|
| !fov <value> | Set target acquisition field of view in degrees. |
| !response <value> | Set aim smoothing / response time in seconds (lower = snappier). |
| !reaction <value> | Set reaction delay before engaging in seconds. |
| !yaw <value> | Set horizontal aim speed (rad/s). |
| !pitch <value> | Set vertical aim speed (rad/s). |
| !lock <value> | Set target lock stickiness / scoring bias. |
| !fire_tolerance <value> | Set angular error tolerance before firing. |
| !fire_radius <value> | Set aim radius around target to allow firing. |

Each command takes effect **immediately** in live memory and is **saved
automatically to BotSettingsEnhanced.ini**. The corresponding aim field is also enabled in the patch mask so
the override is active.

## Building

This is a native C++ project. Build `dinput8.cpp` together with `IniConfig.cpp`/`IniConfig.h` as a DLL for x64 Release. The output `dinput8.dll` is the proxy DLL to install.


## Credits

Made by Bardmask. You can do whatever you want with this — use it, modify it, distribute it, anything. Just give credit.
