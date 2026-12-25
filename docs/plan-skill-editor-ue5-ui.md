# 技能節點編輯器 UE5 實作拆分（P3 遊戲內編輯器 UI）

> 狀態：草案（2026-12-23）。依據：網頁原型（`docs/網頁原型/template.html`，Artifact「技能節點編輯器（網頁原型）」）的最終行為；UE5 端的可行性判斷**尚未在引擎裡驗證**（雲端沒有 UE5）。
> 關係：本文是 `docs/plan-skill-node-graph.md` 的 P3 展開；原型是行為規格，C++ 資料模型沿用 P1～P2d。
> 專案規則：**打包後的遊戲裡，玩家要能操作這個面板**。所以編輯器必須是 Runtime 程式碼（UMG／自繪），不得依賴 `GraphEditor`／`UnrealEd` 等 Editor 專用模組（打包後不存在）；節點與連線自己畫。
> 放哪個模組：目前寫 `SkillCreatorRuntime` 只是現況（舊積木編輯器就在那）。為了讓別的遊戲能從本 repo 整包搬走，新編輯器**傾向做成獨立的 Runtime 類型外掛**（`SkillEditorUI`，只依賴 `AbilitySystem` 與引擎 UI 模組，見 `plan-skill-ui-split.md`）；這是傾向，**尚未決定**，動工前再定。兩者都滿足「打包後可用」。

## 一、原型行為 → UE5 做法

類別：**程式**＝純 C++／UMG；**資料**＝可放 DataAsset／ini 的數值；**資產**＝要在 Editor 手動做的材質／Niagara／貼圖。

| # | 功能 | 原型做法 | UE5 做法 | 類別 | 工作量／風險 |
|---|---|---|---|---|---|
| 1 | 畫布平移縮放 | CSS transform | 自訂 `UWidget` 持有 Pan／Zoom，子元素用 `UCanvasPanel` 或自繪座標轉換 | 程式 | 中 |
| 2 | 圖騰節點 | DOM，寬度依內容（200～600px） | 每個節點一個 `UUserWidget`（`NativeOnInitialized` 建 WidgetTree），寬度用 `SizeBox` 設最小最大，排版後再量尺寸 | 程式 | 大：連線要在排版完成後才算 |
| 3 | 結構圖騰徽記與邊框 | SVG＋CSS 金色雙層邊、角飾、頂冠 | 材質（漸層邊框）＋ 9-slice 貼圖；徽記用圖示貼圖 | 資產＋程式 | 中：風格統一靠調材質參數 |
| 4 | 接孔（右緣外側）與主流程接點 | 絕對定位圓，金邊＋金頸 | 節點 widget 外緣的子 widget；位置固定（主流程接點距左緣 46px） | 程式＋資產 | 小 |
| 5 | 連線 | canvas 閃電＋光暈＋分岔＋流動光點 | `OnPaint` 畫折線＋Niagara／材質做光效；折線規則照原型（垂直－水平－垂直、細節接孔往右） | 程式＋資產 | 大：特效是資產工作 |
| 6 | 拖曳節點、磁吸、整串移動 | `findMagnet`／`simulate`／`computeLayout` | 照原型演算法移植（純邏輯，可單元測試） | 程式 | 中 |
| 7 | 自動排版 | 強制排版：主流程往下、細節往右，左對齊 | 同演算法移植 | 程式 | 中 |
| 8 | 執行節點的刻印格 | 動作＋修飾二維格子（動作在 (0,0)，修飾向右／下／右下） | `UUniformGridPanel` 或自算座標；空格偵測用幾何判斷 | 程式 | 中 |
| 9 | 刻印拖放（新增／搬移／刪除／懸空） | 縫隙插入、空格、垃圾桶、空白處懸空 | `UDragDropOperation`；懸空刻印存在圖的 `EditorFloating` | 程式 | 大 |
| 10 | 運算插槽型別系統 | `typeOf`／`accepts`／`typeProblems`，自動轉型（實體→座標、數值↔條件） | 移植到 C++，**與 `FEngraveRegistry` 的 `ESlotType` 合併**（需「依輸入推導輸出」） | 程式 | 中：會動 `Engraving.h`，須關 Editor 完整 Rebuild |
| 11 | 圖示選單（側邊彈出，圖案＋名稱） | `openPick`／`iconSel` | 單一通用 `USkillIconMenu` widget | 程式＋資料 | 小 |
| 12 | 浮動提示、訊息框 | `#tip`、`.msg` | 全域 tooltip widget，黑底金字 | 程式＋資料 | 小 |
| 13 | 左側面板 | 圖騰／刻印開關、四個分頁圓鈕、可展開收合分類、滑動切換、可收合 | `UWidgetSwitcher`＋動畫（`UWidgetAnimation` 或程式 tween） | 程式 | 中 |
| 14 | 頂列 | 返回、名稱、骰子、形態、上一步／重做／五小珠、範例、設定 | 同版面；置中靠 Anchor | 程式 | 小 |
| 15 | 右側面板 | 白霧、能力點徽記、MP 消耗（圖示彈出清單）、狀態圖示、摘要、JSON | `BackgroundBlur` 做霧；其餘 UMG | 程式 | 小～中 |
| 16 | 圖騰出場、魔法陣光環、震盪落石、MP 色光暈、火星 | CSS 動畫＋canvas | 材質參數動畫＋Niagara | 資產＋程式 | 大 |
| 17 | 背景光絮 | canvas 粒子 | Niagara（螢幕空間或 UMG 後方） | 資產 | 中 |
| 18 | Undo／Redo | 整份狀態快照 | 同做法（序列化 `FSpellGraphDoc` 快照） | 程式 | 小 |
| 19 | 存讀檔 | JSON（`EditorFloating`、`GridX`／`GridY` 為編輯器欄位） | 接進 `FSpellSaveSystem`；編輯器欄位 C++ 需保存或忽略 | 程式 | 小 |
| 20 | 文字／數字輸入 | `<input>` | `SEditableText`／`UEditableTextBox`；焦點與 IME 需實測 | 程式 | 中：原型沒碰過 |

