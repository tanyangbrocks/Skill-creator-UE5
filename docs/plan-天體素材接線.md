# 天體素材接線計畫（C3：天空繪製）

建立日期：2027-01-02　狀態：程式與匯入腳本已寫（2027-01-02），全部未編譯、未匯入、未實看；下一步是編譯與匯入（見 §六）

接續 `docs/plan-天體系統.md` 的 C3 階段。天體的資料與規則已經完成（`UCelestialSubsystem`），這份計畫只處理一件事：把 GPT 交付的天體素材畫到天上。

素材包：`asset/inbox/gpt/SkillCreator_Celestial_Full_v1/`（原檔 `SkillCreator_Celestial_Full_v1_Claude.zip`，2027-01-02 收到，199 個檔、130 MB）。包內的 `START_HERE.md`、`INTEGRATION.md`、`VALIDATION.md` 是 GPT 自己的說明，下面引用的尺寸與 alpha 數字都取自它們和 `QA.json`。

## 一、現況（2027-01-02 讀過原始碼）

- `UCelestialSubsystem` 每 0.5 秒取樣一次，提供每顆太陽的 `bUp`、`Elevation01`、`AzimuthDeg`，月亮的 `Phase01`、`PhaseIdx`、`Illum01`、`Color`、`bUp`，今晚主星座與兩側伴星座（`MainGod`、`CompanionPrev/Next`）、`NightProgress01`、`StarVisibility`，以及魔神夜、垂象夜、七曜連珠的旗標。另有月相、太陽數、主神變化的事件。
- `ASkyController` 只有太陽光、`USkyAtmosphereComponent`、`USkyLightComponent`，沒有畫太陽圓盤、月亮、星星或星座。
- 所以這次不需要改天體規則，要新增的是「讀取上面的狀態並畫出來」的部分。

## 二、素材清單與用法

全部 PNG 都是透明背景。太陽與星座 1024×1024，月相 512×512，月飾 1024×1024。

- **太陽 CEL-1（14 張）**：七顆各一張主圖 `CEL_SUN_sun_<元素>`，另有各自的 `_glow` 外光層。主圖已含原生光暈，預設只用主圖；`_glow` 是近似的外光層（alpha 上限 34～67），是否疊加要實際看亮度再定。
- **星座 CEL-2（39 張）**：13 個神明，各有三張。完整圖 `CEL_CON_<Id>`；投影層 `_projection`（藍色，alpha 上限 77，約 30%，已烘焙，程式不可再乘 0.30）；星點層 `_stars`（金色主星與連線）。完整圖與「投影＋星點」二選一，不能三張一起疊。
- **月亮 CEL-3（10 張）**：八個月相 `CEL_MOON_<相>`、共用外飾 `CEL_MOON_ornaments`、魔神夜用的暗色樣本 `CEL_MOON_dark_sample`。八個月相是同一張月面加受光遮罩做的，陰面是透明。月盤貼圖的可見直徑約 533 px（512 畫布的 90%），放在 1024 外飾中央時建議畫成約 592×592。新月關閉外飾，殘月可降低外飾強度。
- **概念全景 CEL-4（4 張）**：帶地景的合成示意圖，不是天空貼圖，不進執行期，只當排版參考。
- **不進執行期**：`sources/`（原圖與參考）、總覽圖、`build_cel.cjs`、各種 JSON（`star_coordinates.json` 與程式內建座標同源，不用讀）。

## 三、Id 命名與登記表（依 `plan-asset-registry.md`）

程式不寫路徑，用 Id 查表。實作時改為獨立的 `UCelestialTextureRegistry`（資產 `/Game/Data/DA_CelestialTextures`，欄位 `Textures`、`BillboardMaterial`），不動 `UGameAssetRegistry`：天體貼圖 63 張自成一類，單獨一份登記表可以新增檔案而不改既有標頭，也不影響別的 session 的編譯。Id 由素材檔名規律產生：

- 太陽：`Sun.<元素>`、`Sun.<元素>.Glow`，例如 `Sun.fire`、`Sun.fire.Glow`。對應關係：`sun_fire`、`sun_water`、`sun_wood`、`sun_metal`、`sun_earth`、`sun_wind`、`sun_thunder`，與 `CelestialModel.h` 裡太陽的 Id 一致，程式直接用 `FSunDef::Id` 去掉前綴查表。
- 星座：`Con.<神明Id>`、`Con.<神明Id>.Projection`、`Con.<神明Id>.Stars`，神明 Id 與 `FGodDef::Id` 相同（`god_selvrona`…、`demon_gulewiks`…）。
- 月亮：`Moon.<相>`、`Moon.Ornaments`、`Moon.DarkSample`，相名用 `PhaseIdx` 對應的 `new`、`waxing_crescent`、`first_quarter`、`waxing_gibbous`、`full`、`waning_gibbous`、`last_quarter`、`waning_crescent`。
- 匯入：`scripts/make_celestial_registry.py`（已寫、未跑），一次做完：建面片材質、匯入 63 張、建登記表。掃 `asset/inbox/gpt/SkillCreator_Celestial_Full_v1/CEL-1|2|3`，匯入 `/Game/Celestial/{Sun,Con,Moon}/`，填登記表。可重複執行。
- 貼圖設定（腳本內設定，不要求手動點）：sRGB 開、壓縮 `TC_Default`、Mip 開、`NeverStream` 視情況、地址模式 Clamp。透明邊緣的雙線性取樣要在 Editor 實測（包自己也標為待驗證）。
- `/Game/Celestial` 要加進 `DefaultGame.ini` 的 AlwaysCook（同 `/Game/Audio` 的做法）。

## 四、畫法

