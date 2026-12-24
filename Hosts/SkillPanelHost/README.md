# SkillPanelHost

只裝「技能核心（AbilitySystem）＋技能面板（SkillEditorUI）」的最小宿主專案。不含世界、地形、NPC、舊積木編輯器，所以舊世界端的編譯錯誤不會影響它。

- **外掛程式碼只有一份**：`Plugins/` 底下是資料夾連結（Junction），指向 repo 根目錄的 `Plugins/AbilitySystem` 與 `Plugins/SkillEditorUI`。連結由 `build-panel-only.ps1` 建立，被 `.gitignore` 排除。
- 也等於「別的遊戲拿到這兩個外掛」的最小實測：這個專案能編過，就代表外掛不依賴世界端。
- **狀態**：雲端撰寫，**從未編譯或執行過**。

## 用法
```
powershell -ExecutionPolicy Bypass -File Hosts\SkillPanelHost\build-panel-only.ps1          # 只編譯
powershell -ExecutionPolicy Bypass -File Hosts\SkillPanelHost\build-panel-only.ps1 -Test    # 編譯＋跑 SkillEditorUI 的 Automation 測試
```
log 在 `Hosts\SkillPanelHost\Saved\BuildLogs\`。

## 開編輯器看結果
編譯過後，雙擊 `SkillPanelHost.uproject`（引擎版本 5.9）。目前面板還沒有畫面，只有規則層與測試。

## 可能要調整的地方
- `Target.cs` 用 `BuildSettingsVersion.Latest`／`EngineIncludeOrderVersion.Latest`；若 5.9 不接受，改成明確版本。
- 若 5.9 找不到 `StructUtils`（可能已併入引擎）：拿掉 `SkillPanelHost.uproject` 與 `AbilitySystem.uplugin`／`AbilitySystem.Build.cs` 裡的 StructUtils，並同步 `check_ability_system_standalone.py` 的白名單。
