# 計畫：讓遊戲不再有「空模型」（2026-12-27 擬）

目標（使用者原話）：「讓整個遊戲不再有『空模型』的地方」。缺的 3D 資產先用 Blender 腳本生成的佔位頂上，匯入流程已確定可行，之後有好模型再換。

狀態：只做了盤點與玩家朝向的程式修改（未編譯、未實測），其餘都還沒動。

## 一、你的模型現在放在哪（2026-12-27 實查）

- 原始檔（FBX 等）：`C:\SkillCreatorUE5\asset\3d\`（在**根目錄**那份，`_main59` 的同名資料夾是空的，因為這些檔案沒進 git）
  - `action\`：Fast Run、Slow Run、Running、Punching（Mixamo 動作）
  - `characters\`：`Ch09_nonPBR.fbx`（玩家）與 `.fbm` 貼圖
  - `real_object\demon_sword\`：魔劍
  - `building&scenery\`：目前是空的
- 已匯入的引擎資產：`Content\Characters\Player\`（`SK_Player`、骨架、貼圖、`Anim\`）、`Content\Weapons\DemonSword\`、`Content\Items\SM_*`（41 個佔位）、`Content\Icons\ICO_*`（66 個）
- 物品圖示原始 PNG：`asset\icons\`；技能面板圖示 `asset\skill-editor-icons\png\`、底圖 `asset\skill-editor-ui-bases\`

## 二、要補的範圍（使用者指定）

1. **物品與實體物品**：每個 `EItemId` 都要有模型。盤點：58 個物品，41 個有 `SM_`，缺 17 個（熔爐、鐵砧、鐵桶、火把、燧石、黑曜石方塊、玻璃、木炭、銅錠…）；`WeaponWoodSword` 目前借用魔劍，要改成自己的模型。
2. **各結構、各生物群系內的元件**：結構本體是體素模板，不需要網格；要查的是結構與群系裡用到的「可放置物件」「掉落物」「植物／裝飾」有哪些沒有造型（盤點時列出）。
3. **NPC、敵人等所有生物**：目前 `FMobMeshRegistry` 沒有對應網格，全部要補，**依「部位表」**（`docs/設定-身體部位.md`：頭、軀幹、左右臂、左右腿；站／蹲各一張部位方盒表；白獸 61 種先用通用三段）。
4. **玩家**：保留現成模型與動作，不重做。只修方向：現在一直朝右，改成朝前並跟著視角轉。
5. **出生點浮空方塊**：要找出來源並處理。
6. **物品欄圖示（使用者新提）**：地形材質也要有圖示；建議用 Blender 把我們做的方塊模型直接渲染成圖示，與模型一致。

## 三、做法

- 全部用 Blender 5.1 無頭腳本產生（沿用 `generate_models.py`，已存在的檔案自動跳過），輸出 FBX，再用 `scripts\run-editor-python.ps1 import_assets.py` 匯入，不需要使用者手動操作。
- 生物：每種生物一個低多邊形造型，部位切分對應部位表，使用者之後換成正式模型時部位 Id 不變。
- 單色低面數、一眼看得出是什麼，不貼圖。
- 素材登記：`docs/plan-asset-registry.md` 規定新素材走登記表（`TSoftObjectPtr`），現行物品模型用慣例路徑 `/Game/Items/SM_{名稱}`。**待使用者決定**：這批佔位沿用慣例路徑，還是順便接進登記表。生物走既有的 `UMobMeshRegistry`（資料表）。

## 四、步驟與分工

1. 盤點（用腳本）：列出所有沒有模型的物品、生物、可放置物件、群系元件，結果寫進本檔第六節。
2. 物品與實體物品佔位（17 個＋木劍）。
3. 生物佔位（依部位表）。
4. 結構與群系元件佔位。
5. 材質圖示（Blender 渲染）。
6. 玩家朝向與出生點浮空方塊。
7. 匯入、編譯、打包、驗證（只有這步需要 Editor 與打包，必須一次一個，不能並行）。

可以並行的是 2、3、4、5 的「Blender 生成」階段（各自輸出到不同資料夾）；匯入與打包要排隊。

## 五、待使用者決定

- 佔位用慣例路徑還是接登記表。
- 生物造型要不要有顏色區分（我的預設：每種一個主色，不貼圖）。
- 結構／群系元件要補到什麼程度（盤點結果出來後再問）。

## 六、盤點結果（2026-12-27，結構／群系元件；腳本掃 `Source`、`Plugins` 的 `/Game/...` 路徑並比對 `Content/`）

**查證**（讀原始碼＋比對檔案是否存在）：

結構本體（`StructureRegistry`）是體素模板，無網格參照，不缺。群系／裝飾缺的是下列非體素東西：

1. **裝飾 5 件，Content 下完全沒有 `/Game/Decorations/`**（`DecorationRegistry.cpp:24–74`）：`SM_Rock_Small`（草地／乾土）、`SM_Mushroom_Red`（草地）、`SM_Cactus`（沙地）、`SM_Crystal_Blue`（石地）、`SM_Weed_Grass`（元素反應紮根用）。`UDecorationSubsystem.cpp:180` 載不到時靜默略過，所以現況是「群系裡根本沒有這些裝飾」，不會出現怪方塊。
2. **可放置物件 4 種共用同一個 Cube**：`AChestActor`、`AWorkbenchActor`、`AFurnaceActor`、`AAnvilActor` 都繼承 `APlacedFixtureActor`，網格是引擎 `BasicShapes/Cube` 縮成 1 格（`APlacedFixtureActor.cpp:22`），四種長得一樣。
3. **掉落碎片 `ADebrisActor`**：引擎 Sphere（`ADebrisActor.cpp:19`），可接受，是否要換成碎塊造型待決定。
4. **`AWeedEntity`**：用引擎 Plane 貼在地面（`AWeedEntity.cpp:18`），算有造型但很陽春，依賴 `SM_Weed_Grass` 的決定。
5. **生物 `ABeastCharacter`**（敵人）：整隻是 Cube 縮成 1 格＋依類型上色（`ABeastCharacter.cpp:40`）；`UMobMeshRegistry` 的資料表 `/Game/Data/DT_MobMeshRegistry` 不存在。屬生物 session 範圍，這裡只記錄。
6. 其餘 MISS 項目（`DA_GameAssetRegistry`、`DA_SkEdAssetRegistry`、`/Game/VFX/M_UI_*` 材質、`GE_%s`）不屬 3D 模型：UI 特效材質與資料表，各有程式端備援，列在此處供使用者知道，不在本任務補。

**可補的項目建議（待使用者決定補到什麼程度）**：
- 最低：裝飾 5 件（Blender 佔位 FBX，輸出 `asset/3d/generated_scenery/`）＋熔爐／鐵砧／木寶箱／工作臺 4 個可放置物各自造型（改程式讓它們用 `/Game/Placed/SM_*`，缺才退回 Cube）。
- 加碼：碎片造型、雜草。

**出生點浮空方塊（B）現況**：尚未證實。已排除：`AVoxelWorldActor` 的 `HighlightMesh`（預設隱藏，只在採掘時顯示）與兩處 `DrawDebugBox`（只在瞄準時畫，生命 0.05 秒）。**推測**嫌疑最大的是出生點附近生成的敵人 Cube（`ABeastCharacter`，格子 pawn，靠 `ApplyGravity` 落地）：若生成時下方區塊尚未載入，會停在空中。取得證據需要新的遊戲 log／截圖（目前 `Packaged` 內的 log 只到 12/25，沒有這個症狀）。

## 六之二、結構／群系元件補齊進度（2026-12-27，加碼版：含碎片與雜草）

- 已生成：`asset/3d/generated_scenery/SM_*.fbx` 共 10 個（`generate_scenery.py`；Blender 5.1 的 FBX 匯出不接受 `NORMALS_ONLY`，這支腳本改用 `FACE`，`generate_models.py` 因此會退回 OBJ，那是物品 session 的事）。
- 程式已寫（**未編譯**）：四個可放置物各自載入 `/Game/Placed/SM_Chest|Workbench|Furnace|Anvil`（載不到退回 Cube）；碎片載 `/Game/Placed/SM_Debris`；雜草載 `/Game/Decorations/SM_Weed_Grass`；裝飾 5 件走原本的路徑。
- 診斷：`ASkillCreatorCharacter::BeginPlay` 新增 `[FloatDiag]`（出生後 3／8／20 秒列周圍 40 格內所有帶網格元件，含類別、網格、座標、高度差）。
- **電腦端待辦（需整個專案一次一個行程）**：Build（改了 .h，關 Editor 一般 Build）→ `scripts\run-editor-python.ps1 import_scenery.py` → 打包 → 開遊戲後 `grep "\[FloatDiag\]" SkillCreatorUE5.log`，把結果貼回，我再判斷浮空方塊來源。
- 我沒有編譯或打包：這個工作樹沒有 Intermediate／Content，且偵測到另一個 `dotnet` 行程，不確定是否有人在編譯。

### 6.1 物品與實體物品＋材質圖示（2026-12-27 完成；生物、結構元件由別的 session 補在這裡）

實查：`EItemId` 共 103 個（plan 寫 58 是舊數字），`Content/Items/SM_*` 原有 41 個，**缺 62 個**（含借用魔劍的 `WeaponWoodSword`）；其中 61 個也沒有 `ICO_*`。

缺→補對照（全部由 `generate_models.py` 產 FBX、`import_items.py` 匯入 `/Game/Items/SM_{名稱}`，慣例路徑，未接登記表）：
- 礦（共用 `gen_ore`）：OreTinRaw、OreLeadRaw、OreSilverRaw、OreTungstenRaw、OrePlatinumRaw、OreDiamond、OreSulfur、OreMagnetite
- 錠（新 `gen_ingot`，階梯狀錠）：IngotCopper／Tin／Iron／Lead／Silver／Tungsten／Gold／Platinum
- 材料（新）：MaterialCharcoal（三塊炭）、MaterialGlass（薄片）、MaterialFlint（尖石片）、MaterialCrystal（三根水晶簇）、MaterialSpiderSilk（絲球）
- 工具／消耗品（新）：ToolFlintSteel（打火石）、ConsumableTorch（火把）、ToolIronBucket／WaterBucket／LavaBucket／MudBucket（`gen_bucket`，內容物顏色只在圖示，3D 無貼圖）
- 可放置（新）：PlaceableFurnace（熔爐）、PlaceableAnvil（鐵砧）
- 方塊（`gen_block`）：BlockObsidian／Brick／Sandstone／Permafrost／AncientStone／Gravel／Snow／RedClay／Moss／GlowFungus／Limestone
- 碎片（`gen_fragment`）：Tin、Lead、Silver、Tungsten、Platinum、Diamond、Sulfur、Magnetite、Obsidian、Brick、Sandstone、Permafrost、AncientStone、Gravel、Glass、Snow、RedClay、Moss、GlowFungus、Crystal、Limestone
- 木劍：WeaponWoodSword 新造型（短刃劍）；`ItemRegistry.cpp` 移除借用魔劍的 `MeshPath`（**未編譯**）

材質圖示（地形材質，`EMaterialType` 1～50，共 50 張）：
- 物品欄只認 `EItemId`（`UInventoryWidget::GetOrLoadIcon` → 登記表 `ItemIcons` → `/Game/Icons/ICO_{名稱}`），沒有材質圖示的查找點。因此材質圖示的 key 定為 **`/Game/Icons/ICO_Mat_{EMaterialType 名稱}`**（例 `ICO_Mat_Stone_Cobble`），**尚未有 C++ 讀取端**，要用時加 `GetMaterialIcon(EMaterialType)`。
- 由 `render_icons.py`（Blender 工作台引擎，64×64）把方塊模型渲染而成，顏色取自 `MaterialRegistry.cpp` 的 `GMatColors`；礦石＝灰方塊＋礦色小塊，氣體＝球，火把＝火把模型，半透明材質往白偏。
- 物品圖示 61 張（`ICO_{名稱}`）也是同一支腳本由造型渲染。

匯入結果（電腦端，`_main59` 專案）：`Content/Items` 41→103，`Content/Icons` 66→177（含 `ICO_Mat_*` 50）。已匯入的 41 個沒有被重匯（`generate_models.py` 偵測到 `SM_*.uasset` 就跳過）。

注意：`asset/3d/generated/` 另有 62 組 `.obj/.mtl`（第一次執行時 Blender 5.1 的 FBX 參數 `NORMALS_ONLY` 已改名，掉進 OBJ 備援；已修成 `FACE` 並補出 FBX）。匯入優先取 FBX，OBJ 是多餘殘留，待使用者同意後移至資源回收筒。

## 七、已做的小改動

- 玩家網格偏轉改為 -180 度（`ASkillCreatorCharacter.cpp` 建構函式）。推算：`ACharacter` 預設 -90 度，Ch09 原生朝 -X，所以現在朝右；要朝前總偏轉需 -180 度。**未編譯、未看畫面**；若方向反了，把 -180 改成 0。
