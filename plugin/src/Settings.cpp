#include "Settings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace BackupTools
{
namespace
{
std::string Trim(const std::string& aText)
{
    size_t start = 0, end = aText.size();
    while (start < end && std::isspace(static_cast<unsigned char>(aText[start])))
        start++;
    while (end > start && std::isspace(static_cast<unsigned char>(aText[end - 1])))
        end--;
    return aText.substr(start, end - start);
}

std::string Lower(std::string aText)
{
    std::transform(aText.begin(), aText.end(), aText.begin(), [](unsigned char c) { return std::tolower(c); });
    return aText;
}

// The value part of "key = value": a quoted value up to its closing quote, else up to a ';' that follows a space
// (an inline comment, as Mod Settings' INI reader reads it)
std::string ValuePart(const std::string& aRaw)
{
    std::string value = Trim(aRaw);
    if (!value.empty() && value.front() == '"')
    {
        for (size_t i = 1; i < value.size(); i++)
        {
            if (value[i] == '\\')
            {
                i++;
                continue;
            }
            if (value[i] == '"')
                return value.substr(0, i + 1);
        }
        return value;
    }
    for (size_t i = 1; i < value.size(); i++)
    {
        if (value[i] == ';' && std::isspace(static_cast<unsigned char>(value[i - 1])))
            return Trim(value.substr(0, i));
    }
    return value;
}

bool ToBool(const std::string& aValue, bool aDefault)
{
    auto value = Lower(aValue);
    if (value == "1" || value == "true" || value == "yes" || value == "on")
        return true;
    if (value == "0" || value == "false" || value == "no" || value == "off")
        return false;
    return aDefault;
}

int ToInt(const std::string& aValue, int aDefault)
{
    char* end = nullptr;
    long number = std::strtol(aValue.c_str(), &end, 10);
    if (end == aValue.c_str())
        return aDefault;
    return static_cast<int>(number);
}

// "SavedGames", "Drive", "SettingsFile" (as Mod Settings writes an enum value) or the value's number
BackupLocation ToLocation(const std::string& aValue, BackupLocation aDefault)
{
    auto value = Lower(aValue);
    if (value == "savedgames" || value == "0") return BackupLocation::SavedGames;
    if (value == "drive" || value == "1") return BackupLocation::Drive;
    if (value == "settingsfile" || value == "2") return BackupLocation::SettingsFile;
    return aDefault;
}

// "D" (an enum value name; "D:" also read) or the value's number, C = 0 ... Z = 23
char ToDrive(const std::string& aValue, char aDefault)
{
    auto value = aValue;
    if (value.size() == 2 && value[1] == ':')
        value.pop_back();
    if (value.size() == 1 && std::isalpha(static_cast<unsigned char>(value[0])))
    {
        char letter = static_cast<char>(std::toupper(static_cast<unsigned char>(value[0])));
        return letter >= 'C' ? letter : aDefault;
    }
    if (!value.empty() && value.find_first_not_of("0123456789") == std::string::npos && value.size() < 3)
    {
        int index = std::atoi(value.c_str());
        if (index <= 'Z' - 'C')
            return static_cast<char>('C' + index);
    }
    return aDefault;
}

bool IsOurSection(const std::string& aName)
{
    auto name = Lower(Trim(aName));
    auto ours = Lower(SettingsSection);
    if (name == ours)
        return true;
    // a class declared in a module is named "Module.Class"
    return name.size() > ours.size() && name.compare(name.size() - ours.size(), ours.size(), ours) == 0 &&
           name[name.size() - ours.size() - 1] == '.';
}
} // namespace

std::string SettingsFileTemplate()
{
    const char* lines[] = {
        "; Secure Your Mods - backup settings",
        ";",
        "; The backup folder used when, in the game, Settings > Mods > Secure Your Mods > Backup location",
        "; is \"Folder in the settings file\".",
        ";",
        "; Write the full path after the = sign, as Windows copies it: quotes are fine, single backslashes,",
        "; and variables such as %USERPROFILE% work. Save the file; it applies at the next game launch.",
        "; Each launch makes a dated subfolder in it, SYM_Backup_<date>. When the line is empty or the folder",
        "; can't be made, the copy goes to Saved Games\\SYM Backups instead (the plugin's log says so).",
        ";",
        "; Example:",
        ";   BackupFolder = E:\\Backups\\Cyberpunk",
        "",
        "BackupFolder = ",
    };
    std::string text;
    for (const char* line : lines)
        text += std::string(line) + "\r\n";
    return text;
}

std::string ParseFolderFile(const std::string& aText)
{
    std::string text = aText;
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) // Notepad's UTF-8 mark
        text.erase(0, 3);
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line))
    {
        auto trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#' || trimmed[0] == '[')
            continue;
        auto equals = trimmed.find('=');
        if (equals == std::string::npos || Lower(Trim(trimmed.substr(0, equals))) != "backupfolder")
            continue;
        auto value = Trim(trimmed.substr(equals + 1));
        // "Copy as path" adds quotes
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
            value = Trim(value.substr(1, value.size() - 2));
        return value;
    }
    return {};
}

