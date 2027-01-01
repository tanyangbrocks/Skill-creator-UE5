"""動作素材登記表的原始資料：專案裡的「用途槽位」對應哪些 Mixamo 動作。
這是唯一手填的地方；sync_mixamo_actions.py 讀它，去動作庫挑檔、複製進專案、產生紀錄與登記表。

每個槽位（slot）：
  id      槽位代號（小寫底線）。接 ActionDef 的動作就用 ActionDef 的 Id；動畫藍圖的移動狀態用 loco_ 開頭；NPC／生物用 npc_、mob_ 開頭。
  use     這個槽位用在哪、什麼時候播
  wire    接線位置：action（PlayAction，蒙太奇）、abp（動畫藍圖狀態機）、npc、mob、emote（表情輪盤／社交）、future（之後才會用）
  status  ok＝素材夠、可直接接；borrow＝沒有專用的，先借相近動作；gap＝庫裡沒有，要生成或另找
  clips   Mixamo 動作名（不含 __雜湊）；第一個是主選，其餘是備選或同槽位的變化（隨機或依武器切換）
  note    補充（借用理由、缺什麼）
"""

G = []   # (群組代號, 群組說明, [槽位...])


def S(id, use, wire, status, clips, note="", own_key=""):
    # own_key：自製動作（scripts/anim/specs 規格匯出，資產 AS_<own_key>）；有的話 ActionDef 用它，clips 只當備選
    return dict(id=id, use=use, wire=wire, status=status, clips=clips, note=note, own_key=own_key)


G.append(("01_移動", "動畫藍圖的移動狀態機：待機、走、跑、轉向、側移、蹲、跳、落、飛、游、爬", [
    S("loco_idle", "站著不動（空手）", "abp", "ok", ["Breathing Idle", "Standing Idle", "Standing Idle 02 Looking", "Standing Idle 03 Examine", "Weight Shift"], "待機另有看四周、重心移動等變化，可隨機插播"),
    S("loco_walk", "走（SpeedRatio≈1）", "abp", "ok", ["Walking", "Standard Walk", "Walk Forward"]),
    S("loco_walk_back", "往後走", "abp", "ok", ["Walking Backwards", "Walk Backward"]),
    S("loco_walk_strafe", "走路側移（鎖定目標時）", "abp", "ok", ["Walk Strafe Left", "Walk Strafe Right"]),
    S("loco_jog", "慢跑（疾跑之前的中間檔）", "abp", "ok", ["Jog Forward", "Jogging", "Slow Run"]),
    S("loco_run", "跑（疾跑，SpeedRatio≈2）", "abp", "ok", ["Running", "Run Forward", "Standard Run", "Medium Run"]),
    S("loco_run_back", "後退跑", "abp", "ok", ["Run Backward", "Running Backward"]),
    S("loco_run_strafe", "跑步側移", "abp", "ok", ["Run Left", "Run Right", "Jog Strafe Left", "Jog Strafe Right"]),
    S("loco_fastrun", "超速跑（SpeedRatio≈4，Z 長按）", "abp", "ok", ["Fast Run", "Sprint", "Two Cycle Sprint", "Sprint Forward"]),
    S("loco_start_stop", "起步與煞車（走、跑）", "abp", "ok", ["Start Walking", "Stop Walking", "Idle To Running", "Run To Stop", "Walk To Stop", "Idle To Sprint"]),
    S("loco_turn", "原地轉向", "abp", "ok", ["Turn 90 Left", "Turn 90 Right", "Quick 180 Turn", "Standing Turn 90 Left", "Standing Turn 90 Right"], "實際走 ActionDef：turn_left_90／turn_right_90／turn_180（ASkillCreatorCharacter::UpdateBodyTurn）；這五個動畫自己會轉身體 ±90／180 度（Blender 量過，scripts/anim/probe_turn_yaw.py）"),
    S("loco_crouch_idle", "蹲待機", "abp", "ok", ["Crouch Idle", "Crouching Idle", "Crouch Idle 01"]),
    S("loco_crouch_walk", "蹲走（前後左右）", "abp", "ok", ["Crouch Walk Forward", "Crouch Walk Back", "Crouch Walk Left", "Crouch Walk Right", "Crouched Walking"]),
    S("loco_crouch_trans", "站蹲切換", "abp", "ok", ["Stand To Crouch", "Crouch To Stand", "Crouch To Standing"]),
    S("loco_prone", "趴下與匍匐（目前沒有這個移動狀態，之後潛行或躲藏用）", "future", "ok", ["Crouch To Prone", "Prone Idle", "Prone Forward", "Low Crawl", "Prone To Crouch Transition"]),
    S("jump_start", "起跳（含二段跳、大跳）", "action", "ok", ["Jump", "Standing Jump", "Big Jump", "Jump Up"], "ActionDef：jump_start"),
    S("jump_run", "疾跑中起跳", "abp", "ok", ["Running Jump", "Standing Jump Running"]),
    S("loco_air", "空中／下墜循環", "abp", "ok", ["Falling Idle", "Jump Loop", "Fall A Loop", "Fall B Loop"]),
    S("land", "落地（輕、重、落地接跑）", "action", "ok", ["Landing", "Hard Landing", "Fall A Land To Standing Idle 01", "Fall A Land To Run Forward", "Falling To Landing"], "ActionDef：land；依下墜速度選輕重"),
    S("loco_fly_idle", "飛行待機（空中懸停）", "abp", "borrow", ["Floating", "Flying"], "庫裡的 Flying／Floating 是漂浮姿勢，不是前飛；前傾靠程式加旋轉"),
    S("loco_fly_move", "飛行前進、疾飛", "abp", "gap", ["Flying"], "沒有超人式前飛。先借 Flying 加上程式傾斜；要像樣得自己用規格工具生成（plan P3）"),
    S("loco_swim", "游泳、踩水、入水", "abp", "ok", ["Swimming", "Treading Water", "Swimming To Edge", "Falling Into Pool"], "目前世界有水，玩家尚無游泳動畫"),
    S("loco_climb", "爬梯、爬繩、攀牆、懸吊、翻越", "abp", "ok", ["Climbing Ladder", "Rope Climb", "Climbing Up Wall", "Braced Hang Shimmy", "Vault Over Box", "Start Climbing Ladder", "Climbing To Top", "Freehang Climb"], "目前沒有攀爬機制，先備著"),
    S("loco_ride", "坐載具、駕駛", "future", "ok", ["Driving", "Entering Car", "Exiting Car", "Piloting"]),
]))

