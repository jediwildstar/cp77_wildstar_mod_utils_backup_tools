// Tests of the backup logic on Linux (the DLL's Windows parts are tested under Wine separately)
#include "../src/BackupCore.hpp"
#include "../src/Settings.hpp"

#include <sys/stat.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <utime.h>

using namespace BackupTools;
static int fails = 0;
#define CHECK(cond, msg) do { if (cond) std::cout << "  ok   " << msg << "\n"; else { std::cout << "  FAIL " << msg << "\n"; fails++; } } while (0)

static std::string Read(const fs::path& p) { std::ifstream s(p, std::ios::binary); std::stringstream b; b << s.rdbuf(); return b.str(); }
static void Write(const fs::path& p, const std::string& text, int64_t mtimeSec = 0)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
    if (mtimeSec) { struct utimbuf t{mtimeSec, mtimeSec}; utime(p.c_str(), &t); }
}


static int stampCounter = 0;
static std::vector<std::string> logs;
static Platform LinuxPlatform()
{
    Platform p;
    p.stat = [](const fs::path& path) {
        FileStat st; struct stat s{};
        if (stat(path.c_str(), &s) == 0) { st.ok = true; st.size = s.st_size; st.mtimeMs = (int64_t)s.st_mtim.tv_sec * 1000 + s.st_mtim.tv_nsec / 1000000; }
        return st;
    };
    p.copy = [](const fs::path& a, const fs::path& b, std::string* err) {
        std::error_code ec; fs::copy_file(a, b, fs::copy_options::overwrite_existing, ec);
        if (ec && err) *err = ec.message();
        return !ec;
    };
    p.removeTree = [](const fs::path& path, std::string* err) { std::error_code ec; fs::remove_all(path, ec); if (ec && err) *err = ec.message(); return !ec; };
    p.folderStamp = [] { char t[64]; snprintf(t, sizeof t, "2026-12-08_10-00-%02d", stampCounter++); return std::string(t); };
    p.nowText = [] { return std::string("2026-12-08 10:00:00"); };
    p.expandVariables = [](const std::string& s) { return s; };
    p.log = [](LogLevel, const std::string& m) { logs.push_back(m); };
    return p;
}

static size_t CountBackups(const fs::path& dest)
{
    size_t n = 0;
    for (auto& e : fs::directory_iterator(dest)) if (fs::exists(e.path() / "backup_info.txt")) n++;
    return n;
}

