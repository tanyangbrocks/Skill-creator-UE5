# 給 GPT 的素材任務（先寫給人看的草案，你可以直接貼給 GPT 或讓 GPT 讀 repo）

> 建立：2026-12-28。這份是「GPT 的工作說明」。計畫見 `docs/plan-ai-assets-trial.md` §七。
> 你（使用者）可以修改任何一條；GPT 只做素材，**不改程式、不改 `docs/` 裡的設計文件、不碰 CLAUDE.md**。

## 一、基本規則（每次任務都適用）

1. 你只負責**素材圖片與說明檔**，放在 `asset/inbox/gpt/<任務編號>/`。不要動這個資料夾以外的任何檔案。
2. 不要直接推到 `main`、`sandbox`、`claude/skill-module-split-plan`。只推到自己的分支 `gpt/inbox`（或開 PR 到它），由使用者或電腦端 AI 合併。
3. 每個任務交付的每張圖旁邊都要有同名的說明檔 `<檔名>.json`，內容：

```json
{
  "task": "A-01",
  "item": "OreIronRaw",
  "tool": "ChatGPT image generation",
  "date": "2026-12-28",
  "prompt": "完整提示詞（原文）",
  "style_ref": "style-guide 的版本或檔名",
  "license_note": "使用條款的出處與日期，查不到寫「待確認」",
  "notes": "自己的觀察，例如哪裡不滿意"
}
```

4. 查不到的資訊（授權、工具版本）寫「待確認」，不要猜。
5. 檔案命名：圖示 `ICO_<EItemId 名稱>.png`；3D 用概念圖 `CON_<EItemId 名稱>_<front|side|back|three_quarter>.png`。名稱以 `Source/SkillCreatorCore/Public/ItemId.h` 的 `EItemId` 為準，大小寫要一致。
6. 圖示規格：正方形、至少 256×256（我們會縮到 64×64）、**透明背景**、單一物件置中、不要文字、不要邊框、不要陰影落在畫面外。如果工具不給透明背景，就用純綠色（#00FF00）背景交付，並在說明檔註明，去背由腳本做。
7. 一次最多交付 10 張，每張都要自己先看過再交。

## 二、任務清單

### 任務 S：風格樣本（先做這個，不做就不要做後面的）
- 目標：讓使用者在 3 種風格裡選一種。
- 做法：對同一個物品（`OreIronRaw` 鐵礦）各生成一張：①手繪質感低多邊形、②乾淨平塗低多邊形、③半寫實。其他條件完全相同（同角度、同光、同背景）。
- 交付：`asset/inbox/gpt/S/ICO_OreIronRaw_style1.png` ～ `style3.png` 與各自的說明檔。
- 結束後等使用者決定風格；決定後把那段風格描述整理成 `asset/inbox/gpt/style-guide.md`（200 字內：色調、線條、光源方向、禁止事項）。

### 任務 A：10 個物品圖示
- 前提：使用者已選定風格，`style-guide.md` 已存在。每張的提示詞開頭都要貼 `style-guide.md` 的內容。
- 清單（可由使用者調整）：`OreIronRaw`、`OreGoldRaw`、`OreDiamond`、`IngotIron`、`ConsumableBerry`、`ConsumableTorch`、`ToolIronPick`、`EquipBasicSword`、`PlaceableWoodChest`、`PlaceableFurnace`。
- 交付：`asset/inbox/gpt/A/ICO_<名稱>.png` ＋ 說明檔。
- 驗收（電腦端腳本檢查）：尺寸、透明度、命名、說明檔欄位齊全。

### 任務 B：5 個 3D 物件的概念圖
- 目標：給 Meshy／Tripo 當輸入。清單：`PlaceableWoodChest`、`PlaceableWoodWorkbench`、`PlaceableFurnace`、`PlaceableAnvil`、`ConsumableTorch`。
- 每個物件各生成：正面（front）、側面（side）、四分之三視角（three_quarter）三張，**同一個物件、同一個比例、純色背景、均勻柔光、沒有透視誇張、不要地面陰影**。
- 交付：`asset/inbox/gpt/B/CON_<名稱>_<視角>.png` ＋ 說明檔。
- 注意：圖轉 3D 的品質看輸入圖是否乾淨；物件要完整入鏡、不要被裁切、不要有其他雜物。

### 任務 C：（先預留）風格補強
- 等 A、B 看過成果後，由使用者決定要不要做：地形材質貼圖、UI 底圖、立繪等。

## 三、GPT 收到任務時請先回報

1. 你能做到什麼：能讀 repo 嗎？能寫回 repo（推分支）嗎？還是只能在對話裡產圖、由使用者手動下載再放進資料夾？
2. 圖片生成支援哪些尺寸、能不能透明背景。
3. 你這個方案的生成圖商用條款在哪裡看（附網址，查不到就寫待確認）。
