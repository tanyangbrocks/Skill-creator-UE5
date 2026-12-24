# 電腦端編譯與實測回報（給雲端）

*日期：2026-12-24 ｜ 對象：commit `0c653fe`（畫面層第三刀）｜ 環境：Windows、UE 5.9 已安裝版、`Hosts/SkillPanelHost`*

## 先講結論

- 第一刀到第三刀的畫面層**都沒有編過**，電腦端第一次編譯共發現 6 類錯誤，修完後 0 錯誤 0 警告，`SkillEditorUI.Model.AllRules` 通過。修正都已推上這個分支，雲端下次先 `git merge`，不要用舊版本覆蓋。
- 在 PIE 內用主控台指令 `SkillEditor.Open` 實際開了面板，能開、能操作，但**外觀有明顯問題**（見第三節）。
- 電腦端現在能用 Epic 官方 Unreal MCP 自己操作 Editor、截圖、點擊、拖曳、跑 Python。**所以「雲端看不到畫面」這個限制已經解除，只是要透過電腦端轉述。**雲端不用再憑原型數字猜位置，可以請電腦端截圖、量尺寸、回報。
- 使用者說明：雲端先前沒有把原型讀完，有部分是憑記憶做的，所以實際差異比 `docs/ui-面板與原型差異清單.md` 的 96 項多很多。**使用者希望雲端重做時，先把原型完整讀過再寫**（網頁原型 `docs/網頁原型/template.html` 與 C++ 原型），不要再憑記憶補。

## 一、編譯才知道的錯誤與寫法規則（UE 5.9）

以下每一條都是這次實際遇到的，請寫程式時直接避開。

1. **`SCompoundWidget` 子類別裡不要用 `ChildSlot` 當區域變數名。** 基底類別有成員 `ChildSlot`，區域變數同名會觸發 C4458（本專案把警告當錯誤）。`SSkEdPanel.cpp` 的運算式編輯樹用過，已改成 `ChildExprSlot`。類似的名字還有 `Visibility`、`Cursor`、`Tag`、`Clipping`、`RenderTransform` 這類 `SWidget` 成員，區域變數一律加前綴避開。
2. **`FSlateRoundedBoxBrush` 沒有預設建構子。** 把它當成 Slate 控件的成員，`SNew` 會失敗（C2280，因為 `SNew` 要整個類別可預設建構）。成員要給初始值，例如 `FSlateRoundedBoxBrush NodeBrush{FLinearColor::Transparent};`，再於 `Construct()` 用複製指派換成真正樣式。**之後新增任何筆刷成員都要這樣寫**（目前 8 個）。
3. **`DRAG_DROP_OPERATOR_TYPE` 巨集內有名叫 `Type` 的區域變數**，所以 `FDragDropOperation` 子類別不能有成員叫 `Type`（C4458）。已改成 `DragType`。同理，`FDragDropOperation` 子類別的成員不要取巨集內可能出現的常見名稱。
4. **標頭要自己引入用到的型別。** `SkEdDocument.h` 用到 `FSpellGraph`、`FSpellGraphContents`，卻沒有 `#include "NodeContent.h"` 與 `"SpellGraph.h"`，一個漏洞造成十幾個連帶錯誤（C4430、C2143、C2511、C2597、C2352）。雲端沒有編譯器，**請每個新標頭逐一檢查它用到的每個型別來自哪個標頭**；轉接層 `Adapter/SkEdGraphConvert.h` 的 include 寫法可當範例。
5. **Slate 參數（`SLATE_BEGIN_ARGS` 的初始化列表）順序要與 `SLATE_ARGUMENT` 宣告順序一致**，否則 C5038。`SSkEdPaletteItem` 先宣告 `Tint`、後宣告 `bLocked`，初始化列表也要先 `_Tint` 後 `_bLocked`。
6. **本專案編譯設定：警告＝錯誤。** 使用者規定 Build 必須 0 錯誤 0 警告，所以連 C5038 這種排序警告都不能留。
7. **既有的測試只涵蓋規則層。** 畫面層沒有任何自動測試，編得過不代表畫得對。

## 二、驗證方式（雲端要請電腦端做的事）

電腦端的循環是：`git fetch` → 合併 → `Hosts\SkillPanelHost\build-panel-only.ps1 -Test`（約 2～5 分鐘）→ 開宿主專案 Editor → 進 PIE → 執行 `SkillEditor.Open` → 用 MCP 截圖與操作。

- 面板必須在 **PIE 內**才開得出來（`SkEdPanelWidget::Open` 需要 PlayerController）。在關卡編輯模式執行 `SkillEditor.Open` 什麼都不會發生，也沒有錯誤訊息。
- 電腦端可以做：截圖（整個視窗或單一控件）、查控件樹、點擊、拖曳、滾輪、鍵盤輸入、執行 Python、讀 Output Log、量效能。**輸入法（IME）候選字視窗可能測不到**，要使用者手動試。
- 請雲端在回報需求時，**直接列出「請截這個畫面」「請拖這個到那個」**，電腦端就能逐項回報，不用再憑文字描述。

## 三、第三刀實測看到的狀況

截圖：`docs/images/ui-ue59-第三刀-開啟畫面.png`、`docs/images/ui-ue59-第三刀-拖入如果節點.png`。

