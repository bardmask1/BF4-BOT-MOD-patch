# dinput8 - BF4 LAN Bot Mod

A proxy dinput8.dll for Battlefield 4 that enhances LAN bot behavior. It intercepts the game's aim profile and chat systems so you can tune bot aim, chat, names, and tags through an INI config file.

## Features

- **Aim tuning** - Override the game's aim profile values per field (all 8 fields always active):
  - fov_degrees - Target acquisition field of view
  - response_seconds - Aim smoothing / response time (lower = snappier)
  - reaction_seconds - Reaction delay before engaging
  - yaw_rate - Horizontal aim speed
  - pitch_rate - Vertical aim speed
  - lock_bias - Target lock stickiness / scoring bias
  - fire_tolerance - Angular error tolerance before firing
  - fire_radius - Aim radius around target to allow firing
- **Custom bot names & tags** - Define your own bot names and clan tags, with identity modes:
  - 0 = native (game defaults)
  - 1 = custom only
  - 2 = custom and native
  - 3 = off (disable tags completely, names only)
- **Custom chat** - Replace per-topic bot chat lines (10 topics x 6 slots). Chat can rotate through extra lines when a topic has more than 6 entries, controlled by rotate_interval_ms.
- **Randomized map list** - Shuffles MapList.txt entries on server startup and writes the randomized rotation to MapList.txt (with a backup at MapList.txt.bak). Controlled by enable_random_map_list in [BotMapList]. Only runs at startup, never during live server operation. The original map list is restored from the backup when disabled.
- **Auto-reload** - The INI is watched for changes and reloaded automatically while the game is running.
- **Default INI generated on first run** - If BotSettingsEnhanced.ini is missing, a default configuration is written automatically the first time the DLL loads.
- **Logging** - Logs are written to server\logs\BotsSettingsEnhanced\.
- **Transparent proxy** - All original dinput8 exports are forwarded to dinput8_orig.dll, so the game behaves normally apart from the bot patches.
- **In-game chat commands** - Change aim settings live via chat: !fov, !response, !reaction, !yaw, !pitch, !bias, !tolerance, !radius. Changes take effect immediately and are saved to INI.

## Installation
> [!WARNING]
> bf4 has a dinput8.dll in the install directory next to the bf4.exe. This is the original DLL that the game loads.
> This is not the correct dinput8.dll to replace. The bot mod proxy DLL must be installed in the server folder where the game loads dinput8.dll from (wherever the server executable is located).
> Do Not overwrite the original dinput8.dll in the bf4 server directory. The proxy DLL will forward all exports to the original DLL, so the game will still function normally.
> It needs to be renamed to dinput8_orig.dll and placed in the same folder as the proxy DLL.

1. Build the project (or obtain a prebuilt dinput8.dll) for your target platform (x64 Release).
2. In the server folder where the bot mod is installed (wherever the server loads dinput8.dll from), rename the original dinput8.dll to dinput8_orig.dll. The proxy DLL loads this original DLL and forwards all exports to it.
3. Place the proxy dinput8.dll in that same folder, taking the spot the original used to occupy.
4. Launch the server. On first run, a default BotSettingsEnhanced.ini will be generated automatically next to the server executable.
5. Edit BotSettingsEnhanced.ini to tune aim values, chat lines, bot names/tags, and other settings. Changes are picked up automatically while the game is running.
6. Check server\logs\BotsSettingsEnhanced\BotSettingsEnhanced_<date>.log for load and patch status.

## Configuration

The generated BotSettingsEnhanced.ini contains these sections:

- [BotAim] - The 8 aim fields (all always active, no patch mask).
- [BotNames] - names_mode, tags_mode, and name1, name2, ... / tag1, tag2, ... entries.
- [BotChat] - enable_custom_chat and rotate_interval_ms.
- [BotChat.<topic>] - One section per chat topic with line1, line2, ... entries.
- [BotMapList] - enable_random_map_list (1 = enable randomized map list rotation, 0 = use original MapList.txt).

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
| !bias <value> | Set target lock stickiness / scoring bias. |
| !tolerance <value> | Set angular error tolerance before firing. |
| !radius <value> | Set aim radius around target to allow firing. |

Each command takes effect immediately in live memory and is saved automatically to BotSettingsEnhanced.ini. The corresponding aim field is also enabled in the patch mask so the override is active.

## Bot Identity Modes

