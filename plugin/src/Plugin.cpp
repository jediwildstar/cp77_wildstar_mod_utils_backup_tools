// Secure Your Mods - RED4ext plugin. At every launch of the game it copies the mod data you picked in
// Settings > Mods > Secure Your Mods (a redscript Mod Settings page) to your backup folder, on a background
// thread with low CPU and disk priority, so the game isn't slowed down. Redscript and CET can't read or write files
// outside their own folders, so the copying has to be done by a native plugin; the settings page is redscript.
//
// The page picks where the copies go: Saved Games, a drive, or the folder written in SYM_Backup_Settings.ini, a
// readable file next to this plugin (the game's text boxes can't paste, so a path is typed there instead). The plugin
// makes that file when it is missing.
//
// "Back up now" on the page: switching it on makes the page's script (BackupNow.reds) write a request file in
// r6\storages\SecureYourMods with RedFileSystem. This plugin waits (without using any CPU) for that file, deletes it
// and makes a backup.
#include "BackupCore.hpp"
#include "Red4extApi.hpp"
#include "Settings.hpp"

#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace
{
using namespace BackupTools;

Red4ext::PluginHandle gHandle = nullptr;
const Red4ext::Sdk* gSdk = nullptr;
HANDLE gThread = nullptr;
HANDLE gStopEvent = nullptr; // set when the game closes: wakes the thread waiting for "Back up now"
std::atomic<bool> gStop{false};

void Log(LogLevel aLevel, const std::string& aMessage)
{
    if (!gSdk || !gSdk->logger)
        return;
    switch (aLevel)
    {
    case LogLevel::Info: gSdk->logger->Info(gHandle, aMessage.c_str()); break;
    case LogLevel::Warn: gSdk->logger->Warn(gHandle, aMessage.c_str()); break;
    case LogLevel::Error: gSdk->logger->Error(gHandle, aMessage.c_str()); break;
    }
}

// \\?\ form for paths longer than MAX_PATH
std::wstring LongPath(const fs::path& aPath)
{
    std::wstring text = aPath.wstring();
    if (text.size() < 240 || text.rfind(L"\\\\?\\", 0) == 0)
        return text;
    if (text.rfind(L"\\\\", 0) == 0)
        return L"\\\\?\\UNC\\" + text.substr(2);
    return L"\\\\?\\" + text;
}

FileStat Stat(const fs::path& aPath)
{
    FileStat stat;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(LongPath(aPath).c_str(), GetFileExInfoStandard, &data))
        return stat;
    ULARGE_INTEGER time;
    time.LowPart = data.ftLastWriteTime.dwLowDateTime;
    time.HighPart = data.ftLastWriteTime.dwHighDateTime;
    stat.ok = true;
    stat.size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    stat.mtimeMs = static_cast<int64_t>((time.QuadPart - 116444736000000000ULL) / 10000ULL);
    return stat;
}

std::string LastErrorText(DWORD aError)
{
    wchar_t* buffer = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                   aError, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::string text = buffer ? fs::path(buffer).u8string() : "error " + std::to_string(aError);
    if (buffer)
        LocalFree(buffer);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ' || text.back() == '.'))
        text.pop_back();
    return text;
}

bool Copy(const fs::path& aFrom, const fs::path& aTo, std::string* aError)
{
    auto to = LongPath(aTo);
    if (!CopyFileW(LongPath(aFrom).c_str(), to.c_str(), FALSE))
    {
        if (aError)
            *aError = LastErrorText(GetLastError());
        return false;
    }
    // a read-only source would make the copy read-only, and the old copy undeletable later
    DWORD attributes = GetFileAttributesW(to.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY))
        SetFileAttributesW(to.c_str(), attributes & ~FILE_ATTRIBUTE_READONLY);
    return true;
}

bool RemoveTree(const fs::path& aPath, std::string* aError)
{
    std::error_code ec;
    for (fs::recursive_directory_iterator it(aPath, ec), end; !ec && it != end; it.increment(ec))
    {
        auto path = LongPath(it->path());
        DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY))
            SetFileAttributesW(path.c_str(), attributes & ~FILE_ATTRIBUTE_READONLY);
    }
    ec.clear();
    fs::remove_all(aPath, ec);
    if (ec && aError)
        *aError = ec.message();
    return !ec;
}

