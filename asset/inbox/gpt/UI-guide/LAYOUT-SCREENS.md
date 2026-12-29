# v5逐畫面配置表

全部座標以1920×1200為基準，rect相對parent左上。數字是本次配置方案，非原圖精確量測。A優先修訂；B保留視覺，只補索引。詳見LAYOUT-CONTRACT。

## 01 啟動｜A

參考：[A_01_title.png](styles/A/A_01_title.png)；[JSON](layout/screens/01.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| emblem | 四尖星徽記 | root | 600,80,720,720 | 10 | decoration |
| title | SkillCreator | root | 560,440,800,96 | 50 | text |
| enter | 進入遊戲 | root | 800,624,320,72 | 40 | control |

- 徽記為現有素材；文字獨立。徽記不可連同標題烘成背景。

## 02 角色選擇｜A

參考：[A_02_character-select.png](styles/A/A_02_character-select.png)；[JSON](layout/screens/02.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| heading | 選擇角色 | root | 32,24,650,56 | 50 | text |
| list | 角色列表 | root | 32,100,1856,940 | 20 | container |
| character_row_0 | 角色列範例；真資料決定列數 | list | 0,0,1768,72 | 40 | control |
| delete_0 | 刪除角色 | list | 1784,0,72,72 | 40 | control |
| create | 創建角色 | root | 32,1096,200,64 | 40 | control |

- 列表重複列高72、垂直間距16；列表範圍裁切並捲動，不畫死一位角色。

## 03 刪除角色確認｜A

參考：[A_03_character-delete.png](styles/A/A_03_character-delete.png)；[JSON](layout/screens/03.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| heading | 選擇角色 | root | 32,24,650,56 | 50 | text |
| list | 角色列表 | root | 32,100,1856,940 | 20 | container |
| character_row_0 | 角色列範例；真資料決定列數 | list | 0,0,1768,72 | 40 | control |
| delete_0 | 刪除角色 | list | 1784,0,72,72 | 40 | control |
| create | 創建角色 | root | 32,1096,200,64 | 40 | control |
| scrim | 模態遮罩 | root | 0,0,1920,1200 | 100 | decoration |
| dialog | 刪除確認框 | root | 640,450,640,300 | 110 | container |
| question | 確定要刪除角色？ | dialog | 32,44,576,44 | 130 | text |
| irreversible | 此操作無法復原 | dialog | 32,102,576,40 | 130 | text |
| cancel | 取消 | dialog | 104,204,176,60 | 140 | control |
| confirm_delete | 確定刪除 | dialog | 304,204,232,60 | 140 | control |

- 底層角色列表不移位；模態開啟後底層不可點；Esc等行為沿用實作。

## 04 創角名稱｜A

參考：[A_07_world-create.png](styles/A/A_07_world-create.png)；[JSON](layout/screens/04.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| heading | 1. 輸入角色名字 | root | 32,24,800,56 | 50 | text |
| name_label | 角色名稱 | root | 40,180,180,56 | 50 | text |
| name | 名稱輸入 | root | 236,180,560,60 | 40 | control |
| quick | 快速建立 | root | 1660,24,220,64 | 40 | control |
| back | 上一步 | root | 32,1096,200,64 | 40 | control |
| next | 下一步 | root | 1680,1096,200,64 | 40 | control |

- 沿用A輸入元件，不移植世界名稱／種子欄位。

## 05 創角資訊確認｜A

參考：[A_05_character-review.png](styles/A/A_05_character-review.png)；[JSON](layout/screens/05.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| heading | 11. 最終角色資訊確認 | root | 32,24,1000,56 | 50 | text |
| row_0 | 角色名稱 | root | 48,140,1520,60 | 50 | text |
| edit_0 | 編輯 | root | 1696,140,152,56 | 40 | control |
| row_1 | 創建能力點 | root | 48,216,1520,60 | 50 | text |
| edit_1 | 編輯 | root | 1696,216,152,56 | 40 | control |
| row_2 | 種族 | root | 48,292,1520,60 | 50 | text |
| edit_2 | 編輯 | root | 1696,292,152,56 | 40 | control |
| row_3 | 基礎能力點 | root | 48,368,1520,60 | 50 | text |
| edit_3 | 編輯 | root | 1696,368,152,56 | 40 | control |
| restart | 重新建立 | root | 32,1096,240,64 | 40 | control |
| create | 確定創建 | root | 1600,1096,280,64 | 40 | control |

- 基礎能力長列可在自己的60高區域換兩行；資料不從生成圖OCR取值。

## 06 世界選擇｜A

參考：[A_02_character-select.png](styles/A/A_02_character-select.png)；[JSON](layout/screens/06.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| heading | 選擇世界 | root | 32,24,600,56 | 50 | text |
| back | 返回角色選擇 | root | 32,92,320,60 | 40 | control |
| list | 世界列表 | root | 32,180,1856,860 | 20 | container |
| world_row_0 | 世界列 | list | 0,0,1768,72 | 40 | control |
| delete_0 | 刪除世界 | list | 1784,0,72,72 | 40 | control |
| create | 創建世界 | root | 32,1096,220,64 | 40 | control |

- 列表共用02的列高與間距。

## 07 創建世界｜A

參考：[A_07_world-create.png](styles/A/A_07_world-create.png)；[JSON](layout/screens/07.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| heading | 創建世界 | root | 32,24,680,56 | 50 | text |
| back | 返回 | root | 40,100,180,60 | 40 | control |
| world_label | 世界名稱 | root | 48,184,160,56 | 50 | text |
| world_name | 世界名稱輸入 | root | 232,184,520,60 | 40 | control |
| seed_label | 種子碼 | root | 48,268,160,56 | 50 | text |
| seed | 種子碼輸入 | root | 232,268,520,60 | 40 | control |
| create | 確認創建世界 | root | 1480,1096,400,64 | 40 | control |


## 08 生成世界｜A

參考：[A_08_world-generating.png](styles/A/A_08_world-generating.png)；[JSON](layout/screens/08.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| scrim | 生成狀態遮罩 | root | 0,0,1920,1200 | 20 | decoration |
| loading_art | 幾何載入裝飾 | root | 720,170,480,350 | 25 | decoration |
| progress_text | 正在生成世界：真實區塊數 | root | 360,548,1200,56 | 50 | text |
| detail | 請稍候／地形生成狀態 | root | 480,620,960,44 | 50 | text |
| progress | 實際進度條 | root | 720,708,480,12 | 40 | data_visual |

- 背景表單可見但停用，不另外疊加一份可點表單。16/999不得畫成全滿。

## 09 載入地形｜A

參考：[A_08_world-generating.png](styles/A/A_08_world-generating.png)；[JSON](layout/screens/09.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| message | 載入地形中 | root | 480,548,960,56 | 50 | text |
| detail | 周圍地形與已等待時間 | root | 360,624,1200,48 | 50 | text |

- 只保留原兩行資料，無百分比或虛構進度條。

## 10 主世界HUD｜B

參考：[B_10_hud-explore_v2.png](styles/B/B_10_hud-explore_v2.png)；[JSON](layout/screens/10.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| hpmp | HP血液／MP環 | root | 12,8,192,192 | 40 | data_visual |
| counter | 原計數 | root | 16,208,80,44 | 50 | text |
| left_panel | 左側原面板 | root | 64,410,230,342 | 30 | container |
| minimap | 小地圖 | root | 1740,16,124,124 | 40 | data_visual |
| clock | 世界日期時間 | root | 1410,16,330,44 | 50 | text |
| money | 金錢 | root | 1790,284,114,44 | 50 | text |
| crosshair | 準星 | root | 948,588,24,24 | 45 | data_visual |
| survival | 五槽配置範圍 | root | 16,910,340,252 | 35 | container |
| xp | 經驗值條 | root | 640,1024,672,20 | 40 | data_visual |
| hotbar | 快捷欄範圍 | root | 560,1048,816,80 | 40 | container |
| key_help | 原有快捷鍵說明 | root | 560,1144,816,40 | 50 | text |
| active_group | 技能組圓章 | root | 1820,1090,76,76 | 50 | data_visual |
| survival_0 | 溫度 | survival | 0,0,60,252 | 40 | data_visual |
| survival_1 | 飢餓 | survival | 68,0,60,252 | 40 | data_visual |
| survival_2 | 口渴 | survival | 136,0,60,252 | 40 | data_visual |
| survival_3 | 氧氣 | survival | 204,0,60,252 | 40 | data_visual |
| survival_4 | 體力 | survival | 272,0,60,252 | 40 | data_visual |
| hotkey_0 | 1 | hotbar | 72,4,64,64 | 40 | control |
| hotkey_1 | 2 | hotbar | 139,4,64,64 | 40 | control |
| hotkey_2 | 3 | hotbar | 206,4,64,64 | 40 | control |
| hotkey_3 | 4 | hotbar | 273,4,64,64 | 40 | control |
| hotkey_4 | 5 | hotbar | 340,4,64,64 | 40 | control |
| hotkey_5 | 6 | hotbar | 407,4,64,64 | 40 | control |
| hotkey_6 | 7 | hotbar | 474,4,64,64 | 40 | control |
| hotkey_7 | 8 | hotbar | 541,4,64,64 | 40 | control |
| hotkey_8 | 9 | hotbar | 608,4,64,64 | 40 | control |
| hotkey_9 | 0 | hotbar | 675,4,64,64 | 40 | control |

- B配置只補座標索引；本輪不重新設計B。

## 11 技能組切換｜B

參考：[B_12_shape.png](styles/B/B_12_shape.png)；[JSON](layout/screens/11.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| hpmp | HP血液／MP環 | root | 12,8,192,192 | 40 | data_visual |
| counter | 原計數 | root | 16,208,80,44 | 50 | text |
| left_panel | 左側原面板 | root | 64,410,230,342 | 30 | container |
| minimap | 小地圖 | root | 1740,16,124,124 | 40 | data_visual |
| clock | 世界日期時間 | root | 1410,16,330,44 | 50 | text |
| money | 金錢 | root | 1790,284,114,44 | 50 | text |
| crosshair | 準星 | root | 948,588,24,24 | 45 | data_visual |
| survival | 五槽配置範圍 | root | 16,910,340,252 | 35 | container |
| xp | 經驗值條 | root | 640,1024,672,20 | 40 | data_visual |
| hotbar | 快捷欄範圍 | root | 560,1048,816,80 | 40 | container |
| key_help | 原有快捷鍵說明 | root | 560,1144,816,40 | 50 | text |
| active_group | 技能組圓章 | root | 1820,1090,76,76 | 50 | data_visual |
| survival_0 | 溫度 | survival | 0,0,60,252 | 40 | data_visual |
| survival_1 | 飢餓 | survival | 68,0,60,252 | 40 | data_visual |
| survival_2 | 口渴 | survival | 136,0,60,252 | 40 | data_visual |
| survival_3 | 氧氣 | survival | 204,0,60,252 | 40 | data_visual |
| survival_4 | 體力 | survival | 272,0,60,252 | 40 | data_visual |
| hotkey_0 | 1 | hotbar | 72,4,64,64 | 40 | control |
| hotkey_1 | 2 | hotbar | 139,4,64,64 | 40 | control |
| hotkey_2 | 3 | hotbar | 206,4,64,64 | 40 | control |
| hotkey_3 | 4 | hotbar | 273,4,64,64 | 40 | control |
| hotkey_4 | 5 | hotbar | 340,4,64,64 | 40 | control |
| hotkey_5 | 6 | hotbar | 407,4,64,64 | 40 | control |
| hotkey_6 | 7 | hotbar | 474,4,64,64 | 40 | control |
| hotkey_7 | 8 | hotbar | 541,4,64,64 | 40 | control |
| hotkey_8 | 9 | hotbar | 608,4,64,64 | 40 | control |
| hotkey_9 | 0 | hotbar | 675,4,64,64 | 40 | control |
| group_panel | 切換技能組 | root | 740,380,440,420 | 80 | container |
| group_0 | 技能組1 | group_panel | 32,64,376,52 | 90 | control |
| group_1 | 技能組2 | group_panel | 32,128,376,52 | 90 | control |
| group_2 | 技能組3 | group_panel | 32,192,376,52 | 90 | control |
| group_3 | 技能組4 | group_panel | 32,256,376,52 | 90 | control |
| group_4 | 技能組5 | group_panel | 32,320,376,52 | 90 | control |

- 只類推B薄框；五組與V關閉保留。

## 12 形狀與大小｜B

參考：[B_12_shape.png](styles/B/B_12_shape.png)；[JSON](layout/screens/12.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| hpmp | HP血液／MP環 | root | 12,8,192,192 | 40 | data_visual |
| counter | 原計數 | root | 16,208,80,44 | 50 | text |
| left_panel | 左側原面板 | root | 64,410,230,342 | 30 | container |
| minimap | 小地圖 | root | 1740,16,124,124 | 40 | data_visual |
| clock | 世界日期時間 | root | 1410,16,330,44 | 50 | text |
| money | 金錢 | root | 1790,284,114,44 | 50 | text |
| crosshair | 準星 | root | 948,588,24,24 | 45 | data_visual |
| survival | 五槽配置範圍 | root | 16,910,340,252 | 35 | container |
| xp | 經驗值條 | root | 640,1024,672,20 | 40 | data_visual |
| hotbar | 快捷欄範圍 | root | 560,1048,816,80 | 40 | container |
| key_help | 原有快捷鍵說明 | root | 560,1144,816,40 | 50 | text |
| active_group | 技能組圓章 | root | 1820,1090,76,76 | 50 | data_visual |
| survival_0 | 溫度 | survival | 0,0,60,252 | 40 | data_visual |
| survival_1 | 飢餓 | survival | 68,0,60,252 | 40 | data_visual |
| survival_2 | 口渴 | survival | 136,0,60,252 | 40 | data_visual |
| survival_3 | 氧氣 | survival | 204,0,60,252 | 40 | data_visual |
| survival_4 | 體力 | survival | 272,0,60,252 | 40 | data_visual |
| hotkey_0 | 1 | hotbar | 72,4,64,64 | 40 | control |
| hotkey_1 | 2 | hotbar | 139,4,64,64 | 40 | control |
| hotkey_2 | 3 | hotbar | 206,4,64,64 | 40 | control |
| hotkey_3 | 4 | hotbar | 273,4,64,64 | 40 | control |
| hotkey_4 | 5 | hotbar | 340,4,64,64 | 40 | control |
| hotkey_5 | 6 | hotbar | 407,4,64,64 | 40 | control |
| hotkey_6 | 7 | hotbar | 474,4,64,64 | 40 | control |
| hotkey_7 | 8 | hotbar | 541,4,64,64 | 40 | control |
| hotkey_8 | 9 | hotbar | 608,4,64,64 | 40 | control |
| hotkey_9 | 0 | hotbar | 675,4,64,64 | 40 | control |
| shape_panel | 形狀工具框 | root | 780,330,360,520 | 80 | container |
| shape_title | 形狀選擇／N關閉 | shape_panel | 24,28,312,42 | 100 | text |
| shape_0 | 單格 | shape_panel | 32,90,144,50 | 100 | control |
| shape_1 | 立方 | shape_panel | 184,90,144,50 | 100 | control |
| shape_2 | 球形 | shape_panel | 32,148,144,50 | 100 | control |
| shape_3 | 圓柱 | shape_panel | 184,148,144,50 | 100 | control |
| shape_4 | 平面 | shape_panel | 32,206,144,50 | 100 | control |
| size_title | 大小（格） | shape_panel | 24,290,312,44 | 100 | text |
| size_0 | 0.5 | shape_panel | 24,352,72,56 | 100 | control |
| size_1 | 1 | shape_panel | 104,352,72,56 | 100 | control |
| size_2 | 2 | shape_panel | 184,352,72,56 | 100 | control |
| size_3 | 3 | shape_panel | 264,352,72,56 | 100 | control |
| current | 目前形狀與大小 | shape_panel | 24,440,312,40 | 100 | text |


## 13 地圖｜B

參考：[B_13_map.png](styles/B/B_13_map.png)；[JSON](layout/screens/13.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| hpmp | HP血液／MP環 | root | 12,8,192,192 | 40 | data_visual |
| counter | 原計數 | root | 16,208,80,44 | 50 | text |
| left_panel | 左側原面板 | root | 64,410,230,342 | 30 | container |
| minimap | 小地圖 | root | 1740,16,124,124 | 40 | data_visual |
| clock | 世界日期時間 | root | 1410,16,330,44 | 50 | text |
| money | 金錢 | root | 1790,284,114,44 | 50 | text |
| crosshair | 準星 | root | 948,588,24,24 | 45 | data_visual |
| survival | 五槽配置範圍 | root | 16,910,340,252 | 35 | container |
| xp | 經驗值條 | root | 640,1024,672,20 | 40 | data_visual |
| hotbar | 快捷欄範圍 | root | 560,1048,816,80 | 40 | container |
| key_help | 原有快捷鍵說明 | root | 560,1144,816,40 | 50 | text |
| active_group | 技能組圓章 | root | 1820,1090,76,76 | 50 | data_visual |
| survival_0 | 溫度 | survival | 0,0,60,252 | 40 | data_visual |
| survival_1 | 飢餓 | survival | 68,0,60,252 | 40 | data_visual |
| survival_2 | 口渴 | survival | 136,0,60,252 | 40 | data_visual |
| survival_3 | 氧氣 | survival | 204,0,60,252 | 40 | data_visual |
| survival_4 | 體力 | survival | 272,0,60,252 | 40 | data_visual |
| hotkey_0 | 1 | hotbar | 72,4,64,64 | 40 | control |
| hotkey_1 | 2 | hotbar | 139,4,64,64 | 40 | control |
| hotkey_2 | 3 | hotbar | 206,4,64,64 | 40 | control |
| hotkey_3 | 4 | hotbar | 273,4,64,64 | 40 | control |
| hotkey_4 | 5 | hotbar | 340,4,64,64 | 40 | control |
| hotkey_5 | 6 | hotbar | 407,4,64,64 | 40 | control |
| hotkey_6 | 7 | hotbar | 474,4,64,64 | 40 | control |
| hotkey_7 | 8 | hotbar | 541,4,64,64 | 40 | control |
| hotkey_8 | 9 | hotbar | 608,4,64,64 | 40 | control |
| hotkey_9 | 0 | hotbar | 675,4,64,64 | 40 | control |
| map_panel | 地圖外框 | root | 440,230,1040,760 | 80 | container |
| map_heading | 地圖及操作提示 | map_panel | 32,28,976,44 | 100 | text |
| map_data | 真實地圖內容 | map_panel | 32,92,976,500 | 90 | data_visual |
| zoom_out | 縮小 | map_panel | 32,616,72,48 | 100 | control |
| zoom_label | 縮放倍率 | map_panel | 112,616,104,48 | 100 | text |
| zoom_in | 放大 | map_panel | 224,616,72,48 | 100 | control |
| locate | 回到我的位置 | map_panel | 316,616,260,48 | 100 | control |
| mark | 新增標記 | map_panel | 596,616,260,48 | 100 | control |
| map_legend | 原座標與圖例 | map_panel | 32,686,976,48 | 100 | text |


## 14 T個人資訊｜A

參考：[A_14_personal-panel.png](styles/A/A_14_personal-panel.png)；[JSON](layout/screens/14.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| t_panel | T面板A範圍 | root | 32,24,1856,1152 | 20 | container |
| t_header | T頂部頁籤列 | t_panel | 0,0,1856,76 | 30 | container |
| tab_0 | 個人資訊面板 | t_header | 24,12,244,52 | 50 | control |
| tab_1 | 職業能力 | t_header | 276,12,244,52 | 50 | control |
| tab_2 | 技能創建空間 | t_header | 528,12,244,52 | 50 | control |
| tab_3 | 內部空間 | t_header | 780,12,244,52 | 50 | control |
| utility_0 | 引導 | t_header | 1556,12,88,52 | 50 | control |
| utility_1 | 圖鑑 | t_header | 1652,12,88,52 | 50 | control |
| utility_2 | 設定 | t_header | 1748,12,88,52 | 50 | control |
| stats_panel | 個人資訊內容框 | t_panel | 24,104,344,476 | 30 | container |
| stats_text | 既有角色數值 | stats_panel | 20,24,304,428 | 50 | text |
| reserved | 其餘內容空間，不添功能 | t_panel | 392,104,1440,1024 | 25 | reserved |

- 數值區使用垂直捲動以容納完整資料；不縮成不可讀小字。空白區不是新增人物／雷達圖的授權。

## 15 T技能創建空間｜A

參考：[A_15_skill-space.png](styles/A/A_15_skill-space.png)；[JSON](layout/screens/15.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| t_panel | T面板A範圍 | root | 32,24,1856,1152 | 20 | container |
| t_header | T頂部頁籤列 | t_panel | 0,0,1856,76 | 30 | container |
| tab_0 | 個人資訊面板 | t_header | 24,12,244,52 | 50 | control |
| tab_1 | 職業能力 | t_header | 276,12,244,52 | 50 | control |
| tab_2 | 技能創建空間 | t_header | 528,12,244,52 | 50 | control |
| tab_3 | 內部空間 | t_header | 780,12,244,52 | 50 | control |
| utility_0 | 引導 | t_header | 1556,12,88,52 | 50 | control |
| utility_1 | 圖鑑 | t_header | 1652,12,88,52 | 50 | control |
| utility_2 | 設定 | t_header | 1748,12,88,52 | 50 | control |
| space_toolbar | 技能創建子列 | t_panel | 16,88,1824,64 | 30 | container |
| space_label | 技能創建空間 | space_toolbar | 16,8,300,48 | 50 | text |
| space_help | 點擊圓球編輯技能／E關閉 | space_toolbar | 1310,8,490,48 | 50 | text |
| space_canvas | 技能球畫布 | t_panel | 16,168,1824,912 | 25 | container |
| add_skill | 新增技能圓球 | space_canvas | 32,260,280,280 | 40 | control |
| capacity | 主動／被動上限 | t_panel | 32,1096,600,36 | 50 | text |
| space_page_0 | 1 | space_toolbar | 332,12,40,40 | 50 | control |
| space_page_1 | 2 | space_toolbar | 380,12,40,40 | 50 | control |
| space_page_2 | 3 | space_toolbar | 428,12,40,40 | 50 | control |
| space_page_3 | 4 | space_toolbar | 476,12,40,40 | 50 | control |
| space_page_4 | 5 | space_toolbar | 524,12,40,40 | 50 | control |

- 技能球位置其餘依實際資料，不把圖上的單球當固定上限。新增圓球280是點擊控制項，外暈另加24不擴大命中區。

## 16 編輯器錯誤狀態｜A

參考：[A_17_energy-picker.png](styles/A/A_17_energy-picker.png)；[JSON](layout/screens/16.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| toolbar | 編輯器頂列 | root | 0,48,1920,72 | 25 | container |
| back | 返回 | toolbar | 16,12,56,44 | 40 | control |
| skill_name | 技能整構名稱 | toolbar | 88,12,320,44 | 40 | control |
| name_help | 名稱說明 | toolbar | 420,12,52,44 | 40 | control |
| energy_mode | 能量模式 | toolbar | 600,0,72,72 | 40 | control |
| undo | 復原 | toolbar | 952,12,56,44 | 40 | control |
| redo | 重做 | toolbar | 1016,12,56,44 | 40 | control |
| stages | 階段指示 | toolbar | 1112,16,144,36 | 45 | data_visual |
| examples | 範例 | toolbar | 1260,12,100,44 | 40 | control |
| example_help | 範例說明 | toolbar | 1372,12,52,44 | 40 | control |
| palette | 左側圖騰庫 | root | 0,132,400,988 | 25 | container |
| palette_tab_0 | 圖騰 | palette | 24,16,176,56 | 40 | control |
| palette_tab_1 | 刻印 | palette | 200,16,176,56 | 40 | control |
| collapse | 折疊圖騰庫 | root | 400,142,32,72 | 40 | control |
| node_canvas | 節點編輯視野 | root | 432,144,1000,880 | 25 | container |
| summary | 右側摘要區 | root | 1448,64,448,960 | 30 | container |
| point_circle | 能力點 | summary | 160,0,144,144 | 45 | data_visual |
| max_level | 最高解鎖 | summary | 80,148,288,44 | 50 | text |
| mp_label | MP消耗 | summary | 16,224,248,44 | 50 | text |
| mp | MP值 | summary | 304,224,128,44 | 40 | control |
| status | 成功或錯誤訊息 | summary | 16,284,416,72 | 50 | text |
| summary_heading | 技能整構摘要 | summary | 16,376,416,48 | 50 | text |
| summary_text | 摘要內容 | summary | 16,440,416,420 | 50 | text |
| reset | 重置視角 | root | 432,1080,176,48 | 40 | control |
| zoom | 縮放值 | root | 624,1080,120,48 | 50 | text |
| delete | 刪除區：保留原入口 | root | 1320,1040,100,100 | 40 | control |
| save | 儲存技能整構 | root | 1448,1060,448,72 | 40 | control |
| totem_0 | 能量圖騰 | palette | 32,120,160,144 | 40 | control |
| totem_1 | 定義圖騰 | palette | 216,120,160,144 | 40 | control |
| totem_2 | 如果 | palette | 32,296,160,144 | 40 | control |
| totem_3 | 重複 | palette | 216,296,160,144 | 40 | control |
| totem_4 | 分流 | palette | 32,472,160,144 | 40 | control |
| totem_5 | 執行 | palette | 216,472,160,144 | 40 | control |
| totem_6 | 選擇 | palette | 32,648,160,144 | 40 | control |
| totem_7 | 使用條件 | palette | 216,648,160,144 | 40 | control |
| totem_8 | 改造 | palette | 32,824,160,144 | 40 | control |
| node_energy | 能量節點範例 | node_canvas | 250,250,320,240 | 45 | node |
| node_execute | 執行節點範例 | node_canvas | 250,580,320,160 | 45 | node |

- 能量選單收起。節點位置僅示例fixture，不覆寫使用者已存節點座標或拓撲。狀態顯示原缺MP警告。

## 17 編輯器能量選單｜A

參考：[A_17_energy-picker.png](styles/A/A_17_energy-picker.png)；[JSON](layout/screens/17.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| toolbar | 編輯器頂列 | root | 0,48,1920,72 | 25 | container |
| back | 返回 | toolbar | 16,12,56,44 | 40 | control |
| skill_name | 技能整構名稱 | toolbar | 88,12,320,44 | 40 | control |
| name_help | 名稱說明 | toolbar | 420,12,52,44 | 40 | control |
| energy_mode | 能量模式 | toolbar | 600,0,72,72 | 40 | control |
| undo | 復原 | toolbar | 952,12,56,44 | 40 | control |
| redo | 重做 | toolbar | 1016,12,56,44 | 40 | control |
| stages | 階段指示 | toolbar | 1112,16,144,36 | 45 | data_visual |
| examples | 範例 | toolbar | 1260,12,100,44 | 40 | control |
| example_help | 範例說明 | toolbar | 1372,12,52,44 | 40 | control |
| palette | 左側圖騰庫 | root | 0,132,400,988 | 25 | container |
| palette_tab_0 | 圖騰 | palette | 24,16,176,56 | 40 | control |
| palette_tab_1 | 刻印 | palette | 200,16,176,56 | 40 | control |
| collapse | 折疊圖騰庫 | root | 400,142,32,72 | 40 | control |
| node_canvas | 節點編輯視野 | root | 432,144,1000,880 | 25 | container |
| summary | 右側摘要區 | root | 1448,64,448,960 | 30 | container |
| point_circle | 能力點 | summary | 160,0,144,144 | 45 | data_visual |
| max_level | 最高解鎖 | summary | 80,148,288,44 | 50 | text |
| mp_label | MP消耗 | summary | 16,224,248,44 | 50 | text |
| mp | MP值 | summary | 304,224,128,44 | 40 | control |
| status | 成功或錯誤訊息 | summary | 16,284,416,72 | 50 | text |
| summary_heading | 技能整構摘要 | summary | 16,376,416,48 | 50 | text |
| summary_text | 摘要內容 | summary | 16,440,416,420 | 50 | text |
| reset | 重置視角 | root | 432,1080,176,48 | 40 | control |
| zoom | 縮放值 | root | 624,1080,120,48 | 50 | text |
| delete | 刪除區：保留原入口 | root | 1320,1040,100,100 | 40 | control |
| save | 儲存技能整構 | root | 1448,1060,448,72 | 40 | control |
| totem_0 | 能量圖騰 | palette | 32,120,160,144 | 40 | control |
| totem_1 | 定義圖騰 | palette | 216,120,160,144 | 40 | control |
| totem_2 | 如果 | palette | 32,296,160,144 | 40 | control |
| totem_3 | 重複 | palette | 216,296,160,144 | 40 | control |
| totem_4 | 分流 | palette | 32,472,160,144 | 40 | control |
| totem_5 | 執行 | palette | 216,472,160,144 | 40 | control |
| totem_6 | 選擇 | palette | 32,648,160,144 | 40 | control |
| totem_7 | 使用條件 | palette | 216,648,160,144 | 40 | control |
| totem_8 | 改造 | palette | 32,824,160,144 | 40 | control |
| node_energy | 能量節點範例 | node_canvas | 250,250,320,240 | 45 | node |
| node_execute | 執行節點範例 | node_canvas | 250,580,320,160 | 45 | node |
| picker | 能量類型選單 | root | 1026,394,360,700 | 70 | container |
| picker_content | 類型列表可捲動 | picker | 24,24,312,652 | 75 | container |
| mana_0 | 武道 | picker_content | 0,0,100,100 | 90 | control |
| mana_1 | 仙道 | picker_content | 106,0,100,100 | 90 | control |
| mana_2 | 法道 | picker_content | 212,0,100,100 | 90 | control |
| mana_3 | 意道 | picker_content | 0,108,100,100 | 90 | control |
| mana_4 | 魂道 | picker_content | 106,108,100,100 | 90 | control |
| mana_5 | 詭道 | picker_content | 212,108,100,100 | 90 | control |
| mana_6 | 魔法 | picker_content | 0,216,100,100 | 90 | control |
| mana_7 | 妖力 | picker_content | 106,216,100,100 | 90 | control |
| mana_8 | 奧術 | picker_content | 212,216,100,100 | 90 | control |
| mana_9 | 神聖力 | picker_content | 0,324,100,100 | 90 | control |
| mana_10 | 源能 | picker_content | 106,324,100,100 | 90 | control |
| mana_11 | 星能 | picker_content | 212,324,100,100 | 90 | control |
| mana_12 | 技能 | picker_content | 0,432,100,100 | 90 | control |
| mana_13 | 職業 | picker_content | 106,432,100,100 | 90 | control |
| mana_14 | 超能 | picker_content | 212,432,100,100 | 90 | control |
| mana_15 | 神力 | picker_content | 0,540,100,100 | 90 | control |
| mana_16 | 概念 | picker_content | 106,540,100,100 | 90 | control |
| mana_17 | 導能 | picker_content | 212,540,100,100 | 90 | control |

- picker座標是此示例開啟位置；實際錨定被點節點右緣+24，上緣同節點，超出編輯器邊界時向左翻轉。選單不能覆蓋右側摘要與底部儲存。類型以真資料為準，不固定此18項。

## 18 編輯器已儲存｜A

參考：[A_17_energy-picker.png](styles/A/A_17_energy-picker.png)；[JSON](layout/screens/18.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| dream | 夢境背景 | root | 0,0,1920,1200 | 0 | decoration |
| top_mist | 頂霧 | root | 0,0,1920,100 | 5 | decoration |
| ink_left | 左下筆勢 | root | 0,950,960,250 | 5 | decoration |
| ink_right | 右下筆勢 | root | 960,950,960,250 | 5 | decoration |
| toolbar | 編輯器頂列 | root | 0,48,1920,72 | 25 | container |
| back | 返回 | toolbar | 16,12,56,44 | 40 | control |
| skill_name | 技能整構名稱 | toolbar | 88,12,320,44 | 40 | control |
| name_help | 名稱說明 | toolbar | 420,12,52,44 | 40 | control |
| energy_mode | 能量模式 | toolbar | 600,0,72,72 | 40 | control |
| undo | 復原 | toolbar | 952,12,56,44 | 40 | control |
| redo | 重做 | toolbar | 1016,12,56,44 | 40 | control |
| stages | 階段指示 | toolbar | 1112,16,144,36 | 45 | data_visual |
| examples | 範例 | toolbar | 1260,12,100,44 | 40 | control |
| example_help | 範例說明 | toolbar | 1372,12,52,44 | 40 | control |
| palette | 左側圖騰庫 | root | 0,132,400,988 | 25 | container |
| palette_tab_0 | 圖騰 | palette | 24,16,176,56 | 40 | control |
| palette_tab_1 | 刻印 | palette | 200,16,176,56 | 40 | control |
| collapse | 折疊圖騰庫 | root | 400,142,32,72 | 40 | control |
| node_canvas | 節點編輯視野 | root | 432,144,1000,880 | 25 | container |
| summary | 右側摘要區 | root | 1448,64,448,960 | 30 | container |
| point_circle | 能力點 | summary | 160,0,144,144 | 45 | data_visual |
| max_level | 最高解鎖 | summary | 80,148,288,44 | 50 | text |
| mp_label | MP消耗 | summary | 16,224,248,44 | 50 | text |
| mp | MP值 | summary | 304,224,128,44 | 40 | control |
| status | 成功或錯誤訊息 | summary | 16,284,416,72 | 50 | text |
| summary_heading | 技能整構摘要 | summary | 16,376,416,48 | 50 | text |
| summary_text | 摘要內容 | summary | 16,440,416,420 | 50 | text |
| reset | 重置視角 | root | 432,1080,176,48 | 40 | control |
| zoom | 縮放值 | root | 624,1080,120,48 | 50 | text |
| delete | 刪除區：保留原入口 | root | 1320,1040,100,100 | 40 | control |
| save | 儲存技能整構 | root | 1448,1060,448,72 | 40 | control |
| totem_0 | 能量圖騰 | palette | 32,120,160,144 | 40 | control |
| totem_1 | 定義圖騰 | palette | 216,120,160,144 | 40 | control |
| totem_2 | 如果 | palette | 32,296,160,144 | 40 | control |
| totem_3 | 重複 | palette | 216,296,160,144 | 40 | control |
| totem_4 | 分流 | palette | 32,472,160,144 | 40 | control |
| totem_5 | 執行 | palette | 216,472,160,144 | 40 | control |
| totem_6 | 選擇 | palette | 32,648,160,144 | 40 | control |
| totem_7 | 使用條件 | palette | 216,648,160,144 | 40 | control |
| totem_8 | 改造 | palette | 32,824,160,144 | 40 | control |
| node_energy | 能量節點範例 | node_canvas | 250,250,320,240 | 45 | node |
| node_execute | 執行節點範例 | node_canvas | 250,580,320,160 | 45 | node |
| saved_toast | 已儲存「12345」 | root | 1120,144,320,56 | 80 | text |

- 名稱顯示真資料12345；選單關閉。提示不佔版面流，不搬動節點。

## 19 HUD帶技能組圓章｜B

參考：[B_10_hud-explore_v2.png](styles/B/B_10_hud-explore_v2.png)；[JSON](layout/screens/19.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| hpmp | HP血液／MP環 | root | 12,8,192,192 | 40 | data_visual |
| counter | 原計數 | root | 16,208,80,44 | 50 | text |
| left_panel | 左側原面板 | root | 64,410,230,342 | 30 | container |
| minimap | 小地圖 | root | 1740,16,124,124 | 40 | data_visual |
| clock | 世界日期時間 | root | 1410,16,330,44 | 50 | text |
| money | 金錢 | root | 1790,284,114,44 | 50 | text |
| crosshair | 準星 | root | 948,588,24,24 | 45 | data_visual |
| survival | 五槽配置範圍 | root | 16,910,340,252 | 35 | container |
| xp | 經驗值條 | root | 640,1024,672,20 | 40 | data_visual |
| hotbar | 快捷欄範圍 | root | 560,1048,816,80 | 40 | container |
| key_help | 原有快捷鍵說明 | root | 560,1144,816,40 | 50 | text |
| active_group | 技能組圓章 | root | 1820,1090,76,76 | 50 | data_visual |
| survival_0 | 溫度 | survival | 0,0,60,252 | 40 | data_visual |
| survival_1 | 飢餓 | survival | 68,0,60,252 | 40 | data_visual |
| survival_2 | 口渴 | survival | 136,0,60,252 | 40 | data_visual |
| survival_3 | 氧氣 | survival | 204,0,60,252 | 40 | data_visual |
| survival_4 | 體力 | survival | 272,0,60,252 | 40 | data_visual |
| hotkey_0 | 1 | hotbar | 72,4,64,64 | 40 | control |
| hotkey_1 | 2 | hotbar | 139,4,64,64 | 40 | control |
| hotkey_2 | 3 | hotbar | 206,4,64,64 | 40 | control |
| hotkey_3 | 4 | hotbar | 273,4,64,64 | 40 | control |
| hotkey_4 | 5 | hotbar | 340,4,64,64 | 40 | control |
| hotkey_5 | 6 | hotbar | 407,4,64,64 | 40 | control |
| hotkey_6 | 7 | hotbar | 474,4,64,64 | 40 | control |
| hotkey_7 | 8 | hotbar | 541,4,64,64 | 40 | control |
| hotkey_8 | 9 | hotbar | 608,4,64,64 | 40 | control |
| hotkey_9 | 0 | hotbar | 675,4,64,64 | 40 | control |

- 與10共用，active_group綁目前組號，不重做另一套HUD。

## NPC NPC圓點互動｜B

參考：[B_NPC_basis.png](styles/B/B_NPC_basis.png)；[JSON](layout/screens/NPC.json)。

| id | 內容 | parent | x,y,w,h | z | 類型 |
| --- | --- | --- | --- | --- | --- |
| hpmp | HP血液／MP環 | root | 12,8,192,192 | 40 | data_visual |
| counter | 原計數 | root | 16,208,80,44 | 50 | text |
| left_panel | 左側原面板 | root | 64,410,230,342 | 30 | container |
| minimap | 小地圖 | root | 1740,16,124,124 | 40 | data_visual |
| clock | 世界日期時間 | root | 1410,16,330,44 | 50 | text |
| money | 金錢 | root | 1790,284,114,44 | 50 | text |
| crosshair | 準星 | root | 948,588,24,24 | 45 | data_visual |
| survival | 五槽配置範圍 | root | 16,910,340,252 | 35 | container |
| xp | 經驗值條 | root | 640,1024,672,20 | 40 | data_visual |
| hotbar | 快捷欄範圍 | root | 560,1048,816,80 | 40 | container |
| key_help | 原有快捷鍵說明 | root | 560,1144,816,40 | 50 | text |
| active_group | 技能組圓章 | root | 1820,1090,76,76 | 50 | data_visual |
| survival_0 | 溫度 | survival | 0,0,60,252 | 40 | data_visual |
| survival_1 | 飢餓 | survival | 68,0,60,252 | 40 | data_visual |
| survival_2 | 口渴 | survival | 136,0,60,252 | 40 | data_visual |
| survival_3 | 氧氣 | survival | 204,0,60,252 | 40 | data_visual |
| survival_4 | 體力 | survival | 272,0,60,252 | 40 | data_visual |
| hotkey_0 | 1 | hotbar | 72,4,64,64 | 40 | control |
| hotkey_1 | 2 | hotbar | 139,4,64,64 | 40 | control |
| hotkey_2 | 3 | hotbar | 206,4,64,64 | 40 | control |
| hotkey_3 | 4 | hotbar | 273,4,64,64 | 40 | control |
| hotkey_4 | 5 | hotbar | 340,4,64,64 | 40 | control |
| hotkey_5 | 6 | hotbar | 407,4,64,64 | 40 | control |
| hotkey_6 | 7 | hotbar | 474,4,64,64 | 40 | control |
| hotkey_7 | 8 | hotbar | 541,4,64,64 | 40 | control |
| hotkey_8 | 9 | hotbar | 608,4,64,64 | 40 | control |
| hotkey_9 | 0 | hotbar | 675,4,64,64 | 40 | control |
| npc_layer | NPC互動範圍 | root | 560,160,800,860 | 70 | container |
| npc_center | NPC中央圓 | npc_layer | 195,225,410,410 | 80 | container |
| npc_name | NPC身分 | npc_center | 32,278,346,52 | 100 | text |
| npc_portrait | 抽象人形佔位／真NPC內容 | npc_center | 100,64,210,190 | 90 | data_visual |
| npc_orbit | 環形裝飾 | npc_layer | 60,90,680,680 | 75 | decoration |
| npc_action_0 | 對話 | npc_layer | 334.0,54.0,132,132 | 100 | control |
| npc_action_1 | 交易 | npc_layer | 501.6,103.21,132,132 | 100 | control |
| npc_action_2 | 任務 | npc_layer | 615.99,235.22,132,132 | 100 | control |
| npc_action_3 | 送禮 | npc_layer | 640.84,408.12,132,132 | 100 | control |
| npc_action_4 | 探查 | npc_layer | 568.28,567.01,132,132 | 100 | control |
| npc_action_5 | 切磋 | npc_layer | 421.34,661.44,132,132 | 100 | control |
| npc_action_6 | 威脅 | npc_layer | 246.66,661.44,132,132 | 100 | control |
| npc_action_7 | 偷竊 | npc_layer | 99.72,567.01,132,132 | 100 | control |
| npc_action_8 | 邀請同行 | npc_layer | 27.16,408.12,132,132 | 100 | control |
| npc_action_9 | 打聽消息 | npc_layer | 52.01,235.22,132,132 | 100 | control |
| npc_action_10 | 離開 | npc_layer | 166.4,103.21,132,132 | 100 | control |

- 十一圓點位置公式固定；文字最多兩行；任務停用。原對話功能與順序若現行程式不同先核對，不擅自改綁定。

## 僅風格板，不建立可點擊配置

A_open-dream、A_cloud-ink、A_editor-basis為配色／筆觸／節點質感依據。B三張detail為材質參考，B舊HUD已被v2取代。不得把上述當新增功能畫面或拿局部近圖的比例反推資料值。