G.append(("02_閃避與防禦", "翻滾、滑鏟、後撤、閃避、格擋", [
    S("roll", "翻滾（X）", "action", "ok", ["Sprinting Forward Roll", "Stand To Roll", "Quick Roll To Run", "Dive Roll", "Running Dive Roll"], "ActionDef：roll；前衝由程式給衝量，所以動畫要原地"),
    S("slide", "滑鏟（疾跑中 X）", "action", "ok", ["Running Slide", "Sprint To Backslide"], "ActionDef：slide"),
    S("backdash", "快速後撤（L）", "action", "ok", ["Standing Dodge Backward", "Dodging Back", "Jump Backward"], "ActionDef：backdash"),
    S("dodge_side", "側閃、前閃（之後的閃避系統）", "future", "ok", ["Standing Dodge Left", "Standing Dodge Right", "Standing Dodge Forward", "Dodging Right", "Aerial Evade", "Corkscrew Evade"]),
    S("guard_idle", "防禦待機（X＋J）", "abp", "ok", ["Standing Block Idle", "Blocking", "Box Idle"], "空手防禦；持盾用下面的盾類槽位"),
    S("guard_enter", "舉起與放下防禦", "abp", "ok", ["Standing Block Start", "Standing Block End"]),
    S("guard_hit", "防禦時被打", "action", "ok", ["Standing Block React Large", "Rifle Block", "Sword And Shield Impact"], "ActionDef：guard_hit"),
]))

