// Secure Your Mods - settings page (Settings > Mods > Secure Your Mods, needs Mod Settings).
//
// The copying itself is done by the RED4ext plugin red4ext\plugins\SecureYourMods\SecureYourMods.dll, at every
// launch of the game and on "Back up now" (see BackupNow.reds); redscript can't read or write files outside its own
// storage. The plugin reads these values from red4ext\plugins\mod_settings\user.ini, where Mod Settings saves them.
// Until the page has been saved once, the defaults below apply: keep them the same as the plugin's
// (src\Settings.hpp), and keep the field names, which are the names in user.ini.

// "Backup location": the value names are what Mod Settings writes in user.ini (location = SavedGames)
enum SecureYourModsLocation {
  SavedGames = 0,
  Drive = 1,
  SettingsFile = 2
}

// "Drive": C = 0 ... Z = 23, written as the letter (drive = D)
enum SecureYourModsDrive {
  C = 0,
  D = 1,
  E = 2,
  F = 3,
  G = 4,
  H = 5,
  I = 6,
  J = 7,
  K = 8,
  L = 9,
  M = 10,
  N = 11,
  O = 12,
  P = 13,
  Q = 14,
  R = 15,
  S = 16,
  T = 17,
  U = 18,
  V = 19,
  W = 20,
  X = 21,
  Y = 22,
  Z = 23
}

public class SecureYourModsSettings {