## 二、可用 UE5 內建的與必須自製的

- **內建可用／可當起點**：材質函數（放射漸層、噪點、菲涅爾、時間脈動）、`BackgroundBlur`、`FSlateRoundedBoxBrush`（圓角＋描邊）、版面元件（`SizeBox`、`Overlay`、`UniformGridPanel`）、Niagara 範本（粒子、光束、爆發）、`/Engine/BasicShapes` 佔位。
- **必須自製**：雙層金邊與角飾（材質或 9-slice 圖）、約 200 個圖示（原型是 SVG 暫用圖，需轉 PNG 或自繪；UE5.4 的 SVG 匯入外掛是實驗性，**未驗證，不依賴**）、閃電連線的 Niagara 系統、石板質感按鈕。
- 授權：引擎內建內容通常可用於自己發行的遊戲；Fab／Marketplace 素材要看各自授權，使用前確認。

## 三、樣式表草案（資料化的起點）

目標：這些值放進一個 `USkillEditorTheme`（`UDataAsset`）或 ini，改數值不用重新編譯。**取自原型目前的值**：

**尺寸與版面**
- 左側面板寬 272、右側面板寬 340、頂列高 50
- 節點最小／最大寬 200／600；節點間距 水平 88、垂直 40；細節接孔外移 34；主流程接點距節點左緣 46
- 修飾格子：每列最多 4 格；懸空預設落點偏移 (−16, −16)
- 能量圖騰最多 3 個、每個最多 3 種 MP、整個技能最多 3 種 MP；分流／選擇 2～8 支

**顏色**
- 刻印分類：行動 `#66d9ff`、流程 `#ff7ab8`、分析 `#c9ff7a`；修飾七類：傷害 `#ff4f9a`、控制 `#ff9a3c`、改造 `#5a8dff`、侵略 `#ff5a5a`、輔助 `#5fcf8f`、額外操作 `#b07aff`、限制 `#ffd84a`
- 金邊漸層：`#6e5220 → #e9cf86 → #a8812f → #f4e2a6 → #7a5c24`
- 18 種 MP 光暈色（RGB）：武道 255,120,90／仙道 130,230,200／法道 190,150,255／異道 120,200,255／魂道 170,255,220／鬼道 210,100,200／魔法 255,150,255／妖力 255,170,90／奧術 120,150,255／神聖 255,240,160／元能 110,240,255／星能 255,225,120／技能 200,210,230／職業 160,190,255／超能 255,255,120／神力 255,200,80／概念 230,230,255／巡能 120,255,170
- 連線：主流程 `#6ab4ff`、門檻 `#ffd84a`、細節 `#5fe6a0`

**時間（秒）**
- 分類展開收合 0.32、面板收合 0.32、圖騰／刻印切換 0.2、選單彈出 0.22／收回 0.2、MP 清單 0.24、懸空刻印出現 0.3、JSON 區展開 0.3

**圖示清單（需要的圖案數）**：行動 19、流程 10、修飾 52（含附加狀態 10／元素 11／法則 14 的選項共 35）、運算／分析 24（含比較與四則符號、屬性、分量等選單）、MP 18、其餘（結構徽記、形態、頁籤、選單）約 46；原型 `ICON` 字典共 202 個 key（可作為美術清單的來源）。

## 四、C++ 端需要先補（與原型對齊）

1. `FCondExpr`／`FNumExpr`：`xor`、`dist`、`comp`；四則運算支援座標；屬性節點改吃實體輸入並加位置、面向。
2. `ESlotType` 的型別推導與轉型表；`Validate` 同步。
3. 修飾的格子座標欄位（`GridX`／`GridY`）與懸空刻印（`EditorFloating`）的保存或忽略規則。
4. 修飾數值來源（目前加點是固定整數）：使用者決定先不做。

## 五、建議順序

1. **P3-a** 畫布骨架：平移縮放、節點 widget、連線（先用純色折線）、拖曳與磁吸、自動排版。
2. **P3-b** 節點內容：執行節點的刻印格、運算插槽與型別系統、圖示選單、提示。
3. **P3-c** 面板與頂列：左右面板、分頁、收合、存讀檔、Undo／Redo。
4. **P3-d** 資料化：樣式表 DataAsset、所有數值移出程式。
5. **P3-e** 視覺特效：閃電連線、光暈、火星、光絮、出場動畫（資產工作為主）。
6. 圖示替換為美術正式圖（以 id 對應，不動程式）。