std::string Stamp(const char* aFormat)
{
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char text[64];
    std::snprintf(text, sizeof(text), aFormat, time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute,
                  time.wSecond);
    return text;
}

std::string ExpandVariables(const std::string& aText)
{
    if (aText.find('%') == std::string::npos)
        return aText;
    auto wide = fs::u8path(aText).wstring();
    DWORD size = ExpandEnvironmentStringsW(wide.c_str(), nullptr, 0);
    if (!size)
        return aText;
    std::wstring out(size, L'\0');
    ExpandEnvironmentStringsW(wide.c_str(), out.data(), size);
    out.resize(wcslen(out.c_str()));
    return fs::path(out).u8string();
}

fs::path KnownFolder(REFKNOWNFOLDERID aId)
{
    PWSTR path = nullptr;
    fs::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(aId, KF_FLAG_DEFAULT, nullptr, &path)) && path)
        result = path;
    if (path)
        CoTaskMemFree(path);
    return result;
}

fs::path GameRoot()
{
    // <game>\bin\x64\Cyberpunk2077.exe
    std::wstring buffer(32768, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(length);
    return fs::path(buffer).parent_path().parent_path().parent_path();
}


std::string ReadText(const fs::path& aPath, bool* aOk = nullptr)
{
    std::ifstream stream(aPath, std::ios::binary);
    if (aOk)
        *aOk = static_cast<bool>(stream);
    if (!stream)
        return {};
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

fs::path UserIniPath(const Locations& aLocations)
{
    return aLocations.gameRoot / L"red4ext" / L"plugins" / L"mod_settings" / L"user.ini";
}

Locations FindLocations()
{
    Locations locations;
    locations.gameRoot = GameRoot();
    auto local = KnownFolder(FOLDERID_LocalAppData);
    if (!local.empty())
        locations.localAppData = local / L"CD Projekt Red" / L"Cyberpunk 2077";
    auto saved = KnownFolder(FOLDERID_SavedGames);
    if (!saved.empty())
        locations.savedGames = saved / L"CD Projekt Red" / L"Cyberpunk 2077";
    // default: Saved Games\SYM Backups, next to the game's own save folder (not inside it, where the game
    // lists its saves and Steam Cloud syncs them); Documents if Windows has no Saved Games folder
    auto savedGamesRoot = saved.empty() ? KnownFolder(FOLDERID_Documents) : saved;
    locations.defaultDestination = (savedGamesRoot.empty() ? locations.gameRoot : savedGamesRoot) / L"SYM Backups";
    return locations;
}

Platform MakePlatform()
{
    Platform platform;
    platform.stat = Stat;
    platform.copy = Copy;
    platform.removeTree = RemoveTree;
    platform.folderStamp = [] { return Stamp("%04u-%02u-%02u_%02u-%02u-%02u"); };
    platform.nowText = [] { return Stamp("%04u-%02u-%02u %02u:%02u:%02u"); };
    platform.expandVariables = ExpandVariables;
    platform.log = Log;
    return platform;
}

// ---- SYM_Backup_Settings.ini ----------------------------------------------------------------------------------

// the folder this DLL is in (red4ext\plugins\SecureYourMods)
fs::path PluginFolder()
{
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&PluginFolder), &module))
        return {};
    std::wstring buffer(32768, L'\0');
    DWORD length = GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(length);
    return fs::path(buffer).parent_path();
}

std::string WideToUtf8(const std::wstring& aText)
{
    if (aText.empty())
        return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, aText.data(), static_cast<int>(aText.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, aText.data(), static_cast<int>(aText.size()), out.data(), size, nullptr, nullptr);
    return out;
}

