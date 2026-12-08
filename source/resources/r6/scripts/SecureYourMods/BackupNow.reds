// Secure Your Mods - the "Back up now" switch (Settings > Mods > Secure Your Mods).
//
// Switching it on asks the plugin (red4ext\plugins\SecureYourMods\SecureYourMods.dll) for a backup right away: this
// service writes r6\storages\SecureYourMods\SYM_Backup_Request.txt with RedFileSystem, and the plugin, which waits for
// that file, deletes it and makes the copy. The page's other pending changes are applied first, so the plugin reads
// them. The switch stays on while the page is open; the next save (Apply, or leaving the page) stores it as off again,
// so it is always off when the page opens.
//
// Needs Mod Settings, Codeware (ScriptableService: lives from the main menu on) and RedFileSystem (writing the request
// file). When one of them is missing this file compiles to nothing: the switch does nothing, and the other mods'
// scripts still compile.

@if(ModuleExists("RedFileSystem"))
import RedFileSystem.*

@if(ModuleExists("RedFileSystem") && ModuleExists("Codeware") && ModuleExists("ModSettingsModule"))
public class SecureYourModsBackupNow extends ScriptableService {
  private let m_storage: ref<FileSystemStorage>;
  // true while this service changes the switch itself (its own changes come back through the listener calls)
  private let m_busy: Bool;

  private cb func OnLoad() {
    // a storage can be asked for only once per session (RedFileSystem refuses a second time)
    if !IsDefined(this.m_storage) {
      this.m_storage = FileSystem.GetStorage("SecureYourMods");
    }
    ModSettings.RegisterListenerToModifications(this);
  }

  private cb func OnReload() {
    ModSettings.RegisterListenerToModifications(this);
  }

  // the switch's row (its value is the one shown on the page)
  private func Switch() -> ref<ModConfigVarBool> {
    for configVar in ModSettings.GetVars(n"Secure Your Mods", n"General") {
      if Equals(configVar.GetName(), n"backupNow") {
        return configVar as ModConfigVarBool;
      }
    }
    return null;
  }

  // the player changed a row: the switch turned on = back up now
  public cb func OnModVariableChangeRequested(groupPath: CName, varName: CName) -> Void {
    if this.m_busy || NotEquals(varName, n"backupNow") {
      return;
    }
    let backupNow = this.Switch();
    if !IsDefined(backupNow) || !backupNow.GetValue() {
      return;
    }
    this.m_busy = true;
    // apply the page's other changes first (the plugin reads them from user.ini), without storing the switch as on
    backupNow.SetValue(false);
    ModSettings.AcceptChanges();
    backupNow.SetValue(true);
    this.m_busy = false;

    if IsDefined(this.m_storage) {
      let request = this.m_storage.GetFile("SYM_Backup_Request.txt");
      if IsDefined(request) {
        request.WriteText("Back up now");
      }
    }
  }

  // a save (Apply, or leaving the page): store the switch as off, so the page opens with it off
  public cb func OnModSettingsChange() -> Void {
    if this.m_busy {
      return;
    }
    let backupNow = this.Switch();
    if IsDefined(backupNow) && backupNow.GetValue() {
      this.m_busy = true;
      backupNow.SetValue(false);
      ModSettings.AcceptChanges();
      this.m_busy = false;
    }
  }
}
