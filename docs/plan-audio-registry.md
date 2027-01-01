# 音訊登記表與播放系統計畫（音樂層＋音效層）

建立日期：2026-12-29　狀態：第一步實作中（見 §七）；音樂層（播放清單、開場接循環、音樂導演、各情境觸發）2027-01-02 已寫並 commit，見 §十一，尚未實聽

## 一、現況（2026-12-29 查過原始碼與計畫檔）

- `docs/plan-asset-registry.md` 的登記表涵蓋材質、生物模型、特效、技能面板圖示；音訊只在 `FEffectEntry::HitSound`（一個軟參照欄位）和資源包章節（「音效、BGM：中等難度，之後再決定」）出現。
- 原始碼完全沒有播放音訊的程式；`asset/audio/` 是空資料夾，`Content` 沒有音訊資產。
- 只有語音辨識的「收音」用到 AudioCapture 模組，與播放無關。
- 結論：沒有音樂層、沒有音效層，從零開始。

## 二、設計原則（沿用 `plan-asset-registry.md`）

1. C++ 只用 `FName` 事件 Id 查表（例如 `Sfx.Dig.Stone`、`Music.Explore`），不寫檔案路徑。
2. 對應關係放 DataAsset 登記表，音檔用 `TSoftObjectPtr<USoundBase>`，換音檔不改 C++。
3. 世界觀相關的名稱、數值一律走資料，不寫死在程式。
4. 登記表資產由腳本建立並填滿，使用者不手動操作 Editor。

## 三、事件 Id 命名

`<匯流排>.<類別>.<細項>`，全部用 `FName`。

- `Sfx.Dig.Stone`、`Sfx.Step.Grass`、`Sfx.Place.Wood`、`Sfx.Skill.Cast`
- `Music.Explore`、`Music.Combat`、`Music.Menu`
- `Amb.Wind.Day`、`Amb.Cave`
- `Ui.Click`、`Ui.Open`

同一 Id 可有多個音檔變體，播放時隨機挑一個。

## 四、資料結構

`USoundRegistry : UDataAsset`，資產路徑 `/Game/Data/DA_SoundRegistry`（`/Game/Data` 已在 AlwaysCook）。

- `Entries`：`TMap<FName, FSoundEntry>`
- `BusClasses`：`TMap<EAudioBus, TSoftObjectPtr<USoundClass>>`（選填，見 §五）

`FSoundEntry` 欄位：

- `Sounds`：`TArray<TSoftObjectPtr<USoundBase>>`，多個＝隨機變體
- `Bus`：`EAudioBus`（Music／Sfx／Ambient／Ui）
- `VolumeMin`／`VolumeMax`（預設 1）、`PitchMin`／`PitchMax`（預設 1）：每次播放在範圍內隨機
- `MinIntervalSec`：同一 Id 的最短重播間隔，防止大量方塊同時破壞時聲音疊爆（第一步先用間隔，不用 Concurrency 資產）
- `Attenuation`：`TSoftObjectPtr<USoundAttenuation>`，3D 音效才用，選填

## 五、四個匯流排

`EAudioBus`：音樂、音效、環境、介面。

- 音量控制：第一步用 C++ 乘數（每條匯流排一個 0～1，加一個主音量），播放時乘進音量，音樂播放中改音量會即時跟著變。存在 `GGameUserSettingsIni` 的 `[/Script/SkillCreatorRuntime.AudioSettings]`。
- 與先前提案的差異：先前說用 `USoundClass`＋`USoundMix` 控制音量。實作時改成「音量走 C++ 乘數，`USoundClass` 只掛上去、先不靠它調音量」，原因是 SoundMix 要先 Push 到世界才生效、載入時機麻煩，乘數做法在 PIE 與打包都確定能動。`USoundClass` 保留給之後的閃避（戰鬥時壓低音樂）與低通。
- `scripts/make_sound_registry.py` 會順手建立 `SC_Master`、`SC_Music`、`SC_Sfx`、`SC_Ambient`、`SC_Ui`，填進 `BusClasses`；建不起來不影響播放。

## 六、執行期元件

