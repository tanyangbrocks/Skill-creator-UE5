# SkillEditorUI 2.0

遊戲內技能節點編輯器外掛（Runtime 類型，打包後玩家可操作）。可從本 repo 整個資料夾複製到其他遊戲。

**狀態（2026-12-24）**：有「規則層」（含編輯操作、檢查、摘要、復原、樣式）與「轉接層」（對 AbilitySystem 的目錄與存檔互轉），**畫面層寫了三刀（Slate 畫布、整體版面與檢查器、拖放／對話框／儲存載入／動畫），`SkillEditor.Open` 主控台指令開面板；尚未編譯、沒看過畫面。與原型的差異見 `docs/ui-面板與原型差異清單.md`**；尚未在 UE5 編譯過（`EnabledByDefault: false`，也沒有加進 `.uproject`，不會影響現有遊戲的編譯）。

## 結構
```
SkillEditorUI.uplugin               版本 2.0；Runtime 模組；只依賴 AbilitySystem 外掛
Source/SkillEditorUI/
  SkillEditorUI.Build.cs            只依賴 Core, CoreUObject, Engine, Slate, SlateCore, UMG, InputCore, AbilitySystem
  Public/SkillEditorUI.h            模組類別
  Private/SkillEditorUIModule.cpp
  Private/Model/                    規則層：純 C++（不含任何 UE 標頭），可用 g++ 單獨編譯測試
    SkEdExpr.*                      運算式與型別推導（typeOf／accepts／typeProblems）
    SkEdGraph.*                     節點圖資料模型、連線規則、能力點、修飾格子、內容目錄介面 ISkEdCatalog
    SkEdLayout.*                    自動排版與磁吸（節點大小由呼叫端傳入量測函式）
    SkEdOps.*                       編輯操作：新增／刪除節點、連線、插入／搬移／刪除刻印、放進格子、懸空
    SkEdHistory.h                   復原／重做（整張圖快照）
    SkEdValidate.*                  整張圖的檢查、摘要文字、需要的玩家等級
    SkEdStyle.h                     樣式表（顏色、版面常數）
    SkEdExprEdit.*, SkEdView.*, SkEdAnim.*   運算式編輯、視角與命中、動畫曲線
    SkEdModelTests.*, SkEdOpsTests.cpp, SkEdViewTests.cpp, SkEdTestSupport.h   測試案例（182 項）
  Private/Adapter/                  轉接層：用到 UE 型別與 AbilitySystem（**從未編譯過**）
    SkEdEngineCatalog.*             用 FTotemLibrary／FNodeContentLowering／FManaTypeRegistry 實作 ISkEdCatalog
    SkEdExprConvert.*               運算式 ⇄ FEngraveExpr（引擎沒有的功能會回報錯誤）
    SkEdGraphConvert.*              節點圖 ⇄ FSpellGraph＋FSpellGraphContents
    SkEdStrings.h                   std::string ⇄ FString／FName
  Public/SkEdHostApi.h              遊戲端介面：FSkEdHost（玩家等級、MP 種類上限、儲存回呼、關閉通知、載入既有技能）
  Public/SkEdSlateHostWidget.h, SkEdPanelWidget.h   畫面層（UMG 包裝）：USkEdSlateHostWidget、USkEdPanelWidget（Open／OpenWith／Close）
  Private/UI/SkEdDocument.*         面板正在編輯的文件：圖、復原歷史、目錄、選取、名稱、未儲存標記、彈出訊息、載入／儲存
  Private/UI/SkEdDragDrop.*         拖放物件與清單項目元件
  Private/UI/SSkEdPanel.*           Slate 整體版面：頂列、左側新增節點、右側檢查器（檢查、摘要、節點參數、條件運算式編輯樹、動作與修飾）
  Private/UI/SSkEdCanvas.*          Slate 畫布：畫節點與連線、平移縮放、選取、拖曳與磁吸連線；位置與命中判斷用 Model/SkEdView
  Private/UI/SkEdSlateHostWidget.cpp, SkEdPanelWidget.cpp, SkEdConsole.cpp   控件實作與 SkillEditor.Open／Close 指令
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
- **畫面**：節點、連線、面板、選單（UMG／自繪；`NativeOnInitialized()` 建立 WidgetTree）。第一個切片與「在遊戲裡開面板」的方式見 `docs/plan-skill-editor-ue5-ui.md` 第十三節。規格見該文件，行為對照 `docs/網頁原型/cpp原型/skill_editor_proto.cpp`。
- 引擎還沒有的運算式與流程刻印（xor、狀態剛施加、距離、座標分量、自己、座標乘除…）：見 `docs/skill-editor-model-mapping.md` 第六節；編輯器遇到時會拒絕轉換並說明，不會默默丟掉。
- 版面座標、懸空刻印、修飾格子座標的存檔位置（引擎存檔格式目前沒有）。
- 已知風險：Private/Model 用了 `std::` 容器與 `shared_ptr`（為了能在 UE5 以外驗證）；UE5 編譯時若有 `std` 與引擎巨集（min／max／check）衝突，要在這層調整。
