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

## 四、待決定
1. 預設模型大小（建議 `small`）與模型檔放哪（隨遊戲打包，還是首次啟動時下載）。
2. 要不要支援 NVIDIA GPU 加速（CUDA 版需要額外相依）。
3. 語音對話要不要「按住說話」（push-to-talk）而不是點一下開始／自動結束。