// the file's text as UTF-8, however Notepad saved it: UTF-8 (with or without its mark), UTF-16 ("Unicode") or ANSI
std::string DecodeText(const std::string& aBytes)
{
    if (aBytes.size() >= 2 && static_cast<unsigned char>(aBytes[0]) == 0xFF && static_cast<unsigned char>(aBytes[1]) == 0xFE)
    {
        std::wstring wide((aBytes.size() - 2) / 2, L'\0');
        memcpy(wide.data(), aBytes.data() + 2, wide.size() * 2);
        return WideToUtf8(wide);
    }
    if (aBytes.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, aBytes.data(),
                                              static_cast<int>(aBytes.size()), nullptr, 0) > 0)
        return aBytes;
    int size = MultiByteToWideChar(CP_ACP, 0, aBytes.data(), static_cast<int>(aBytes.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_ACP, 0, aBytes.data(), static_cast<int>(aBytes.size()), wide.data(), size);
    return WideToUtf8(wide);
}

// BackupFolder from SYM_Backup_Settings.ini, making the file (with its explanation) when it isn't there
std::string FolderFromSettingsFile()
{
    auto folder = PluginFolder();
    if (folder.empty())
        return {};
    auto path = folder / fs::u8path(SettingsFileName);
    bool read = false;
    auto bytes = ReadText(path, &read);
    if (!read)
    {
        std::error_code ec;
        if (!fs::exists(path, ec))
        {
            std::ofstream out(path, std::ios::binary);
            out << SettingsFileTemplate();
            if (out)
                Log(LogLevel::Info, "Made " + path.u8string() + " (the folder for Backup location \"Folder in the settings file\").");
            else
                Log(LogLevel::Warn, "Could not make " + path.u8string() + ".");
        }
        return {};
    }
    return ParseFolderFile(DecodeText(bytes));
}

const char* LocationName(const Settings& aSettings)
{
    switch (aSettings.location)
    {
    case BackupLocation::Drive: return "a drive";
    case BackupLocation::SettingsFile: return "the folder in the settings file";
    default: return "Saved Games";
    }
}

// One backup with the settings as they are now. aManual: "Back up now", a new copy even when nothing changed, and
// also when backups at launch are switched off.
void Backup(const Locations& aLocations, Settings aSettings, bool aManual)
{
    // low CPU and disk priority: the game runs at full speed while this copies
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
    try
    {
        if (aManual)
        {
            aSettings.enabled = true;
            aSettings.skipUnchanged = false;
        }
        aSettings.folderFromFile = FolderFromSettingsFile();
        Log(LogLevel::Info, std::string(aManual ? "Back up now. " : "") + "Backup location: " + LocationName(aSettings) + ".");

        auto platform = MakePlatform();
        auto result = RunBackup(aSettings, aLocations, platform, gStop);
        switch (result.status)
        {
        case Result::Status::Done:
            Log(result.failed ? LogLevel::Warn : LogLevel::Info, result.message);
            if (aSettings.userDataOnly && !result.haveModManagerList)
                Log(LogLevel::Warn, "No Vortex deployment list found, so every file of the chosen folders was copied.");
            break;
        case Result::Status::Unchanged:
        case Result::Status::Disabled: Log(LogLevel::Info, result.message); break;
        case Result::Status::Failed: Log(LogLevel::Error, result.message); break;
        }
    }
    catch (const std::exception& e)
    {
        Log(LogLevel::Error, std::string("Backup failed: ") + e.what());
    }
    catch (...)
    {
        Log(LogLevel::Error, "Backup failed (unknown error).");
    }
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
}

// true: the stop event was set (the game is closing)
bool WaitStopped(HANDLE aOther, DWORD aMilliseconds, bool* aOtherSignaled = nullptr)
{
    HANDLE handles[] = {gStopEvent, aOther};
    DWORD wait = WaitForMultipleObjects(aOther ? 2 : 1, handles, FALSE, aMilliseconds);
    if (aOtherSignaled)
        *aOtherSignaled = wait == WAIT_OBJECT_0 + 1;
    return wait == WAIT_OBJECT_0 || wait == WAIT_FAILED;
}