G.append(("03_徒手與近戰", "徒手、格鬥（武器類別：徒手、棍、刷）", [
    S("attack_basic", "目前的蓄力出拳（沿用舊 Punch）", "action", "ok", ["Punching", "Standing Melee Punch", "Cross Punch", "Jab Cross"], "ActionDef：attack_basic；專案現有 AS_Punch 就是 Punching"),
    S("attack_light", "輕攻擊（J）徒手", "action", "ok", ["Lead Jab", "Cross Punch", "Hook Punch", "Uppercut", "Body Jab Cross", "Jab To Elbow Punch"], "ActionDef：attack_light；依武器類別切變體，徒手用這批"),
    S("attack_heavy", "重攻擊（J 長按）徒手", "action", "ok", ["Standing Melee Kick", "Mma Kick", "Roundhouse Kick", "Side Kick", "Drop Kick", "Flying Kick"], "ActionDef：attack_heavy"),
    S("attack_charge", "蓄力中的姿勢", "action", "borrow", ["Fight Idle", "Bouncing Fight Idle", "Mma Idle", "Fighting Idle"], "沒有專用蓄力動作，借格鬥待機；之後可用規格工具造「拉開架勢」"),
    S("attack_air", "空中攻擊（跳砍）", "action", "ok", ["Jump Attack", "Standing Melee Run Jump Attack", "Flying Knee Punch Combo", "Great Sword Jump Attack"], "ActionDef：attack_air"),
    S("cast_form_combo", "施放形式：多重連擊", "action", "ok", ["Punch Combo", "Standing Melee Combo Attack Ver. 1", "Standing Melee Combo Attack Ver. 2", "Standing Melee Combo Attack Ver. 3", "Quad Punch", "Elbow Uppercut Combo", "Knee Jabs To Uppercut"], "戰技施放形式，見 設定-戰技與投射物修飾"),
    S("cast_form_whirl", "施放形式：迴旋旋風", "action", "ok", ["Standing Melee Attack 360 High", "Standing Melee Attack 360 Low", "Great Sword High Spin Attack", "Hurricane Kick", "Flying Bicycle Kick"], "連續多段、可移動；以自身為中心"),
    S("cast_form_fan", "施放形式：扇形衝擊", "action", "ok", ["Standing Melee Attack Horizontal", "Standing Melee Attack Backhand", "Heavy Weapon Swing", "Great Sword Slash"]),
    S("unarmed_kick", "踢類技能、格鬥動作補充", "action", "ok", ["Inside Crescent Kick", "Scissor Kick", "Spin Flip Kick", "Leg Sweep", "Stomp", "Roll Kicking", "Kick To The Groin"]),
    S("unarmed_grapple", "擒抱、摔技（給 NPC 對打、處決用）", "future", "ok", ["Double Leg Takedown - Attacker", "Double Leg Takedown - Victim", "Shoulder Throw, Aggressor", "Shoulder Throw, Victim", "Grab And Slam", "Headbutt"]),
]))

