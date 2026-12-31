# Claude接入UE

1. 先讀現行專案入口與任務表，建立本輪隔離實作。此處沒有現行commit可驗證，不能把離線包說成repo同步成果。
2. 匯入assets五PNG，保留sRGB色彩，UI2D RGBA壓縮，Clamp雙軸，Alpha直通。先關mip作1:1檢查，再按實際縮小評估mip，不要sRGB與Linear重複轉色。SK01不無縫、不平鋪；SK02只沿單一完整曲線取樣一次，兩端變淡；SK03固定比例；圓球固定比例。皆不九宮格。
3. 建一個HitTestInvisible特效overlay；互動鎖由控制器管理，不讓裝飾搶滑鼠。用UserInterface domain材質／可提交Slate頂點的自訂Widget畫32×16曲面。若純UMG難做曲面，先用Retainer/自訂Slate或現成RenderTarget路徑，不用硬拉整張圖代替。
4. runtime.js給出可移植數學參考，不是UE插件、不提供虛構Blueprint節點名稱。UE必須自行接現有Widget、球入口與技能連線資料。SCurve/curve素材按ANIMATION表建立，單一時鐘同步全層。
5. 若用UI AlphaComposite，向GPU輸出RGB需乘alpha一次；若用Translucent straight輸出不要預乘。包內PNG已是straight，不能預乘兩遍。顏色層與Mask分開控制，不用RGB黑色當透明。
6. 在進入時保留原頁Widget引用及入口局部中心；目標頁掛好但alpha0。按照動畫開關工具列與內容。退出按實際節點回流，然後移除overlay；整段只觸發一次page_changed通知。
7. 全部時間參數、原點、曲面規格集中為一份DataAsset/config；修改需同時更新文件與離線樣本。PREVIEW內demoScene只是示意，不能取代A15/A17既有布局。

## 驗收
A. 五素材可載入、透明邊無黑框/洋紅殘點，暗底與亮底均檢查；新三件alpha<=3已清零，低透明細節仍應由引擎取樣確認。
B. 700/550ms端點：沒有殘膜、雙球、工具列突然跳位；歸球收筆550ms歸零。
C. 60/120fps及低幀相同總長；連點不重播疊加，退出取消不誤離開。
D. 16:9/21:9/4:3、DPI0.75/1/1.25/1.5、入口四個安全帶位置，球心偏差目標<=2design px（工程驗收門檻，尚未量測通過）。
E. 回流亮點確實沿真實連線，不直穿節點；無資料fallback有記錄。
F. 與核准02/05/06並排檢查，膜須有柔軟薄層而非厚布，暖色前緣須清楚，網格不能壓過文字；視覺由使用者／Claude實機回報確認。
G. 減少動態、缺檔、建立目標失敗、未存確認、視窗失焦及銷毀均有安全終態。