int main()
{
    std::cout << "settings (Mod Settings user.ini):\n";
    {
        bool found = true;
        auto s = ParseSettings("[OtherMod]\nenabled = 0\nlocation = Drive\n", &found);
        CHECK(!found && s.enabled && s.maxBackups == 10 && s.cet && !s.saves && s.location == BackupLocation::SavedGames && s.drive == 'D',
              "defaults when the page was never saved (Saved Games, drive D)");
        // as Mod Settings 0.2.38 writes it: Bools as true/false, lists as the value's name; the old version's
        // destination and chooseFolder lines stay in the file (Mod Settings keeps keys it doesn't know)
        std::string ini = "[JackedInConfig.JackedInConfig]\r\nmodEnabled = true\r\nlocation = SettingsFile\r\n\r\n[SecureYourModsSettings]\r\n"
                          "userDataOnly = true\r\nmaxFileSizeMB = 0\r\nbackupCet = true\r\nbackupModList = true\r\nbackupArchives = true\r\n"
                          "backupSaves = true\r\nbackupRed4ext = true\r\nbackupGameSettings = false\r\nbackupRedscript = false\r\n"
                          "skipUnchanged = false\r\nmaxBackups = 3 ; comment\r\nenabled = true\r\nlocation = Drive\r\ndrive = F\r\n"
                          "chooseFolder = 0\r\ndestination = \"\"\r\n\r\n[Next]\r\nmaxBackups = 99\r\n";
        s = ParseSettings(ini, &found);
        CHECK(found, "section found");
        CHECK(s.location == BackupLocation::Drive && s.drive == 'F', "location = Drive, drive = F");
        CHECK(s.maxBackups == 3 && !s.skipUnchanged && s.maxFileSizeMB == 0 && !s.redscript && !s.gameSettings && s.saves && s.folderFromFile.empty(),
              "values read, inline comment dropped, old lines and other sections ignored");
        s = ParseSettings("[SecureYourModsSettings]\r\nbackupNow = Again\r\nenabled = false\r\n");
        CHECK(!s.enabled, "the old Back up now list value is ignored");
        s = ParseSettings("[Mod.SecureYourModsSettings]\r\nmaxBackups = 0\r\nmaxFileSizeMB = -5\r\nlocation = settingsfile\r\ndrive = Z:\r\n", &found);
        CHECK(found && s.maxBackups == 1 && s.maxFileSizeMB == 0 && s.location == BackupLocation::SettingsFile && s.drive == 'Z',
              "module-qualified section, values clamped, any case, D: form");
        s = ParseSettings("[SecureYourModsSettings]\nlocation = 1\ndrive = 2\n");
        CHECK(s.location == BackupLocation::Drive && s.drive == 'E', "numbers: location 1 = Drive, drive 2 = E");
        s = ParseSettings("[SecureYourModsSettings]\nlocation = Cloud\ndrive = A\n");
        CHECK(s.location == BackupLocation::SavedGames && s.drive == 'D', "unknown values keep the defaults (A: and B: aren't offered)");
    }

    std::cout << "readable settings file (" << SettingsFileName << "):\n";
    {
        auto tmpl = SettingsFileTemplate();
        CHECK(ParseFolderFile(tmpl).empty(), "as made: no folder yet");
        CHECK(tmpl.find("\r\n") != std::string::npos && tmpl.find("\n") == tmpl.find("\r\n") + 1, "Windows line endings (Notepad)");
        CHECK(tmpl.find("Saved Games\\SYM Backups") != std::string::npos && tmpl.find("BackupFolder = E:\\Backups\\Cyberpunk") != std::string::npos,
              "explains the fallback and gives an example with single backslashes");
        auto withPath = [&](const std::string& line) {
            auto t = tmpl; t.replace(t.rfind("BackupFolder = "), std::string::npos, line + "\r\n"); return ParseFolderFile(t);
        };
        CHECK(withPath("BackupFolder = E:\\Backups\\Cyberpunk") == "E:\\Backups\\Cyberpunk", "path after the =, example line in the comments ignored");
        CHECK(withPath("BackupFolder = \"E:\\My Backups\\CP77\"") == "E:\\My Backups\\CP77", "Copy as path quotes removed");
        CHECK(withPath("  backupfolder=E:\\a;b\\c d  ") == "E:\\a;b\\c d", "any case, spacing; ';' in a path kept");
        CHECK(withPath("BackupFolder = %USERPROFILE%\\Backups") == "%USERPROFILE%\\Backups", "variables passed on (expanded by the plugin)");
        CHECK(ParseFolderFile("\xEF\xBB\xBF" "BackupFolder = F:\\Ba\xC3\xBA") == "F:\\Ba\xC3\xBA", "UTF-8 mark, accents, no line ending");
        CHECK(ParseFolderFile("; BackupFolder = C:\\x\n# BackupFolder = C:\\y\n").empty(), "commented-out lines ignored");
    }

    auto root = fs::temp_directory_path() / "bt_test";
    fs::remove_all(root);
    auto game = root / "Cyberpunk 2077";
    auto dest = root / "backups";
    auto cet = game / "bin/x64/plugins/cyber_engine_tweaks";
    const int64_t T = 1790000000; // a fixed mtime for "deployed" files

    Write(cet / "bindings.json", "{}");
    Write(cet / "scripting.log", "log");
    Write(cet / "__folder_managed_by_vortex", "x");
    Write(cet / "mods/entSpawner/init.lua", "vanilla", T);              // from Vortex, unchanged
    Write(cet / "mods/entSpawner/modules/rht.lua", "patched", T + 500); // from Vortex, changed (patched)
    Write(cet / "mods/entSpawner/data/objects/H10 Removals.json", "{\"a\":1}");
    Write(cet / "mods/removalEditor/logs/old.txt", "x");
    Write(cet / "mods/removalEditor/data/a\xC3\xA7\xC3\xA3o.xl", "yaml");
    Write(game / "r6/cache/final.redscripts", "big");
    Write(game / "r6/storages/Mod/config.json", "{}");
    Write(game / "r6/scripts/Mod/m.reds", "reds", T);
    Write(game / "r6/logs/redscript_rCURRENT.log", "x");
    Write(game / "red4ext/plugins/mod_settings/user.ini", "[x]\n");
    Write(game / "red4ext/logs/red4ext.log", "x");
    Write(game / "red4ext/plugins/Codeware/Data/KnownHashes.txt", "hashes", T);
    Write(game / "archive/pc/mod/mine.archive", std::string(300 * 1024, 'a'));
    Write(game / "archive/pc/mod/huge.archive", std::string(3 * 1024 * 1024, 'b'));
    Write(game / "archive/pc/mod/vortexmod.archive", "v", T);
    Write(root / "appdata/UserSettings.json", "{}");
    Write(root / "saves/ManualSave-1/sav.dat", "save");

    auto manifestEntry = [&](const std::string& rel, const std::string& source) {
        return "{\"relPath\":\"" + rel + "\",\"source\":\"" + source + "\",\"target\":\"\",\"time\":" + std::to_string(T * 1000) + "}";
    };
    Write(game / "vortex.deployment.json", "{\"instance\":\"x\",\"version\":1,\"deploymentMethod\":\"move_activator\",\"gameId\":\"cyberpunk2077\","
        "\"deploymentTime\":1,\"stagingPath\":\"F:\\\\Vortex\",\"targetPath\":\"F:\\\\Game\",\"files\":[" +
        manifestEntry("bin\\\\x64\\\\plugins\\\\cyber_engine_tweaks\\\\mods\\\\entSpawner\\\\init.lua", "World Builder 2.0.1") + "," +
        manifestEntry("bin\\\\x64\\\\plugins\\\\cyber_engine_tweaks\\\\mods\\\\entSpawner\\\\modules\\\\rht.lua", "World Builder 2.0.1") + "," +
        manifestEntry("r6\\\\scripts\\\\Mod\\\\m.reds", "Some Mod \\u00e9 1.0") + "," +
        manifestEntry("RED4EXT\\\\plugins\\\\Codeware\\\\Data\\\\KnownHashes.txt", "Codeware") + "," +
        manifestEntry("archive\\\\pc\\\\mod\\\\vortexmod.archive", "Some Mod \\u00e9 1.0") + "]}");

    Locations loc{game, root / "appdata", root / "saves", dest};
    auto platform = LinuxPlatform();
    std::atomic<bool> stop{false};
    platform.driveRoot = [&](char c) { return root / (std::string("drive_") + c); };
    fs::create_directories(root / "drive_F");
    Settings settings; settings.maxFileSizeMB = 1; settings.maxBackups = 2; // location: Saved Games = dest here

    std::cout << "backup location:\n";
    {
        Settings s; auto d = ResolveDestination(s, loc, platform);
        CHECK(d.folder == dest && d.fallbackReason.empty(), "Saved Games = the default folder (Saved Games\\SYM Backups in the plugin)");
        s.location = BackupLocation::Drive; s.drive = 'F'; d = ResolveDestination(s, loc, platform);
        CHECK(d.folder == root / "drive_F" / "Cyberpunk2077 Mods" / "SYM Backups" && d.fallbackReason.empty(), "drive F: = F:\\Cyberpunk2077 Mods\\SYM Backups");
        s.drive = 'Q'; d = ResolveDestination(s, loc, platform);
        CHECK(d.folder == dest && d.fallbackReason == "drive Q: isn't there", "missing drive: default folder, reason given");
        s.location = BackupLocation::SettingsFile; d = ResolveDestination(s, loc, platform);
        CHECK(d.folder == dest && d.fallbackReason.find("is empty") != std::string::npos, "settings file without a folder: default folder");
        s.folderFromFile = "Backups\\here"; d = ResolveDestination(s, loc, platform);
        CHECK(d.folder == dest && d.fallbackReason.find("isn't a full path") != std::string::npos, "partial path: default folder");
        s.folderFromFile = (root / "custom/./x/..").u8string(); d = ResolveDestination(s, loc, platform);
        CHECK(d.folder == root / "custom/" && d.fallbackReason.empty(), "full path from the settings file used");
    }
    std::cout << "first launch:\n";
    auto r = RunBackup(settings, loc, platform, stop);
    CHECK(r.status == Result::Status::Done, "backup made: " + r.message);
    CHECK(r.folder.filename().u8string() == "SYM_Backup_2026-12-08_10-00-00", "copy folder named " + r.folder.filename().u8string());
    auto b = r.folder;
    auto has = [&](const std::string& rel) { return fs::exists(b / fs::u8path(rel)); };
    CHECK(has("game/bin/x64/plugins/cyber_engine_tweaks/bindings.json"), "CET settings");
    CHECK(has("game/bin/x64/plugins/cyber_engine_tweaks/mods/entSpawner/data/objects/H10 Removals.json"), "World Builder project");
    CHECK(has("game/bin/x64/plugins/cyber_engine_tweaks/mods/removalEditor/data/a\xC3\xA7\xC3\xA3o.xl"), "non-ASCII file name");
    CHECK(has("game/bin/x64/plugins/cyber_engine_tweaks/mods/entSpawner/modules/rht.lua"), "mod file changed after install (patched) is kept");
    CHECK(!has("game/bin/x64/plugins/cyber_engine_tweaks/mods/entSpawner/init.lua"), "unchanged Vortex file left out");
    CHECK(!has("game/r6/scripts/Mod/m.reds") && !has("game/red4ext/plugins/Codeware/Data/KnownHashes.txt") && !has("game/archive/pc/mod/vortexmod.archive"), "other Vortex files left out (case-insensitive paths)");
    CHECK(r.fromModManager == 4, "4 Vortex files counted: " + std::to_string(r.fromModManager));
    CHECK(!has("game/bin/x64/plugins/cyber_engine_tweaks/scripting.log") && !has("game/r6/logs") && !has("game/red4ext/logs") && !has("game/bin/x64/plugins/cyber_engine_tweaks/mods/removalEditor/logs"), "logs left out");
    CHECK(!has("game/r6/cache") && !has("game/bin/x64/plugins/cyber_engine_tweaks/__folder_managed_by_vortex"), "script cache and Vortex markers left out");
    CHECK(has("game/r6/storages/Mod/config.json") && has("game/red4ext/plugins/mod_settings/user.ini"), "redscript storages and Mod Settings' user.ini");
    CHECK(has("game/archive/pc/mod/mine.archive") && !has("game/archive/pc/mod/huge.archive") && r.tooLarge == 1, "own archive kept, the 3 MB one over the 1 MB limit left out");
    CHECK(has("appdata_local/CD Projekt Red/Cyberpunk 2077/UserSettings.json") && !has("saved_games"), "game settings yes, saves off by default");
    auto mods = Read(b / "mods_installed.txt");
    CHECK(mods.find("World Builder 2.0.1  (2 files)") != std::string::npos && mods.find("Some Mod \xC3\xA9 1.0  (2 files)") != std::string::npos, "mod list (unicode escapes decoded)");
    CHECK(has("vortex/vortex.deployment.json"), "Vortex's list copied");
    auto info = Read(b / "backup_info.txt");
    CHECK(info.rfind(BackupMarker, 0) == 0 && info.find("status: complete") != std::string::npos && info.find("huge.archive") != std::string::npos, "backup_info.txt complete, lists the file left out");

    std::cout << "next launches:\n";
    r = RunBackup(settings, loc, platform, stop);
    CHECK(r.status == Result::Status::Unchanged && CountBackups(dest) == 1, "nothing changed: no new copy");
    Write(cet / "mods/entSpawner/data/objects/H10 Removals.json", "{\"a\":2}");
    r = RunBackup(settings, loc, platform, stop);
    CHECK(r.status == Result::Status::Done && CountBackups(dest) == 2, "a project changed: new copy");
    Write(dest / "2026-01-01_00-00-00/mine.txt", "not ours");
    Write(dest / "SYM_Backup_2026-01-01_00-00-00/mine.txt", "same name pattern, no marker: not ours");
    Write(dest / "notes/readme.txt", "not ours");
    Write(cet / "bindings.json", "{\"x\":1}");
    r = RunBackup(settings, loc, platform, stop);
    CHECK(r.status == Result::Status::Done && CountBackups(dest) == 2 && r.removedOld == 1, "max 2 copies: the oldest deleted");
    CHECK(!fs::exists(b), "the first copy is the one deleted");
    CHECK(fs::exists(dest / "2026-01-01_00-00-00/mine.txt") && fs::exists(dest / "SYM_Backup_2026-01-01_00-00-00/mine.txt") && fs::exists(dest / "notes/readme.txt"), "folders without our marker untouched");

    std::cout << "interrupted copy:\n";
    Write(cet / "bindings.json", "{\"x\":2}");
    {
        // stop as soon as the copying starts
        Platform p2 = platform; auto inner = platform.copy;
        p2.copy = [&](const fs::path& a, const fs::path& bb, std::string* e) { stop = true; return inner(a, bb, e); };
        r = RunBackup(settings, loc, p2, stop);
        CHECK(r.status == Result::Status::Failed && fs::exists(r.folder) && Read(r.folder / "backup_info.txt").find("in progress") != std::string::npos, "closing the game mid-copy leaves an unfinished copy");
        stop = false;
        auto unfinished = r.folder;
        r = RunBackup(settings, loc, platform, stop);
        CHECK(r.status == Result::Status::Done && !fs::exists(unfinished), "next launch deletes the unfinished copy");
        CHECK(CountBackups(dest) == 2, "still 2 copies");
    }

    std::cout << "options:\n";
    settings.enabled = false;
    CHECK(RunBackup(settings, loc, platform, stop).status == Result::Status::Disabled, "switched off");
    settings.enabled = true; settings.saves = true;
    r = RunBackup(settings, loc, platform, stop);
    CHECK(r.status == Result::Status::Done && fs::exists(r.folder / "saved_games/CD Projekt Red/Cyberpunk 2077/ManualSave-1/sav.dat"), "saves when switched on (a settings change makes a new copy)");
    settings.saves = false;

    // backups kept inside the game folder are never copied into themselves
    auto inside = game / "r6/storages/SecureYourModsBackups";
    Settings s2 = settings; s2.location = BackupLocation::SettingsFile; s2.folderFromFile = inside.u8string(); s2.skipUnchanged = false;
    RunBackup(s2, loc, platform, stop);
    r = RunBackup(s2, loc, platform, stop);
    CHECK(r.status == Result::Status::Done && r.destination == inside && !fs::exists(r.folder / "game/r6/storages/SecureYourModsBackups"), "folder inside the game folder: not copied into itself");

    // no Vortex list: everything except logs / cache / size limit
    fs::rename(game / "vortex.deployment.json", root / "manifest.bak");
    Settings s3 = settings; s3.location = BackupLocation::Drive; s3.drive = 'F';
    r = RunBackup(s3, loc, platform, stop);
    CHECK(r.status == Result::Status::Done && !r.haveModManagerList && fs::exists(r.folder / "game/bin/x64/plugins/cyber_engine_tweaks/mods/entSpawner/init.lua"), "without Vortex's list every file is copied (to drive F:)");
    CHECK(Read(r.folder / "mods_installed.txt").find("No Vortex") == 0, "mod list says there is no Vortex list");

    // a folder that can't be created
    Write(root / "afile", "x");
    Settings s4 = settings; s4.location = BackupLocation::SettingsFile; s4.folderFromFile = (root / "afile/sub").u8string(); s4.skipUnchanged = false;
    logs.clear();
    r = RunBackup(s4, loc, platform, stop);
    CHECK(r.status == Result::Status::Done && r.destination == dest, "folder that can't be made: copy goes to the default folder");
    CHECK(!logs.empty() && logs[0].find("can't be created: using") != std::string::npos, "and the log says so: " + (logs.empty() ? std::string() : logs[0]));
    s4.location = BackupLocation::Drive; s4.drive = 'Q';
    logs.clear();
    r = RunBackup(s4, loc, platform, stop);
    CHECK(r.status == Result::Status::Done && r.destination == dest && !logs.empty() && logs[0].find("drive Q: isn't there") != std::string::npos,
          "missing drive: copy goes to the default folder, logged");
    Write(dest.parent_path() / "blocked", "x");
    Locations bad = loc; bad.defaultDestination = dest.parent_path() / "blocked/sub";
    r = RunBackup(s4, bad, platform, stop);
    CHECK(r.status == Result::Status::Failed && r.message.find("can't be created") != std::string::npos, "nowhere to write: reported, " + r.message);

    std::cout << "a game with no other mods:\n";
    {
        // only this mod: no CET, no World Builder or other Lua mods, no archive\pc\mod, no mods folder, no Vortex,
        // no game settings or saves folders yet
        auto bare = root / "bare";
        auto bareGame = bare / "Cyberpunk 2077";
        Write(bareGame / "red4ext/plugins/SecureYourMods/SecureYourMods.dll", "dll");
        Write(bareGame / "r6/scripts/SecureYourMods/Settings.reds", "reds");
        Write(bareGame / "r6/cache/final.redscripts", "cache");
        Locations bareLoc{bareGame, bare / "no_appdata", bare / "no_saves", bare / "SYM Backups"};
        Settings all; all.saves = true;
        logs.clear();
        r = RunBackup(all, bareLoc, platform, stop);
        CHECK(r.status == Result::Status::Done && r.failed == 0 && r.files == 2, "backup made, nothing fails: " + r.message);
        CHECK(fs::exists(r.folder / "game/red4ext/plugins/SecureYourMods/SecureYourMods.dll") && !fs::exists(r.folder / "game/r6/cache"),
              "copies what is there, script cache left out");
        CHECK(Read(r.folder / "mods_installed.txt").find("No Vortex") == 0, "mod list says there is no Vortex list");
        r = RunBackup(all, bareLoc, platform, stop);
        CHECK(r.status == Result::Status::Unchanged, "next launch: nothing changed, no new copy");

        // an empty game folder (nothing at all to copy)
        auto empty = root / "empty";
        fs::create_directories(empty / "game");
        Locations emptyLoc{empty / "game", empty / "a", empty / "s", empty / "SYM Backups"};
        r = RunBackup(all, emptyLoc, platform, stop);
        CHECK(r.status == Result::Status::Done && r.files == 0, "empty game folder handled: " + r.message);
    }

    std::cout << (fails ? std::to_string(fails) + " FAILED" : std::string("ALL PASSED")) << "\n";
    return fails ? 1 : 0;
}
