# 交接給Claude

這包已完成五件素材與兩版參考動畫，不需再向GPT索取泛用光暈/框/遮罩圖片；煙墨質感在PNG，內容揭示/裁切/粒子與時間由程式完成。

正式檔案清點：
- assets/ST_03_ink_wake_black_v1.png + assets/ST_03_ink_wake_black_v1.layout.json
- assets/ST_04_ink_flywhite_v1.png + assets/ST_04_ink_flywhite_v1.layout.json
- assets/ST_01_smoke_color_v1.png + assets/ST_01_smoke_color_v1.layout.json
- assets/ST_02_front_ridge_v1.png + assets/ST_02_front_ridge_v1.layout.json
- assets/ST_05_geometry_atlas_v1.png + assets/ST_05_geometry_atlas_v1.layout.json

先跑PREVIEW，按INTEGRATION核對共同平面offset，使用layout/config的兩個profiles，不把整頁版簡單等比放大。先在UE等尺寸重現350/450ms、標記未驗收，再接既有創角步驟。展示UI是程序佔位，不是要你改正式創角造型或資料。

本包只新增自己的inbox資料夾；沒有更改根規範、QUEUE、正式素材、C++或存檔。Git/遠端版本未驗證，未提交/推送。後續session先按repo現行入口讀規範，再讀本包；規範應該做的流程已放AGENTS，不依賴聊天記憶。

可重跑：node tools/build.cjs → node tools/proofs.cjs → 用ffmpeg編碼影片 → node tools/document.cjs → node tools/validate.cjs。依賴Node sharp、@napi-rs/canvas、ffmpeg；字體示範用系統思源宋體/Noto Serif CJK TC（對應Noto Serif TC家族），未附字體檔。

尚待：使用者對新素材的美術驗收、UE視覺/效能/導覽事件、瀏覽器實際播放。文檔完整與離線通過不自動等於上述通過。

提醒：還有工作臺、熔爐、鐵砧、火把的３Ｄ示意圖文件要做。記得要匯入游標、標題、點擊動畫。

精確可重跑指令亦可用npm run build，或依序node tools/build.cjs、node tools/proofs.cjs、node tools/encode.cjs、node tools/document.cjs、node tools/validate.cjs。交付省略可再生的56張逐格PNG以縮小壓縮檔，但保留生成它們的程式、正式關鍵影格與兩支影片。