Settings ParseSettings(const std::string& aIniText, bool* aFound)
{
    Settings settings;
    bool inSection = false, found = false;

    std::istringstream stream(aIniText);
    std::string line;
    while (std::getline(stream, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        auto trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#')
            continue;
        if (trimmed[0] == '[')
        {
            auto close = trimmed.find(']');
            inSection = close != std::string::npos && IsOurSection(trimmed.substr(1, close - 1));
            found = found || inSection;
            continue;
        }
        if (!inSection)
            continue;
        auto equals = trimmed.find('=');
        if (equals == std::string::npos)
            continue;
        auto key = Lower(Trim(trimmed.substr(0, equals)));
        auto value = ValuePart(trimmed.substr(equals + 1));

        if (key == "enabled") settings.enabled = ToBool(value, settings.enabled);
        else if (key == "location") settings.location = ToLocation(value, settings.location);
        else if (key == "drive") settings.drive = ToDrive(value, settings.drive);
        else if (key == "maxbackups") settings.maxBackups = ToInt(value, settings.maxBackups);
        else if (key == "skipunchanged") settings.skipUnchanged = ToBool(value, settings.skipUnchanged);
        else if (key == "userdataonly") settings.userDataOnly = ToBool(value, settings.userDataOnly);
        else if (key == "maxfilesizemb") settings.maxFileSizeMB = ToInt(value, settings.maxFileSizeMB);
        else if (key == "backupcet") settings.cet = ToBool(value, settings.cet);
        else if (key == "backupredscript") settings.redscript = ToBool(value, settings.redscript);
        else if (key == "backupred4ext") settings.red4ext = ToBool(value, settings.red4ext);
        else if (key == "backuparchives") settings.archives = ToBool(value, settings.archives);
        else if (key == "backupmodlist") settings.modList = ToBool(value, settings.modList);
        else if (key == "backupgamesettings") settings.gameSettings = ToBool(value, settings.gameSettings);
        else if (key == "backupsaves") settings.saves = ToBool(value, settings.saves);
    }

    settings.maxBackups = std::clamp(settings.maxBackups, 1, 1000);
    settings.maxFileSizeMB = std::max(0, settings.maxFileSizeMB);
    if (aFound)
        *aFound = found;
    return settings;
}

std::string Settings::Signature() const
{
    std::ostringstream out;
    out << "userDataOnly=" << userDataOnly << " maxFileSizeMB=" << maxFileSizeMB << " cet=" << cet
        << " redscript=" << redscript << " red4ext=" << red4ext << " archives=" << archives << " modList=" << modList
        << " gameSettings=" << gameSettings << " saves=" << saves;
    return out.str();
}
} // namespace BackupTools