G.append(("04_持械攻擊", "依武器類別：劍、刀、匕、戟、槍、棍、鎚、斧、工具類", [
    S("sword_idle", "持劍待機（劍、刀、匕）", "abp", "ok", ["Sword And Shield Idle", "Ninja Idle", "Warrior Idle", "Knife Idle"], "HoldPose＝hold_1h_blade；持盾版同一組"),
    S("sword_move", "持劍走、跑、側移、轉向、跳", "abp", "ok", ["Sword And Shield Walk", "Sword And Shield Run", "Sword And Shield Strafe", "Sword And Shield Turn", "Sword And Shield Jump", "Run With Sword", "Sword And Shield Crouch Idle", "Sword And Shield Crouch"]),
    S("sword_slash", "斬擊（劍、刀）", "action", "ok", ["Stable Sword Inward Slash", "Stable Sword Outward Slash", "Slash Advance", "Sword And Shield Slash", "One Hand Sword Combo", "Standing Melee Attack Downward"], "施放形式：斬擊；attack_light.sword 變體"),
    S("sword_thrust", "刺擊（劍、匕、槍）", "action", "ok", ["Thrust Slash", "Upward Thrust", "Stabbing", "Bayonet Stab", "Double Dagger Stab"], "施放形式：刺擊"),
    S("sword_heavy", "劍類重攻擊、蓄力斬", "action", "ok", ["Sword And Shield Attack", "Two Hand Sword Combo", "Sword And Shield Kick", "Sword And Shield Power Up"]),
    S("sword_draw", "拔劍、收劍", "action", "ok", ["Draw Sword 1", "Draw Sword 2", "Sheath Sword 1", "Sheath Sword 2", "Withdrawing Sword"], "切換使用中物品時播"),
    S("sword_react", "持劍受擊、死亡", "action", "ok", ["Sword And Shield Impact", "Sword And Shield Death", "Two Handed Sword Death"]),
    S("shield_guard", "持盾格擋（盾類）", "abp", "ok", ["Sword And Shield Block Idle", "Sword And Shield Block", "Sword And Shield Crouch Block Idle", "Sword And Shield Crouch Block"], "HoldPose＝hold_shield"),
    S("greatsword_idle", "雙手大劍待機與移動（戟、槍、長柄、雙手鎚也先借用）", "abp", "ok", ["Great Sword Idle", "Great Sword Walk", "Great Sword Run", "Great Sword Strafe", "Great Sword Turn", "Great Sword Jump", "Great Sword Crouching", "Great Sword 180 Turn"], "HoldPose＝hold_2h_pole"),
    S("greatsword_attack", "大劍、長柄攻擊", "action", "ok", ["Great Sword Attack", "Great Sword Slash", "Great Sword Slide Attack", "Great Sword Kick", "Great Sword Jump Attack", "Great Sword Blocking", "Great Sword Impact", "Great Sword Power Up"]),
    S("greatsword_draw", "拔收大劍", "action", "ok", ["Draw A Great Sword 1", "Draw A Great Sword 2", "Sheath A Great Sword 1", "Sheath A Great Sword 2"]),
    S("cast_form_smash", "施放形式：敲擊（棍、鎚、斧）", "action", "ok", ["Smash", "Bash", "Heavy Weapon Swing", "One Hand Club Combo", "Two Hand Club Combo", "Dual Weapon Combo"], "施放形式：敲擊、砍擊"),
    S("cast_form_chop", "施放形式：砍擊（斧、刀砍下）", "action", "ok", ["Standing Melee Attack Downward", "Great Sword Attack", "Standing Torch Melee Attack 01"]),
    S("whip_fan_light", "鞭、扇、剪、刷、暗器等輕武器揮動", "action", "borrow", ["Slash Advance", "Stable Sword Outward Slash", "Throw"], "庫裡沒有鞭、扇專用動作，先借單手揮砍；要有特色得另外生成"),
    S("tool_mine", "採掘（鎬、鑽；LMB 長按）", "action", "ok", ["Heavy Weapon Swing", "Smash", "Digging"], "ActionDef：mine；自製動作 MinePry（scripts/anim/specs/mine.json；2027-01-02 重做：往前撬、由上往下壓，不再過頂高舉；舊 Mine 過頂下鑿不用）；Mixamo 三個是備選", own_key="MinePry"),
    S("tool_dig", "鏟、鋤（挖、翻土）", "action", "ok", ["Digging", "Dig And Plant Seeds", "Harvesting"], "鏟＝Digging、鋤＝Harvesting"),
    S("tool_axe", "砍樹（斧；LMB 長按）", "action", "ok", ["Standing Melee Attack Downward", "Heavy Weapon Swing"], "ActionDef：chop；自製動作 Chop（scripts/anim/specs/chop.json，側邊橫砍、砍進去停頓）；Mixamo 兩個是備選", own_key="Chop"),
]))

G.append(("05_遠程", "弓、槍、投擲", [
    S("bow_idle", "持弓待機、瞄準、走", "abp", "ok", ["Standing Aim Idle 01", "Standing Aim Walk Forward", "Standing Aim Walk Back", "Standing Aim Walk Left", "Standing Aim Walk Right"], "HoldPose＝hold_bow"),
    S("bow_shoot", "拉弓、放箭", "action", "ok", ["Standing Draw Arrow", "Standing Aim Overdraw", "Standing Aim Recoil"]),
    S("bow_equip", "拿出、收起弓", "action", "ok", ["Standing Equip Bow", "Standing Disarm Bow"]),
    S("gun_pistol", "手槍：待機、走、跑、瞄準", "abp", "ok", ["Pistol Idle", "Pistol Walk", "Pistol Run", "Pistol Strafe", "Pistol Aim", "Pistol Kneeling Idle"], "武器類別：槍（槍械）"),
    S("gun_rifle", "步槍：待機、走、跑、瞄準、蹲", "abp", "ok", ["Rifle Idle", "Rifle Walk", "Rifle Run", "Rifle Aiming Idle", "Rifle Crouch Walk", "Rifle Jump", "Rifle Turn"]),
    S("gun_fire", "開槍與換彈", "action", "ok", ["Shooting Pistol", "Shoot Rifle", "Fire Rifle", "Firing Rifle", "Reload", "Reloading", "Crouch Rapid Fire"]),
    S("gun_equip", "拔槍、收槍", "action", "ok", ["Drawing Gun", "Grab Rifle From Back", "Put Back Rifle", "Rifle Pull Out", "Rifle Put Away", "Lower Pistol"]),
    S("throw_item", "丟東西（F）、擲鏢、手榴彈", "action", "ok", ["Throw", "Throw Object", "Throw Grenade", "Grenade Throw", "Toss Grenade", "Run And Throw Grenade"], "ActionDef：throw_item"),
]))