void WatchAndBackUp()
{
    auto locations = FindLocations();
    bool found = false;
    auto settings = ParseSettings(ReadText(UserIniPath(locations)), &found);
    if (!found)
        Log(LogLevel::Info, "No saved settings yet (Settings > Mods > Secure Your Mods): using the defaults.");

    // "Back up now": the page's script writes the request file in its RedFileSystem storage. Waiting for it costs
    // nothing; the watch starts before the launch backup, so a request made during it isn't missed.
    auto requestFolder = locations.gameRoot / L"r6" / L"storages" / fs::u8path(RequestStorage);
    auto requestFile = requestFolder / fs::u8path(RequestFileName);
    std::error_code ec;
    fs::create_directories(requestFolder, ec);
    DeleteFileW(LongPath(requestFile).c_str()); // one left from a session that ended before it was handled
    HANDLE change = FindFirstChangeNotificationW(requestFolder.c_str(), FALSE,
                                                 FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME);
    if (change == INVALID_HANDLE_VALUE)
    {
        change = nullptr;
        Log(LogLevel::Warn, "Can't watch " + requestFolder.u8string() + ": Back up now won't work this session.");
    }

    Backup(locations, settings, false);

    int64_t handledMtime = 0; // a request that couldn't be deleted is handled once
    while (change && !gStop)
    {
        bool changed = false;
        if (WaitStopped(change, INFINITE, &changed) || !changed)
            break;
        // let the script finish writing: go on once nothing has changed for a moment
        bool stopped = false;
        do
        {
            if (!FindNextChangeNotification(change))
            {
                stopped = true;
                break;
            }
            stopped = WaitStopped(change, 300, &changed);
        } while (!stopped && changed);
        if (stopped || gStop)
            break;

        auto request = Stat(requestFile);
        if (!request.ok)
            continue;
        if (!DeleteFileW(LongPath(requestFile).c_str()))
        {
            if (request.mtimeMs == handledMtime)
                continue;
            Log(LogLevel::Warn, "Could not delete " + requestFile.u8string() + ": " + LastErrorText(GetLastError()));
        }
        handledMtime = request.mtimeMs;
        // the settings as the page just saved them
        Backup(locations, ParseSettings(ReadText(UserIniPath(locations))), true);
    }
    if (change)
        FindCloseChangeNotification(change);
}

DWORD WINAPI Worker(LPVOID)
{
    // a drive with no disc or card in it: an error, not a "no disk in the drive" window
    SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, nullptr);
    // nothing may leave this thread (an exception here would close the game)
    try
    {
        WatchAndBackUp();
    }
    catch (const std::exception& e)
    {
        Log(LogLevel::Error, std::string("Secure Your Mods stopped: ") + e.what());
    }
    catch (...)
    {
        Log(LogLevel::Error, "Secure Your Mods stopped (unknown error).");
    }
    return 0;
}
} // namespace

extern "C" __declspec(dllexport) bool Main(Red4ext::PluginHandle aHandle, Red4ext::EMainReason aReason,
                                           const Red4ext::Sdk* aSdk)
{
    switch (aReason)
    {
    case Red4ext::EMainReason::Load:
        gHandle = aHandle;
        gSdk = aSdk;
        gStop = false;
        gStopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        gThread = gStopEvent ? CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr) : nullptr;
        if (!gThread)
            Log(LogLevel::Error, "Could not start the backup thread.");
        break;
    case Red4ext::EMainReason::Unload:
        if (gThread)
        {
            gStop = true;
            SetEvent(gStopEvent);
            WaitForSingleObject(gThread, 10000);
            CloseHandle(gThread);
            gThread = nullptr;
        }
        if (gStopEvent)
        {
            CloseHandle(gStopEvent);
            gStopEvent = nullptr;
        }
        break;
    }
    return true;
}

extern "C" __declspec(dllexport) void Query(Red4ext::PluginInfo* aInfo)
{
    aInfo->name = L"SecureYourMods";
    aInfo->author = L"Jedi Wildstar";
    aInfo->version = Red4ext::SemVer{1, 0, 0, {0, 0}};
    // touches no game memory: works with any game version
    aInfo->runtime = Red4ext::FileVer{0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
    aInfo->sdk = Red4ext::SemVer{0, 5, 0, {0, 0}};
}

extern "C" __declspec(dllexport) uint32_t Supports()
{
    return Red4ext::ApiVersion;
}
