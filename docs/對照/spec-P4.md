# spec-P4：原型 docs/網頁原型/index.html 第 801–1100 行規格摘要

格式：行號｜函式或常數｜行為或值｜意義或用途。數字與顏色照原文抄（原文的浮點寫成 5.500、4.500 這類三位小數，圖示座標此處不抄）。圖示只列 key 與形狀種類。

## 一、MICON（MP 類型圖示，801–819）

801｜const MICON｜物件，key＝MP 類型 id，值＝SVG 內層字串（viewBox 24x24 內的 path／circle／ellipse）｜MP（魔力）類型圖示表
802｜MICON.wu_dao｜path×1（兩條對角線加箭頭角）｜武道
803｜MICON.xian_dao｜path×1（折線）＋circle×1（cx=17 cy=6 r=2）｜仙道
804｜MICON.fa_dao｜path×1（月牙形弧）｜法道
805｜MICON.yi_dao｜path×1（眼形）＋circle×1（cx=12 cy=12 r=3）｜異道
806｜MICON.hun_dao｜path×1（幽靈外形加兩點眼）｜魂道
807｜MICON.gui_dao｜path×1（螺旋弧）｜鬼道
808｜MICON.mo_fa｜path×1（魔杖加星芒）｜魔法
809｜MICON.yao_li｜path×1（獸頭形加兩點眼）｜妖力
810｜MICON.ao_shu｜path×1（上下交疊兩個三角形）｜奧術
811｜MICON.shen_sheng｜path×1（十字）＋ellipse×1（cx=12 cy=4 rx=4 ry=1.500，光環）｜神聖
812｜MICON.yuan_neng｜path×1（菱形寶石加刻面線）｜源能
813｜MICON.xing_neng｜path×1（五角星）｜星能
814｜MICON.ji_neng｜path×1（三層疊片）｜技能
815｜MICON.zhi_ye｜path×1（盾形）｜職業
816｜MICON.chao_neng｜path×1（閃電）｜超能
817｜MICON.shen_li｜circle×1（cx=12 cy=12 r=4）＋path×1（八條放射短線）｜神力
818｜MICON.gai_nian｜path×1（∞ 狀雙波浪）｜概念
819｜MICON.xun_neng｜circle×1（cx=12 cy=12 r=9）＋path×1（羅盤指針）｜巡能；MICON 共 18 個 key，到此結束（行尾 `};`）
820｜const MCOL｜MP 類型→RGB 字串（供 rgb()/rgba() 組色）：wu_dao '255,120,90'；xian_dao '130,230,200'；fa_dao '190,150,255'；yi_dao '120,200,255'；hun_dao '170,255,220'；gui_dao '210,100,200'；mo_fa '255,150,255'；yao_li '255,170,90'；ao_shu '120,150,255'；shen_sheng '255,240,160'；yuan_neng '110,240,255'；xing_neng '255,225,120'；ji_neng '200,210,230'；zhi_ye '160,190,255'；chao_neng '255,255,120'；shen_li '255,200,80'；gai_nian '230,230,255'；xun_neng '120,255,170'｜每種 MP 的代表色（能量圖騰光暈、火花顏色）
821｜const prevMana={}｜記錄每個能量節點上次渲染時的 mana.join()｜用來偵測 MP 變更以觸發旋轉與火花特效

## 二、ICON（主圖示表，823–881）