`UAudioSubsystem : UGameInstanceSubsystem`（`Source/SkillCreatorRuntime`）：

- `Play2D(Id)`、`PlayAt(Id, Location)`：音效與介面音，回傳 `UAudioComponent*`。
- `PlayMusic(Id, FadeSec)`、`StopMusic(FadeSec)`：音樂永遠只有一首；換曲是舊的淡出、新的淡入（兩個 `UAudioComponent` 交叉淡化）；重複要求同一首不重播。
- `SetBusVolume`／`GetBusVolume`／`SetMasterVolume`，並存檔。
- 診斷 log 前綴 `[Audio]`：初始化（登記表有沒有找到、幾筆、各匯流排音量）、每次播放（Id、挑到哪個檔、最終音量與音高）、查不到 Id 或音檔載入失敗（同一 Id 只警告一次）、因間隔被略過的次數（節流後印出）。
- 測試用主控台指令：`Audio.Play <Id>`、`Audio.Music <Id>`、`Audio.StopMusic`、`Audio.Vol <Music|Sfx|Ambient|Ui|Master> <0~1>`、`Audio.List`（列出登記表所有 Id）。

## 七、實作分階段

**第一步（本次）：查表播放＋四個匯流排＋匯入工具**

- [x] 計畫檔
- [x] `USoundRegistry`、`UAudioSubsystem`、主控台指令
- [x] `scripts/mp3_to_wav.py`：用 ffmpeg（已裝在 `C:\Program Files\FFMPEG`）把 `asset/audio/` 下的 mp3 轉成 wav，不刪原檔
- [x] `scripts/make_sound_registry.py`：掃 `asset/audio/<sfx|music|ambient|ui>/*.wav`，匯入到 `/Game/Audio/<匯流排>/`，建立或更新 `DA_SoundRegistry`，可重複執行
- [x] `DefaultGame.ini` 加 `/Game/Audio` AlwaysCook
- [ ] Build 0 錯誤 0 警告（音樂層加入前曾通過一次，之後新增的程式尚未重新編譯）；遊戲內實際聽過才算完成（尚未聽過）

**第二步：接地形事件**：挖、放置、踩踏，依 `EMaterialType` 查事件 Id（`FMaterialData` 加三個事件 Id 欄位，先只做石、土、木、沙四類通用音，其餘落到預設）。

**第三步：接技能事件**：`FEffectEntry` 的 `HitSound` 改成事件 Id，另加施放、命中、結束。

**第四步：音樂情境切換**（探索、戰鬥、選單）、環境音、設定面板的音量滑桿（四條加主音量）。其中選單、標題、世界（日夜、地下、城邦、海邊）、T 面板、技能編輯器的切換已在 2027-01-02 完成，見 §十一；戰鬥音樂、環境音、音量滑桿尚未做。

**之後再決定**：戰鬥時壓低音樂（閃避）、洞穴低通、3D 衰減預設值、資源包掛載音訊。

## 八、音檔規格與檔名約定（佔位音檔：Pixabay）

- 來源放 `asset/audio/<sfx|music|ambient|ui>/`，檔名 `<事件Id>.wav`；同一 Id 的變體加 `_01`、`_02`，例如 `Sfx.Dig.Stone_01.wav`、`Sfx.Dig.Stone_02.wav`。檔名裡的 `.` 是事件 Id 的分隔，匯入後資產名會把 `.` 換成 `_`（UE 資產名不能含 `.`）。
- BGM 是 mp3 時：`scripts/mp3_to_wav.py` 轉成 48 kHz 16-bit 立體聲 wav（專案 `AudioSampleRate=48000`）。ffmpeg 解碼 mp3 時會依 LAME 資訊去掉編碼器補的空白，一般循環點不會多出空隙；若某首轉完仍有接縫，是原檔本身沒做無縫，需要換檔。
- 音樂與環境音匯入時設為 Looping 與 Streaming，音效不循環。
- 容量風險：wav 比 mp3 大約 8～10 倍（立體聲 48 kHz 約 11.5 MB／分鐘）。打包時 UE 會重新壓縮，所以打包後不大，但 repo 與 `Content` 會變大。預設做法：mp3 原檔進 git，轉出的 wav 不進 git（`.gitignore`），由腳本隨時重轉；`Content` 裡的音訊 `.uasset` 照一般素材處理。這點要你確認。