## 六、風險與要先實測

- **效能**：節點多＋連線特效＋粒子同時跑的每幀成本，原型沒有數據，需在 UE5 實測。
- **疊代速度**：每次打包 Standalone 很慢；建議視覺調整在 Editor 的 PIE／獨立視窗預覽，只有定案才打包。先實測「改一個 `.cpp` 數值（Live Coding）到看到結果」要幾秒。
- **文字輸入與焦點**：名稱框、數字欄在 UMG 的焦點、IME 行為。
- **節點寬度自適應**：UMG 需先排版再量尺寸，連線位置要等排版完成後再算，容易出現一幀錯位。

## 七、純 C++ 自繪可行性驗證（2026-12-23 夜間，使用者要求「不放 UE5、不給我驗證，存成一個檔案」）

位置：`docs/網頁原型/cpp原型/skill_editor_proto.cpp`（單一檔案，約 1000 行，不依賴 UE5、不依賴任何外部函式庫或圖檔）；成品截圖 `skill_editor_proto.png`（1500x900，由這支程式自己輸出）。

**做了什麼**
- 軟體繪圖器：抗鋸齒圓、圓角矩形、描邊、漸層、外擴光暈、虛線、背景模糊（白霧）、PNG 輸出，全部自己寫。
- **SVG 路徑繪製器**：直接解析原型的 202 個圖示的路徑資料（M／L／H／V／C／S／Q／T／A／Z，含弧線與虛線、圓、橢圓、矩形、數字文字）並畫出，不需要任何圖檔。證明圖示可以由資料畫出，不必匯入貼圖。
- **規則**：運算式型別推導、自動轉型、型別警告（`typeOf`／`accepts`／`typeProblems`）從原型 JS 逐行移植，並用 15 項自我檢查對照原型的測試案例（全部通過）。
- **排版**：`computeLayout`（主流程往下、細節往右、左對齊）移植並檢查（主流程連線為直線、分支同欄不重疊）。
- **畫面**：重現原型預設範例的畫面：左側面板與圖騰清單、頂列（含形態鈕置中、五顆小珠）、六個圖騰（金邊、頂冠、角飾、徽記、運算插槽、動作與修飾膠囊、外移接孔、主流程接點）、閃電連線與流動光點、光絮背景、右側白霧面板、垃圾桶、懸空刻印。
- g++ 與 clang++ 編譯出的程式輸出**逐位元組相同**；執行約 0.2 秒。

**證明了什麼**
- 「純 C++ 自繪、零手動、零外部資產」在畫面與規則兩層都可行；圖示靠路徑資料、特效靠距離衰減近似，不需要材質或 Niagara 也能做出接近原型的外觀。
- 規則層可以脫離引擎在雲端用 g++ 驗證（符合第六節「成功率優先」的策略第 1 點）。

**沒有證明、必須誠實列出的**
- **這不是 UE5**：沒有 UMG／Slate、沒有輸入事件、沒有焦點、沒有 `OnPaint` 的實際效能；移植到 Slate 的繪製呼叫（`FSlateDrawElement`）還是要重寫繪製層。
- **沒有文字**：不引入字型，中文標籤用灰條代替，只有數字用點陣字；實機一定需要字型。
- **不是互動程式**：只輸出一張靜態圖；拖曳、磁吸、懸空搬移等互動邏輯沒有移植到這支檔案。
- **光暈與柔邊是近似**：以距離衰減做，和 CSS 的模糊陰影不完全相同。
- 每幀重繪的效能沒有量測（這支程式一次性輸出）。

**用途**：作為規則層（`SkillCreatorCore`）與圖示繪製器的**移植起點**，以及 UE5 版畫面的「黃金參考圖」。

## 八、互動版 C++ 原型（2026-12-23，使用者要求「互動全部移植、字型也引入，之後直接改 C++ 原型」）

位置：`docs/網頁原型/cpp原型/skill_editor_proto.cpp`（單一檔案，約 4600 行，已取代第七節的靜態版；舊的靜態 PNG 被新截圖覆蓋）。`skill_editor_proto.exe` 是用 mingw-w64 在雲端交叉編譯的 Windows 視窗版（`-mwindows -static`，只用 Win32 的 gdi32／user32）。截圖：`skill_editor_proto.png`（初始）與 `shot_*.png`。

**移植了什麼**
- 資料：18 個 MP、動作／流程／52 個修飾（含選項與 AP／等級）、14 種運算與兩組運算清單、8 種圖騰、202 個圖示路徑，由網頁原型的 `DATA` 用腳本抽成 C++ 表格，貼在檔案中段。
- 規則：型別推導、自動轉型、型別警告、連線規則、磁吸、排版、能力點計算、undo／redo、五個技能組、JSON 匯出。
- 互動（全部走滑鼠／鍵盤事件）：畫布平移縮放；從左側拖圖騰成節點（磁吸預覽）；拖整串節點；拖到垃圾桶刪除；接孔連線與斷線；拖動作到縫隙（插入線）；拖修飾到動作旁的空格；拖運算刻印進插槽取代原值；刻印搬移、刪除、放到空白處懸空；數字與名稱輸入（第一個字會取代舊值）；圖示選單、MP 選單；分頁圓鈕與展開收合動畫；左側面板收合；黑底金字提示；警告訊息。
- 字型：從系統內的文泉驛正黑（WenQuanYi Zen Hei）用 fonttools 切出「本程式用到的 819 個字」，約 217 KB，base64 內嵌；自己寫的 TrueType 解析與點陣化。Windows 上若找得到系統字型（微軟正黑體等）會優先補字。**授權請在正式出貨前自行確認**（我記得是 Apache-2.0 或 GPLv2＋字型例外，沒有查證）。

