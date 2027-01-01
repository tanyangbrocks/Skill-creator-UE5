# Claude 接入與重跑

1. 先用根kit.json讀取本套28件。PNG路徑相對本包根。若分家族讀families/**/kit.json，file路徑相對那份kit；資料由母表產生。
2. 面板尺寸先換成2x貼圖座標。依短邊挑半徑，角固定，線寬8，只有沿邊長度平鋪／裁切。立邊轉水平件90度；裁剩餘長度使用guard。
3. 個別片的完整PNG含16透明邊，還有24光暈空間。不要把整canvas拉成Widget邊；按anchor、repeatRect、structuralExtent定位。內容從inset內緣起，再加既有文字安全距離。
4. glow放獨立Max層，一次Over；fill與shade在內容下，core及裝飾在內容外緣。不要Additive整張筆勢。
5. 重用title牌的固定端與中段；主面板上邊在title區挖去，預留上方40邏輯內容。中點、右上如意、左下尾按外側錨點掛，不綁特定HUD佈局。
6. 圓的draw整圖邊長=canvas×(目標直徑×2/896)。環與光暈同心，中央保透明；8裝飾用一件按45度旋轉。
7. 在目前UE先拍同樣6組（含3圓），再拍目標UI；回報DPI、尺寸、原圖crop與差異，別只說「接上」。驗收A第一批後再開始第二批。

工具：Node.js與sharp；缺依賴時在本包目錄執行npm install sharp。依序 node tools/build.cjs → node tools/assemble.cjs → node tools/verify.cjs → node tools/export_metadata.cjs。build會重建工程PNG與母kit，verify補hash/bbox並重寫同名JSON；本輪文件與分家族副本也需同步更新，不能只跑build便假定全包自動同步。

程式實際讀取本包kit的幾何、素材、anchor、tile與layer。build.cjs是本輪參數來源；改色光／8px規格應同時改build與kit、驗證並重組證據。源圖在source是保存備查，不放入執行期texture atlas。