## 九、授權與素材記錄

- Pixabay 內容授權（Pixabay Content License）：可免費商用、不需標示作者，但不可單獨轉售或散布原檔。它不是 CC0，記錄表要照實寫「Pixabay Content License」，不可寫成 CC0。
- 素材記錄表（`docs/素材記錄/index.html`）要新增「音訊」類別：每個音檔記來源網址、作者、授權、下載日期；使用者提供檔案後，同一個 commit 補上，來源網址不知道的寫「待確認」。
- 不在計畫裡新增資料夾以外的素材類別，直到有真實音檔再建列。

## 十、風險與待確認

1. 音量乘數與 `USoundClass` 並存是第一步的折衷，閃避功能要做時再決定是否改走 SoundMix。
2. `UAudioComponent::SoundClassOverride`、`USoundWave` 的 Looping／Streaming 屬性名稱在 5.9 要以引擎原始碼為準，Python 設定失敗時腳本會印出警告，不中斷。
3. wav 是否進 git（§八）。
4. BGM 的無縫循環要實際聽過才算，不能只看轉檔成功。

## 十一、音樂層（2027-01-02 實作）

### 11.1 曲目與事件 Id

全部是使用者提供的 GPT 生成曲目（授權待確認）。音檔放 `asset/audio/music/`，被 `.gitignore` 擋（只在電腦端磁碟，§八）。

- `Music.Title`：標題畫面。整檔循環 160 秒；另有開場 5.5 秒。
- `Music.Menu.Character`：建立角色、選角色。備用資料夾的 UnfinishedWorld，120 秒，單檔循環。
- `Music.Menu.World`：建立世界、選世界。備用資料夾的 Epic_Loop_v3，154.5 秒，單檔循環。
- `Music.Grassland.Day`：白天草原。兩首各 60 秒（`_01`、`_02`），播放清單輪播。
- `Music.Grassland.Night`：夜晚草原。120 秒，單檔循環。
- `Music.Underground`：地下。60 秒，單檔循環。
- `Music.Village`：城邦。開場 2.857 秒、循環 168.533 秒（44.1 kHz）。
- `Music.SeasideNight`：夜晚海邊（月潮之下）。開場 5.6 秒、循環 170.4 秒。
- `Music.TPanel`：T 面板（靈識迴路）。開場 4.56 秒、循環 171.44 秒。
- `Music.SkillEditor`：技能編輯器。開場 2.223 秒、循環 175.567 秒（44.1 kHz）。

尚未使用：備用資料夾的 Title_Epic_Loop v2、v4、take-1；腳步聲 `FFG002`（戶外）、`FFW003`（室內）兩個 96 kHz 音效還沒匯入。

### 11.2 播放清單（`FSoundEntry::bPlaylist`）

- `Sounds` 依序播放，每首不循環，播完接下一首，最後一首接回第一首，所以整體無限輪播；換曲有 1.5 秒淡入淡出。`bPlaylist` 為 false 時 `Sounds` 仍是隨機變體。
- `UAudioSubsystem::OnMusicFinished` 只處理目前的音樂元件，被停掉或淡出的元件不會觸發換曲。
- 匯入腳本的 `PLAYLIST_IDS`（目前只有 `Music.Grassland.Day`）列出清單 Id；清單內的音檔匯入時關閉 looping，其他音樂與環境音 looping 開啟。清單音檔若被設成循環，log 會警告。

### 11.3 開場接循環（`FSoundEntry::IntroSound`）

GPT 的「有開場版」是「開場＋循環區」的單一音檔，UE 的音檔不支援只循環後段，所以拆成兩個檔：