**驗證了什麼（都在雲端）**
- g++ 與 clang++ 編譯，0 錯誤；19 項規則／排版自我檢查全過。
- `--headless` 用腳本事件驅動，走與真實滑鼠相同的路徑，共 20 項互動斷言全過（動作插入、修飾落在 (1,1) 格、數字改 7、運算取代原值、圖騰建立新節點、懸空與垃圾桶、undo／redo、面板收合、匯出），並輸出 18 張截圖，我逐張看過。
- g++ 與 clang++ 輸出的 18 張截圖中，17 張逐位元組相同，只有最後一張（`18_最後`）有差異（疑為動畫時間點的浮點差，沒有深究）。
- mingw-w64 能編譯並連結出 .exe。

**沒有驗證、必須誠實列出的**
- **沒有在真的 Windows 上執行過**：視窗層（WM_PAINT／計時器／滑鼠／滾輪／鍵盤）只通過編譯。輸入法的中文輸入走 WM_CHAR，沒有處理 IME 組字視窗。
- **每幀效能沒有在目標機器量過**：headless 全程約 14 秒（含 18 張 PNG 輸出與大量動畫迴圈），純軟體繪製；若實機卡頓，下一步是做節點快取。
- 這仍不是 UE5：移植到 Slate／UMG 時繪製層要重寫，規則層與資料表可直接沿用。
- 光暈與模糊是近似；JSON 匯出是原型格式，不是遊戲存檔格式。

**怎麼改**：資料表在檔案中段（`ACTS()` `MODS()` `CALCS()` 等）；規則在 `typeOf`／`accepts`／`typeProblems`；互動在 `onMouseDown／Move／Up`、`finishEng`；測試情境在 `runHeadless`。改完用 `--selftest` 與 `--headless 資料夾` 檢查。

## 九、放哪裡、怎麼編、怎麼移植（2026-12-24 討論，**建議，尚未定案**）

> 本節是使用者提出目標後，我（Claude）的評估與建議；第 4 項的決定已由使用者於 2026-12-24 做出，其餘仍是建議。所有 UE5 指令都**沒有在使用者環境驗證過**。

**使用者的目標**：(1) 打包後的遊戲裡玩家能操作面板；(2) 面板能獨立出來，讓多個遊戲方便從本 repo 移植；(3) 測試太頻繁會拖慢效率與熱忱，希望縮短每輪等待。

**1. 放哪個分支（建議，待決定）**
- 使用者原本的想法：面板在分支開發，別的遊戲再移植過去。
- 評估：直接在 `main` 建、但**所有面板程式碼只放在獨立外掛資料夾**，對本體的改動只有一處入口；面板未完成時入口不接、外掛不啟用，不會拖壞 main。這樣不用在 Windows 來回切分支（切換會觸發大量重編，與目標 (3) 衝突）。
- 開分支的好處是 main 穩定、歷史乾淨；壞處是分支與主線隔越久越難合併、面板合回 main 時衝突一次爆出。
- 改建議開分支的條件：預期要大改技能核心的介面；或想讓別的遊戲長期追著面板這條線更新。
- （只有選「開分支」時才需要另外決定：面板最後要不要合回 `main`；若不合回，技能核心改介面時分支要自己跟上。選「直接在 `main` 建」就沒有這個問題。）
- 專案現有決定（`plan-skill-module-split.md` S7）：**不另開 repo**，其他遊戲複製 `Plugins/AbilitySystem` 資料夾或用 sparse checkout。面板可沿用同一做法。
- 目前 GitHub 分支：`main`（遊戲本體）、`claude/skill-module-split-plan`（原型與文件，網頁與 C++ 原型都在這）、`sandbox`（內容未查看）。UE5 面板尚未開始寫，沒有專屬分支。

**2. 外掛結構（建議，沿用 `plan-skill-ui-split.md` 第四節）**
```
Plugins/SkillEditorUI/
  SkillEditorUI.uplugin          Type 為 Runtime（打包後存在）；只依賴 AbilitySystem
  Source/SkillEditorUI/
    SkillEditorUI.Build.cs       只依賴 Core, CoreUObject, Engine, Slate, SlateCore, UMG, AbilitySystem
    Public/                      對外只有一組小介面：開啟（初始技能整構）、關閉、儲存事件
    Private/Model/               型別規則、排版、磁吸、AP 計算（純邏輯，來自第八節 C++ 原型）
    Private/Widgets/             節點、連線、面板、選單（NativeOnInitialized 建立 WidgetTree）
    Private/Tests/               Automation 測試（規則層與排版，不依賴畫面）
```
- 不得依賴 `UnrealEd`／`GraphEditor`／`SkillCreatorCore`／`SkillCreatorRuntime`；遊戲專屬內容（元素文字、MP 清單、樣式）用註冊或回呼提供。
- 面板邏輯分兩層：**Model（純邏輯，可用單元測試與命令列驗證）**與 **Widgets（畫面）**；第八節 C++ 原型的規則層可直接當 Model 的起點。
- 擴充 `check_ability_system_standalone.py`：同樣檢查 `SkillEditorUI`（依賴白名單、`#include` 不指向外掛之外、無專案專屬名稱）。

