# 讓 AI 直接操作 UE5（建立資產、特效、跑測試）的做法清單

*建立：2026-12-24 ｜ 狀態：**全部是「待逐一嘗試」的清單，沒有任何一項在本專案驗證過** ｜ 依據：2026-12-24 的對話與網路搜尋（連結見每項）｜ 上層：`docs/plan-skill-editor-ue5-ui.md` 第十、十一節

## 一、為什麼要有這份文件

使用者的原則（CLAUDE.md「最小化手動 Editor 操作」）：能不讓使用者在 Editor 裡手動做的，就不要讓他做。目前雲端的 Claude **沒有 UE5**，只能寫程式碼，材質、Niagara、貼圖等 `.uasset` 以及「進遊戲看結果」都要靠使用者。
若能讓 AI 直接操作 UE5 編輯器，這三件事會一起改善：建立特效資產、驗證畫面、縮短每輪測試。使用者要求**每一種可能的做法都列出來，由使用者一個個嘗試**。

> 重要的誠實聲明：下面的工具與版本資訊來自網路搜尋結果的摘要，我**沒有打開原始頁面逐項核對**，也沒有任何一項在 UE 5.7 實測。版本支援、功能覆蓋（尤其 Niagara）都要試了才知道。

## 二、決策紀錄（2026-12-24，使用者與 Claude 的討論）

1. **特效路線評估更正**：先前 Claude 只強調「程式手刻、材質、Niagara」且偏向避開 Niagara（因為不想要使用者手動做資產）。使用者指出：**若 AI 能操作 Niagara，Slate、貼圖等特效也都可以改用 Niagara 做**。此判斷成立，前提是第三節某一項工具確實能穩定建立／編輯 Niagara 資產。因此：**特效路線暫不定案**，先試第三節，依結果決定走「Niagara」或「程式生成貼圖＋UI 材質＋控件動畫」（見 `plan-skill-editor-ue5-ui.md` 第十節）。
2. **2D 介面特效的另一條主力是 UI 材質**（材質網域設為 User Interface）：旋轉光環、柔光、擴散環、呼吸光暈用一個材質就能做，不一定要粒子系統。Claude 先前低估了它。
3. 位移／縮放／旋轉／透明度類動畫，**一律在 C++ 做**（控件動畫或程式 tween），已在 C++ 原型驗證規格。
4. 網頁原型是規格，C++ 原型是規則與互動的對照；UE5 面板放獨立外掛 `SkillEditorUI`（2.0），直接在 `main` 建（見 `plan-skill-editor-ue5-ui.md` 第九節）。

## 三、做法清單（建議嘗試順序由上而下；每項都寫了：是什麼／能做什麼／風險與未知）

### A. Epic 官方 Unreal MCP（編輯器內建）— **最優先試**
- 是什麼：Epic 文件「Unreal MCP in Unreal Editor」說明編輯器行程內嵌一個 MCP 伺服器，任何支援 MCP 的 AI 代理可透過本機 HTTP 控制編輯器；另有「Unreal Assistant」面板可在編輯器內執行 Claude Code、Codex、Cursor 等代理。文件：<https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor>
- 未知：**是否隨 UE 5.7 提供**。搜尋結果互相矛盾：社群論壇說 Epic 在 5.8 隨附，並有人提供 5.7 的非官方回植（<https://forums.unrealengine.com/t/unreal-mcp-for-ue-5-7/2885444>）。官方文件頁面沒有看到明確版本。**請先在 5.7 的 Plugins 視窗搜尋「MCP」確認。**
- 風險：若只有 5.8 才有，需要升級引擎（本專案 `EngineAssociation` 為 5.7，升級要評估）。

