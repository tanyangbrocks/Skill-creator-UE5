# Style A｜第三輪素材交付 v1

先開 [PREVIEW.html](PREVIEW.html)，再讀 [INTEGRATION.md](INTEGRATION.md) 與 [layout.json](layout.json)。正式PNG只有assets/內七張；sources/generated是生成候選紀錄，不能直接匯入。

| 需求 | 正式檔 | 實際像素 | 內容 |
| --- | --- | --- | --- |
| R3-1 | `assets/R3_confirm_flame_ring_v1.png` | 720×200 | 確認創建世界整圈火焰環 |
| R3-2 | `assets/R3_A15_title_open_frame_v1.png` | 480×150 | 第二列標題開放式雲紋框 |
| R3-3a | `assets/R3_fog_top_ribbon_v1.png` | 1586×220 | 上緣紫白絲帶霧 |
| R3-3b | `assets/R3_fog_bottom_left_ribbon_v1.png` | 560×420 | 左下紫白絲帶霧 |
| R3-3c | `assets/R3_fog_left_ribbon_v1.png` | 140×992 | 左緣疏密紫白絲帶霧 |
| R3-4 | `assets/R3_A01_enter_veins_v1.png` | 640×160 | 進入遊戲灰綠薄膜與細脈紋 |
| R3-5 | `assets/R3_A07_input_silk_mesh_v1.png` | 824×104 | 輸入欄右密左疏細網 |

本輪實際看過完整A01/A07/A14/A15、Claude所有12張局部/並排附件，並配準四張x3近圖到原生座標。來源、配準、生成退回理由與限制見 [SOURCE-CHECK.md](SOURCE-CHECK.md)。逐件造型/使用方式見 [ASSET-CARDS.md](ASSET-CARDS.md)，同名JSON可機讀。

交付包含透明PNG、sRGB直通Alpha、固定/延展區、原位兩倍並排、疊圖、暗亮背景、九宮格尺寸測試、原圖與生成紀錄。已完成技術檢查與離線組裝，**不等於達成兩倍視覺無差或UE實機通過**；既有Alpha/背景估計、A14共用霧及種子欄共用紋路的差異仍明列保留。

來源為使用者本輪附件與既存v9匯出。未取得遠端branch/commit，未修改QUEUE、正式資產或程式，未推送。整合端待辦見 [INBOX-INTEGRATION.md](INBOX-INTEGRATION.md)。