**3. 縮短每輪 build 與測試（待在 Windows 驗證）**
- 面板是獨立模組後，改它只會重編它與依賴它的模組。
- 只編某個模組：UBT 的 `-Module=` 類參數（細節用 `Build.bat -help` 確認）。
- 單獨驗證外掛可搬走：`RunUAT BuildPlugin -Plugin=<.uplugin 路徑> -Package=<輸出資料夾>`（不需整個遊戲專案；非日常開發用）。
- 只跑面板測試：`run-all-tests.ps1 -Filter "SkillEditorUI"`（測試前綴要與實際 `IMPLEMENT_SIMPLE_AUTOMATION_TEST` 名稱一致）。
- 限制：外掛依賴 `AbilitySystem`，它要先編過；改 `.h`（UCLASS／UPROPERTY／UENUM）仍須關 Editor＋完整 Rebuild（範圍僅限該模組）；只編譯不等於能看到畫面，仍要啟動遊戲確認。

**4. 使用者決定（2026-12-24）**
- **直接在 `main` 建**，不開分支；面板程式碼只放在獨立外掛資料夾。
- **外掛名稱 `SkillEditorUI`，版本 2.0**：資料夾與模組名稱為 `SkillEditorUI`（UE5 的外掛／模組名不能含空格與點），「2.0」寫在 `SkillEditorUI.uplugin` 的 `VersionName`，與 `AbilitySystem` 的做法一致（我對「2.0」的解讀，若使用者另有意思請更正）。
- **舊 `SkillCreatorUI`（Editor 專用 Slate）先留著**，不淘汰、不改動；日後再決定（`plan-skill-ui-split.md` 待決定 1 維持未決）。
- 仍待決定：`SpellDescriptionGenerator` 歸屬（`plan-skill-ui-split.md`）。

## 十、動畫特效：C++ 原型已移植的、留給 UE5 的、以及「不用在 Editor 手動做資產」的做法（2026-12-24）

**C++ 原型已移植（位移／縮放／旋轉／透明度／裁切類，`a5b_fx` 段，24 項規則檢查，含 5 項動畫檢查）**

| 效果 | 網頁原型來源 | 規格（C++ 已實作，UE5 可直接抄數字） |
|---|---|---|
| 圖騰出場（各類型不同） | `.spawn-*`、`@keyframes spIf…spRise`（template.html 202～210 行） | 時長 0.85s，每段套 `cubic-bezier(.2,.9,.3,1.15)`。如果：左右由中線展開＋淡入（55% 達全透明度）；重複：旋轉 -200°→10°→0、縮放 .15→1.05→1；分流：以下緣為軸，旋轉 -45°＋縱向 .25→正常；執行：從上方 70px 落下、過衝 8px，68% 處橘色光暈尖峰；選擇：縮放 0→1.14→1；使用條件：由上往下展開＋位移 -14px；能量／定義：上移 34px＋縮放 .92→1 |
| 出場擴散環 | `spawnRing`、`@keyframes ringx` | 節點下緣兩圈橢圓（260×52），縮放 .2→1.35、透明 1→0，0.9s ease-out，第二圈延遲 160ms |
| 連上後畫布震動 | `#wrap.quake`、`@keyframes quake` | 0.42s 線性，偏移 (0,0)→(-2.5,1.5)→(2.5,-1.5)→(-1.8,-1)→(1.8,1.2)→(-.8,.5)→(0,0)，位於 15/30/45/60/80% |
| 換 MP 徽記旋轉 | `.emb.spin`、`@keyframes embspin` | 1.1s，旋轉 0→360°(45%)→720°、縮放 1→1.35→1，`cubic-bezier(.3,.9,.3,1)` |
| 沒選 MP 的心跳與擴散白環 | `.need-mp`、`@keyframes heart／ripple` | 心跳 1.5s 循環：縮放 1→1.16(14%)→1(28%)→1.1(42%)→1(56%)；白環 2.4s 循環，半徑 ×1→×2.5、透明 .9→0，兩圈相隔 1.2s |
| 連線端點轉動弧 | `svg#rings .orb` | 半徑 11，線寬 2.6，虛線 16/53，2.2s 轉一圈；外圈 ×1.35、透明 .35 |

**C++ 原型刻意沒移植（要用 GPU 效果或粒子，手刻軟體版沒有參考價值）**
- 背景飄散火星（240 顆粒子，含拖尾、搖擺、淡入淡出）：規格見 template.html 1174～1200 行（速度 vx 8~68、vy -14~-106，壽命 4~16s）。
- 連接火花與碎石（`sparkAt`／`connectFx`）、MP 色光暈與爆發（`.gl`、`mburst`）、旋轉的錐形漸層光環（`.halo`，3.6s 一圈）、右側白霧模糊、節點呼吸光暈（`glow` 4.5s）。

