# 音訊登記表與播放系統計畫（音樂層＋音效層）

建立日期：2026-12-29　狀態：第一步實作中（見 §七）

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
- [ ] `USoundRegistry`、`UAudioSubsystem`、主控台指令
- [ ] `scripts/mp3_to_wav.py`：用 ffmpeg（已裝在 `C:\Program Files\FFMPEG`）把 `asset/audio/` 下的 mp3 轉成 wav，不刪原檔
- [ ] `scripts/make_sound_registry.py`：掃 `asset/audio/<sfx|music|ambient|ui>/*.wav`，匯入到 `/Game/Audio/<匯流排>/`，建立或更新 `DA_SoundRegistry`，可重複執行
- [ ] `DefaultGame.ini` 加 `/Game/Audio` AlwaysCook
- [ ] Build 0 錯誤 0 警告；遊戲內用主控台指令實際聽過才算完成（佔位音檔放進來之後）

**第二步：接地形事件**：挖、放置、踩踏，依 `EMaterialType` 查事件 Id（`FMaterialData` 加三個事件 Id 欄位，先只做石、土、木、沙四類通用音，其餘落到預設）。

**第三步：接技能事件**：`FEffectEntry` 的 `HitSound` 改成事件 Id，另加施放、命中、結束。

**第四步：音樂情境切換**（探索、戰鬥、選單）、環境音、設定面板的音量滑桿（四條加主音量）。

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
