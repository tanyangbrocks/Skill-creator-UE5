# 供repo根入口加入的引用

本包未修改repo根AGENTS.md。請整合端在保留其餘原文的前提下加入以下段落，使其他目錄工作的GPT／Claude也能找到規範：

```markdown
## UI美術與配置任務

處理介面風格、素材組裝、布局或還原前，先讀：
- asset/inbox/gpt/UI-guide/AGENTS.md
- asset/inbox/gpt/UI-guide/README.md
- asset/inbox/gpt/UI-guide/LAYOUT-CONTRACT.md
- asset/inbox/gpt/UI-guide/HANDOFF.md

配置以UI-guide/layout/screens.json為共同來源；T面板用Style A。不能只根據概念圖猜座標或未經確認追加生圖。
```

整合後請回報實際branch／commit及入口路徑；不要把本建議片段存在包內說成根入口已改。
