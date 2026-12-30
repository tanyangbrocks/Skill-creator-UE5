# 交接

本次依使用者提供的Claude需求、A07試作及路徑，產出12件候選。先開PREVIEW.html，再看VISUAL-REVIEW.md，不要把技術通過誤登為美術驗收。

## 交付清點
- assets/R_body_thin_v1.png + 同名.layout.json
- assets/R_body_med_v1.png + 同名.layout.json
- assets/R_body_thick_v1.png + 同名.layout.json
- assets/R_head_single_v1.png + 同名.layout.json
- assets/R_head_double_v1.png + 同名.layout.json
- assets/R_head_rise_v1.png + 同名.layout.json
- assets/R_veil_light_v1.png + 同名.layout.json
- assets/R_veil_dense_v1.png + 同名.layout.json
- assets/R_btn_primary_wisp_left_v1.png + 同名.layout.json
- assets/R_btn_primary_wisp_right_v1.png + 同名.layout.json
- assets/R_btn_primary_flame_edge_v1.png + 同名.layout.json
- assets/R_tab_selected_wisp_v1.png + 同名.layout.json

## 下一步
Claude先確認repo現行規範與任務表，再將本包原樣入新資料夾。跑12項讀取、6項平鋪、3項接合；在既有A07腳本使用這批材質並附同座標實機對照；若不符，回報具體crop、尺寸、UV、Alpha和畫面，勿只說不夠像。沿用舊包可回退。
本次未改QUEUE、遊戲程式或推送repo；遠端branch/commit未驗證。可重現建置：python3 tools/path.py → node tools/build.cjs → node tools/proofs.cjs → node tools/document.cjs。Node需sharp及@napi-rs/canvas；Python需numpy/scipy。tab重用原檔已附native，build優先用native內備份，不需要外部網路。

提醒：還有工作臺、熔爐、鐵砧、火把的３Ｄ示意圖文件要做。記得要匯入游標、標題、點擊動畫。