G.append(("06_施法與技能", "魔法與戰技的施放動作（cast_start／cast_release 與施放形式）", [
    S("cast_start", "施法前搖", "action", "ok", ["Standing 1H Cast Spell 01", "Standing 2H Cast Spell 01", "Magic Spell Casting", "Two Hand Spell Casting", "Wide Arm Spell Casting", "Casting Spell"], "ActionDef：cast_start"),
    S("cast_release", "施法出手（投射物發射）", "action", "ok", ["Standing 1H Magic Attack 01", "Standing 1H Magic Attack 02", "Standing 1H Magic Attack 03", "Standing 2H Magic Attack 01", "Standing 2H Magic Attack 02", "Standing 2H Magic Attack 03", "Standing 2H Magic Attack 04", "Standing 2H Magic Attack 05", "Fireball", "Spell Cast"], "ActionDef：cast_release；可依戰技元素或形式選不同的"),
    S("cast_area", "範圍施法（撼地、範圍魔法）", "action", "ok", ["Standing 2H Magic Area Attack 01", "Standing 2H Magic Area Attack 02", "Stomp"], "設定：撼地震盪擊＝範圍動作「身邊」"),
    S("cast_buff", "增益、治療、蓄能", "action", "ok", ["Magic Heal", "Great Sword Power Up", "Sword And Shield Power Up", "Focus", "Praying"]),
    S("cast_weapon", "持武器施法（劍技、魔劍）", "action", "ok", ["Great Sword Casting", "Sword And Shield Casting"]),
    S("cast_locomotion", "施法中的移動（可邊走邊放）", "abp", "borrow", ["Standing Walk Forward", "Standing Run Forward"], "Mixamo 有 Magic Locomotion Pack 的 zip（在動作庫 zip 裡，尚未解壓），要時再取"),
]))

G.append(("07_受傷與死亡", "受擊、擊退、倒地、死亡、異常狀態", [
    S("hit_light", "輕受擊（四方向）", "action", "ok", ["Standing React Small From Front", "Standing React Small From Back", "Standing React Small From Left", "Standing React Small From Right", "Hit Reaction", "Standing React Small From Headshot"], "ActionDef：hit_light；依受擊方向選"),
    S("hit_heavy", "重受擊（四方向）", "action", "ok", ["Standing React Large From Front", "Standing React Large From Back", "Standing React Large From Left", "Standing React Large From Right", "Standing React Large Gut", "Big Hit To Head"], "ActionDef：hit_heavy"),
    S("knockback", "被擊退", "action", "ok", ["Getting Hit Backwards", "Shoved Reaction With Spin", "Stumble Backwards", "Falling From Losing Balance"], "ActionDef：knockback"),
    S("fall_down", "倒地、趴倒、起身", "action", "ok", ["Knocked Down", "Fall Flat", "Falling Flat Impact", "Getting Up", "Stand Up", "Standing Up"], "ActionDef：fall_down；起身播 Getting Up"),
    S("death", "死亡（四方向、蹲中）", "action", "ok", ["Standing Death Forward 01", "Standing Death Backward 01", "Standing Death Left 01", "Standing Death Right 01", "Death From The Front", "Death From The Back", "Crouch Death", "Standing Death Forward 02", "Standing Death Left 02", "Standing Death Right 02"], "ActionDef：death；依受擊方向選，播完停最後一格"),
    S("status_stun", "暈眩、失衡", "future", "ok", ["Stunned", "Dizzy Idle", "Wobbling", "Teeter", "Sitting Dazed"]),
    S("status_shock", "感電、灼燒、痛苦", "future", "ok", ["Being Electrocuted", "Agony", "Writhing In Pain", "Convulsing", "Shaking It Off"], "異常狀態：感電、灼燒等；凍結用靜止姿勢，沒有專用動作"),
    S("status_sick", "生病、咳嗽、嘔吐、喘息", "future", "ok", ["Laying Mild Cough", "Laying Severe Cough", "Laying Vomiting", "Laying Breathless", "Using An Inhaler"]),
    S("status_injured", "重傷行走（血量低時）", "abp", "ok", ["Injured Idle", "Injured Walk", "Injured Run", "Injured Jog", "Injured Hurting Idle"], "Mixamo 的 Injured 包；血量低於門檻時換整套移動"),
    S("status_drunk", "醉酒、中毒類", "future", "ok", ["Drunk Idle", "Drunk Walk", "Drunk Run Forward", "Drunk Turn"]),
    S("status_sleep", "睡著", "action", "ok", ["Laying Sleeping", "Sleeping Idle", "Waking"], "ActionDef：sleep"),
]))

