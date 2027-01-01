#include "RuneDefs.h"

// 符文定義（36 個：原型已有 5 個＋新增 28 個＋2027-01-01 連擊節拍 3 個＋天氣 2 個＋地下深度 2 個；舊刻印 var／took_damage／player_stat 直接改角色，見 Engraving.cpp）。
// 規則（FEngraveValidator／RuneTests 會檢查）：符文沒有 Typed 插槽，只有選單（Option）、文字（Text）、字面數字（Literal）。
// 選單選項與文字參數（狀態、元素、材質、物品、實體種類、能量類別…）由遊戲端資料表決定，這裡只宣告「有這個參數」；世界觀相關內容不寫死。

namespace
{
    FEngraveSlotDef Opt(const TCHAR* Name, const TArray<FName>& Options)
    {
        FEngraveSlotDef S; S.Name = FName(Name); S.Kind = ESlotKind::Option; S.Options = Options;
        S.DefaultOption = Options.Num() > 0 ? Options[0] : FName();
        return S;
    }
    FEngraveSlotDef Txt(const TCHAR* Name)
    {
        FEngraveSlotDef S; S.Name = FName(Name); S.Kind = ESlotKind::Text;
        return S;
    }
    FEngraveSlotDef Lit(const TCHAR* Name, float Default)
    {
        FEngraveSlotDef S; S.Name = FName(Name); S.Kind = ESlotKind::Literal; S.DefaultNumber = Default;
        return S;
    }
    FEngraveDef Rune(const TCHAR* Id, const TCHAR* Display, ESlotType Output, const TArray<FEngraveSlotDef>& Slots)
    {
        FEngraveDef D; D.Role = EEngraveRole::Rune; D.Id = FName(Id); D.DisplayName = Display; D.Output = Output; D.Slots = Slots;
        return D;
    }
    TArray<FName> Names(std::initializer_list<const TCHAR*> L)
    {
        TArray<FName> Out; for (const TCHAR* S : L) Out.Add(FName(S)); return Out;
    }
}

bool RuneDefs::IsVectorAttr(FName Attr) { return Attr == TEXT("pos") || Attr == TEXT("facing"); }

