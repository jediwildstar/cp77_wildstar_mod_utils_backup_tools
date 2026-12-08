// The settings the player picks in the game's Settings > Mods > Secure Your Mods page (Mod Settings). Mod Settings
// saves them in <game>\red4ext\plugins\mod_settings\user.ini, section [SecureYourModsSettings], which is read here
// at launch, before any script runs. Keep the defaults in step with r6\scripts\SecureYourMods\Settings.reds: they
// apply until the page has been saved once.
#pragma once
#include <string>

namespace BackupTools
{
// Where the copies go: the "Backup location" list. The names are the enum's value names in Settings.reds, which is how
// Mod Settings writes the choice in user.ini (location = SavedGames).
enum class BackupLocation
{
    SavedGames,   // Saved Games\SYM Backups
    Drive,        // <drive>:\Cyberpunk2077 Mods\SYM Backups
    SettingsFile  // the folder written in SYM_Backup_Settings.ini
};

struct Settings
{
    bool enabled = true;          // a backup at every launch
    BackupLocation location = BackupLocation::SavedGames;
    char drive = 'D';             // BackupLocation::Drive: <drive>:\Cyberpunk2077 Mods\SYM Backups
    std::string folderFromFile;   // BackupLocation::SettingsFile: BackupFolder in SYM_Backup_Settings.ini (UTF-8),
                                  // filled in by the plugin (ParseFolderFile), not read from user.ini
    int maxBackups = 10;          // copies kept, oldest deleted first
    bool skipUnchanged = true;    // no new copy when nothing changed since the last one
    bool userDataOnly = true;     // leave out files the mod manager (Vortex) installed and nobody changed
    int maxFileSizeMB = 100;      // larger files are left out (0 = no limit)

    bool cet = true;              // bin\x64\plugins\cyber_engine_tweaks (CET settings, every Lua mod's data)
    bool redscript = true;        // r6 (storages, configs) without r6\cache and logs
    bool red4ext = true;          // red4ext (plugin settings, Mod Settings' user.ini) without logs
    bool archives = true;         // archive\pc\mod and mods (your own .archive / .xl files)
    bool modList = true;          // list of the installed mods + Vortex's deployment list
    bool gameSettings = true;     // %LOCALAPPDATA%\CD Projekt Red\Cyberpunk 2077 (UserSettings.json)
    bool saves = false;           // Saved Games\CD Projekt Red\Cyberpunk 2077

    // one line per setting, used to tell whether the last copy was made with the same choices
    std::string Signature() const;
};

constexpr const char* SettingsSection = "SecureYourModsSettings";

// Reads the settings from Mod Settings' user.ini text; the defaults stay for anything missing. found = the section exists.
Settings ParseSettings(const std::string& aIniText, bool* aFound = nullptr);

// The readable settings file next to the plugin, <game>\red4ext\plugins\SecureYourMods\SYM_Backup_Settings.ini, for
// what the game's settings page can't take (a folder path: its text boxes can't paste)
constexpr const char* SettingsFileName = "SYM_Backup_Settings.ini";

// "Back up now": the page's script (BackupNow.reds) writes this file in <game>\r6\storages\SecureYourMods (its
// RedFileSystem storage); the plugin deletes it and makes a backup
constexpr const char* RequestStorage = "SecureYourMods";
constexpr const char* RequestFileName = "SYM_Backup_Request.txt";

// The file as the plugin writes it when it is missing (UTF-8, Windows line endings)
std::string SettingsFileTemplate();

// The BackupFolder value of that file's text (UTF-8): everything after the '=', trimmed, without surrounding quotes.
// Lines starting with ; or # are comments; a ';' later in a line is part of the path. Empty when there is none.
std::string ParseFolderFile(const std::string& aText);
} // namespace BackupTools