G.append(("08_生存與互動", "採集、放置、交互、吃喝、搬運、睡坐", [
    S("place", "放置方塊與物件", "action", "ok", ["Putting Down", "Plant A Plant", "Tender Placement"], "ActionDef：place"),
    S("interact", "交互（開箱、開門、按鈕、拉桿）", "action", "ok", ["Button Pushing", "Opening Door Inwards", "Opening A Lid", "Pulling Lever", "Pick Up Item", "Picking Up", "Reaching Down", "Using A Filing Cabinet"], "ActionDef：interact"),
    S("eat", "吃東西（固定 1 秒）", "action", "borrow", ["Taking A Pill", "Taking Item", "Drinking"], "Mixamo 沒有專門的「吃」，借吃藥；嚼食要另做"),
    S("drink", "喝水、喝藥", "action", "ok", ["Drinking", "Sitting Drinking"], "ActionDef：drink"),
    S("carry", "搬運（拿取中）", "action", "ok", ["Carrying", "Carrying Turn", "Holding Idle", "Holding Walk", "Lifting Object", "Jogging With Box"], "ActionDef：carry；持續到放下"),
    S("push_pull", "推拉重物", "future", "ok", ["Push", "Pushing", "Pull Heavy Object", "Push Start", "Push Stop", "Pull Heavy Object Start", "Pull Heavy Object Stop"]),
    S("sit", "坐下、起身、坐姿待機", "future", "ok", ["Stand To Sit", "Sit To Stand", "Sitting Idle", "Seated Idle", "Typing"], "之後有椅子、床"),
    S("farm", "種田、採果、擠奶、種樹", "npc", "ok", ["Harvesting", "Dig And Plant Seeds", "Pick Fruit", "Cow Milking", "Plant Tree", "Gathering Objects"]),
    S("craft_work", "工作臺、酒保、寫字、閱讀", "npc", "ok", ["Bartending", "Writing", "Working On Device", "Rummaging", "Searching Pockets", "Looking Through Files Low"]),
    S("fishing", "釣魚", "future", "ok", ["Fishing Cast", "Fishing Idle"]),
    S("torch", "手持火把整套（移動、待機、點火、揮火把）", "abp", "ok", ["Standing Torch Idle 01", "Standing Torch Walk Forward", "Standing Torch Run Forward", "Standing Torch Light Torch", "Standing Torch Melee Attack 01", "Unarmed Equip Torch 01", "Crouch Torch Idle 01", "Standing Torch Inspect Forward"], "火把是獨立的一整套（約 47 個），洞穴、夜晚探索時用"),
]))

