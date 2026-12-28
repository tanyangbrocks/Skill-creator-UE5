# 計畫：離線 Whisper 語音辨識後端（給電腦端 AI 實作）

2026-12-27 使用者決定語音辨識用**離線 Whisper 類模型**。語音層與介面已寫好（`USpeechSubsystem`、`ISpeechRecognizer`，見 `docs/plan-chant-engraving.md` §七）；**後端要在有 UE5 與麥克風的電腦端實作與實測**——雲端不能下載、編譯第三方函式庫，也驗證不了收音 API（這個專案用的 UE 版本與我熟悉的 API 可能有差異，寫錯會讓整個專案編不過，所以不在雲端猜）。

## 一、它能做什麼（使用者問：可以用來語音輸入文字和 NPC 對話嗎？）
可以，而且是同一個後端：
- **NPC 語音打字**：NPC 對話視窗已經有「語音」按鈕（`UNPCDialogueWidget::OnMicClicked`）：按下開麥克風、說完自動結束（靜音偵測）、辨識出的文字填進輸入框，玩家確認後按送出。後端接上就能用，不用再改對話視窗。
- **語言**：Whisper 能自動判斷語言，玩家用哪種語言說都行（不指定語言時）；也可以固定用遊戲語言（`USpeechSubsystem::GameLanguageId`）以提高準確度。NPC 的 LLM 對話本來就可以收任何語言的文字。
- **發聲詠唱**：同一個後端，但會把咒語當提示（initial prompt）傳給模型，辨識結果再用相似度比對。
- 差別：對話要求「聽懂整句話」，延遲約 1～3 秒可接受；詠唱要求「像不像咒語」，容錯比對。

## 二、後端要實作的東西（`ISpeechRecognizer`）
1. **收音**：用 UE 的 AudioCapture（`Audio::FAudioCapture`／AudioCapture 外掛）打開預設麥克風；轉成 16 kHz 單聲道 float（Whisper 的輸入）。需要在 `.uproject` 啟用 AudioCapture 外掛、`Build.cs` 加 `AudioCaptureCore`（以實際 UE 版本的 API 為準）。
2. **語音端點偵測（VAD）**：能量門檻判斷開始說話與結束（連續約 0.8 秒靜音就結束），最長 `MaxSeconds`；`GetInputLevel()` 回傳目前音量給介面畫音量條。
3. **推論**：`whisper.cpp`（MIT 授權）或同類（ONNX Runtime 版的外掛）；**背景執行緒**跑推論，完成後回到主執行緒呼叫 `OnResult`。模型建議多語言版：預設 `small`（約 466 MB，準確度與速度折衷），低階機器退到 `base`（約 142 MB）；有 NVIDIA 顯卡可用 CUDA 版。用 `SpeechLanguages::WhisperCodeFor` 把語言編號轉成 Whisper 代碼，空字串＝自動判斷；`HintText` 傳成 initial prompt。
4. **可用性**：`IsAvailable` 檢查模型檔存在、麥克風存在、系統麥克風權限；不能用時回傳給玩家看的原因（「找不到麥克風」「語音模型還沒安裝」）。
5. **註冊**：遊戲啟動時 `USpeechSubsystem::RegisterRecognizer(MakeShared<FWhisperRecognizer>(...))`。
6. **打包**：模型檔放專案外的下載資料夾或隨遊戲打包（要列為非資產檔案複製）；授權文字放進遊戲致謝。

## 三、自動測試與實測清單
- 純邏輯（已有）：`AbilitySystem.Chant.*`（相似度比對、點數）。
- 後端單元測試：餵一段錄好的 16 kHz 測試音檔（中、日、英各一句）→ 比對辨識文字；餵靜音 → `bOk=false`。
- 實測：①NPC 對話按「語音」說一句話，文字填進輸入框；②發聲詠唱唸對／唸錯／不唸；③長按技能鍵取消；④麥克風被拔掉時的提示；⑤沒有模型檔時的提示；⑥CPU 與 GPU 的延遲。

## 四、使用者決定（2026-12-27）
1. 預設模型：**照建議**——`small`（約 466 MB），低階機器退到 `base`（約 142 MB）。
2. 模型檔**隨遊戲打包**（要列為非資產檔案複製到打包目錄）。
3. **GPU 加速：現在就要**（2026-12-28）。顯卡不相容或不對就退回 CPU。使用者補充：遊戲在算繪執行緒的資源本來就不太夠，所以很需要把辨識搬去 GPU（不要再吃 CPU）。
4. **NPC 語音打字的操作（2026-12-28）**：按一下麥克風鍵開始說話，再按一次才把這段語音轉成文字（手動結束，不用靜音自動結束）。後端要支援 `FSpeechListenParams::bManualStop`：錄音一直開到 `StopListening()`，之後才推論並用 `OnResult` 回報；上限 60 秒。發聲詠唱仍用靜音偵測自動結束。
5. **Vulkan 版（2026-12-28）**：要。後端選擇順序：NVIDIA 且驅動夠新 → CUDA；其他顯卡且支援 Vulkan → Vulkan；都不行 → CPU（同樣有自動退回與一次性提示）。要多帶 Vulkan 版函式庫並多測 AMD／Intel 顯卡。