### B. 社群 MCP 伺服器（適用 5.7 的優先）
| 名稱 | 連結 | 自稱能力 | 備註 |
|---|---|---|---|
| ChiR24 unreal_mcp | <https://hub.docker.com/mcp/server/unreal-engine-mcp-server> | 透過 Remote Control API，35 個工具；資產類型含藍圖、材質、Niagara | MIT 授權（依其頁面） |
| UnrealMCP（PyPI） | <https://pypi.org/project/unrealmcp/> | 280 個指令、13 類，含材質、藍圖、Niagara；C++ 外掛＋本機 TCP | |
| MCP Automation Bridge（Fab） | <https://forums.unrealengine.com/t/chirag-panwar-mcp-automation-bridge/2727105> | 資產、場景、藍圖、材質、Niagara | 需啟用 Editor Scripting Utilities、Niagara、PythonScriptPlugin |
| Flopperam unreal-engine-mcp | <https://docsearch.algolia.com/mcp/docs/repo/flopperam/unreal-engine-mcp> | 50+ 工具，含藍圖、材質、VFX | |
| Jutsu Unreal MCP | <https://forums.unrealengine.com/t/david-blum-jutsu-unreal-mcp/2742773> | 標示支援 5.5～5.9；免費 Lite 版只建藍圖與關卡 Actor | |
| 5.7 專用 MCP | <https://forums.unrealengine.com/t/unreal-mcp-for-ue-5-7/2885444> | 連接 Claude Code、Cursor 等 | 非官方 |
- 使用者表示專案曾在自己電腦嘗試連 unreal MCP，結果不明；**repo 內沒有任何 MCP 紀錄**。下次嘗試請記錄：用了哪個、版本、卡在哪裡，補進本表。
- 通用風險：社群專案維護狀況不一；工具名稱與功能要實測；Niagara 的覆蓋程度尤其不確定。

### C. 編輯器內 Python 腳本（專案已有先例，最穩）
- 是什麼：使用者在 Editor 的 Python Console 執行一行指令（`generate_placeholders.py`、`import_assets.py` 已是此模式）。UE 的 Python API 能建立與匯入資產；材質可用 `MaterialEditingLibrary` 程式化建立節點與連線（`create_material_expression`、`connect_material_property` 等，**函式名稱未逐一核對**）。
- Niagara：Python API 有 `unreal.NiagaraSystemFactoryNew`、`NiagaraEmitterFactoryNew`（<https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/NiagaraSystemFactoryNew>），工廠有「複製既有系統」屬性；**沒有查到完整可用的建立範例**。
- 風險：有論壇回報（MCP 工具情境）以引擎內建 MinimalLightweight 範本建立 Niagara 系統後，開啟時編輯器當機（<https://forums.unrealengine.com/t/editor-crash-opening-a-niagara-system-made-from-the-minimallightweight-template/2878069>）；單一回報，僅作警示。
- 作法：我（Claude）寫腳本，使用者執行一次；失敗訊息貼回來修。

### D. 無畫面命令列執行編輯器腳本（可串進 `run-all-tests.ps1`）
- 是什麼：用 `UnrealEditor-Cmd.exe` 無畫面執行 Python 或 commandlet，不用開編輯器視窗，可寫成腳本一鍵產生資產並跑測試。
- 用途：把 C（資產產生）與測試串成一個指令。
- 未知：指令列參數要在使用者環境確認（`run-all-tests.ps1` 的 Automation 參數也尚未驗證）。

### E. Remote Control API（引擎內建外掛，HTTP）
- 是什麼：Epic 的 Remote Control 外掛提供 HTTP／WebSocket 介面，可在編輯器開著時從外部呼叫函式、讀寫屬性、執行 Python。ChiR24 等 MCP 伺服器就是建在它上面。
- 用途：自己寫小工具從外部控制編輯器，不依賴第三方 MCP。
- 風險：功能面向偏「操作已存在的物件」，建立複雜資產需搭配 Python。

### F. 專案自有的 Editor 模組（C++，`SkillCreatorEditor`）
- 是什麼：專案已有 Editor 類型模組。可在其中用 C++ 的工廠類別（`UMaterialFactoryNew`、`UMaterialExpression*` 等）建立資產，掛成選單項目或 commandlet。
- 優點：版本由專案控制、不依賴第三方；缺點：寫起來比 Python 重，Niagara 的 C++ 編輯 API 較不穩定。

### G. 複製範本，只在執行時調參數（避開「建立」）
- 是什麼：不由 AI 建立 Niagara 資產，改用引擎內建或 Fab 上的特效範本（<https://www.fab.com/> 的 VFX 包，注意授權），C++ 在執行時用 `UNiagaraComponent::SetVariable*` 調顏色、數量、速度。
- 優點：幾乎不用建立資產；缺點：外觀受限於範本，授權要檢查。

