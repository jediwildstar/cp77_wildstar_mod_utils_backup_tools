// The backup itself, kept free of Windows calls (they come in through Platform) so it can be tested anywhere.
#pragma once
#include "Settings.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace BackupTools
{
namespace fs = std::filesystem;

struct FileStat
{
    bool ok = false;
    uint64_t size = 0;
    int64_t mtimeMs = 0; // milliseconds since 1970-01-01 UTC
};

enum class LogLevel { Info, Warn, Error };

struct Platform
{
    std::function<FileStat(const fs::path&)> stat;
    std::function<bool(const fs::path& aFrom, const fs::path& aTo, std::string* aError)> copy;
    std::function<bool(const fs::path&, std::string* aError)> removeTree;
    std::function<std::string()> folderStamp;         // "2026-12-08_14-05-33", local time
    std::function<std::string()> nowText;             // "2026-12-08 14:05:33"
    std::function<std::string(const std::string&)> expandVariables; // %USERPROFILE% and the like
    std::function<void(LogLevel, const std::string&)> log;
    std::function<fs::path(char aLetter)> driveRoot;  // "D:\" (unset: that)
};

struct Locations
{
    fs::path gameRoot;           // the folder with bin, r6, red4ext and archive in it
    fs::path localAppData;       // %LOCALAPPDATA%\CD Projekt Red\Cyberpunk 2077 (empty = unknown)
    fs::path savedGames;         // Saved Games\CD Projekt Red\Cyberpunk 2077 (empty = unknown)
    fs::path defaultDestination; // Saved Games\SYM Backups
};

struct Result
{
    enum class Status { Done, Unchanged, Disabled, Failed } status = Status::Failed;
    fs::path destination;          // the folder the copies went to
    fs::path folder;               // the new copy (Done) or the copy that is still current (Unchanged)
    size_t files = 0;
    uint64_t bytes = 0;
    size_t fromModManager = 0;     // left out: installed by Vortex and unchanged
    size_t tooLarge = 0;
    size_t failed = 0;
    size_t removedOld = 0;
    bool haveModManagerList = false;
    std::string message;
};

constexpr const char* BackupMarker = "Secure Your Mods backup";
// each copy is a folder "SYM_Backup_2026-12-08_14-05-33" (easy to find by searching "backup")
constexpr const char* BackupFolderPrefix = "SYM_Backup_";

// the folder under a drive the copies go to with BackupLocation::Drive
constexpr const char* DriveFolder = "Cyberpunk2077 Mods";
constexpr const char* DriveSubfolder = "SYM Backups";

struct Destination
{
    fs::path folder;
    std::string fallbackReason; // why the chosen place isn't used and the default folder is (empty: it is used)
};

// The folder the settings choose (Saved Games, a drive, or the settings file's folder), or the default folder
// (Saved Games\SYM Backups) when the chosen one can't be used: a drive that isn't there, an empty or partial path.
Destination ResolveDestination(const Settings& aSettings, const Locations& aLocations, const Platform& aPlatform);

Result RunBackup(const Settings& aSettings, const Locations& aLocations, const Platform& aPlatform,
                 const std::atomic<bool>& aStop);
} // namespace BackupTools
