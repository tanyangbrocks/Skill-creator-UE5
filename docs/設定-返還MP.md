# 綠色修飾刻印〔返還MP〕`green_mp_refund`

> 2027-01-01 你要求：綠色修飾刻印新增「返還 X% MP」。程式已寫、未編譯。

## 已定
- 綠色修飾刻印，名稱「返還MP」，參數 X（百分比）。

## 我補的（待確認）
| 項目 | 值 |
|---|---|
| 效果 | 技能**結算時**，把這次施放**實際花費的 MP**（含修飾與情緒的成本倍率後的總額）的 X% 還給施法者（`HostRefundMana`） |
| X 範圍／預設 | 1～50％／20％（上限 50 是我設的，避免 100％ 變成免費施放） |
| 多個疊加 | 相加，總和上限 50％ |
| 基礎成本 | 6 點（Linear，沒有點數欄） |
| 不返還的情況 | 宣告型技能被無效化或打斷（走不到結算）；取消技能本來就會全額退還，不重複 |
| 返還對象 | 施法者自己；敵人、NPC 施放也適用 |

## 實作
- `TotemLibrary.cpp`：`green_mp_refund`（綠）；`EngraveParams.cpp`：數字欄 `percent`；`USpellCaster::ReadMods` 讀進 `FSpellMods::MpRefundPct`；`FinishCast` 結算時返還。
- 圖示：`mod:green_mp_refund`（`scripts/skill-icons-extra.json`，簡易佔位圖，`SkEd_297`），電腦端要再匯入一次圖示（`import_skill_icons.py`）。

## 待你決定
1. 上限 50％ 要不要調整？
2. 「花費的 MP」要不要只算帶這個修飾的那個動作的成本（現在是整個技能的總成本）？