## 五、有沒有 GPU 加速的差別（一般情況的估計，不是在這個專案上量的）
| | 只用 CPU | 加 GPU 加速 |
|---|---|---|
| 速度 | `small` 模型辨識 5 秒的話，近年的 CPU 大約 1～4 秒；`base` 更快 | 大約 0.2～0.5 秒，可以用更大的模型（`medium`、`large`）換更高準確度 |
| 玩家硬體 | 所有電腦都能用 | NVIDIA（CUDA 版）才加速；其他顯卡自動退回 CPU。另有跨廠牌的 Vulkan 版，但較不成熟 |
| 打包大小 | 不增加 | CUDA 版要多帶 CUDA 執行庫（約數百 MB） |
| 遊戲流暢度 | 在背景執行緒跑，限制執行緒數就不太影響；低階 CPU 辨識時可能稍微卡 | 顯卡要同時畫遊戲與辨識，辨識的那一兩百毫秒畫面可能掉幀 |
| 開發與測試 | 單純 | 多一條建置相依與驅動相容問題，電腦端要多測 |
Super Shout Showdown 建議 6 GB 顯存，推測它走的是 GPU；但那是以「即時喊招、要求低延遲」為目標，我們的詠唱與對話可以容忍 1～3 秒。

## 六、GPU 加速的實作要求（2026-12-28 決定）
- **後端選擇順序**：NVIDIA 顯卡且驅動夠新 → CUDA；其他顯卡且支援 Vulkan → Vulkan（2026-12-28 使用者決定要）；否則 → CPU。
- **要帶三份函式庫、執行時動態載入**：CPU 版、CUDA 版、Vulkan 版各打包一份，啟動時偵測顯卡與驅動再決定載入哪一份。不能只帶 CUDA 版——沒有 NVIDIA 驅動的電腦連載入都會失敗。
- **自動退回 CPU 的條件**：偵測不到相容顯卡；初始化失敗；顯存不足（`small` 在 CUDA 上約需 1 GB 以上，載入前先檢查可用顯存）；執行中推論出錯。退回時記 log 並提示一次，不是每次都跳。
- **設定項**：「語音辨識使用 GPU」（預設開、自動偵測）；玩家可以手動關掉。
- **算繪資源的注意**：辨識搬去 GPU 能減少 CPU 負擔（對算繪執行緒有利），但 GPU 本身要同時畫畫面，辨識的短暫時間可能讓畫面幀時間變長。建議：①只在玩家真的在講話時推論（先靠靜音偵測，不是持續辨識）；②推論放在背景執行緒，不佔用算繪與遊戲執行緒；③電腦端實測「辨識前後的幀時間」，若明顯變差，GPU 上改用 `base` 模型或限制一次只處理一段語音；④必要時降低辨識期間的畫質或讓辨識在載入畫面／對話中進行。
- **測試**：有 NVIDIA 卡、沒有 NVIDIA 卡（AMD／內顯）、驅動太舊、顯存不足四種環境各驗證一次會不會正確退回 CPU；量測各環境的辨識延遲與幀時間。

## 七、實作狀態（2026-12-28，電腦端）
- [x] 已寫（**未編譯、未跑測試**）：`FWhisperRecognizer`（收音、VAD、手動停止、背景推論、後端選擇與退回 CPU、`[SpeechDiag]` log）、自動註冊、`Build.cs` 相依與 RuntimeDependencies、自動測試 `SkillCreator.Speech.Whisper.Transcribe`。
- [x] CPU 版 whisper.cpp v1.9.6 DLL（`ThirdParty/Whisper/bin/cpu`，需 AVX2）與模型（`Models/whisper`，不進 git）。
- [ ] 未做：CUDA 版、Vulkan 版函式庫（缺 CUDA Toolkit／Vulkan SDK，這台只有 Intel 內顯）；放進 `bin/cuda`、`bin/vulkan` 即自動啟用。
- [ ] 未驗證：編譯 0 錯誤 0 警告、單元測試、NPC 對話與發聲詠唱實測、麥克風拔掉／無模型的提示、GPU／CPU 延遲與幀時間、打包時模型與 DLL 是否被複製。
- 未做：「語音辨識使用 GPU」的遊戲內設定介面（目前只有 `DefaultGame.ini [Speech] UseGpu`）；授權文字還沒放進遊戲致謝。