void RuneDefs::Append(TArray<FEngraveDef>& D)
{
    const TArray<FName>& Subjects = FRuneSubjects::All();
    const TArray<FName> Attrs = Names({ TEXT("hp"), TEXT("maxhp"), TEXT("mp"), TEXT("maxmp"), TEXT("attack"), TEXT("defense"), TEXT("speed"), TEXT("pos"), TEXT("facing") });
    const TArray<FName> Emotions = Names({ TEXT("joy"), TEXT("disgust"), TEXT("pleasure"), TEXT("sorrow"), TEXT("excitement"), TEXT("fear"), TEXT("anger"), TEXT("apathy") });   // 喜厭樂哀興懼怒漠（情緒系統的 Id）
    // 「對象」選單：除了單一對象，也可選友方／敵方／任意（多值；只能用在條件裡）
    auto Subj = [&](const TCHAR* Name = TEXT("subject")) { return Opt(Name, Subjects); };
    // 選「最近敵人」時用的兩個字面數字（第幾近、半徑〔格〕）
    const FEngraveSlotDef Nth = Lit(TEXT("nth"), 0.f);
    const FEngraveSlotDef Radius = Lit(TEXT("radius"), 10.f);

    // ── 實體型（輸出實體）────────────────────────────────────────
    D.Add(Rune(TEXT("rune_entity"), TEXT("實體對象"), ESlotType::Entity, { Opt(TEXT("subject"), Names({ TEXT("self"), TEXT("nearest") })), Nth, Radius }));
    D.Add(Rune(TEXT("rune_eye_enemy"), TEXT("眼前敵人"), ESlotType::Entity, { Lit(TEXT("max_dist"), 30.f) }));   // 準心指到的敵人；沒有就取離準心射線最近的
    D.Add(Rune(TEXT("rune_locked"), TEXT("當前鎖定目標"), ESlotType::Entity, {}));
    D.Add(Rune(TEXT("rune_attacker"), TEXT("攻擊者"), ESlotType::Entity, {}));
    D.Add(Rune(TEXT("rune_any"), TEXT("任意"), ESlotType::Entity, { Opt(TEXT("filter"), Names({ TEXT("any"), TEXT("ally"), TEXT("enemy") })) }));

    // ── 數值型 ───────────────────────────────────────────────────
    D.Add(Rune(TEXT("rune_attr"), TEXT("實體屬性"), ESlotType::Number, { Subj(), Opt(TEXT("attr"), Attrs), Nth, Radius }));   // 輸出型別依屬性：位置／面向＝座標（FEngraveTypes::Resolve）
    D.Add(Rune(TEXT("rune_near_count"), TEXT("附近敵人數量"), ESlotType::Number, { Lit(TEXT("radius"), 10.f) }));
    D.Add(Rune(TEXT("rune_near_projectile_count"), TEXT("附近投射物數量"), ESlotType::Number, { Lit(TEXT("radius"), 10.f) }));
    D.Add(Rune(TEXT("rune_emotion"), TEXT("情緒值"), ESlotType::Number, { Opt(TEXT("emotion"), Emotions) }));
    D.Add(Rune(TEXT("rune_energy"), TEXT("能量剩餘"), ESlotType::Number, { Txt(TEXT("energy_class")) }));
    D.Add(Rune(TEXT("rune_combo"), TEXT("連擊數"), ESlotType::Number, {}));
    // 連擊節拍（2027-01-01；docs/plan-連擊系統.md）：讀施法者自己的連擊追蹤器。BPM、容許誤差為字面數字（預設 120、15%，我補的）
    // 天氣（2027-01-01；docs/plan-天氣系統.md W4）：讀玩家所在位置的天氣（施法者是玩家時＝自己腳下；敵人、NPC 用同一份玩家處天氣，之後再細分）
    D.Add(Rune(TEXT("rune_weather_value"), TEXT("天氣數值"), ESlotType::Number, { Opt(TEXT("kind"), Names({ TEXT("temperature"), TEXT("wind_speed"), TEXT("wind_dir"), TEXT("humidity"), TEXT("uv"), TEXT("aqi"), TEXT("rain_chance"), TEXT("intensity"), TEXT("visibility") })) }));
    // 地下深度（2027-01-01；docs/plan-地下管理.md）：讀玩家所在位置的深度帶（資料表，Id／標籤由遊戲端資料決定）
    D.Add(Rune(TEXT("rune_depth_value"), TEXT("地下深度"), ESlotType::Number, { Opt(TEXT("kind"), Names({ TEXT("depth_units"), TEXT("fraction"), TEXT("blend") })) }));
    D.Add(Rune(TEXT("rune_combo_gap"), TEXT("打擊間隔（秒）"), ESlotType::Number, {}));   // 最近兩次打擊的間隔；連擊不足兩下＝0
    D.Add(Rune(TEXT("rune_beat_streak"), TEXT("連續準拍數"), ESlotType::Number, { Lit(TEXT("bpm"), 120.f), Lit(TEXT("tolerance"), 15.f) }));   // 往回數連續幾次間隔都準拍
    D.Add(Rune(TEXT("rune_on_beat"), TEXT("準拍打擊"), ESlotType::Condition, { Lit(TEXT("bpm"), 120.f), Lit(TEXT("tolerance"), 15.f) }));   // 最近一次打擊是否準拍
    D.Add(Rune(TEXT("rune_loop_index"), TEXT("迴圈第幾輪"), ESlotType::Number, {}));
    D.Add(Rune(TEXT("rune_cast_time"), TEXT("技能已執行秒數"), ESlotType::Number, {}));
    D.Add(Rune(TEXT("rune_game_time"), TEXT("遊戲時間"), ESlotType::Number, { Opt(TEXT("kind"), Names({ TEXT("hour"), TEXT("day") })) }));
    D.Add(Rune(TEXT("rune_status_stacks"), TEXT("狀態層數"), ESlotType::Number, { Subj(), Txt(TEXT("status")), Nth, Radius }));
    D.Add(Rune(TEXT("rune_height"), TEXT("離地高度"), ESlotType::Number, { Subj(), Nth, Radius }));
    D.Add(Rune(TEXT("rune_hurt_amount"), TEXT("本幀受傷量"), ESlotType::Number, {}));
    D.Add(Rune(TEXT("rune_random"), TEXT("隨機數"), ESlotType::Number, { Lit(TEXT("min"), 0.f), Lit(TEXT("max"), 1.f) }));

    // ── 座標型 ───────────────────────────────────────────────────
    D.Add(Rune(TEXT("rune_aim_point"), TEXT("準心命中點"), ESlotType::Vector, { Lit(TEXT("max_dist"), 30.f) }));
    D.Add(Rune(TEXT("rune_anchor"), TEXT("錨點"), ESlotType::Vector, {}));   // 最近一次「設錨點」時施法者所在的位置（沒設過＝0,0,0）

    // ── 條件型 ───────────────────────────────────────────────────
    D.Add(Rune(TEXT("rune_depth_band"), TEXT("所在深度層"), ESlotType::Condition, { Txt(TEXT("band")) }));   // 文字＝深度帶 Id 或標籤（mine、water、cavern、deep、hot…；surface＝在地表）；空＝在地下任何一層
    D.Add(Rune(TEXT("rune_weather"), TEXT("目前天氣"), ESlotType::Condition, { Txt(TEXT("weather")) }));   // 文字＝天氣 Id 或標籤（rain、snow、thunder、wet、cold、stormy…）；空＝有任何事件天氣
    D.Add(Rune(TEXT("rune_flag"), TEXT("狀態旗標"), ESlotType::Condition, { Subj(), Opt(TEXT("flag"), Names({ TEXT("air"), TEXT("water"), TEXT("ground"), TEXT("day"), TEXT("night") })), Nth, Radius }));
    D.Add(Rune(TEXT("rune_status"), TEXT("實體狀態"), ESlotType::Condition,
        { Subj(), Txt(TEXT("status")), Opt(TEXT("mode"), Names({ TEXT("has"), TEXT("applied"), TEXT("removed") })), Nth, Radius }));
    D.Add(Rune(TEXT("rune_weapon"), TEXT("持有武器類別"), ESlotType::Condition, { Subj(), Txt(TEXT("weapon_class")), Nth, Radius }));
    D.Add(Rune(TEXT("rune_element"), TEXT("身上附著元素"), ESlotType::Condition, { Subj(), Txt(TEXT("element")), Nth, Radius }));
    D.Add(Rune(TEXT("rune_material"), TEXT("腳下材質"), ESlotType::Condition, { Subj(), Txt(TEXT("material")), Nth, Radius }));
    D.Add(Rune(TEXT("rune_skill_energy"), TEXT("本技能能量類別"), ESlotType::Condition, { Txt(TEXT("energy_class")) }));
    D.Add(Rune(TEXT("rune_item"), TEXT("持有物品"), ESlotType::Condition, { Subj(), Txt(TEXT("item")), Opt(TEXT("where"), Names({ TEXT("any"), TEXT("hand"), TEXT("bag") })), Nth, Radius }));
    D.Add(Rune(TEXT("rune_kind"), TEXT("實體種類"), ESlotType::Condition, { Subj(), Txt(TEXT("kind")), Nth, Radius }));
    D.Add(Rune(TEXT("rune_same"), TEXT("比對相同"), ESlotType::Condition,
        { Subj(TEXT("subject")), Subj(TEXT("subject_b")), Opt(TEXT("item"), Names({ TEXT("element"), TEXT("weapon"), TEXT("kind") })), Nth, Radius }));
    D.Add(Rune(TEXT("rune_action"), TEXT("實體行為"), ESlotType::Condition, { Subj(), Txt(TEXT("action")), Nth, Radius }));   // 動作欄填動作 Id 或類別 Id（見 docs/plan-實體行為事件.md）
    D.Add(Rune(TEXT("rune_mark"), TEXT("實體標記"), ESlotType::Condition, { Subj(), Txt(TEXT("mark")), Nth, Radius }));
}