- 開場檔 `<Id>.Intro.wav`：有開場版的前段（樣本數＝循環起點）；循環檔 `<Id>.wav`：純循環版整檔。已逐樣本驗證「有開場版的後段＝純循環版」，所以兩檔相接等於原曲。
- 匯入腳本把 `<Id>.Intro.wav` 掛到 `<Id>` 的 `IntroSound`，不另成事件；開場檔不循環。
- 播放用 Quartz 時鐘（`UAudioSubsystem::StartIntroThenLoop`）：拍號 1/4，tick＝開場長度÷8，所以一小節剛好等於開場長度；開場在時鐘啟動時播，循環版排在下一小節起點，由音訊執行緒在同一個樣本接上。Quartz 不可用時退回只播循環版。
- 需要 `AudioMixer` 模組依賴（`SkillCreatorRuntime.Build.cs`）。44.1 kHz 的兩首在 48 kHz 裝置上每 tick 樣本數為小數，接縫要實聽。

### 11.4 音樂導演（`UMusicDirectorSubsystem`）

`UAudioSubsystem` 只負責照 Id 播放；「現在該播哪一首」由音樂導演決定。它是世界子系統，每 0.5 秒評估一次，只在該播的曲子改變時才呼叫 `PlayMusic`。優先序由高到低：

1. 面板音樂：T 面板（`Music.TPanel`）、技能編輯器（`Music.SkillEditor`），後開的蓋過先開的。
2. 所在結構：城邦（`CityState`）播 `Music.Village`；對應表在 `MusicForStructure`，要加別的結構只加一行。
3. 地下：`UUndergroundSubsystem::IsUnderground()`（自帶遲滯與去彈跳）播 `Music.Underground`。
4. 夜晚靠海：夜晚且靠海播 `Music.SeasideNight`。靠海＝玩家格本人與八個方向（半徑 15 公尺）任一點 `FWorldNoise::WaterDepth` 大於 0。
5. 夜晚：`UGameClockSubsystem::IsDay()` 為 false 播 `Music.Grassland.Night`（白天為 04:30 至 19:30）。
6. 白天：`Music.Grassland.Day`。

- 結構與靠海的變化要穩定 2 秒才採用；剛進世界時直接採用現況。日夜與地下切換淡入 2.5～4 秒。
- 世界音樂有兩個閘門：找得到 `AVoxelWorldActor`（還在選單就不管），且 `IsTerrainReady()` 為真（地形載入完成才換，載入期間維持選單音樂）。
- 面板以 `PanelOn`／`PanelOff`（各帶面板名）疊加；關閉時還原成「當下該播的那首」，而不是開面板前的舊曲，所以開面板期間天亮或出地下也不會還原成過期的曲子。
- 診斷 log 前綴 `[MusicDir]`：每次切換的前後 Id、面板數、目前播放，以及靠海、所在結構的變化。

### 11.5 選單與載入的切換時機（`UGameFlowWidget`）

- 標題畫面：`Music.Title`（`ASkillCreatorGameMode` 起手，無淡入）。
- 按下「進入遊戲」的瞬間切 `Music.Menu.Character`；選好角色的瞬間切 `Music.Menu.World`；世界選擇返回選角時切回 `Music.Menu.Character`。都在按下按鈕時切，不等大轉場遮滿。`ShowScreen` 依畫面再補一次，所以取消、除錯跳頁等路徑也一致；同一首已在播會略過。
- 進世界：整段轉場與載入維持 `Music.Menu.World`，地形載入完成後才由音樂導演換成當前地形的曲子。

### 11.6 尚未驗證與未做

- 全部音樂尚未在遊戲內實聽：各首循環接縫、開場接循環、清單輪播、切換淡入淡出、Quartz 排程都要實測。GPT 的交接文件也都註明自己沒聽過、UE 未驗。
- 上一輪實測曾發現清單每首只播 1.3～2.7 秒就被回報播完（懷疑 `FadeIn` 對初始音量 0 的元件提早結束）；另一個工作階段已改成清單不用 `FadeIn`、改 `AdjustVolume` 漸入，並加了 `[AudioDiag]` 診斷，尚待下一輪實測確認。
- 海邊只在夜晚；白天靠海仍播白天草原曲。被占領的城邦與自由的城邦目前播同一首。
- 戰鬥音樂、環境音、音量滑桿、腳步聲等未做。