823｜const ICON={｜物件開頭，key＝圖示 id｜行動／流程／選項等圖示
824｜act_summon｜circle×1（r=9）＋path×1（三角形）｜行動：召喚
825｜act_area｜path×1（三層同心半弧加底線）｜行動：範圍
826｜act_projectile｜path×1（斜箭頭）｜行動：投射物
827｜act_technique｜path×1（劍形斜線加護手）｜行動：招式
828｜act_technique_shield｜path×1（盾形加十字）｜行動：招式（護盾）
829｜act_passive_continuous｜circle×1（cx=12 cy=12 r=2）＋path×1（四條對稱弧波）｜被動：持續
830｜act_passive_switch｜rect×1（x=3 y=8 width=18 height=8 rx=4）＋circle×1（cx=16 cy=12 r=2.5）｜被動：開關
831｜act_morph_speed｜path×1（雙箭頭 >>）｜變身：加速
832｜act_morph_flight｜path×1（翼形）｜變身：飛行
833｜act_morph_invisible｜path×1（眼形加斜線）｜變身：隱形
834｜act_morph_strengthen｜path×1（上箭頭加底線）｜變身：強化
835｜act_morph_possession｜path×1（頭與肩）｜變身：附身
836｜act_dash｜path×1（速度線加右箭頭）｜衝刺
837｜act_teleport｜circle×1（r=3）＋path×1（八條放射線）｜傳送
838｜act_dodge｜path×1（弧線加箭頭）｜閃避
839｜act_portal｜path×1（拱門雙層）｜傳送門
840｜act_domain_barrier｜path×1（半圓丘加三條放射線）｜領域：結界
841｜act_domain_terrain｜path×1（山形）｜領域：地形
842｜act_domain_weather｜path×1（雲加閃電）｜領域：天氣
843｜flow_setvar｜path×1（方括號加橫線）｜流程：設變數
844｜flow_setprop｜path×1（人頭加加號）｜流程：設屬性
845｜flow_wait｜path×1（沙漏）｜流程：等待
846｜flow_broadcast｜circle×1（cx=12 cy=12 r=1.5）＋path×1（四條對稱弧波）｜流程：廣播
847｜flow_anchor｜path×1（錨形）｜流程：錨點
848｜flow_rewind｜path×1（雙左三角）｜流程：倒帶
849｜flow_end｜rect×1（x=5 y=5 width=14 height=14 rx=2）｜流程：結束
850｜flow_loopctl｜path×1（箭頭加豎線）｜流程：迴圈控制
851｜flow_call｜path×1（書頁加三角）｜流程：呼叫
852｜flow_cast｜path×1（魔杖加四芒星）｜流程：施放
853｜'act_summon:minion'｜path×1（火滴形）｜召喚：小兵
854｜'act_summon:turret'｜path×1（砲塔）｜召喚：砲台
855｜'act_summon:guardian'｜path×1（盾形）｜召喚：守衛
856｜'act_summon:weapon'｜path×1（劍形）｜召喚：武器
857｜'act_summon:building'｜path×1（房屋）｜召喚：建築
858｜'act_summon:vehicle'｜path×1（車身），其內含兩個輪廓圓弧（以 path 弧畫輪子）｜召喚：載具
859｜'act_area:fan'｜path×1（扇形）｜範圍：扇形
860｜'act_area:around'｜circle×2（r=8、r=2）｜範圍：周圍
861｜'act_area:distant'｜circle×1（r=8）＋path×1（十字）｜範圍：遠處
862｜'act_area:beam'｜path×1（三條橫線）｜範圍：光束
863｜'act_projectile:energy'｜circle×1（r=4）＋path×1（八條放射線）｜投射物：能量
864｜'act_projectile:physical'｜path×1（不規則石塊）｜投射物：物理
865｜'act_technique:sword'｜path×1（劍形）｜招式：劍
866｜'act_technique:punch'｜path×1（拳頭）｜招式：拳
867｜'flow_loopctl:break'｜path×1（同 flow_loopctl）｜迴圈控制：跳出
868｜'flow_loopctl:continue'｜path×1（三角加豎線）｜迴圈控制：繼續
869｜'tr:WhileTrue'、'tr:RisingEdge'、'tr:FallingEdge'、'tr:FirstTrue'｜各 path×1（方波、上升緣、下降緣、旗形）｜If 觸發模式圖示（同一行寫四個 key）
870｜'rp:Count'｜path×1（# 字形）｜重複：計次
871｜'rp:While'｜path×1（循環箭頭加勾）｜重複：當真
872｜'rp:Until'｜path×1（循環箭頭加方塊）｜重複：直到
873｜'rp:ForEachNearby'｜path×1（三個小圓加連線）｜重複：對附近每個
874｜'br:Random'｜path×1（骰子加三點）｜分支：隨機
875｜'br:Sequential'｜path×1（右箭頭）｜分支：依序
876｜'br:OddEven'｜path×1（上下箭頭）｜分支：奇偶
877｜count｜path×1（同 rp:Count）｜參數：次數
878｜arms｜path×1（三叉）｜參數：支數
879｜radius｜circle×1（r=9）＋path×1（半徑線）｜參數：半徑
880｜dest｜circle×2（r=8、r=2）＋path×1（四條準星短線）｜參數：目的地（最後一個 key，無尾逗號）
881｜`};`｜ICON 物件結束｜—

## 三、SVG 路徑常數（882–889）

882｜const HEART｜'M12 21s-8-5-8-11a4.5 4.5 0 0 1 8-2.5A4.5 4.5 0 0 1 20 10c0 6-8 11-8 11z'｜心形（血量、HP 消耗、死亡替代用）
883｜const FLAME｜'M12 21a6 6 0 0 1-6-6c0-4 3-5 3-9 3 2 4 4 4 6 1-1 1.5-2 1.5-3 2 2 3.5 4 3.5 6a6 6 0 0 1-6 6z'｜火焰（燒傷、火元素）
884｜const DROP｜'M12 3c4 5 6 8 6 11a6 6 0 0 1-12 0c0-3 2-6 6-11z'｜水滴（流血）
885｜const SKULL｜'M6 14a6 6 0 1 1 12 0v3H6zM9 17v3M12 17v3M15 17v3M9.5 12h.01M14.5 12h.01'｜骷髏（即死）
886｜const BOLT｜'M13 2 5 13h6l-1 9 8-12h-6z'｜閃電（雷元素）
887｜const FLASK｜'M9 3h6M10 3v6l-5 10a2 2 0 0 0 2 3h10a2 2 0 0 0 2-3l-5-10V3M8 15h8'｜燒瓶（MP 消耗）
888｜const SHIELD｜'M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z'｜盾形（無視防禦、無敵）
889｜const INF｜'M12 12c-2-3-3-4-5-4a4 4 0 0 0 0 8c2 0 3-1 5-4 2 3 3 4 5 4a4 4 0 0 0 0-8c-2 0-3 1-5 4z'｜無限符號（法則：無量）

## 四、MODICON（修飾刻印圖示，890–988）

890｜const MODICON={｜物件開頭，註解行 891「傷害」｜修飾刻印圖示表，按顏色分類
892｜white_dmg｜path×1（爆炸星芒）｜白：傷害
893｜white_pen｜path×1（穿透箭頭加方塊）｜白：穿透
894｜white_fixed｜path×1（六角形加兩條橫線）｜白：固定傷害
895｜white_crit｜circle×2（r=8、r=4）＋path×1（斜箭頭）｜白：暴擊
896｜white_multi_hit｜path×1（三條斜線）｜白：多段
897｜white_ignore_def｜path：SHIELD＋'M12 3v5l-2 3 3 2-2 4'（盾加裂痕）｜白：無視防禦
898｜white_ignore_res｜circle×1（r=8，stroke-dasharray="3 3"）＋path×1｜白：無視抗性
899｜（註解）控制｜—｜分類標示
900｜orange_push｜path×1（推出箭頭）｜橘：推
901｜orange_slow｜path×1（半圓錶盤加指針）｜橘：減速
902｜orange_pull｜path×1（雙向內箭頭）＋circle×1（cx=12 cy=12 r=1）｜橘：拉
903｜orange_levitate｜circle×1（cx=12 cy=9 r=5）＋path×1（浮起波紋）｜橘：浮空
904｜orange_pos_swap｜path×1（上下互換箭頭）｜橘：換位
905｜orange_rand_tp｜rect×1（x=3 y=8 width=13 height=13 rx=2，骰子）＋path×1（點與加號）｜橘：隨機傳送
906｜orange_reflect_atk｜path×1（V 形加折返箭頭）｜橘：反射攻擊
907｜orange_charm｜path×1（螺旋）｜橘：魅惑
908｜（註解）改造｜—｜分類標示
909｜blue_multi｜path×1（兩層疊方塊）｜藍：多重
910｜blue_chargeable｜path×1（電池加三格）｜藍：可蓄力
911｜blue_no_interrupt｜path×1（八角形加橫線）｜藍：不可打斷
912｜blue_quick_cancel｜path×1（叉加弧箭頭）｜藍：快速取消
913｜blue_track_trail｜path×1（stroke-dasharray="2 3" 虛線軌跡）＋circle×1（cx=20 cy=14 r=1.800）｜藍：軌跡記錄
914｜blue_track_replay｜path×1（軌跡加回箭頭）｜藍：軌跡回放
915｜（註解）侵略｜—｜分類標示
916｜red_combo_break｜circle×2（cx=6 cy=7 r=2.500、cx=6 cy=17 r=2.500）＋path×1（交叉線）｜紅：打斷連招
917｜red_sense_deprive｜path×1（閉眼加睫毛）｜紅：剝奪感官
918｜red_stack_amplify｜path×1（三層 V 疊加）｜紅：疊加放大
919｜red_effect_steal｜path×1（菱形加彎鉤）｜紅：效果竊取
920｜red_target_replace｜circle×2（cx=6 cy=14 r=3、cx=18 cy=14 r=3）＋path×1（弧箭頭）｜紅：目標替換
921｜red_dot｜path×1（大小兩滴加線）｜紅：持續傷害
922｜red_ability_seal｜circle×1（r=9）＋path×1（斜線）｜紅：封印能力
923｜red_ability_copy｜circle×2（cx=9 r=6；cx=15 r=6 且 stroke-dasharray="3 2.500"）｜紅：複製能力
924｜red_ability_steal｜circle×1（cx=8 cy=8 r=4）＋path×1（斜箭頭）｜紅：奪取能力
925｜（註解）輔助｜—｜分類標示
926｜green_shield｜circle×1（r=9）＋path×1（弧加十字）｜綠：護盾
927｜green_heal｜path×1（粗十字）｜綠：治療
928｜green_death_replace｜path：HEART＋ellipse×1（cx=12 cy=3.200 rx=4 ry=1.300）｜綠：死亡替代
929｜green_dmg_to_heal｜path×1（箭頭轉加號）｜綠：傷害轉治療
930｜green_observe｜circle×1（cx=10 cy=10 r=6）＋path×1（放大鏡柄加十字）｜綠：觀察
931｜green_evasion｜path×1（三條風線）｜綠：閃避
932｜green_lifesteal｜path×1（弧加兩個尖牙）｜綠：吸血
933｜green_reflect｜path×1（雙向箭頭）｜綠：反彈
934｜green_tracking｜circle×1（cx=18 cy=6 r=3）＋path×2（虛線軌跡 stroke-dasharray="3 2.500"＋箭頭）｜綠：追蹤
935｜green_mark｜path×1（旗幟）｜綠：標記
936｜（註解）額外操作｜—｜分類標示
937｜purple_rhythm｜path×1（音符）＋circle×2（cx=6 cy=18 r=3、cx=16 cy=16 r=3）｜紫：節奏
938｜purple_puzzle｜path×1（拼圖塊）｜紫：謎題
939｜purple_bullet_ctrl｜path×1（遊戲手把）｜紫：操控子彈
940｜purple_fps｜circle×2（r=5、r=1）＋path×1（準星短線）｜紫：第一人稱
941｜（註解）限制｜—｜分類標示
942｜yellow_cd｜circle×1（cx=12 cy=13 r=8）＋path×1（指針加頂鈕）｜黃：冷卻
943｜yellow_mp｜path：FLASK｜黃：MP 消耗
944｜yellow_range｜path×1（雙向箭頭加兩端豎線）｜黃：射程
945｜yellow_hp_cost｜path：HEART＋'M12 8l-2 4 3 2-2 4'（心加裂痕）｜黃：HP 消耗
946｜yellow_negative_cost｜circle×1（r=9）＋path×1（下箭頭）｜黃：負面代價
947｜attach_status｜circle×1（r=9）＋path×1（驚嘆號）｜附加：狀態
948｜attach_element｜circle×4（cx=12 cy=5；cx=19 cy=12；cx=12 cy=19；cx=5 cy=12；皆 r=2.500）＋path×1（十字連線）｜附加：元素
949｜attach_law｜path×1（天秤）｜附加：法則
950｜（註解）附加狀態選項｜—｜分類標示
951｜'attach_status:暈眩'｜path×1（三顆小星）｜暈眩
952｜'attach_status:燒傷'｜path：FLAME｜燒傷
953｜'attach_status:流血'｜path：DROP｜流血
954｜'attach_status:石化'｜path×1（岩塊）｜石化
955｜'attach_status:恐懼'｜circle×1（r=9）＋path×1（眼加張口，含弧命令 `a2 2.500 1 0 .01 0`）｜恐懼
956｜'attach_status:麻痺'｜circle×1（r=9）＋path×1（閃電）｜麻痺
957｜'attach_status:結凍'｜path×1（雪花）｜結凍
958｜'attach_status:即死'｜path：SKULL｜即死
959｜'attach_status:霸體'｜path×1（八邊金剛形）｜霸體
960｜'attach_status:無敵'｜path：SHIELD＋'M12 8l1.500 3 3 .5-2.200 2 .6 3-2.900-1.600-2.900 1.600.6-3-2.200-2 3-.5z'（盾加星）｜無敵
961｜（註解）附加元素選項｜—｜分類標示
962｜'attach_element:金'｜path×1（金條）｜金
963｜'attach_element:木'｜path×1（樹）｜木
964｜'attach_element:水'｜path×1（雙波浪）｜水
965｜'attach_element:火'｜path：FLAME｜火
966｜'attach_element:土'｜path×1（山丘）｜土
967｜'attach_element:冰'｜path×1（冰晶）｜冰
968｜'attach_element:風'｜path×1（漸縮橫線）｜風
969｜'attach_element:光'｜circle×1（r=4）＋path×1（八條放射線）｜光
970｜'attach_element:暗'｜circle×1（r=8）＋path×1（半圓，帶 fill="#f9e7b0"）｜暗（此圖示唯一帶填色的 path）
971｜'attach_element:雷'｜path：BOLT｜雷
972｜'attach_element:毒'｜circle×3（cx=9 cy=15 r=4；cx=16 cy=8 r=3；cx=17 cy=18 r=2）｜毒（氣泡）
973｜（註解）附加法則選項｜—｜分類標示
974｜'attach_law:時間'｜path×1（沙漏）｜時間
975｜'attach_law:空間'｜path×1（立方體）｜空間
976｜'attach_law:造化'｜circle×1（r=10）＋path×1（嫩芽）｜造化
977｜'attach_law:因果'｜path×1（鎖鏈）｜因果
978｜'attach_law:輪迴'｜path×1（雙循環箭頭）｜輪迴
979｜'attach_law:生死'｜path×1（十字加葉形）｜生死
980｜'attach_law:靈魂'｜path×1（雙翼）｜靈魂
981｜'attach_law:陰陽'｜circle×1（r=9）＋path×1（S 曲線加兩點）｜陰陽
982｜'attach_law:極點'｜path×1（四芒星）｜極點
983｜'attach_law:無量'｜path：INF｜無量
984｜'attach_law:創造'｜path×1（鉛筆）｜創造
985｜'attach_law:次元'｜rect×2（x=4 y=4 width=12 height=12；x=8 y=8 width=12 height=12）＋path×1（四條連接斜線）｜次元
986｜'attach_law:世界'｜circle×1（r=9）＋path×1（經緯線）｜世界
987｜'attach_law:混沌'｜path×1（米字放射線）＋circle×1（r=2）｜混沌（MODICON 最後一個 key，無尾逗號）
988｜`};`｜MODICON 結束｜—
989｜Object.assign(ICON,Object.fromEntries(Object.entries(MODICON).map(([k,v])=>['mod:'+k.replace(':',':'),v])))｜把 MODICON 每個 key 加前綴 'mod:' 後併入 ICON（replace(':',':') 為空操作）｜例：ICON['mod:white_dmg']、ICON['mod:attach_status:暈眩']

## 五、第 990 行（長行，4335 字元，已用 fold -w 1500 分段讀完）

990｜Object.assign(ICON,{...})｜一次併入以下 key（皆 path／circle／text／rect，無填色）｜結構、屬性、計算節點、比較／運算子圖示
990｜'form:Instant'、'form:Declare'、'form:Passive'｜path×1（閃電）；path×1（旗幟）；circle×1（cx=12 cy=12 r=2.500）＋path×1（四條對稱弧波）｜施法形式：瞬發、宣告、被動
990｜'sub:行動'、'sub:流程'、'sub:修飾'、'sub:分析'｜path×1（劍）；path×1（箭頭加豎線）；circle×4（皆 r=2.500，四方位）＋path×1（十字）；path×1（二元樹狀）｜子分類
990｜'attr:位置'、'attr:面向'｜path×1（圖釘）＋circle×1（cx=12 cy=10 r=2）；circle×1（r=8）＋path×1（斜箭頭）｜屬性
990｜'calc:dist'｜circle×2（cx=5、cx=19，r=2）＋path×1｜距離
990｜'calc:comp'｜path×1（座標軸加分量線）｜分量
990｜'comp:x'、'comp:y'、'comp:z'｜各 text×1（x=12 y=17 text-anchor="middle" font-size="14" fill="#f9e7b0" stroke="none"，內容 x／y／z）｜座標分量
990｜'calc:logic'｜path×1（V 形加倒 V）｜邏輯
990｜'calc:xor'｜path×1（V 加底線）｜互斥或
990｜'calc:ent'｜circle×1（cx=12 cy=12 r=10）＋path×1（人形）｜實體
990｜'plus'｜path×1（加號）｜新增按鈕
990｜'calc:cmp'｜path×1（<>）｜比較
990｜'calc:and'、'calc:or'、'calc:not'｜各 path×1（倒 V、V、「┐」形）｜且、或、非
990｜'calc:hurt'｜path×1（星形）｜受傷
990｜'calc:st'｜path×1（雙循環箭頭）｜狀態
990｜'calc:const'｜text×1（x=12 y=16 text-anchor="middle" font-size="11" fill="#f9e7b0" stroke="none"，內容 123）｜常數
990｜'calc:pattr'｜path×1（人頭肩）｜玩家屬性
990｜'calc:enemy'｜path×1（人頭肩加兩根角）｜敵人
990｜'calc:eattr'｜path×1（人頭加三條線）｜敵人屬性
990｜'calc:bin'｜path×1（同 sub:分析）｜二元運算
990｜'calc:var'｜rect×1（x=3 y=6 width=18 height=12 rx=2）＋path×1（叉）｜變數
990｜'calc:nen'｜circle×1（r=9，stroke-dasharray="3 3"）＋circle×3（r=1.500，三點）｜附近實體數
990｜'calc:npr'｜circle×1（r=9，stroke-dasharray="3 3"）＋path×1（斜箭頭）｜附近屬性
990｜'calc:coord'｜path×1（座標軸加斜線）｜座標
990｜'calc:epos'｜path×1（圖釘）＋circle×1（cx=12 cy=10 r=2）｜實體位置
990｜'calc:vop'｜path×1（向量加箭頭）｜向量運算
990｜'calc:selfent'｜circle×1（r=10）＋path×1（人形）｜自身實體
990｜'calc:nearest'｜circle×2（r=6、r=1.500）＋path×1（四條準星短線）｜最近
990｜'cmp:<'、'cmp:≤'、'cmp:='、'cmp:≥'、'cmp:>'、'cmp:≠'｜各 path×1（<；< 加底線；兩橫線；> 加底線；>；兩橫線加斜線）｜比較運算子
990｜'op:＋'、'op:－'、'op:×'、'op:÷'｜各 path×1（十字；橫線；叉；橫線加上下兩點）｜四則運算子
990｜'attr:血量'、'attr:最大血量'｜path×1（心形，含 4.500 弧）；同上加 'M7 2h10'｜屬性
990｜'attr:魔力'、'attr:攻擊力'、'attr:防禦力'、'attr:移動速度'｜path×1（四芒星；劍；盾；雙箭頭）｜屬性
990｜'st:施加'、'st:解除'｜path×1（下箭頭加底線）；path×1（上箭頭加頂線）｜狀態施加、解除（物件結尾 `});`）
990｜註：此行 fold 之後原文在 `circle cx="` 與 `<path d` 處被切段（段尾換行），屬 fold 造成，非原文換行｜—｜—

## 六、第 991 行（MODTIP，2510 字元，已用 fold -w 1500 分段讀完）

991｜const MODTIP｜修飾刻印 key→提示文字（key 同 MODICON 的 key，不含 attach 選項）｜滑鼠懸停提示
991｜白｜white_dmg「提高傷害並放大影響範圍」；white_pen「攻擊穿透目標」；white_fixed「固定數值傷害，不受倍率影響」；white_crit「提高暴擊機率」；white_multi_hit「單次命中內多段結算」；white_ignore_def「無視目標一定比例的防禦」；white_ignore_res「無視目標一定比例的抗性」｜—
991｜橘｜orange_push「附近敵人被推離施放點」；orange_slow「附近敵人減速」；orange_pull「附近敵人被拉向施放點」；orange_levitate「讓目標浮起」；orange_pos_swap「與目標交換位置」；orange_rand_tp「把目標隨機傳送」；orange_reflect_atk「反射來襲的攻擊」；orange_charm「操控目標（魅惑）」｜—
991｜藍｜blue_multi「整個技能重複發動」；blue_chargeable「可蓄力、儲存後再放」；blue_no_interrupt「施放時不可被打斷」；blue_quick_cancel「額外消耗 MP，取消施放延遲」；blue_track_trail「投射物記錄飛行軌跡」；blue_track_replay「沿記錄的軌跡反向飛回」｜—
991｜紅｜red_combo_break「打斷目標正在施放的技能」；red_sense_deprive「剝奪目標感官」；red_stack_amplify「強化負面狀態的疊加」；red_effect_steal「目標獲得增益時改為轉移給施法者」；red_target_replace「命中時改為對命中者的盟友施放」；red_dot「持續傷害」；red_ability_seal「封印目標的能力」；red_ability_copy「複製目標的能力」；red_ability_steal「奪取目標的能力」｜—
991｜綠｜green_shield「給施法者護盾」（原文「護」與「盾」之間被 fold 切行）；green_heal「回復生命」；green_death_replace「致命傷害改為 HP 剩 1（一次）」；green_dmg_to_heal「受到的傷害改為回復同等 HP」；green_observe「偵測、視野強化」；green_evasion「提高閃避」；green_lifesteal「造成傷害時回復 HP」；green_reflect「把受到的傷害一部分反彈」；green_tracking「投射物追蹤目標」；green_mark「在目標身上放標記（定義圖騰）」｜—
991｜紫｜purple_rhythm「跟著節奏按鍵，打得準效果更強」；purple_puzzle「施放時要解小謎題」；purple_bullet_ctrl「親自操控投射物」；purple_fps「施放時切換成第一人稱瞄準」｜—
991｜黃｜yellow_cd「多一段冷卻，換回點數」；yellow_mp「多耗 MP，換回點數」；yellow_range「縮短射程，換回點數」；yellow_hp_cost「施放時自損 HP，換回點數」；yellow_negative_cost「承受負面效果，換回點數」｜—
991｜附加｜attach_status「附加異常狀態」；attach_element「附加元素屬性」；attach_law「附加法則」｜—

## 七、函式與互動邏輯（992–1100）

992–994｜function iconEl(key,cls,glyph)｜建立 <span>，className=cls||'ic'；inner=ICON[key]；若無：g=glyph||key，字級 fs＝長度≤1 為 15、長度 =2 為 11、其餘 9；文字 <text x="12" y=（長度≤1 為 17，否則 15） text-anchor="middle" font-size=fs fill="#f9e7b0" stroke="none">；innerHTML='<svg viewBox="0 0 24 24">'+inner+'</svg>'；回傳 span｜取圖示，缺圖示時以文字代替
995｜tipEl｜建立 div#tip 加入 body｜全域提示框
996｜mouseover 監聽｜找最近的 [data-tip],[title]；若有 title 且無 dataset.tip：把 title 搬到 dataset.tip 並移除 title；找不到元素則 tipEl.display='none' 並返回；否則 textContent=dataset.tip、display='block'；left＝max(6, min(innerWidth−tip寬−6, r.left+r.width/2−tip寬/2))，top＝max(4, r.top−tip高−8)｜自製提示框，置中於目標上方 8px，左右留邊 6px，頂端留邊 4px
997｜mousedown 監聽（capture）｜提示框隱藏｜按下即關提示
998｜let pickEl=null｜目前開啟的選單元素｜—
999｜closePick()｜無 pickEl 則返回；取 m，pickEl=null；移除 class 'pop'、加 'out'；setTimeout 210ms 後 m.remove()｜關閉選單，210ms 淡出動畫
1000–1006｜openPick(anchor,items,cur,onPick)｜先移除既有 pickEl；建立 div#pmenu，className='pop'；n=items.length；欄數 cols＝n<=3 ? n : n===4 ? 4 : 3；gridTemplateColumns='repeat(cols,1fr)'；寬度＝cols*78+24 px；每項 div.mit（v===cur 加 ' on'）內含 it.icon、<b>label、若有 sub 再加 <small>sub；點擊：closePick() 後 onPick(it.v)；選單 mousedown 停止冒泡；append 到 body；位置：L=r.right+12，若 L+寬>innerWidth−8 則 L=r.left−寬−12；left＝max(8,L)；top＝max(8, min(innerHeight−高−8, r.top−8))｜彈出式圖示選單，優先在錨點右側 12px，放不下改左側；上緣對齊錨點上方 8px
1007｜mousedown 監聽（capture）｜若 pickEl 存在且點擊不在 #pmenu 或 .ic.sel 內則 closePick()｜點外面關選單
1008–1012｜iconSel(opts,cur,fn,cls,keyOf,subOf)｜o0＝opts 中 o[0]===cur 者，找不到取 opts[0]；gl＝o0[1] 去掉第一個全形「（」起的後綴；span.className='ic sel sm '+(cls||'')；innerHTML 取自 iconEl(keyOf?keyOf(o0[0]):o0[0],'x',gl)；dataset.tip=o0[1]；click：stopPropagation；若 pickEl 已開則 closePick 並返回；否則 openPick，每項 {v:o[0], label:o[1] 去掉「（…」後綴, sub：有 subOf 用 subOf(o[0])，否則取 o[1] 內所有「（…）」（不含巢狀括號）的內容以「，」連接, icon:iconEl(...,'mi',label)}；回傳 ctl(e)｜下拉選單圖示按鈕；選項文字格式「名稱（說明）」
1013｜manaIcon(k)｜span.className='mi'，內含 SVG 內層為 MICON[k]，缺則 '<circle cx="12" cy="12" r="6"/>'｜MP 圖示
1014｜let manaMenuId=null｜目前 MP 選單屬於哪個節點｜—
1015｜closeMana()｜取 #mmenu；manaMenuId=null；若無則返回；移除 'pop'、加 'out'；210ms 後移除｜關 MP 選單
1016–1026｜openMana(id)｜n=node(id)，無則返回；fresh＝無選單 或 manaMenuId!==id 或 選單含 'out'；若 fresh 條件成立：移除舊選單，建立 div#mmenu 加到 view，mousedown 停止冒泡；manaMenuId=id；left＝n.x+wOf(n)+14 px，top＝n.y−6 px；清空 innerHTML；full＝n.mana.length>=MAX_MANA_PER_ENERGY；對 DATA.mana 每個 [k,nm]：on＝n.mana 含 k；div.mit（on 加 ' on'；未選且已滿加 ' dim'），內含 manaIcon(k) 與 <b>nm；點擊：已選則從 n.mana 移除；未選且未滿則 push；未選且已滿則 toast('一個能量圖騰最多 '+MAX_MANA_PER_ENERGY+' 種 MP') 並返回；其餘情況 commit() 後 openMana(id)；若 G.entry!==n.id：加 div.mentry，文字「▶ 設為入口」，點擊 G.entry=n.id、commit()、openMana(id)；fresh 時加 class 'pop'｜能量圖騰的 MP 選單，位於節點右側 14px；MAX_MANA_PER_ENERGY 常數值不在本段
1027｜mousedown 監聽（capture）｜manaMenuId!=null 且點擊不在 #mmenu 內則 closeMana()｜點外面關 MP 選單
1028｜emblemEl(st)｜span.className='emb'，SVG 內層為 EMB[st]（無則空字串）｜節點卡片左側徽記；EMB 常數在本段之外
1029｜let pendingFx=null｜待播放的生成特效 {id}｜—
1030｜spawnRing(n)｜setTimeout 0：取 nodeEl(n.id)，無則返回；對延遲 [0,160] ms 各建一個 div.ring，style：left＝n.x+NW/2−130 px，top＝n.y+el.offsetHeight−26 px，width:260px，height:52px，animation-delay＝延遲 ms；加到 view；1300ms 後移除｜節點底部生成的兩圈漣漪（間隔 160ms，存活 1300ms）
1031｜cid0(ne)｜回傳 +ne.dataset.id｜取節點元素的數字 id
1032–1039｜sparkAt(id,power)｜取 el、n；無 el／n／el.dataset.mcs 則返回；cs＝mcs 以 '|' 分割；w＝el.offsetWidth；數量 N＝power ? 44 : 26；每個火花 i：色 c＝cs[i%cs.length]；<i class="spark">；x0＝n.x+w*(.1+rand*.8)；y0＝n.y+（rand<.5 ? 0 : el.offsetHeight*.2）；角度 a＝−π/2+(rand−.5)*2.6；速度 v＝70+rand*190；長 len＝3+rand*9；style：left x0px、top y0px、width len px、height (1.5+rand*1.5)px、background:linear-gradient(90deg,transparent,rgb(c),#fff)、box-shadow:0 0 6px rgb(c),0 0 12px rgba(c,.7)、transform:rotate(a rad)；dx＝cos(a)*v，dy＝sin(a)*v，重力 g＝60+rand*120；動畫關鍵影格：0%{translate(0,0) rotate(a),opacity1}、offset .45{translate(dx*.6px, dy*.6+g*.15 px) rotate(a),opacity 1}、100%{translate(dx px, dy+g px) rotate(a+.8 rad) scaleX(.3),opacity 0}；duration＝650+rand*850 ms；easing 'cubic-bezier(.2,.7,.4,1)'；delay＝rand*220 ms；onfinish 移除｜節點噴出的彩色火花；power 為真代表換 MP 時的大噴發（44 顆），一般連線 26 顆
1040–1049｜connectFx(id)｜id!=null 時 40ms 後 sparkAt(id,0)；wrap 重置 class 'quake'（移除、強制 reflow、加上），460ms 後移除；r＝wrap 的 boundingRect；產生 24 顆碎石 i.pebble：side＝rand；side<.55 → x＝rand*寬、y＝−6；side<.78 → x＝rand*36、y＝rand*高*.5；否則 x＝寬−rand*36、y＝rand*高*.5；大小 sz＝3+rand*7；多邊形 5 點：角 a＝k/5*6.283、半徑 rr＝.35+rand*.15、座標 (50+cos(a)*rr*100)% (50+sin(a)*rr*100)%（toFixed(0)）；style：left x、top y、width sz px、height sz*(.7+rand*.5) px、clip-path:polygon(pts)、filter:brightness(.7+rand*.6)；加到 wrap；落下距離 dist＝r.height*(.2+rand*.6)；動畫：{translate(0,0) rotate(0deg),opacity1} → {translate((rand−.5)*34 px, dist px) rotate(rand*540 deg),opacity 0}；duration＝700+rand*800 ms；easing 'cubic-bezier(.45,0,1,.9)'；delay＝rand*180 ms；onfinish 移除｜連線成功特效：畫面晃動 460ms、24 顆碎石從上方與兩側掉落
1050｜title(n)｜Energy→'能量圖騰'；Define→'定義圖騰'；否則 STRUCT_NAME[n.structure]｜節點標題文字
1051｜actLabel(a)｜d=actDef(a.id)，無則回傳 a.id；o＝d.opts 中 v===a.opt 者；文字＝(o ? d.name+'・'+o.name : d.name)＋(a.p ? '「'+a.p+'」' : '')＋(a.dest ? '→'+exprText(a.dest) : '')＋(a.ent ? '，'+exprText(a.ent) : '')＋(a.val ? '＝'+exprText(a.val) : '')｜動作刻印的一行摘要
1052–1063｜slotsOf(n)｜c＝C[n.id]||{actions:[],mods:[],cond:''}；Energy→[{t: n.mana.length ? 'MP：'+n.mana.map(manaName).join('、') : '（未選 MP 類型）', cls: 有選則 '' 否則 'empty'}, {t: c.mods.length ? '全域刻印 ×'+c.mods.length : '全域刻印：拖入修飾刻印', cls: 有則 '' 否則 'empty'}]；Define→[{t:n.name||'（未命名）', cls:有名 '' 否則 'empty'}]；Execute→c.actions 逐項 {t:actLabel(a)+(a.mods.length ? '　＋'+a.mods.length+' 修飾' : ''), cls:'act'}（「＋」前為全形空格），最後追加 {t:'拖入動作刻印',cls:'empty'}；If→[{t:(IF_TRIGGER 中 x[0]===n.trigger 者)[1],cls:''},{t:c.cond||'（條件：點選後輸入）',cls:有則 '' 否則 'empty'}]；Repeat→[{t:(REPEAT_MODE 中 x[0]===n.mode 者)[1]+(n.mode==='Count' ? ' × '+n.count : ''),cls:''}]，若 mode 非 Count 再接 {t:c.cond||'（條件／半徑）',cls:有則 '' 否則 'empty'}；Branch→[{t:(BRANCH_MODE 中 x[0]===n.bmode 者)[1]+'・'+n.arms+' 支',cls:''}]；Choice→[{t:'玩家選 1 支・'+n.arms+' 支',cls:''}]；Require→[{t:c.cond||'（沒有條件）',cls:有則 '' 否則 'empty'}]；其他回傳 []｜節點卡片內各「槽」列的文字與樣式（cls：'' 一般、'empty' 空槽、'act' 動作）
1064｜removeFloat(f)｜在 G.floats 找 f，找到則 splice 移除；commit()｜移除懸空刻印
1065–1072｜renderFloats()｜(G.floats=G.floats||[]) 逐項：div className='float k-'+f.type，dataset.fid=f.id，left=f.x px，top=f.y px，dataset.tip='懸空的刻印：沒有放進圖騰，不會生效'；f.type==='act'：ad=actDef(f.obj.id)，無則略過（return）；r=actionRowEl(f.obj,ad,()=>removeFloat(f),f,null)；append ablockEl(f.obj,ad,r,-1,f)；否則 append modRowEl(f.obj,{splice:()=>removeFloat(f)},0,true,f)；mousedown：非左鍵（button!==0）或點在 input,select,button,.ic,.xs,.mcell,.xbtn 內則略過；preventDefault、stopPropagation；記錄起點 sx、sy、ox=f.x、oy=f.y、moved=false；mousemove：moved=true；f.x=ox+(clientX−sx)/Z；f.y=oy+(clientY−sy)/Z（Z＝畫布縮放）；同步 style；mouseup：移除兩個監聽，若 moved 則 commit()；最後 append 到 view｜渲染可拖曳的懸空刻印，座標隨縮放 Z 換算
1073–1074｜render()｜移除 view 內所有 .node,.float｜重繪節點的起點
1075｜chainGlow｜對每個 Energy 且有 MP 的節點 z：cols＝[MCOL[z.mana[0]]||'255,220,140']；對 chainOf(z.id) 每個 id 把不重複的顏色加進 chainGlow[id]｜鏈上節點的光暈顏色；預設色 '255,220,140'（只取第一種 MP 的色）
1076｜bad、act、fxNode｜bad＝validate() 中 sev==='e' 且 id!=null 的 id 集合；act＝activeSet()；fxNode=null｜錯誤節點集合、啟用節點集合
1077–1080｜節點 div 建立｜className＝'node k-'+（kind 為 Structure 且 structure 為 Require 時用 'Require'，否則 n.kind）＋（sel===n.id 加 ' sel'）＋（bad 含 id 加 ' bad'）＋（Structure 且 parentOf(n.id) 為空加 ' orphan'）；dataset.id=n.id；left=n.x px；top=n.y px｜節點外框 class 與座標
1081–1083｜節點標頭與徽記｜isSt＝kind==='Structure'；flag＝若 G.entry===n.id 則 '<span class="entry" title="入口">▶</span>'；innerHTML＝'<div class="hd st">'+flag+'</div>'；加 class 'st-'+(isSt ? n.structure : n.kind)；d.title＝title(n)＋（Structure 且無父 → '（未連接，不會執行）'）；em＝emblemEl(isSt?n.structure:n.kind) 插到最前｜入口旗標、孤立節點提示
1084｜Energy 有 MP｜k0＝n.mana[0]；rgb＝MCOL[k0]||'255,220,140'；徽記換成 MICON[k0]（缺則空）；d.style.setProperty('--g',rgb)；加 class 'has-mp'｜以第一種 MP 的色與圖示呈現能量圖騰
1085｜MP 變更特效｜若 prevMana[n.id]!==undefined 且不等於 n.mana.join()：em 加 'spin'、d 加 'mburst'，1400ms 後移除兩者；60ms 後 sparkAt(n.id,1)｜換 MP 時圖示旋轉與大噴發（1400ms）
1086｜prevMana 更新｜Energy 節點 prevMana[n.id]=n.mana.join()｜記錄供下次比較
1087｜Energy 互動｜若無 MP 則 d 加 'need-mp'；em.style.cursor='pointer'；em.title='點擊選擇 MP 類型'；mousedown：stopPropagation、preventDefault；manaMenuId===n.id ? closeMana() : openMana(n.id)｜點徽記開關 MP 選單
1088｜活躍節點｜act.has(n.id) 且（有父節點 或 n.ports 有任何 key）：加 class 'live'，並 append <i class="halo">｜通電中的節點外暈
1089｜生成特效｜pendingFx 且 pendingFx.id===n.id：cl＝'spawn-'+(n.structure||n.kind)；加 class cl，1100ms 後移除；fxNode=n｜新節點生成動畫（1100ms）
1090｜buildSlots(n,d)｜建立卡片內的槽列｜—
1091–1096｜portsOf(n).forEach(p)｜used＝n.ports[p]!=null；若 isMain(n,p)：div.mdot（used 加 ' used'），dataset.port=p，textContent=portLabel(p)，title＝已連則 '已連到 #'+n.ports[p]+'；按一下斷開'，否則 '按住拖到要連的節點'；mousedown→portDown(e,n,p)；append 到 d｜主輸出埠圓點
1097–1098｜非主埠｜div.prow（p==='Gate' 時加 ' gate'），dataset.port=p｜子埠列
1099｜SV(inner)｜回傳 '<svg class="yn" viewBox="0 0 24 24">'+inner+'</svg>'｜子埠符號用 SVG 外殼
1100｜sym（符號）｜p==='Gate'→SV('<path d="M12 5 20 19H4z"/>')（三角形）；'Then'→SV('<circle cx="12" cy="12" r="7"/>')（圓）；'Else'→SV('<path d="M6 6l12 12M18 6 6 18"/>')（叉）；'Body'→SV('<path d="M19.5 12a7.5 7.5 0 1 1-2.6-5.7M19.5 4v4.2h-4.2"/>')（循環箭頭）；p 以 'Arm' 開頭→'<svg class="yn num" viewBox="0 0 24 24"><text x="12" y="17" text-anchor="middle" font-size="14" fill="currentColor" stroke="none">'+(+p.slice(3)+1)+'</text></svg>'（數字＝Arm 索引＋1）；其他→portLabel(p)｜子埠的符號；本行到 `portLabel(p);` 結束，後續程式在第 1101 行之後，不屬本段

## 本段讀完確認

- 任務範圍：第 801–1100 行，共 300 行。
- 讀取區段（Read 工具）：801–860、861–920、921–980、992–1046、1047–1100；981–989 與 990、991 以 Bash（sed）讀：981–989 以 cut 讀整行，990、991 兩行以 `sed -n 'Np' | fold -w 1500` 分段讀完（990 為 4335 字元，991 為 2510 字元）。
- 以上區段銜接無缺：801–860、861–920、921–980、981–989、990、991、992–1046、1047–1100，合計 300 行。
- 第 1100 行是長行中的最後一行，內容完整讀到 `portLabel(p);`。
- 不確定的條目：
  1. 第 858 行 act_summon:vehicle 的輪子是 path 內的弧命令，不是 circle；我只描述為「車身加兩個輪廓圓弧」。
  2. 各圖示的形狀描述（如「眼形」「沙漏」）是依 path 命令推測的概略形狀，不是原文文字；座標未抄。
  3. MAX_MANA_PER_ENERGY、EMB、NW、IF_TRIGGER、REPEAT_MODE、BRANCH_MODE、STRUCT_NAME、DATA.mana 等常數的值在本段範圍之外，未讀。