G.append(("09_社交與表情", "NPC 與玩家共用：招手、對話、情緒、手勢", [
    S("wave", "招手（打招呼）", "action", "ok", ["Waving", "Waving Gesture", "Standing Greeting"], "ActionDef：wave"),
    S("talk_idle", "對話待機（說話時的手勢）", "action", "ok", ["Talking", "Having A Meeting, Male", "Having A Meeting, Female", "Talking At Watercooler", "Arm Gesture", "Head Gesture", "Happy Hand Gesture"], "ActionDef：talk_idle"),
    S("greet_bow", "行禮、敬禮、握手", "npc", "ok", ["Quick Formal Bow", "Quick Informal Bow", "Salute", "Shaking Hands 1", "Shaking Hands 2"]),
    S("reply_yes_no", "點頭、搖頭、聳肩、指方向", "npc", "ok", ["Head Nod Yes", "Shaking Head No", "Shrugging", "Pointing", "Pointing Gesture", "Thankful", "Standing Thumbs Up"]),
    S("emotion_pos", "高興、歡呼、勝利", "emote", "ok", ["Happy", "Cheering", "Victory", "Clapping", "Standing Fist Pump", "Excited", "Laughing", "Joyful Jump"]),
    S("emotion_neg", "生氣、難過、害怕、失敗", "emote", "ok", ["Angry", "Crying", "Scared", "Terrified", "Defeated", "Disappointed", "Bored", "Angry Gesture"]),
    S("emotion_misc", "思考、驚訝、嘲諷", "emote", "ok", ["Thinking", "Surprised", "Taunt", "Insult", "Yawn", "Whatever Gesture", "Standing Taunt Battlecry"]),
]))

G.append(("10_NPC表演", "遊蕩詩人、舞者、樂手等 NPC 待機表演", [
    S("npc_music", "演奏與唱歌（詩人）", "npc", "ok", ["Guitar Playing", "Playing The Violin", "Piano Playing", "Playing Drums", "Singing", "Rapping"], "plan-base-npc-system：遊蕩詩人的演奏動畫（當時排除在範圍外）"),
    S("npc_dance", "跳舞（慶典、酒館）", "npc", "ok", ["Hip Hop Dancing", "Samba Dancing", "Salsa Dancing", "Rumba Dancing", "Swing Dancing", "Jazz Dancing", "Belly Dance", "Macarena Dance", "Silly Dancing", "Chicken Dance", "Can Can", "Twist Dance"], "庫裡還有霹靂舞、卡波耶拉、伸展台走秀、街舞等上百個，見分類資料夾 05_舞蹈與表演"),
    S("npc_wander", "閒晃待機（站崗、等人、看手機）", "npc", "ok", ["Looking Around", "Leaning On A Wall", "One Shoulder Lean", "Texting While Standing", "Nervously Look Around", "Checking Dice", "Cards", "Old Man Idle", "Old Man Walk"]),
    S("npc_gait", "特殊步態 NPC（老人、醉漢、小丑、矮人）", "npc", "ok", ["Old Man Walk", "Drunk Walk", "Scary Clown Walk", "Dwarf Walk", "Strut Walking", "Swagger Walk", "Sad Walk", "Happy Walk"]),
    S("npc_merchant", "商人、守衛", "npc", "ok", ["Counting", "Asking Question", "Acknowledging", "Beckoning", "Dismissing Gesture", "Military Signaling"]),
]))

G.append(("11_生物", "敵人與生物：人形的殭屍、突變體、獸人", [
    S("mob_zombie", "殭屍整套（待機、走、跑、攻擊、死亡）", "mob", "ok", ["Zombie Idle", "Zombie Walk", "Zombie Run", "Zombie Attack", "Zombie Death", "Zombie Reaction Hit", "Zombie Scream", "Zombie Crawl", "Zombie Stand Up", "Zombie Biting"], "人形敵人可直接用人型骨架"),
    S("mob_mutant", "突變體整套", "mob", "ok", ["Mutant Idle", "Mutant Walking", "Mutant Run", "Mutant Punch", "Mutant Jump Attack", "Mutant Roaring", "Mutant Dying", "Mutant Swiping"]),
    S("mob_orc", "獸人、矮人（哥布林類的人形敵人）", "mob", "ok", ["Orc Idle", "Orc Walk", "Dwarf Idle", "Dwarf Walk"], "只有待機與走路；攻擊借用其他近戰動作"),
    S("mob_humanoid_fight", "人形敵人戰鬥（借玩家的近戰與受擊）", "mob", "borrow", ["Standing Melee Attack Horizontal", "Standing Melee Combo Attack Ver. 1", "Standing React Small From Front", "Standing Death Forward 01"], "現有 6 個生物骨架只有 1 個人形，其他是四足、鳥等，Mixamo 沒有四足動作"),
    S("mob_quadruped", "四足、鳥、史萊姆等非人形生物", "mob", "gap", [], "Mixamo 只有人形骨架，做不了；要另找來源（例如 Creature Pack 的 zip 也是人形）或用規格工具／Blender 生成"),
]))
