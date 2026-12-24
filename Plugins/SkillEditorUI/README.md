# SkillEditorUI 2.0

遊戲內技能節點編輯器外掛（Runtime 類型，打包後玩家可操作）。可從本 repo 整個資料夾複製到其他遊戲。

**狀態（2026-12-24）**：只有「規則層」與模組骨架，**畫面還沒開始寫**；尚未在 UE5 編譯過（`EnabledByDefault: false`，也沒有加進 `.uproject`，不會影響現有遊戲的編譯）。

## 結構
```
SkillEditorUI.uplugin               版本 2.0；Runtime 模組；只依賴 AbilitySystem 外掛
Source/SkillEditorUI/
  SkillEditorUI.Build.cs            只依賴 Core, CoreUObject, Engine, Slate, SlateCore, UMG, AbilitySystem
  Public/SkillEditorUI.h            模組類別
  Private/SkillEditorUIModule.cpp
  Private/Model/                    規則層：純 C++（不含任何 UE 標頭），可用 g++ 單獨編譯測試
    SkEdExpr.*                      運算式與型別推導（typeOf／accepts／typeProblems）
    SkEdGraph.*                     節點圖資料模型、連線規則、能力點、修飾格子
    SkEdLayout.*                    自動排版與磁吸（節點大小由呼叫端傳入量測函式）
    SkEdModelTests.*                測試案例（49 項）
  Private/Tests/SkEdModelAutomationTests.cpp   UE5 Automation 入口（名稱前綴 SkillEditorUI.）
Tests/main.cpp, Tests/run_model_tests.sh        不需要 UE5 的測試執行器
```

## 在沒有 UE5 的地方驗證規則層
```
sh Plugins/SkillEditorUI/Tests/run_model_tests.sh
```
會用 `-Wall -Wextra -Wshadow -Wconversion -Werror -fno-rtti -fno-exceptions`（與 UE5 的編譯設定接近）編譯並執行。

## 在遊戲專案啟用（要測 UE5 編譯時）
1. 在 `SkillCreatorUE5.uproject` 的 `Plugins` 陣列加 `{ "Name": "SkillEditorUI", "Enabled": true }`
2. 編譯（0 錯誤 0 警告）
3. `run-all-tests.ps1 -Filter "SkillEditorUI"`

## 下一步（尚未做）
- 轉接層：`ISkEdCatalog` 實作（讀 AbilitySystem 的 TotemLibrary／刻印註冊表）、`SkEd::Graph` ⇄ `FSpellGraph`（存檔格式）互轉。
- 畫面：節點、連線、面板、選單（UMG／自繪；`NativeOnInitialized()` 建立 WidgetTree）。規格見 `docs/plan-skill-editor-ue5-ui.md`，行為對照 `docs/網頁原型/cpp原型/skill_editor_proto.cpp`。
- 已知風險：Private/Model 用了 `std::` 容器與 `shared_ptr`（為了能在 UE5 以外驗證）；UE5 編譯時若有 `std` 與引擎巨集（min／max／check）衝突，要在這層調整。
