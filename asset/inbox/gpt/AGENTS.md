# 給 AI 代理（GPT／Codex 等）的說明：素材收件匣

這個資料夾是「素材收件匣」。你的工作說明在 `docs/給GPT-素材任務.md`，先讀它。

重點：
- 只在 `asset/inbox/gpt/<任務編號>/` 放素材與同名 `.json` 說明檔；不要改這個資料夾以外的任何檔案。
- 只推到 `gpt/inbox` 分支，不要推 `main`、`sandbox`、`claude/skill-module-split-plan`。
- 領任務、交件時只改 `QUEUE.md` 裡自己那幾行的「狀態」與「交付日」；「使用者回饋」和「驗收」不要動。
- 風格以 `asset/inbox/gpt/style-guide.md` 為準（還沒有的時候先做任務 S）。
- 查不到的資訊（授權、工具版本）寫「待確認」，不要猜。