  // General

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "General")
  @runtimeProperty("ModSettings.category.order", "1")
  @runtimeProperty("ModSettings.displayName", "Back up now")
  @runtimeProperty("ModSettings.description", "Switch on to make a backup right away, in the background. Your other changes on this page are applied first, so the backup uses them. The switch is off again the next time this page opens. Needs Codeware and RedFileSystem.")
  public let backupNow: Bool = false;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "General")
  @runtimeProperty("ModSettings.displayName", "Back up at every launch")
  @runtimeProperty("ModSettings.description", "Copies your mod data to the backup folder each time the game starts, in the background (no slowdown). The other choices on this page apply from the next backup.")
  public let enabled: Bool = true;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "General")
  @runtimeProperty("ModSettings.displayName", "Backup location")
  @runtimeProperty("ModSettings.description", "Where the copies go. Saved Games: Saved Games\\SYM Backups. Drive: <drive>:\\Cyberpunk2077 Mods\\SYM Backups, on the drive picked below. Settings file: the folder written in SYM_Backup_Settings.ini, in the game folder under red4ext\\plugins\\SecureYourMods (made at the first launch; open it with Notepad). Each launch adds a dated subfolder, SYM_Backup_<date>.")
  @runtimeProperty("ModSettings.displayValues.SavedGames", "Saved Games")
  @runtimeProperty("ModSettings.displayValues.Drive", "Drive of your choice")
  @runtimeProperty("ModSettings.displayValues.SettingsFile", "Folder in the settings file")
  public let location: SecureYourModsLocation = SecureYourModsLocation.SavedGames;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "General")
  @runtimeProperty("ModSettings.displayName", "Drive")
  @runtimeProperty("ModSettings.description", "The copies go to <drive>:\\Cyberpunk2077 Mods\\SYM Backups. When the drive isn't there at launch (unplugged, or another letter), that launch's copy goes to Saved Games\\SYM Backups.")
  @runtimeProperty("ModSettings.displayValues.C", "C:")
  @runtimeProperty("ModSettings.displayValues.D", "D:")
  @runtimeProperty("ModSettings.displayValues.E", "E:")
  @runtimeProperty("ModSettings.displayValues.F", "F:")
  @runtimeProperty("ModSettings.displayValues.G", "G:")
  @runtimeProperty("ModSettings.displayValues.H", "H:")
  @runtimeProperty("ModSettings.displayValues.I", "I:")
  @runtimeProperty("ModSettings.displayValues.J", "J:")
  @runtimeProperty("ModSettings.displayValues.K", "K:")
  @runtimeProperty("ModSettings.displayValues.L", "L:")
  @runtimeProperty("ModSettings.displayValues.M", "M:")
  @runtimeProperty("ModSettings.displayValues.N", "N:")
  @runtimeProperty("ModSettings.displayValues.O", "O:")
  @runtimeProperty("ModSettings.displayValues.P", "P:")
  @runtimeProperty("ModSettings.displayValues.Q", "Q:")
  @runtimeProperty("ModSettings.displayValues.R", "R:")
  @runtimeProperty("ModSettings.displayValues.S", "S:")
  @runtimeProperty("ModSettings.displayValues.T", "T:")
  @runtimeProperty("ModSettings.displayValues.U", "U:")
  @runtimeProperty("ModSettings.displayValues.V", "V:")
  @runtimeProperty("ModSettings.displayValues.W", "W:")
  @runtimeProperty("ModSettings.displayValues.X", "X:")
  @runtimeProperty("ModSettings.displayValues.Y", "Y:")
  @runtimeProperty("ModSettings.displayValues.Z", "Z:")
  @runtimeProperty("ModSettings.dependency", "location=Drive")
  public let drive: SecureYourModsDrive = SecureYourModsDrive.D;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "General")
  @runtimeProperty("ModSettings.displayName", "Copies to keep")
  @runtimeProperty("ModSettings.description", "How many dated copies are kept. When there are more, the oldest are deleted (only folders this mod made).")
  @runtimeProperty("ModSettings.min", "1")
  @runtimeProperty("ModSettings.max", "100")
  @runtimeProperty("ModSettings.step", "1")
  public let maxBackups: Int32 = 10;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "General")
  @runtimeProperty("ModSettings.displayName", "Only when something changed")
  @runtimeProperty("ModSettings.description", "Skips the copy when no file changed since the last one, so relaunching the game a lot doesn't push your older copies out.")
  @runtimeProperty("ModSettings.dependency", "enabled")
  public let skipUnchanged: Bool = true;

  // What to back up

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "What to back up")
  @runtimeProperty("ModSettings.category.order", "2")
  @runtimeProperty("ModSettings.displayName", "Cyber Engine Tweaks and its mods")
  @runtimeProperty("ModSettings.description", "bin\\x64\\plugins\\cyber_engine_tweaks: CET's settings and key bindings and every Lua mod's data, e.g. World Builder projects and favorites, Removal Editor lists, AMM, Native Interactions projects.")
  public let backupCet: Bool = true;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "What to back up")
  @runtimeProperty("ModSettings.displayName", "Redscript mods (r6)")
  @runtimeProperty("ModSettings.description", "The r6 folder: mod storages and configs, scripts and tweaks you made. The game's script cache is left out.")
  public let backupRedscript: Bool = true;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "What to back up")
  @runtimeProperty("ModSettings.displayName", "RED4ext plugins")
  @runtimeProperty("ModSettings.description", "The red4ext folder: plugin settings, including the values of every Mod Settings page.")
  public let backupRed4ext: Bool = true;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "What to back up")
  @runtimeProperty("ModSettings.displayName", "Archive and ArchiveXL files")
  @runtimeProperty("ModSettings.description", "archive\\pc\\mod and mods: your own .archive and .xl files (installed WolvenKit projects, installed removal lists).")
  public let backupArchives: Bool = true;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "What to back up")
  @runtimeProperty("ModSettings.displayName", "List of installed mods")
  @runtimeProperty("ModSettings.description", "Writes mods_installed.txt with every mod Vortex deployed, and keeps a copy of Vortex's deployment list: handy to get the same mods back after a reinstall.")
  public let backupModList: Bool = true;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "What to back up")
  @runtimeProperty("ModSettings.displayName", "Game settings")
  @runtimeProperty("ModSettings.description", "%LOCALAPPDATA%\\CD Projekt Red\\Cyberpunk 2077: graphics, controls and other options (UserSettings.json).")
  public let backupGameSettings: Bool = true;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "What to back up")
  @runtimeProperty("ModSettings.displayName", "Save games")
  @runtimeProperty("ModSettings.description", "Saved Games\\CD Projekt Red\\Cyberpunk 2077. Can be hundreds of MB, so it's off by default.")
  public let backupSaves: Bool = false;

  // Filters

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "Filters")
  @runtimeProperty("ModSettings.category.order", "3")
  @runtimeProperty("ModSettings.displayName", "Only your data and changed files")
  @runtimeProperty("ModSettings.description", "Leaves out the files Vortex installed that nobody changed (Vortex still has them), so a copy holds only your own data and edited mod files and stays small. Without Vortex everything in the chosen folders is copied.")
  public let userDataOnly: Bool = true;

  @runtimeProperty("ModSettings.mod", "Secure Your Mods")
  @runtimeProperty("ModSettings.category", "Filters")
  @runtimeProperty("ModSettings.displayName", "Largest file to copy (MB)")
  @runtimeProperty("ModSettings.description", "Bigger files are left out and listed in the copy's backup_info.txt. 0 = no limit. Logs and the game's script cache are always left out.")
  @runtimeProperty("ModSettings.min", "0")
  @runtimeProperty("ModSettings.max", "2000")
  @runtimeProperty("ModSettings.step", "10")
  public let maxFileSizeMB: Int32 = 100;
}
