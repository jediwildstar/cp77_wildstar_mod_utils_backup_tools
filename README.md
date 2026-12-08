# Secure Your Mods

(project `cp77_wildstar_mod_utils_backup_tools`)

A mod that backs up all the data you build up while modding (World Builder projects, Removal Editor lists, ArchiveXL
files, mod settings, etc.) every time you launch Cyberpunk 2077, into a folder outside the game folder.

## Using it

1. Install it (WolvenKit: **Install**). It needs [RED4ext](https://www.nexusmods.com/cyberpunk2077/mods/2380),
   [redscript](https://www.nexusmods.com/cyberpunk2077/mods/1511) and
   [Mod Settings](https://www.nexusmods.com/cyberpunk2077/mods/4885) (0.2.38 or later). The Back up now switch also
   needs [Codeware](https://www.nexusmods.com/cyberpunk2077/mods/7780) and
   [RedFileSystem](https://www.nexusmods.com/cyberpunk2077/mods/13378).
2. In the game: **Settings > Mods > Secure Your Mods**. Pick what to back up, where the copies go
   ([Backup location](#backup-location)), how many to keep, and press Apply.
3. From then on every launch makes a dated copy, e.g. `Saved Games\SYM Backups\SYM_Backup_2026-12-08_14-05-33\`
   (search "SYM_Backup" or "backup" to find them). The settings apply from the next backup.
   [Back up now](#back-up-now) on the same page makes one whenever you want.

Until the page has been saved once, the defaults apply: everything except save games, into
`Saved Games\SYM Backups` (next to the game's own `Saved Games\CD Projekt Red` folder), 10 copies kept.

### Settings

| Setting | Default | What it does |
|---|---|---|
| Back up now | off | Switch on: a backup right away (see [Back up now](#back-up-now)); off again the next time the page opens |
| Back up at every launch | on | A backup each time the game starts |
| Backup location | Saved Games | Saved Games, a drive, or the folder in the settings file: see [Backup location](#backup-location) |
| Drive | D: | With **Drive of your choice**: the drive the copies go to (shown only then) |
| Copies to keep | 10 | Oldest copies beyond this are deleted (only folders this mod made, recognised by their `backup_info.txt`) |
| Only when something changed | on | At launch, no new copy when no file changed since the last one |
| Cyber Engine Tweaks and its mods | on | `bin\x64\plugins\cyber_engine_tweaks` (CET settings and bindings, every Lua mod's data) |
| Redscript mods (r6) | on | `r6`, without the script cache |
| RED4ext plugins | on | `red4ext` (plugin settings, Mod Settings' `user.ini`) |
| Archive and ArchiveXL files | on | `archive\pc\mod` and `mods` |
| List of installed mods | on | `mods_installed.txt` + a copy of Vortex's deployment list |
| Game settings | on | `%LOCALAPPDATA%\CD Projekt Red\Cyberpunk 2077` |
| Save games | off | `Saved Games\CD Projekt Red\Cyberpunk 2077` |
| Only your data and changed files | on | Leaves out files Vortex installed that nobody changed (Vortex keeps them anyway). Without Vortex, everything in the chosen folders is copied |
| Largest file to copy (MB) | 100 | Bigger files are left out and listed in `backup_info.txt`; 0 = no limit |

Always left out: logs (`*.log`, `logs` folders), the game's script cache (`r6\cache`), Vortex's marker files, and the
backup folder itself.

### A copy

```
<backup folder>\SYM_Backup_2026-12-08_14-05-33\
  backup_info.txt       what was copied, what was left out and why
  files.txt             every file with its size and date (used to tell whether anything changed)
  mods_installed.txt    the mods Vortex deployed
  vortex\               Vortex's deployment list
  game\                 files from the game folder, same layout
  appdata_local\        %LOCALAPPDATA%\CD Projekt Red\Cyberpunk 2077
  saved_games\          Saved Games\CD Projekt Red\Cyberpunk 2077
```

To restore, copy what you need back to the same place (`game\` = the game folder).

### Back up now

Switch **Back up now** on and a backup starts right away, in the background. Your other changes on the page are
applied first, so the backup uses them. It always makes a new copy, even when nothing changed, works with **Back up at
every launch** switched off, and counts towards **Copies to keep**. The switch stays on while the page is open and is
off again the next time it opens; switch it off and on again for another copy.

How: the page's script (`BackupNow.reds`, a Codeware service) writes `r6\storages\SecureYourMods\SYM_Backup_Request.txt`
with RedFileSystem; the plugin waits for that file (without using any CPU), deletes it and makes the copy. Without
Mod Settings, Codeware or RedFileSystem, `BackupNow.reds` compiles to nothing (other mods' scripts are not affected)
and the switch does nothing; the backups at launch still work.

### Backup location

| Choice | The copies go to |
|---|---|
| Saved Games (default) | `Saved Games\SYM Backups`, next to the game's own `Saved Games\CD Projekt Red` folder |
| Drive of your choice | `<drive>:\Cyberpunk2077 Mods\SYM Backups`, on the drive picked in **Drive** (C: to Z:) |
| Folder in the settings file | the folder written in `SYM_Backup_Settings.ini` (below) |

The game's text boxes can't paste, so a folder of your own goes in a plain text file instead:
`<game>\red4ext\plugins\SecureYourMods\SYM_Backup_Settings.ini`. The plugin makes it at the first launch, with
the explanation in it. Open it with Notepad and write the path after the `=`, as Windows copies it (quotes are fine,
single backslashes, `%USERPROFILE%` and other variables work):

```
BackupFolder = E:\Backups\Cyberpunk
```

It applies at the next launch. The file is yours: mod updates don't overwrite it (it isn't part of the mod's files),
and it is backed up with the rest of `red4ext`.

When the chosen place can't be used (the drive isn't there, the file's line is empty or not a full path, or the folder
can't be made), that launch's copy goes to `Saved Games\SYM Backups` and the log says why.

The plugin writes what it did to the RED4ext log (`red4ext\logs\`, the `secureyourmods` log).

## How it works

Redscript and Cyber Engine Tweaks can only read and write files in their own folders, so the copying is done by a
small RED4ext plugin (`red4ext\plugins\SecureYourMods\SecureYourMods.dll`). The settings page is redscript
(`r6\scripts\SecureYourMods\Settings.reds`), shown by Mod Settings, which saves the values in
`red4ext\plugins\mod_settings\user.ini`. The plugin reads them from there (and the folder from its own
`SYM_Backup_Settings.ini`) when the game starts, before any script runs, and copies on a background thread with low CPU and disk priority, so the game loads at full speed. It doesn't
touch the game's memory, so it keeps working across game updates.

## Layout

```
source\resources\r6\scripts\SecureYourMods\Settings.reds         settings page (redscript)
source\resources\r6\scripts\SecureYourMods\BackupNow.reds        the Back up now switch (Codeware service)
source\resources\red4ext\plugins\SecureYourMods\SecureYourMods.dll   the plugin, built from plugin\
plugin\src\        plugin source (C++17)
plugin\tests\      tests of the backup logic (run on Linux: see below)
plugin\build_windows.sh
```

## Building the plugin

With MinGW-w64 (Linux, WSL, or MSYS2 on Windows):

```
cd plugin
./build_windows.sh          # -> build/SecureYourMods.dll, copy it to source\resources\red4ext\plugins\SecureYourMods\
g++ -std=c++17 -o build/test_core tests/test_core.cpp src/BackupCore.cpp src/Settings.cpp src/Json.cpp && ./build/test_core
```

The settings page and the plugin share the setting names and defaults (`Settings.reds` and `plugin\src\Settings.hpp`):
change both together.