實作時改為世界子系統 `UCelestialSkySubsystem`（`UTickableWorldSubsystem`），自己生一個隱藏 Actor 放面片，不掛在 `ASkyController` 上，所以完全不動 `ASkyController`，也不動天體規則。

- **基本做法**：天球上用面向相機的面片（billboard）畫，半透明加亮材質，畫在大氣之後、雲之前。天體方向由方位角與仰角算出，距離取遠大於世界的固定半徑，所以不受玩家移動影響。
- **材質**：一個共用的天體材質 `M_Celestial_Billboard`，參數有貼圖、顏色、強度、不透明度。材質本體是 `.uasset`，需要在 Editor 建一次，也可用 `scripts` 的 Python 建（仿 `make_ui_materials.py`）。建立後參數在 C++ 用動態材質實例設定。
- **太陽**：天上每顆 `bUp` 為真的太陽一個面片，強度隨仰角與 `Daylight`。多顆太陽同時在天上時沿各自方位分開。七曜連珠那天七顆全開。
- **月亮**：一個月盤面片依 `PhaseIdx` 換貼圖；外飾另一個面片疊在上面；新月隱藏外飾，殘月降強度。月盤上色：平常用 `Moon.Color`，魔神夜改貼暗色樣本或乘魔神色。
- **星座**：主星座一組，伴星座兩組（較暗）。每組用「投影層＋星點層」。按 `NightProgress01` 從東向西橫越。魔神夜、垂象夜沒有伴星座。星點層另畫一層，才能獨立閃爍與調亮度。
- **可見度**：太陽看 `bUp` 與 `Daylight`，月亮看 `bUp`，星座與星點看 `StarVisibility`，晨昏淡入淡出。
- **事件**：訂閱 `OnMoonPhaseChanged`、`OnNightGodChanged`、`OnSunCountChanged`，狀態變化時才換貼圖；位置與透明度每幀只更新少量參數。
- **診斷 log**：前綴 `[CelestialSky]`，記每次換貼圖、目前顯示的天體數、每個天體的方位仰角、登記表查不到的 Id、材質是否建立成功。

## 五、待決定

1. **星座的顏色**：`INTEGRATION.md` 指出包內星座是藍色圖，直接乘上資料裡每位神明的紅、綠等 tint 會變暗。建議星座與投影不染色，神明顏色只用在月色與星點光暈；要不要染色請你決定。
2. **太陽外光層**：`_glow` 要不要疊，先用主圖試，看亮度。
3. **尺寸**：太陽、月亮、星座在天空中的角直徑沒有標準值，包自己說沒驗證。先用可調參數，在遊戲裡看著調。
4. **星點閃爍**：要不要做，做多強。
5. **素材進 git**：130 MB 的素材要不要 commit。之前的 GPT 包都有進。建議只 commit `CEL-1|2|3` 與說明檔（約 40 MB），`sources/` 與 `CEL-4` 概念圖留在磁碟。
6. **授權**：包內註明授權與模型版本待確認，素材記錄要寫「GPT 生成、授權待確認」。

## 六、分階段與驗收

**第一步：登記與匯入**
- [x] `UCelestialTextureRegistry`（新檔，`.h` 有 UCLASS，要關 Editor 一般 Build）——已寫、未編譯
- [x] `scripts/make_celestial_registry.py`——已寫、未執行
- [x] `DefaultGame.ini` 加 `/Game/Celestial` AlwaysCook
- [ ] Editor 跑匯入，檢查登記表條數（太陽 14、星座 39、月亮 10，共 63）

**第二步：月亮與太陽**（最容易看到效果）
- [x] `UCelestialSkySubsystem`（太陽、月亮、星座一起寫了）、`M_Celestial_Billboard`（由匯入腳本建）——已寫、未編譯
- [ ] 太陽與月亮畫出來（待編譯、匯入後實看）；用 `Celestial.Dump` 與時間快轉確認位置正確

**第三步：星座**
- [x] 主星座與伴星座、橫越、淡入淡出、星點層——程式已寫，待實看

**第四步：調整與驗證**
- [ ] 尺寸、亮度、外光層、色調調參
- [ ] 打包後實際看過夜晚、魔神夜、垂象夜、七曜連珠各一次，再標完成

## 七、風險

- 包裡的素材都是離線合成，沒有在 UE 跑過；mip、透明邊緣、HDR、bloom、遮擋、效能都是未知。
- 概念全景圖的地景是被拉伸的，天空合成效果不能當最終畫面的依據。
- 大氣與天光的亮度由 `ASkyController` 決定，新增的發亮面片在夜晚可能被 bloom 放大，要實測。
- 依規定，編譯、匯入、打包交由 ui-wiring-r4 那邊做；這份計畫只負責確認輸入齊全後交棒。

## 八、接線時的假設（待實看修正）

- 軸向：方位角 0＝北、90＝東；UE 的 +X＝東、+Y＝北。南北若反了，改 `UCelestialSkySubsystem::DirOf` 一處。
- 視角直徑：太陽 7°、月亮 6°、星座 45°，天球半徑 8 km（800000 cm），都是 `UCelestialSkySubsystem.h` 裡的常數。
- 仰角：`Elevation01 × 80°`；星座仰角 20°＋50°×sin(π×夜晚進度)，兩側伴星座方位 ±32°、仰角低 6°。
- 月盤：可見直徑占 512 畫布 90%，外飾畫布邊長＝月盤邊長 ÷ (592/1024)。
- 面片的貼圖方向（是否鏡像、上下）與透明邊緣未驗證。
- 診斷 log 前綴 `[CelestialSky]`：初始化、貼圖查不到、換貼圖、每 3 秒一行狀態。