**不需要使用者在 Editor 手動做資產的做法（建議，未在 UE5 驗證）**
1. **執行時由 C++ 產生貼圖**：用 `UTexture2D::CreateTransient` 在執行時填像素（柔光圈、環、火花條、光點、錐形漸層環），不存 `.uasset`，打包後可用。像素產生函式用本原型已有的 SDF 繪圖（光暈、圓環），**與引擎無關，可在雲端用 g++ 輸出 PNG 驗證**。旋轉光環不需要 shader：把環貼圖旋轉繪製即可。
2. **自訂控件的 `OnPaint` 畫粒子**：背景火星、火花、碎石是大量小貼圖，用 `FSlateDrawElement` 直接畫；加亮感可嘗試預乘 Alpha 混合（需實機確認 Slate 的效果）。白霧模糊用內建 `UBackgroundBlur`。
3. **需要真材質時，用 Editor 內的 Python 腳本一鍵產生**：沿用專案現有做法（`generate_placeholders.py`、`import_assets.py`），例如 `generate_vfx_assets.py` 以 UE Python API 程式化建立材質，使用者只需執行一次。Niagara 用腳本建立不完整，所以粒子走第 2 點。
- 限制：效果上限低於 Niagara（沒有 GPU 粒子規模與泛光）；每幀繪製兩百多個元素的效能、預乘 Alpha 加亮的實際外觀，都要在使用者機器確認。

## 十一、特效路線決策與「讓 AI 操作 UE5」（2026-12-24）

- 使用者指出：若 AI 能操作 Niagara，Slate、貼圖等特效也可以用 Niagara 做；成立的前提是有工具能穩定建立／編輯 Niagara 資產。**特效路線暫不定案**：先試 `docs/plan-ai-ue-operation.md` 第三節的各種做法（官方 Unreal MCP、社群 MCP、Editor Python、無畫面命令列、Remote Control API、專案 Editor 模組、範本＋執行時調參數、貼上節點文字、電腦操作、連接使用者電腦），再依結果決定。
- 補正：第十節只列了「程式手刻、材質、Niagara」且偏向避開 Niagara；實際上 2D 介面特效的主力還有 **UI 材質**（網域 User Interface，旋轉光環、柔光、擴散環一個材質即可）與 UMG 控件動畫。Niagara 進介面需社群外掛 Niagara UI Renderer（<https://forums.unrealengine.com/t/michal-smolen-niagara-ui-renderer/2541829>），僅 CPU 粒子，且有論壇回報在 C++ 建立該控件時當機（推測與模組載入時機有關，未確認解法）。
- 所有「AI 操作 UE5」的工具與版本資訊都**未在本專案驗證**。

## 十二、規則層外掛 `SkillEditorUI` 2.0 與 C++ 原型補完（2026-12-24）

**1. 外掛骨架與規則層（新增 `Plugins/SkillEditorUI/`，見該資料夾的 README.md）**
- 內容：Runtime 類型外掛，只依賴 `AbilitySystem`；`Private/Model/` 是**不含任何 UE 標頭的純 C++ 規則層**：運算式型別推導、節點圖資料模型、連線規則、能力點、修飾格子、自動排版、磁吸。由 C++ 原型整理而來（改成 UE 命名風格、補 `ISkEdCatalog` 讓能力點資料由 AbilitySystem 提供）。
- 驗證（雲端，**不需要 UE5**）：`sh Plugins/SkillEditorUI/Tests/run_model_tests.sh`，用 `-Wall -Wextra -Wshadow -Wconversion -Werror -fno-rtti -fno-exceptions` 編譯，**49 項測試全過**；另做了突變測試（故意弄壞規則確認測試會失敗：4 個突變中 3 個被抓到；「水平間距常數」那個沒被抓到，因為測試是拿常數本身當期望值，只驗證一致性而非數值）。
- 同一份測試有 UE5 Automation 入口（`SkillEditorUI.Model.AllRules`），**尚未在 UE5 執行**。
- **尚未在 UE5 編譯**：外掛 `EnabledByDefault: false`，也沒有加進 `.uproject`，不影響現有遊戲編譯。要測時依 README 的三步驟啟用。
- `check_ability_system_standalone.py` 已擴充，同時檢查 `AbilitySystem` 與 `SkillEditorUI` 可單獨複製（SkillEditorUI 不得依賴 UnrealEd／GraphEditor 等 Editor 模組；用故意加入 UnrealEd 驗證過會報錯）。
- 尚未做：轉接層（`ISkEdCatalog` 實作、與 `FSpellGraph` 存檔格式互轉）、所有畫面。
- 已知風險：規則層用 `std::` 容器與 `shared_ptr`（為了能在雲端驗證），UE5 編譯時若與引擎巨集衝突要在這層調整。