The [BotNames] section supports these modes for both names_mode and tags_mode:

| Value | Mode | Description |
|-------|------|-------------|
| 0 | native | Use game default names/tags only |
| 1 | custom | Use only custom names/tags from INI |
| 2 | custom_and_native | Mix of custom and native (default) |
| 3 | off | Disable completely (names only, no tags) |

Setting tags_mode=off (or 3) will assign custom names to bots but leave clan tags empty.
names_mode=off (or 3) is not supported, as the game requires bots to have names.

## Randomized Map List

The [BotMapList] section controls whether the mod randomizes the server's map rotation on startup.

| Setting | Values | Description |
|---------|--------|-------------|
| enable_random_map_list | 0 or 1 | 1 = enable randomized map list rotation, 0 = use original MapList.txt (default: 1) |

### How it works

1. On server startup, if `enable_random_map_list=1`, the mod reads `MapList.txt` from the server Admin directory (`C:\Program Files (x86)\Steam\steamapps\common\Battlefield 4\Server\Instance\Admin\`).
2. It backs up the original `MapList.txt` to `MapList.txt.bak` (only if a backup doesn't already exist).
3. It shuffles the map entries using a Fisher-Yates shuffle and writes the randomized list to both `RandomMapList.txt` and `MapList.txt`.
4. The server loads the randomized `MapList.txt` on startup.

### Reverting to the original map list

Set `enable_random_map_list=0` in `BotSettingsEnhanced.ini` and restart the server. The mod will restore `MapList.txt` from `MapList.txt.bak`, bringing back the original unrandomized rotation. If no backup exists, `MapList.txt` is left unchanged.

### Important notes

- Map list randomization only runs at **server startup**. It does not modify `MapList.txt` while the server is running.
- The original `MapList.txt` is preserved as `MapList.txt.bak` so you can always revert to the original rotation.

## Building

This is a native C++ project. Build dinput8.cpp together with IniConfig.cpp/IniConfig.h as a DLL for x64 Release. The output dinput8.dll is the proxy DLL to install.

## Known Issues

- Bots tend to spam grenades and launchers if aim settings are set too easy and the launcher settings allow bots to use grenades and launchers.
- dinput8_bf4hook.log is no longer created or used. working on fixing this issue, its not major and doesnt affect gameplay.
- p-a-s launcher shows a read only portion showing fov, reaction, response, yaw, pitch, bias, tolerance, radius. These values do not update to show what settings they actually are, the launcher appears to read these values from the dinput8_bf4hook.log, which is broken. This is a minor issue and does not affect gameplay, only the launcher display.

## BotSettingsEnhanced Editor (BotSettingsEnhancedEditor)

A standalone ImGui-based GUI editor for the BotSettingsEnhanced.ini configuration file. Provides a visual interface to edit all bot settings without manually editing the INI file.

### Features

- **Edit all bot settings visually** - No need to manually edit the INI file
- **Aim settings** - Adjust all 8 aim parameters (FOV, response time, reaction delay, yaw/pitch rates, lock bias, fire tolerance, fire radius) with helpful descriptions and reset-to-default buttons
- **Bot names & tags** - Manage custom bot names and clan tags, choose between native, custom, or combined modes
- **Bot chat** - Configure custom chat lines for 10 different topics (flag events, ticket pressure, kill/death streaks, etc.), with rotation support for topics with more than 6 lines
- **Randomized map list** - Enable/disable randomized map list rotation on server startup
- **Save & generate** - Save changes to the INI or generate a fresh default configuration
- **Exit protection** - Warns about unsaved changes when closing

### Building

The editor is a separate project in the solution (BotSettingsEnhancedEditor.vcxproj). Build for x64 Release. Requires:
- DirectX 11
- ImGui (docking branch)
- Windows SDK

The output is BotSettingsEnhancedEditor.exe - a standalone GUI application.

### Usage

1. Run BotSettingsEnhancedEditor.exe
2. It will auto-detect BotSettingsEnhanced.ini in the current directory or generate a default one if missing.
3. click "Generate Default INI" to restore all settings to defaults if needed
4. Edit settings in the three panels
5. Click "Save" to write changes to the INI file
6. Changes are picked up automatically by the dinput8 mod when the game is running

## Credits

Made by Bardmask. You can do whatever you want with this - use it, modify it, distribute it, anything. Just give credit.