**能動的**
- `SkillEditor.Open` 在 PIE 內開得出面板；繁體中文顯示正常，沒有缺字。
- 頂列：退回、名稱輸入框（占位文字「輸入技能整構名稱（必填）」）、抽名、形態下拉（顯示「瞬發（MP ×0.8）」）、復原、重做、狀態文字（「（未命名）› 主圖」「● 未儲存」）、能力點、最高解鎖 LV1、設定、儲存技能整構。
- 左側：收合／展開、重置視角、整理排版、圖騰／刻印分頁、八種圖騰色塊清單。
- 右側檢查器：所選節點、MP 消耗與基礎 MP 輸入框、檢查、摘要；選到「如果」節點時還有觸發下拉、條件欄位、「從上游拆下」「刪除這個」「刪除整串」。
- 左側拖「如果」到畫布：新增節點、自動選取、右側切換、復原按鈕亮起、狀態變成「● 未儲存」。拖動畫布上的節點：節點跟著移動。
- 背景有緩慢的火星粒子；右下角有垃圾桶；左下角顯示 100%。

**有問題的（依嚴重度）**
1. **節點底色是白色，標題的金字與內文淺色字疊在白底上，幾乎讀不到。** 依樣式表 `NodeFillBottom` 應為深藍（`0x141E4C`）。金色外框有畫出來、填色卻是白色。**推測原因（尚未驗證）**：`FSlateRoundedBoxBrush` 的填色放在筆刷的 `TintColor`，`FSlateDrawElement::MakeBox` 的 `InTint` 參數不會自動乘上筆刷自己的色調；標準寫法是傳 `Brush->GetTint(InWidgetStyle)` 或把筆刷色調乘進去。目前 `SSkEdCanvas.cpp:359` 附近傳的是 `FLinearColor(1,1,1,Opacity)`，白色乘出來就是白。**請雲端改完後讓電腦端截圖確認，不要當作已解決。**
2. **接點旁的標籤字被圓形擋住或截斷**（成立／不成立／門檻之類只露出一部分）。
3. **整體外觀與原型差距仍大**：沒有雙層金邊、角飾、頂冠、徽記、光暈；連線只是一條細藍線，沒有閃電光效；沒有圖示（只有色塊與文字）。這部分差異清單已列，但**實測看到的差距比清單描述的更大**，請重新對照原型逐項檢視。
4. 在 PIE 小視窗中文字很小，是視窗尺寸問題，不能算面板問題；要在全螢幕或大視窗評估比例。

**還沒測的**
滾輪縮放（電腦端的測試呼叫參數寫錯，不是面板問題）、從接孔拖連線、刻印拖放與懸空、儲存與載入、MP 下拉實際操作、名稱輸入與中文輸入法、等級鎖、前置修飾。

## 四、請雲端重做時注意

- **先把原型讀完再寫。** 具體做法：每做一個畫面區塊，先在這份清單或差異清單加上「原型檔案:行號 → 數值」，再寫程式；不要憑記憶補顏色、尺寸、間距、行為。
- 規則層（`Model/`）有 166 項測試通過，可信度高，**重做只動畫面層（`Private/UI/`）**，不要改規則層的公式。
- 電腦端會在每次雲端推新 commit 後編譯、開面板、截圖回報。第一輪回報會很短（編譯錯誤＋已修內容），第二輪才是外觀與互動的比對。
- 要求電腦端做資產工作（約 200 個圖示、光效材質、Niagara）前，先看 `docs/plan-skill-editor-ue5-ui.md` 第十節與 `scripts/make_ui_glow_material.py` 的做法；電腦端已驗證能用 MCP 的 Python 工具在 Editor 內建立材質（`/Game/VFX/M_UI_SoftGlow`）。


---

## 第四輪：畫面層重做（階段 A～E）編譯與初次實測（2026-12-24 電腦端）

**編譯**：合併 `f186df4` 後有 4 處錯誤，已修並推送（commit 7e95e56），現在 0 錯誤 0 警告，`SkillEditorUI.Model.AllRules` 通過。
1. `SSkEdPanel.h`：用了 `std::string` 但沒 `#include <string>`。
2. `SSkEdCanvas.cpp`：`#include "Layout/Anchors.h"` 路徑錯，5.9 是 `Widgets/Layout/Anchors.h`。
3. `SSkEdPanel.cpp`：用了 `SSkEdNumBox` 但沒 include `UI/SkEdSlotParts.h`。
4. `SkillEditorUI.Build.cs`：`FPlatformApplicationMisc::ClipboardCopy` 連結失敗，加 `ApplicationCore` 私有依賴。

**圖示**：`import_skill_icons.py` 的來源路徑寫死 `C:\SkillCreatorUE5\asset\...`，在工作樹裡找不到；我用 MCP 換成工作樹路徑執行，228 張匯入成功（`/Game/SkEdIcons`）。腳本建議改成用腳本自己的位置推算路徑。

**畫面（PIE 小視窗，約 1450×520，字很小，僅能判斷版面）**
- 已改善：節點底色深藍（白底問題解掉）、金色雙邊框、頂冠、四角飾、接孔有符號（綠勾／紅叉）、入口徽記、背景漸層與白色星點、左面板兩欄圖示方塊（圖示有出現）、右面板能力點徽記與 MP／狀態／儲存鈕、左下「重置視角 100%」。
- 剛開啟的預設圖（能量→執行）看不到：畫面上只有左上角面板底下一點淡淡的輪廓，看起來是預設節點被畫在左面板後面。需要一個「開啟時自動置中」或把預設圖放到可見區。
- 頂列最上方有一條不透明的淺藍色橫帶（原型的頂列沒有底），名稱輸入框的提示字很淡。
- 拖「如果」進畫布可以建出節點（定位正確）。
- 尚未測：刻印分頁（WidgetFinder 找不到自繪控件，要用座標點擊，之後補）、MP 選單、連線、磁吸、縮放、對話框、IME。