**2. C++ 原型補完**
- 骰子鈕：改為對照網頁原型的名字產生器（NAME_A／B／C 三段組合），點開選單抽 5 個名字，可再抽一次，點選單外取消。
- 設定鈕：「顯示格線」與「玩家等級」（選單挑 1／10／20／30／50／100；網頁原型是對話框＋數字欄）；等級不足的動作與修飾刻印在清單上變暗、點擊提示需要的等級、不能拖出。
- 清掉未使用的函式，g++／clang++ 0 警告；headless 33 項互動斷言、24 項規則與動畫檢查全過。

**3. 宿主專案 `Hosts/SkillPanelHost/`（只編技能面板，避開舊世界端的編譯錯誤；2026-12-24 使用者要求）**
- 一個只啟用 StructUtils／AbilitySystem／SkillEditorUI 的最小 UE 專案；外掛程式碼不複製，`Plugins/` 底下是資料夾連結（Junction）指向 repo 的 `Plugins/`，連結被 `.gitignore` 排除。
- 腳本 `Hosts\SkillPanelHost\build-panel-only.ps1`：建立連結 → 編譯 `SkillPanelHostEditor` →（加 `-Test`）無畫面跑 `SkillEditorUI` 的 Automation 測試。
- **從未編譯或執行過**（雲端撰寫）；`Target.cs` 用 `BuildSettingsVersion.Latest`；若 5.9 找不到 StructUtils 要拿掉（README 有說明）。同時是「別的遊戲能不能單獨拿走這兩個外掛」的最小實測。

**4. 其他**
- UE 5.7→5.9 的升級風險清單：`docs/plan-ue59-upgrade-risks.md`（純靜態推測，未編譯）。
- 以 Python 建立 UI 材質（柔光圈、圓環）的腳本草稿：`generate_vfx_assets.py`（**從未執行過**，函式名稱未核對）。

## 十三、規則層補完、轉接層與「在遊戲裡開面板」（2026-12-24）

**使用者的目標**：UE5 安裝好、編譯好之後，**能直接在遊戲裡開面板**。

**已完成（雲端）**
- 規則層補完（`Private/Model/`，純 C++，**111 項測試在雲端全過**，同樣用 `-Werror -Wshadow -Wconversion -fno-rtti -fno-exceptions`）：編輯操作（`SkEdOps`）、復原重做（`SkEdHistory`）、整張圖檢查／摘要／所需等級（`SkEdValidate`）、樣式表（`SkEdStyle`）。測試抓到一個真的錯誤（把動作搬到最後時，目的位置換算錯了，結果沒動），已修正。
- 視角與命中（2026-12-24，`Private/Model/SkEdView.h/.cpp`＋`SkEdViewTests.cpp`，純 C++，146 項測試全過）：平移／以游標為中心的滾輪縮放（每格 0.12、範圍 0.2～3）／重置視角、世界⇄畫布座標、連線折線幾何（主流程／門檻／細節三種，對照 C++ 原型 `linkPts`）、點到折線距離、點擊連線與點擊節點（重疊取最上層）。Slate 畫布層只需要把滑鼠與滾輪事件丟進來、把折線畫出來。
- 對照表：`docs/skill-editor-model-mapping.md`（編輯器模型 ⇄ `FSpellGraph`／`FNodeContent`，依實際讀過的原始碼寫成；列出引擎沒有的功能）。
- 轉接層（`Private/Adapter/`，**從未編譯**）：目錄（讀刻印庫、圖騰庫、MP 登錄表）、運算式與整張圖雙向轉換。引擎不支援的運算式與流程刻印會回報錯誤並拒絕轉換。

**還沒有的（所以現在還不能開面板）**：所有畫面。以下是建議的第一個切片：

1. **一個自繪的畫布控件** `SSkEdCanvas`（Slate，`OnPaint` 畫節點方框、連線、文字；從 `SkEd::Graph` 讀資料，用 `SkEd::RelayoutGraph` 排版，量測函式用 Slate 的字型量測）。第一步只做：畫出範例圖、平移縮放、點選節點。不依賴任何 `.uasset`。
2. **一個包裝它的 UUserWidget** `USkEdPanelWidget`（`NativeOnInitialized()` 建立內容，符合專案規則）。
3. **開啟方式：主控台指令 `SkillEditor.Open`／`SkillEditor.Close`**（外掛內用 `FAutoConsoleCommand` 註冊；指令內 `CreateWidget<USkEdPanelWidget>` 並 `AddToViewport`）。好處：不需要改遊戲本體任何程式、不需要 `.uasset`、不需要綁按鍵，只要把外掛啟用，進遊戲按 `~` 輸入指令即可。限制：打包的 Shipping 版沒有主控台；使用者用 Development 打包，可用。
4. 之後才加：左側清單、拖曳、磁吸、刻印、右側面板、特效。

**所以達成目標的最短路徑**：升級 5.9 → 用宿主專案（`Hosts/SkillPanelHost/`）編譯外掛 → 做第 1～3 項（約一個切片）→ 進遊戲輸入 `SkillEditor.Open`。這個切片我可以寫，但同樣只能在使用者的機器編譯驗證。