### H. 貼上節點文字（半手動，一次貼上）
- 是什麼：UE 的材質、藍圖、（我印象中也包含）Niagara 圖表支援「複製節點成文字、再貼上」。AI 可產生這種節點文字，使用者在圖表裡貼一次。
- 未知：文字格式需要實例對照；Niagara 是否同樣支援**未驗證**。

### I. AI 直接操作使用者的電腦畫面（Computer Use）
- 是什麼：Claude 桌面應用的電腦操作功能，以截圖與點擊操作任何桌面程式，包含 UE 編輯器；不需要裝任何外掛。
- 風險：慢、脆弱、需要使用者在場並授權；適合「一次性、做不到其他方式」的情況。

### J. 把使用者的電腦連到雲端工作階段（Remote Control 資料夾）
- 是什麼：雲端 Claude 工作階段可請求連接使用者電腦上已分享的資料夾，之後在該電腦上執行命令（含 `UnrealEditor-Cmd`、`RunUAT`、Python、`run-all-tests.ps1`），等於**AI 自己 build、自己跑測試、自己讀 log**，大幅減少使用者來回貼訊息。
- 目前狀態：2026-12-24 查詢，**沒有任何可用的電腦資料夾**（清單為空）。要用的話：在 Claude 桌面應用的 Settings → Claude Code → Remote Control 分享專案資料夾，且電腦需在線。
- 風險：需要使用者逐次核准；電腦必須開著；與 A、B 可搭配（AI 在電腦上跑 MCP 客戶端）。

### K. Claude Code 的 Unreal 相關外掛
- 搜尋到官方外掛市集有「Unreal Engine Skills for Claude Code」：<https://claude.com/plugins/unreal-engine-skills-for-claude-code>（自稱透過 ToolsetRegistry 暴露數百個工具）。**內容與版本需求未核對**。

## 四、建議的嘗試順序

1. **先確認 A**（5.7 有沒有內建 Unreal MCP）：看 Plugins 視窗，成本最低。
2. 沒有 A：試 **B** 中標示支援 5.7 的一個（建議先試只讀操作，例如列出資產，再試建立材質）。
3. 同時試 **C**（Python 建材質）：不需任何第三方，專案已有先例，成功率最高；先做一個最簡單的「柔光圈 UI 材質」當實驗。
4. **J** 與其他並行：只要接通，AI 就能自己 build 與跑測試，對「測試太頻繁」最有幫助。
5. Niagara 能否由 AI 建立，等 A／B／C 的實驗結果再決定特效路線（第二節第 1 條）。

## 五、實驗紀錄表（使用者填；Claude 之後依此更新計畫）

| 日期 | 試了哪一項 | 環境（UE 版本） | 結果（成功／失敗／部分） | 卡在哪 |
|---|---|---|---|---|
| | | | | |

## 六、待決定

- **引擎升級（使用者 2026-12-24 決定：升到 5.9）**：使用者現用 5.7.x，不在意舊版本開啟資產。已把 `.uproject` 的 `EngineAssociation`、`CLAUDE.md` 的 RunUAT 路徑、`run-all-tests.ps1` 的預設 `EnginePath` 改為 5.9（**尚未在 5.9 編譯，文件與設定先改而已**）。
  - 建議做法：先複製專案資料夾試升級，看編譯錯誤；失敗可退回 5.8。
  - 最大風險：第三方外掛 `RealtimeMeshComponent`（原始碼版，放在本機 `Plugins/RealtimeMeshComponent-master/`，被 `.gitignore` 排除）。其 GitHub README 寫「Supported engine versions: UE 5.5 to 5.9」，但 Fab 頁面與其他搜尋結果寫 5.5～5.8，最新 release（v5.3.2）說明沒提 5.9，且有一則開放中的 issue #303「UE 5.8 網格在 base pass 不顯示（只在線框模式可見）」。若地形渲染壞了，先查此外掛。
  - 其他破壞性變更：只查到 Mover 外掛有專屬遷移指南，其餘 5.7→5.9 的 C++ API 變更沒有查到完整清單，要編譯才知道。
  - 升級後資產用 5.9 存檔，據說無法再用舊版開啟。
- 使用者要先試哪幾項。
