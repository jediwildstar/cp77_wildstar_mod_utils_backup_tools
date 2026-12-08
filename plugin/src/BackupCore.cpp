#include "BackupCore.hpp"
#include "Json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace BackupTools
{
namespace
{
std::string LowerAscii(std::string aText)
{
    for (auto& c : aText)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return aText;
}

std::string U8(const fs::path& aPath)
{
    return aPath.u8string();
}

// Case-insensitive key of a path, '/' separators, no trailing '/'
std::string Key(const fs::path& aPath)
{
    auto text = aPath.generic_u8string();
    std::replace(text.begin(), text.end(), '\\', '/');
    if (text.rfind("//?/", 0) == 0)
        text = text.substr(4);
    while (text.size() > 1 && text.back() == '/')
        text.pop_back();
    return LowerAscii(text);
}

bool StartsWithKey(const std::string& aKey, const std::string& aPrefix)
{
    return aKey == aPrefix || (aKey.size() > aPrefix.size() && aKey.compare(0, aPrefix.size(), aPrefix) == 0 &&
                               aKey[aPrefix.size()] == '/');
}

bool ReadFile(const fs::path& aPath, std::string& aOut)
{
    std::ifstream stream(aPath, std::ios::binary);
    if (!stream)
        return false;
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    aOut = buffer.str();
    return true;
}

bool WriteFile(const fs::path& aPath, const std::string& aText)
{
    std::ofstream stream(aPath, std::ios::binary | std::ios::trunc);
    if (!stream)
        return false;
    stream << aText;
    return static_cast<bool>(stream);
}

std::string HumanSize(uint64_t aBytes)
{
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(1);
    if (aBytes >= 1024ull * 1024 * 1024)
        out << aBytes / (1024.0 * 1024 * 1024) << " GB";
    else if (aBytes >= 1024ull * 1024)
        out << aBytes / (1024.0 * 1024) << " MB";
    else if (aBytes >= 1024)
        out << aBytes / 1024.0 << " KB";
    else
        out << aBytes << " bytes";
    return out.str();
}

bool IsExcludedFile(const std::string& aLowerName)
{
    auto endsWith = [&](const char* aSuffix) {
        std::string suffix(aSuffix);
        return aLowerName.size() >= suffix.size() &&
               aLowerName.compare(aLowerName.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    if (aLowerName == "__folder_managed_by_vortex" || endsWith(".vortex_lnk") || endsWith(".log") || endsWith(".tmp") ||
        endsWith(".dmp"))
        return true;
    // rotated logs: x.log.1
    auto dotLog = aLowerName.rfind(".log.");
    if (dotLog != std::string::npos)
    {
        auto rest = aLowerName.substr(dotLog + 5);
        return !rest.empty() && std::all_of(rest.begin(), rest.end(), [](unsigned char c) { return std::isdigit(c); });
    }
    return false;
}

bool IsExcludedDirName(const std::string& aLowerName)
{
    return aLowerName == "logs" || aLowerName == ".git";
}

// "SYM_Backup_2026-12-08_14-05-33" or "SYM_Backup_2026-12-08_14-05-33_2"
bool IsStampName(const std::string& aFolderName)
{
    const std::string prefix = BackupFolderPrefix;
    if (aFolderName.compare(0, prefix.size(), prefix) != 0)
        return false;
    const std::string aName = aFolderName.substr(prefix.size());
    const std::string pattern = "dddd-dd-dd_dd-dd-dd";
    if (aName.size() < pattern.size())
        return false;
    for (size_t i = 0; i < pattern.size(); i++)
    {
        bool digit = std::isdigit(static_cast<unsigned char>(aName[i])) != 0;
        if (pattern[i] == 'd' ? !digit : aName[i] != pattern[i])
            return false;
    }
    if (aName.size() == pattern.size())
        return true;
    if (aName[pattern.size()] != '_' || aName.size() == pattern.size() + 1)
        return false;
    return std::all_of(aName.begin() + pattern.size() + 1, aName.end(),
                       [](unsigned char c) { return std::isdigit(c); });
}

struct OurBackup
{
    fs::path path;
    std::string name;
    bool complete = false;
};

// Backups this mod made in aDestination, oldest first. Folders without our marker file are never touched.
std::vector<OurBackup> ListOurBackups(const fs::path& aDestination)
{
    std::vector<OurBackup> backups;
    std::error_code ec;
    for (fs::directory_iterator it(aDestination, ec), end; !ec && it != end; it.increment(ec))
    {
        std::error_code typeEc;
        if (!it->is_directory(typeEc))
            continue;
        auto name = it->path().filename().u8string();
        if (!IsStampName(name))
            continue;
        std::string info;
        if (!ReadFile(it->path() / "backup_info.txt", info))
            continue;
        if (info.rfind(BackupMarker, 0) != 0)
            continue;
        backups.push_back({it->path(), name, info.find("status: complete") != std::string::npos});
    }
    std::sort(backups.begin(), backups.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    return backups;
}

struct ModManagerFile
{
    int64_t timeMs = 0;
    std::string source;
};

struct ModManagerList
{
    std::unordered_map<std::string, ModManagerFile> files; // Key(path) -> deployed file
    std::vector<fs::path> manifests;
    std::map<std::string, size_t> mods;                    // mod (Vortex staging folder) -> files deployed
};

// Vortex's deployment lists: <target>\vortex.deployment[.<type>].json, one per mod type, relPath relative to the folder
// the list is in
ModManagerList LoadModManagerList(const fs::path& aGameRoot, const Platform& aPlatform)
{
    ModManagerList list;
    for (const auto& folder : {aGameRoot, aGameRoot / "mods"})
    {
        std::error_code ec;
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
        {
            auto name = LowerAscii(it->path().filename().u8string());
            if (name.rfind("vortex.deployment", 0) != 0 || name.size() < 5 || name.compare(name.size() - 5, 5, ".json") != 0)
                continue;
            std::string text, error;
            Json::Value root;
            if (!ReadFile(it->path(), text) || !Json::Parse(text, root, &error))
            {
                aPlatform.log(LogLevel::Warn, "Could not read " + U8(it->path()) + (error.empty() ? "" : ": " + error));
                continue;
            }
            const auto* files = root.Get("files");
            if (!files || files->type != Json::Value::Type::Array)
                continue;
            list.manifests.push_back(it->path());
            auto base = Key(folder);
            for (const auto& file : files->array)
            {
                const auto* rel = file.Get("relPath");
                if (!rel || rel->type != Json::Value::Type::String)
                    continue;
                std::string relKey = rel->string;
                std::replace(relKey.begin(), relKey.end(), '\\', '/');
                ModManagerFile entry;
                if (const auto* time = file.Get("time"); time && time->type == Json::Value::Type::Number)
                    entry.timeMs = static_cast<int64_t>(time->number);
                if (const auto* source = file.Get("source"); source && source->type == Json::Value::Type::String)
                    entry.source = source->string;
                list.mods[entry.source.empty() ? "(unknown)" : entry.source]++;
                list.files[base + "/" + LowerAscii(relKey)] = std::move(entry);
            }
        }
    }
    return list;
}

struct Source
{
    std::string label;
    fs::path root;
    fs::path destPrefix;  // inside the backup folder
    bool gameTree = true; // files the mod manager installs live here
};

struct Entry
{
    fs::path from;
    fs::path to; // relative to the backup folder
    uint64_t size = 0;
    int64_t mtimeMs = 0;
};

std::string Listing(const Settings& aSettings, const std::vector<Entry>& aEntries)
{
    std::vector<std::string> lines;
    lines.reserve(aEntries.size());
    for (const auto& entry : aEntries)
        lines.push_back(entry.to.generic_u8string() + "\t" + std::to_string(entry.size) + "\t" +
                        std::to_string(entry.mtimeMs));
    std::sort(lines.begin(), lines.end());
    std::string text = "settings: " + aSettings.Signature() + "\n";
    for (const auto& line : lines)
        text += line + "\n";
    return text;
}
} // namespace

Destination ResolveDestination(const Settings& aSettings, const Locations& aLocations, const Platform& aPlatform)
{
    const auto fallback = [&](const std::string& aReason) { return Destination{aLocations.defaultDestination, aReason}; };
    switch (aSettings.location)
    {
    case BackupLocation::SavedGames:
        break;
    case BackupLocation::Drive:
    {
        auto root = aPlatform.driveRoot ? aPlatform.driveRoot(aSettings.drive)
                                        : fs::u8path(std::string(1, aSettings.drive) + ":\\");
        std::error_code ec;
        if (!fs::is_directory(root, ec))
            return fallback(std::string("drive ") + aSettings.drive + ": isn't there");
        return {root / DriveFolder / DriveSubfolder, {}};
    }
    case BackupLocation::SettingsFile:
    {
        auto text = aSettings.folderFromFile;
        if (aPlatform.expandVariables)
            text = aPlatform.expandVariables(text);
        if (text.empty())
            return fallback(std::string("BackupFolder in ") + SettingsFileName + " is empty");
        auto path = fs::u8path(text);
        if (!path.is_absolute())
            return fallback(std::string("BackupFolder in ") + SettingsFileName + " isn't a full path (" + text + ")");
        return {path.lexically_normal(), {}};
    }
    }
    return {aLocations.defaultDestination, {}};
}

Result RunBackup(const Settings& aSettings, const Locations& aLocations, const Platform& aPlatform,
                 const std::atomic<bool>& aStop)
{
    Result result;
    if (!aSettings.enabled)
    {
        result.status = Result::Status::Disabled;
        result.message = "Backups are switched off in the settings.";
        return result;
    }

    auto log = [&](LogLevel aLevel, const std::string& aText) {
        if (aPlatform.log)
            aPlatform.log(aLevel, aText);
    };
    auto chosen = ResolveDestination(aSettings, aLocations, aPlatform);
    auto destination = chosen.folder;
    if (!chosen.fallbackReason.empty())
        log(LogLevel::Warn, "The chosen backup location can't be used (" + chosen.fallbackReason + "): using " +
                                U8(destination) + " this time.");
    std::error_code ec;
    fs::create_directories(destination, ec);
    if (!fs::is_directory(destination, ec) && destination != aLocations.defaultDestination)
    {
        log(LogLevel::Warn, "The backup folder " + U8(destination) + " can't be created: using " +
                                U8(aLocations.defaultDestination) + " this time.");
        destination = aLocations.defaultDestination;
        fs::create_directories(destination, ec);
    }
    if (!fs::is_directory(destination, ec))
    {
        result.message = "The backup folder can't be created: " + U8(destination);
        return result;
    }
    result.destination = destination;
    log(LogLevel::Info, "Backing up to " + U8(destination) + " ...");

    ModManagerList modManager;
    if (aSettings.userDataOnly || aSettings.modList)
        modManager = LoadModManagerList(aLocations.gameRoot, aPlatform);
    result.haveModManagerList = !modManager.manifests.empty();
    const bool filterModManager = aSettings.userDataOnly && result.haveModManagerList;

    auto& game = aLocations.gameRoot;
    std::vector<Source> sources;
    if (aSettings.cet)
        sources.push_back({"Cyber Engine Tweaks", game / "bin" / "x64" / "plugins" / "cyber_engine_tweaks",
                           fs::path("game") / "bin" / "x64" / "plugins" / "cyber_engine_tweaks"});
    if (aSettings.redscript)
        sources.push_back({"r6 (redscript mods)", game / "r6", fs::path("game") / "r6"});
    if (aSettings.red4ext)
        sources.push_back({"RED4ext plugins", game / "red4ext", fs::path("game") / "red4ext"});
    if (aSettings.archives)
    {
        sources.push_back({"archive\\pc\\mod", game / "archive" / "pc" / "mod", fs::path("game") / "archive" / "pc" / "mod"});
        sources.push_back({"mods (REDmod)", game / "mods", fs::path("game") / "mods"});
    }
    if (aSettings.gameSettings && !aLocations.localAppData.empty())
        sources.push_back({"game settings", aLocations.localAppData,
                           fs::path("appdata_local") / "CD Projekt Red" / "Cyberpunk 2077", false});
    if (aSettings.saves && !aLocations.savedGames.empty())
        sources.push_back({"saves", aLocations.savedGames,
                           fs::path("saved_games") / "CD Projekt Red" / "Cyberpunk 2077", false});

    // never copied: the game's script cache, and the backups themselves when they are kept under a source
    std::vector<std::string> excludedDirs = {Key(game / "r6" / "cache"), Key(destination)};
    const uint64_t sizeLimit = static_cast<uint64_t>(aSettings.maxFileSizeMB) * 1024ull * 1024ull;

    std::vector<Entry> entries;
    std::vector<std::string> tooLarge;
    for (const auto& source : sources)
    {
        if (!fs::is_directory(source.root, ec))
            continue;
        fs::recursive_directory_iterator it(source.root, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end; it.increment(ec))
        {
            if (aStop.load())
            {
                result.message = "Stopped: the game is closing.";
                return result;
            }
            const auto& path = it->path();
            auto lowerName = LowerAscii(path.filename().u8string());
            std::error_code typeEc;
            if (it->is_directory(typeEc))
            {
                auto key = Key(path);
                bool skip = IsExcludedDirName(lowerName) ||
                            std::any_of(excludedDirs.begin(), excludedDirs.end(),
                                        [&](const std::string& excluded) { return StartsWithKey(key, excluded); });
                if (skip)
                    it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(typeEc) || IsExcludedFile(lowerName))
                continue;

            auto stat = aPlatform.stat(path);
            if (!stat.ok)
                continue;
            if (source.gameTree && filterModManager)
            {
                auto found = modManager.files.find(Key(path));
                // installed by the mod manager and not changed since (a moved or re-saved file is kept)
                if (found != modManager.files.end() && std::llabs(found->second.timeMs - stat.mtimeMs) <= 2000)
                {
                    result.fromModManager++;
                    continue;
                }
            }
            auto relative = path.lexically_relative(source.root);
            if (sizeLimit && stat.size > sizeLimit)
            {
                result.tooLarge++;
                tooLarge.push_back((source.destPrefix / relative).generic_u8string() + " (" + HumanSize(stat.size) + ")");
                continue;
            }
            entries.push_back({path, source.destPrefix / relative, stat.size, stat.mtimeMs});
        }
        ec.clear();
    }

    auto listing = Listing(aSettings, entries);
    auto backups = ListOurBackups(destination);

    auto rotate = [&](const fs::path& aKeep) {
        size_t complete = 0;
        for (const auto& backup : backups)
            complete += backup.complete ? 1 : 0;
        for (const auto& backup : backups)
        {
            bool remove = false;
            if (!backup.complete && backup.path != aKeep)
                remove = true; // left over from a launch that closed mid-copy
            else if (backup.complete && complete > static_cast<size_t>(aSettings.maxBackups))
            {
                remove = true;
                complete--;
            }
            if (!remove)
                continue;
            std::string error;
            if (aPlatform.removeTree(backup.path, &error))
                result.removedOld++;
            else
                aPlatform.log(LogLevel::Warn, "Could not delete the old backup " + U8(backup.path) + ": " + error);
        }
    };

    if (aSettings.skipUnchanged)
    {
        for (auto it = backups.rbegin(); it != backups.rend(); ++it)
        {
            if (!it->complete)
                continue;
            std::string previous;
            if (ReadFile(it->path / "files.txt", previous) && previous == listing)
            {
                rotate({});
                result.status = Result::Status::Unchanged;
                result.folder = it->path;
                result.files = entries.size();
                result.message = "Nothing changed since the backup " + it->name + ", no new copy made.";
                return result;
            }
            break;
        }
    }

    auto stamp = std::string(BackupFolderPrefix) + aPlatform.folderStamp();
    auto folder = destination / fs::u8path(stamp);
    for (int i = 2; fs::exists(folder, ec); i++)
        folder = destination / fs::u8path(stamp + "_" + std::to_string(i));
    fs::create_directories(folder, ec);
    if (ec)
    {
        result.message = "Could not create " + U8(folder) + ": " + ec.message();
        return result;
    }
    result.folder = folder;
    WriteFile(folder / "backup_info.txt", std::string(BackupMarker) + "\nstatus: in progress\n");

    std::vector<std::string> failed;
    for (const auto& entry : entries)
    {
        if (aStop.load())
        {
            result.message = "Stopped: the game is closing. The unfinished copy is deleted next launch.";
            return result;
        }
        auto target = folder / entry.to;
        fs::create_directories(target.parent_path(), ec);
        std::string error;
        if (aPlatform.copy(entry.from, target, &error))
        {
            result.files++;
            result.bytes += entry.size;
        }
        else
        {
            result.failed++;
            failed.push_back(entry.to.generic_u8string() + ": " + error);
        }
    }

    if (aSettings.modList)
    {
        std::ostringstream mods;
        if (modManager.manifests.empty())
            mods << "No Vortex deployment list (vortex.deployment.json) found in the game folder.\n";
        else
        {
            mods << "Mods deployed by Vortex (staging folder name, files deployed)\n\n";
            for (const auto& [mod, count] : modManager.mods)
                mods << mod << "  (" << count << " files)\n";
            fs::create_directories(folder / "vortex", ec);
            for (const auto& manifest : modManager.manifests)
            {
                std::string error;
                auto name = manifest.parent_path() == aLocations.gameRoot ? manifest.filename()
                                                                          : fs::path("mods_" + manifest.filename().u8string());
                if (!aPlatform.copy(manifest, folder / "vortex" / name, &error))
                    failed.push_back("vortex/" + name.u8string() + ": " + error);
            }
        }
        WriteFile(folder / "mods_installed.txt", mods.str());
    }

    WriteFile(folder / "files.txt", listing);

    std::ostringstream info;
    info << BackupMarker << "\nstatus: complete\n"
         << "made: " << aPlatform.nowText() << "\n"
         << "game folder: " << U8(aLocations.gameRoot) << "\n"
         << "files: " << result.files << " (" << HumanSize(result.bytes) << ")\n";
    if (filterModManager)
        info << "left out, installed by Vortex and unchanged: " << result.fromModManager << " files\n";
    else if (aSettings.userDataOnly)
        info << "no Vortex deployment list found: every file of the chosen folders was copied\n";
    info << "settings: " << aSettings.Signature() << "\n";
    info << "\nRestore: copy the files back to the same place (game\\ = the game folder, appdata_local\\ = "
            "%LOCALAPPDATA%, saved_games\\ = Saved Games).\n";
    if (!tooLarge.empty())
    {
        info << "\nLeft out, over the " << aSettings.maxFileSizeMB << " MB limit:\n";
        for (const auto& line : tooLarge)
            info << "  " << line << "\n";
    }
    if (!failed.empty())
    {
        info << "\nCould not be copied:\n";
        for (const auto& line : failed)
            info << "  " << line << "\n";
    }
    WriteFile(folder / "backup_info.txt", info.str());

    backups = ListOurBackups(destination);
    rotate(folder);

    result.status = Result::Status::Done;
    std::ostringstream message;
    message << "Backed up " << result.files << " files (" << HumanSize(result.bytes) << ") to " << U8(folder);
    if (result.failed)
        message << ", " << result.failed << " could not be copied (see backup_info.txt)";
    if (result.tooLarge)
        message << ", " << result.tooLarge << " left out for size";
    if (result.removedOld)
        message << ", " << result.removedOld << " old backup(s) deleted";
    result.message = message.str() + ".";
    return result;
}
} // namespace BackupTools