### 畫面層（2026-12-24，兩刀，未編譯、沒看過畫面）
- **類別與檔案**：`Public/SkEdSlateHostWidget.h`（`USkEdSlateHostWidget : UWidget`，把 Slate 面板放進 WidgetTree）、`Public/SkEdPanelWidget.h`（`USkEdPanelWidget : UUserWidget`，`NativeOnInitialized()` 建 WidgetTree；`Open(World)`／`Close()`；Esc 關閉）、`Private/UI/SkEdDocument.h`（文件：圖＋復原歷史＋目錄＋選取＋提示，`Commit()`／`Touch()`／`Undo()`／`Redo()`）、`Private/UI/SSkEdCanvas.*`（`SLeafWidget`）、`Private/UI/SSkEdPanel.*`（`SCompoundWidget`）、`Private/UI/SkEdConsole.cpp`（`SkillEditor.Open`／`SkillEditor.Close`）。
- **畫布**：畫背景、連線（`MakeLines`，三種顏色）、節點（圓角框＋標題＋本體文字三行＋細節埠圓孔與名稱）、磁吸預覽框；左鍵拖空白處平移、滾輪以游標為中心縮放、點選節點、拖節點（第一次真的移動時從上游拆下來，連同下游整串移動；放開時靠近可連接的埠就接上並重新排版，同原型磁吸）。位置、縮放、命中、磁吸都在規則層（`SkEdView`、`SkEdLayout`）。
- **整體版面**：頂列（關閉、復原、重做、形態、能力點與需要等級）、左側（新增八種圖騰、整理排版、重置視角）、中間畫布、右側**檢查器**：所選節點的參數（能量：入口與 MP 類型；定義：名稱；如果：觸發方式；重複：模式與次數；分流／選擇：支數與方式）、條件運算式編輯樹（`SkEdExprEdit`：每個槽的選單、欄位、子槽、清除）、執行節點的動作清單（選項、修飾、動作自己的參數與運算式欄位）、能量圖騰的全域修飾、檢查結果與摘要。
- **與網頁原型的差異**：原型是直接在節點本體上編輯；這裡先做成右側檢查器（選中節點才出現欄位），功能齊但手感不同，之後再把編輯搬進節點。
- **還沒有**：節點本體內的刻印格與拖放（動作／修飾的二維格子、縫隙插入、垃圾桶、懸空刻印）、玩家等級鎖定、存讀檔（引擎轉換層已寫，畫面沒接）、側檔（節點座標）讀寫、特效與動畫（出場、光效、閃電連線）、圖示（目前全是文字）、顯示 MP 消耗、`Doc` 與外部（遊戲）的接口（載入現有技能、儲存回遊戲）、鍵盤快捷鍵。
- **編譯時要留意的 API 版本差異**（5.9 可能與我記憶不同）：`ToPaintGeometry(Size, FSlateLayoutTransform)`、`MakeLines` 的點陣列型別（`TArray<FVector2f>`）、`FSlateRoundedBoxBrush` 的建構子與繪製、`ComputeDesiredSize` 的回傳型別、`SComboButton`／`FMenuBuilder` 的用法、`RegisterActiveTimer` 簽名。
- **已知風險**：檢查器的小元件會持有指向圖內資料的指標，所以每次改動後在下一個畫面更新重建整個檢查器（`MarkInspectorDirty`），同一個畫面更新內連點兩下可能打到過期指標；實際是否發生要看實機。

### 畫面層第三刀（2026-12-24，未編譯、沒看過畫面）
依 `docs/ui-面板與原型差異清單.md` 補了 63 項中的大部分（清單最右欄有每一項的狀態）：
- **遊戲端介面** `Public/SkEdHostApi.h`：`FSkEdHost::Options()`（玩家等級、MP 種類上限）、`OnSave()`（儲存回呼，收到引擎格式的圖與內容、名稱、版面檔文字）、`OnClosed()`；`USkEdPanelWidget::OpenWith(World, 圖, 內容, 名稱, 版面檔)` 載入既有技能。
- **頂列**：返回（未儲存確認）、名稱輸入、抽名、形態（含 MP 倍率）、復原／重做與 `Ctrl+Z／Y`、狀態與麵包屑、設定（格線）、儲存、能力點與最高解鎖等級；`Esc`＝返回。
- **左側**：圖騰／刻印分頁，刻印分行動／流程／修飾，可點擊或拖放；等級不足鎖住；收合、重置視角、整理排版。
- **畫布**：從接孔拖線連接、點已連接接孔斷線、拖節點到垃圾桶刪除（長按清空）、懸空刻印、格線、背景火星、節點光暈（會執行／沒接上不同色）、出場動畫與擴散環、連線流動光點與端點轉動弧、連上後畫布震動、主流程接點、縮放百分比。
- **右側檢查器**：MP 消耗（基礎 MP 與分攤）、執行節點最前面的修飾（灰字）、動作的 pt、`flow_call` 定義下拉、邊緣觸發在非被動形態時灰掉。
- **通用**：對話框疊層、彈出訊息。
- **規則層新增**（雲端 182 項測試）：`MpList`、`DefineNames`、`SuggestNames`、`HitTestPort`／`PortAnchor`、`SkEdAnim`（曲線、出場姿態、擴散環、震動、旋轉、火星、流動光點）。
- **仍沒有**：見差異清單最右欄「✖」。
