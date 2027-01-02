#include "TotemLibrary.h"
#include "DiagLog.h"


TArray<FTotemData>& FTotemLibrary::MutableTotems()
{
    static TArray<FTotemData> Data = []
    {
        TArray<FTotemData> T;
        auto Add = [&](const TCHAR* Id, const TCHAR* Name, ETotemType Type, int32 Cost, int32 ReqLevel = 0)
        {
            FTotemData D;
            D.TotemId = Id;
            D.DisplayName = FText::FromString(Name);
            D.Type = Type;
            D.BaseAbilityPointCost = Cost;
            D.RequiredPlayerLevel = ReqLevel;
            T.Add(MoveTemp(D));
        };

        // ── 範圍（無門檻）── Godot TotemLibrary.cs:19-22
        Add(TEXT("area_fan"),     TEXT("扇形衝擊"),     ETotemType::Area, 6);
        Add(TEXT("area_around"),  TEXT("周身衝擊"),     ETotemType::Area, 8);
        Add(TEXT("area_distant"), TEXT("遠距圓形衝擊"), ETotemType::Area, 10);
        Add(TEXT("area_beam"),    TEXT("射線衝擊"),     ETotemType::Area, 8);
        // ── 武技（無門檻）── Godot TotemLibrary.cs:26-28
        Add(TEXT("technique_sword"),  TEXT("劍技"), ETotemType::Technique, 8);
        Add(TEXT("technique_punch"),  TEXT("拳擊"), ETotemType::Technique, 6);
        Add(TEXT("technique_shield"), TEXT("盾防"), ETotemType::Technique, 7);
        // ── 投射物（無門檻）── Godot TotemLibrary.cs:32-33
        Add(TEXT("projectile_energy"),   TEXT("能量投射"), ETotemType::Projectile, 10);
        Add(TEXT("projectile_physical"), TEXT("實物投射"), ETotemType::Projectile, 12);
        // ── 被動（無門檻）── Godot TotemLibrary.cs:37-38
        Add(TEXT("passive_continuous"), TEXT("持續偵測"), ETotemType::Passive, 3);
        Add(TEXT("passive_switch"),     TEXT("開關式"),   ETotemType::Passive, 4);
        // ── 變幻（LV 20+）── Godot TotemLibrary.cs:41-45
        Add(TEXT("morph_speed"),      TEXT("加速形態"), ETotemType::Morph, 10, 20);
        Add(TEXT("morph_flight"),     TEXT("飛行形態"), ETotemType::Morph, 15, 20);
        Add(TEXT("morph_invisible"),  TEXT("隱身形態"), ETotemType::Morph, 15, 20);
        Add(TEXT("morph_strengthen"), TEXT("強化形態"), ETotemType::Morph, 12, 20);
        Add(TEXT("morph_possession"), TEXT("附體形態"), ETotemType::Morph, 20, 20);
        // ── 位移（LV 20+）── Godot TotemLibrary.cs:48-51
        Add(TEXT("displace_dash"),     TEXT("衝刺"),     ETotemType::Displacement, 8,  20);
        Add(TEXT("displace_teleport"), TEXT("瞬移"),     ETotemType::Displacement, 15, 20);
        Add(TEXT("displace_dodge"),    TEXT("閃避翻滾"), ETotemType::Displacement, 10, 20);
        Add(TEXT("displace_portal"),   TEXT("傳送門"),   ETotemType::Displacement, 18, 20);
        // ── 召喚（LV 30+）── Godot TotemLibrary.cs:54-59
        Add(TEXT("summon_minion"),   TEXT("召喚精靈"), ETotemType::Summon, 15, 30);
        Add(TEXT("summon_turret"),   TEXT("召喚砲台"), ETotemType::Summon, 18, 30);
        Add(TEXT("summon_guardian"), TEXT("召喚護衛"), ETotemType::Summon, 14, 30);
        Add(TEXT("summon_weapon"),   TEXT("召喚武器"), ETotemType::Summon, 16, 30);
        Add(TEXT("summon_building"), TEXT("召喚建築"), ETotemType::Summon, 22, 30);
        Add(TEXT("summon_vehicle"),  TEXT("召喚載具"), ETotemType::Summon, 20, 30);
        // ── 領域（LV 50+）── Godot TotemLibrary.cs:62-64
        Add(TEXT("domain_barrier"), TEXT("結界"),     ETotemType::Domain, 20, 50);
        Add(TEXT("domain_terrain"), TEXT("地形改造"), ETotemType::Domain, 25, 50);
        Add(TEXT("domain_weather"), TEXT("天候操控"), ETotemType::Domain, 30, 50);
        // 領域容器（2026-12-28，docs/plan-zone-container.md）：取代上面三個專用領域；效果由「定義圖騰」定義，設定走領域修飾。基礎點數與 LV 沿用 20～30／LV50（你同意的預設）
        Add(TEXT("domain_zone"), TEXT("領域"), ETotemType::Domain, 25, 50);
        Add(TEXT("domain_dispel"), TEXT("解除領域"), ETotemType::Domain, 15, 50);   // 破除自己所在的領域；MP 類型優先級要至少等於對方（2026-12-28；基礎 15 點是我補的）
        return T;
    }();
    return Data;
}

const TArray<FDotInterval>& FTotemLibrary::DotIntervals()
{
    static const TArray<FDotInterval> V = {
        { FName(TEXT("i01")),  TEXT("0.1"),  0.1f }, { FName(TEXT("i025")), TEXT("0.25"), 0.25f },
        { FName(TEXT("i05")),  TEXT("0.5"),  0.5f }, { FName(TEXT("i1")),   TEXT("1"),    1.f },
        { FName(TEXT("i2")),   TEXT("2"),    2.f },  { FName(TEXT("i3")),   TEXT("3"),    3.f },
        { FName(TEXT("i5")),   TEXT("5"),    5.f } };
    return V;
}
const TArray<FOptionValue>& FTotemLibrary::ChainPowers()
{
    static const TArray<FOptionValue> V = {
        { FName(TEXT("p10")), TEXT("10%"), 0.1f }, { FName(TEXT("p20")), TEXT("20%"), 0.2f }, { FName(TEXT("p30")), TEXT("30%"), 0.3f },
        { FName(TEXT("p50")), TEXT("50%"), 0.5f }, { FName(TEXT("p75")), TEXT("75%"), 0.75f }, { FName(TEXT("p100")), TEXT("100%"), 1.f } };
    return V;
}
const TArray<FOptionValue>& FTotemLibrary::RedDotDurations()
{
    static const TArray<FOptionValue> V = {
        { FName(TEXT("d3")), TEXT("3"), 3.f }, { FName(TEXT("d5")), TEXT("5"), 5.f },
        { FName(TEXT("d10")), TEXT("10"), 10.f }, { FName(TEXT("d15")), TEXT("15"), 15.f } };
    return V;
}
const TArray<FOptionValue>& FTotemLibrary::RedDotRates()
{
    static const TArray<FOptionValue> V = {
        { FName(TEXT("r025")), TEXT("0.25"), 0.25f }, { FName(TEXT("r05")), TEXT("0.5"), 0.5f }, { FName(TEXT("r1")), TEXT("1"), 1.f },
        { FName(TEXT("r2")), TEXT("2"), 2.f }, { FName(TEXT("r3")), TEXT("3"), 3.f }, { FName(TEXT("r5")), TEXT("5"), 5.f } };
    return V;
}
const TArray<FOptionValue>& FTotemLibrary::HealKinds()
{
    static const TArray<FOptionValue> V = {
        { FName(TEXT("max_hp")),   TEXT("最大生命值 %"),   1.f }, { FName(TEXT("max_mp")),   TEXT("最大MP %"),   1.f }, { FName(TEXT("max_sp")),   TEXT("最大體力 %"),   1.f },
        { FName(TEXT("lost_hp")),  TEXT("已失去生命值 %"), 1.f }, { FName(TEXT("lost_mp")),  TEXT("已失去MP %"), 1.f }, { FName(TEXT("lost_sp")),  TEXT("已失去體力 %"), 1.f },
        { FName(TEXT("fixed_hp")), TEXT("固定生命值"),     0.f }, { FName(TEXT("fixed_mp")), TEXT("固定MP"),     0.f }, { FName(TEXT("fixed_sp")), TEXT("固定體力"),     0.f } };
    return V;
}
const TArray<FOptionValue>& FTotemLibrary::StageWindows()
{
    static const TArray<FOptionValue> V = {
        { FName(TEXT("w0")), TEXT("不限時"), 0.f }, { FName(TEXT("w1")), TEXT("1 秒"), 1.f }, { FName(TEXT("w2")), TEXT("2 秒"), 2.f },
        { FName(TEXT("w3")), TEXT("3 秒"), 3.f }, { FName(TEXT("w5")), TEXT("5 秒"), 5.f }, { FName(TEXT("w10")), TEXT("10 秒"), 10.f } };
    return V;
}
const TArray<FName>& FTotemLibrary::ChantModeOptions()
{
    static const TArray<FName> V = { FName(TEXT("type")), FName(TEXT("voice")) };
    return V;
}
const TArray<FName>& FTotemLibrary::SkillTransferOptions()
{
    static const TArray<FName> V = { FName(TEXT("steal")), FName(TEXT("copy")) };
    return V;
}
const TArray<FOptionValue>& FTotemLibrary::NegativeCostStatuses()
{
    // 所有負面的異常狀態（正面的霸體、虛化、無敵、元素抵抗、發光、鏡像不列）；Id 與遊戲端 AbnormalStatusId 同名
    static const TArray<FOptionValue> V = {
        { FName(TEXT("Burn")), TEXT("燒傷"), 0.f }, { FName(TEXT("Suffocation")), TEXT("窒息"), 0.f }, { FName(TEXT("Starvation")), TEXT("飢餓"), 0.f },
        { FName(TEXT("Wet")), TEXT("潮濕"), 0.f }, { FName(TEXT("Frostbite")), TEXT("凍傷"), 0.f }, { FName(TEXT("Frozen")), TEXT("結凍"), 0.f },
        { FName(TEXT("Poison")), TEXT("中毒"), 0.f }, { FName(TEXT("DarkErosion")), TEXT("暗蝕"), 0.f }, { FName(TEXT("InstantDeath")), TEXT("即死"), 0.f },
        { FName(TEXT("Paralysis")), TEXT("麻痺"), 0.f }, { FName(TEXT("EnergySeal")), TEXT("能量封印"), 0.f }, { FName(TEXT("SkillSeal")), TEXT("封技"), 0.f },
        { FName(TEXT("Bleed")), TEXT("流血"), 0.f }, { FName(TEXT("Petrification")), TEXT("石化"), 0.f }, { FName(TEXT("Dizzy")), TEXT("暈眩"), 0.f },
        { FName(TEXT("Cripple")), TEXT("癱瘓"), 0.f }, { FName(TEXT("Fear")), TEXT("恐懼"), 0.f }, { FName(TEXT("ExtremeFear")), TEXT("極度恐懼"), 0.f },
        { FName(TEXT("BadLuck")), TEXT("噩運"), 0.f }, { FName(TEXT("MiningFatigue")), TEXT("採掘疲勞"), 0.f }, { FName(TEXT("Weakness")), TEXT("虛弱"), 0.f }, { FName(TEXT("Slow")), TEXT("減速"), 0.f },
        { FName(TEXT("OnFire")), TEXT("著火"), 0.f }, { FName(TEXT("VisionFog")), TEXT("視線遮蔽：霧"), 0.f }, { FName(TEXT("VisionBlack")), TEXT("視線遮蔽：黑"), 0.f },
        { FName(TEXT("Blind")), TEXT("失明"), 0.f }, { FName(TEXT("Stagger")), TEXT("硬直"), 0.f }, { FName(TEXT("Wither")), TEXT("凋零"), 0.f },
        { FName(TEXT("Dust")), TEXT("沙塵"), 0.f }, { FName(TEXT("Rooted")), TEXT("紮根"), 0.f } };
    return V;
}
float FTotemLibrary::OptionValueOf(const TArray<FOptionValue>& Table, FName Option, float Default)
{
    for (const FOptionValue& O : Table) if (O.Option == Option) return O.Value;
    return Default;
}
const TArray<FName>& FTotemLibrary::IgnoreDefOptions()
{
    static const TArray<FName> V = { FName(TEXT("physical")), FName(TEXT("energy")) };
    return V;
}
const TArray<FName>& FTotemLibrary::IgnoreResOptions()
{
    static const TArray<FName> V = {
        FName(TEXT("metal")), FName(TEXT("wood")), FName(TEXT("water")), FName(TEXT("fire")), FName(TEXT("earth")),
        FName(TEXT("ice")), FName(TEXT("wind")), FName(TEXT("light")), FName(TEXT("dark")), FName(TEXT("thunder")), FName(TEXT("poison")),
        FName(TEXT("time")), FName(TEXT("space")), FName(TEXT("genesis")), FName(TEXT("causality")), FName(TEXT("cycle")),
        FName(TEXT("life_death")), FName(TEXT("soul")), FName(TEXT("yin_yang")), FName(TEXT("extreme")), FName(TEXT("infinite")),
        FName(TEXT("create")), FName(TEXT("dimension")), FName(TEXT("world")), FName(TEXT("chaos")) };
    return V;
}
FString FTotemLibrary::IgnoreOptionLabel(FName Option)
{
    static const TMap<FName, FString> L = {
        { FName(TEXT("physical")), TEXT("物理") }, { FName(TEXT("energy")), TEXT("能量") },
        { FName(TEXT("metal")), TEXT("金") }, { FName(TEXT("wood")), TEXT("木") }, { FName(TEXT("water")), TEXT("水") },
        { FName(TEXT("fire")), TEXT("火") }, { FName(TEXT("earth")), TEXT("土") }, { FName(TEXT("ice")), TEXT("冰") },
        { FName(TEXT("wind")), TEXT("風") }, { FName(TEXT("light")), TEXT("光") }, { FName(TEXT("dark")), TEXT("暗") },
        { FName(TEXT("thunder")), TEXT("雷") }, { FName(TEXT("poison")), TEXT("毒") },
        { FName(TEXT("time")), TEXT("時間") }, { FName(TEXT("space")), TEXT("空間") }, { FName(TEXT("genesis")), TEXT("造化") },
        { FName(TEXT("causality")), TEXT("因果") }, { FName(TEXT("cycle")), TEXT("輪迴") }, { FName(TEXT("life_death")), TEXT("生死") },
        { FName(TEXT("soul")), TEXT("靈魂") }, { FName(TEXT("yin_yang")), TEXT("陰陽") }, { FName(TEXT("extreme")), TEXT("極點") },
        { FName(TEXT("infinite")), TEXT("無量") }, { FName(TEXT("create")), TEXT("創造") }, { FName(TEXT("dimension")), TEXT("次元") },
        { FName(TEXT("world")), TEXT("世界") }, { FName(TEXT("chaos")), TEXT("混沌") } };
    const FString* V = L.Find(Option);
    return V ? *V : Option.ToString();
}
float FTotemLibrary::DotIntervalSeconds(FName Option)
{
    for (const FDotInterval& I : DotIntervals()) if (I.Option == Option) return I.Seconds;
    return 1.f;
}

TArray<FEngraveData>& FTotemLibrary::MutableEngravings()
{
    static TArray<FEngraveData> Data = []
    {
        TArray<FEngraveData> E;
        auto Add = [&](const TCHAR* Id, const TCHAR* Name, EEngraveColor Color,
                       EScalingType Scaling, float Coef, float BaseEffect, int32 BaseCost,
                       bool bRestriction = false, int32 ReqLevel = 0,
                       FName Elem = NAME_None,
                       EEngraveCategory Category = EEngraveCategory::Modifier,
                       EEngraveTrigger Trigger = EEngraveTrigger::OnCast)
        {
            FEngraveData D;
            D.EngraveId     = Id;
            D.DisplayName   = FText::FromString(Name);
            D.Color         = Color;
            D.Scaling       = Scaling;
            D.ScalingCoefficient = Coef;
            D.BaseEffect    = BaseEffect;
            D.BaseCost      = BaseCost;
            D.bIsRestriction = bRestriction;
            D.RequiredPlayerLevel = ReqLevel;
            D.Element       = Elem;
            D.Category      = Category;
            D.Trigger       = Trigger;
            E.Add(MoveTemp(D));
        };

        using SC = EScalingType;
        using GC = EEngraveColor;

        // ── 白：傷害型 ── Godot TotemLibrary.cs:74-80
        Add(TEXT("white_dmg"),        TEXT("傷害增幅"), GC::White, SC::Hyperbolic, 1.0f, 0.f, 2);
        // 2026-12-27 白色傷害刻印重整（docs/設定-傷害刻印.md；使用者定案）：
        //  穿透＝投射物可穿過的敵人數；固定傷害＝不吃攻擊力／防禦／減傷、吃抗性的固定數字；真實傷害＝全不吃；
        //  暴擊機率＝加在暴擊率上；持續傷害（原連續傷害）、多段攻擊、無視防禦（物理／能量）、無視抗性（各元素與法則）為選單刻印，
        //  各選項是下面迴圈註冊的獨立刻印（編號 white_ignore_def_*、white_ignore_res_*、white_chain_*），由 NodeContent 的選單換回。
        Add(TEXT("white_beat_bonus"), TEXT("節拍加成"), GC::White, SC::Linear,     1.f,  0.f, 3);   // 2027-01-01 你要求「依連續準拍數加成傷害%」由我設計：點數＝每個連續準拍加成幾 %（1 點＝1%）；基礎成本 3（我補的）
        Add(TEXT("white_fixed"),      TEXT("固定傷害"), GC::White, SC::Linear,     5.f,  0.f, 2);
        Add(TEXT("white_true"),       TEXT("真實傷害"), GC::White, SC::Linear,     5.f,  0.f, 4);   // 【我補的】成本待確認
        Add(TEXT("white_crit"),       TEXT("暴擊機率"), GC::White, SC::Hyperbolic, 1.5f, 0.f, 3);
        Add(TEXT("white_segments"),   TEXT("多段攻擊"), GC::White, SC::Linear,     1.f,  1.f, 3);   // 段數＝1＋點數；【我補的】成本待確認
        // 多參數刻印（2026-12-28 步驟 2；參數宣告在 EngraveParams.cpp）：
        //  連續傷害＝點數是持續秒數（1＋點數）、參數是觸發間隔與強度；無視防禦／抗性＝參數是物理或能量、哪個元素或法則。
        Add(TEXT("white_chain"),      TEXT("連續傷害"), GC::White, SC::Linear,     1.f,  1.f, 4);   // 【我補的】成本待確認（原本強度另有一個刻印 +2，現在併進來沒另外加）
        Add(TEXT("white_ignore_def"), TEXT("無視防禦"), GC::White, SC::Hyperbolic, 0.8f, 0.f, 5);
        Add(TEXT("white_ignore_res"), TEXT("無視抗性"), GC::White, SC::Hyperbolic, 0.8f, 0.f, 5);

        // ── 橙：控制型 ── Godot TotemLibrary.cs:83-92
        Add(TEXT("orange_push"),        TEXT("擊退"),     GC::Orange, SC::Linear,     1.f, 1.f, 3);
        // 減速刻印已拿掉（2026-12-28）：改成異常狀態〔減速〕，由〔附加狀態〕選單附加（red_slow 是它在選單後面的舊式編號）
        Add(TEXT("orange_freeze"),      TEXT("凍結機率"), GC::Orange, SC::Hyperbolic, 2.0f, 0.f, 4);
        Add(TEXT("orange_pull"),        TEXT("牽引"),     GC::Orange, SC::Linear,     1.f, 0.f, 3);
        Add(TEXT("orange_levitate"),    TEXT("浮力"),     GC::Orange, SC::Linear,     1.f, 0.f, 4);
        Add(TEXT("orange_pos_swap"),    TEXT("位置交換"), GC::Orange, SC::Linear,     0.f, 1.f, 6);
        Add(TEXT("orange_rand_tp"),     TEXT("隨機傳送"), GC::Orange, SC::Linear,     1.f, 0.f, 5);
        Add(TEXT("orange_prop_change"), TEXT("性質改造"), GC::Orange, SC::Linear,     0.f, 1.f, 7);
        Add(TEXT("orange_charm"),       TEXT("操控"),     GC::Orange, SC::Hyperbolic, 0.5f, 0.f, 8);

        // ── 藍：技能因子改造 ── Godot TotemLibrary.cs:95-103
        // （blue_passive/blue_switch_mode 已於 Godot 移至被動技能因子層，不在此列）
        // 改造刻印（只能放在「改造」圖騰）：多段發動＝選單（等下一次按鍵的時間限制）＋點數＝段數；可儲存式＝點數＝次數上限
        Add(TEXT("blue_multi"),             TEXT("多段發動"), GC::Blue, SC::Linear, 1.f,   0.f, 5, false, 0, NAME_None, EEngraveCategory::Remodel);   // 參數：等下一次按鍵的時間限制；點數＝段數
        Add(TEXT("blue_chargeable"),        TEXT("可儲存式"), GC::Blue, SC::Linear, 1.f,   0.f, 5, false, 0, NAME_None, EEngraveCategory::Remodel);
        Add(TEXT("blue_condition_trigger"), TEXT("條件觸發"), GC::Blue, SC::Linear, 0.f,   1.f, 4);
        Add(TEXT("blue_no_interrupt"),      TEXT("不可打斷"), GC::Blue, SC::Linear, 0.f,   1.f, 4, false, 0, NAME_None, EEngraveCategory::Remodel);
        Add(TEXT("blue_quick_cancel"),      TEXT("快速取消"), GC::Blue, SC::Linear, 0.1f,  0.f, 2, false, 0, NAME_None, EEngraveCategory::Remodel);
        // 宣告窗口（2026-12-28 你定案：窗口長度要能讓玩家自訂；選單＝縮短／拉長，點數＝調整量）：
        //  縮短＝窗口 0.5 秒起每點縮 0.05 秒（最短 0.05），點數花掉（越短越難被反制，越貴）；拉長＝每點加 0.1 秒（最長 3 秒），點數返還（限制型）。【數字是我補的，待確認】
        Add(TEXT("blue_declare_window_short"), TEXT("宣告窗口：縮短"), GC::Blue, SC::Linear, -0.05f, 0.5f, 0, false, 0, NAME_None, EEngraveCategory::Remodel);
        Add(TEXT("blue_declare_window_long"),  TEXT("宣告窗口：拉長"), GC::Blue, SC::Linear,  0.1f,  0.5f, 0, true, 0, NAME_None, EEngraveCategory::Remodel);
        // 開關切換（2026-12-28 你定案；原被動的「開關式」動作刻印移到這裡）：只能放在改造圖騰、技能必須是被動；按一下鍵打開、再按一下關閉；選單＝預設開啟／預設關閉
        Add(TEXT("blue_toggle"),      TEXT("開關切換"), GC::Blue, SC::Linear, 0.f, 1.f, 2, false, 0, NAME_None, EEngraveCategory::Remodel);   // 參數：預設開啟／預設關閉

        // ── 紅：侵略效果 ── Godot TotemLibrary.cs:106-121
        Add(TEXT("red_stun"),           TEXT("暈眩機率"),     GC::Red, SC::Hyperbolic, 2.0f, 0.f, 4);
        Add(TEXT("red_instakill"),      TEXT("瞬殺機率"),     GC::Red, SC::Hyperbolic, 0.1f, 0.f, 8);
        Add(TEXT("red_combo_break"),    TEXT("打斷"),         GC::Red, SC::Linear,     0.f,  1.f, 4);   // 讓這個技能的攻擊打斷對方的技能或宣告型技能的宣告；會被不可打斷擋住
        Add(TEXT("red_sense_deprive"),  TEXT("感官剝奪"),     GC::Red, SC::Hyperbolic, 1.0f, 0.f, 5);
        Add(TEXT("red_stack_amplify"),  TEXT("狀態疊加強化"), GC::Red, SC::Linear,     5.f,  0.f, 3);
        Add(TEXT("red_target_replace"), TEXT("目標替代"),     GC::Red, SC::Hyperbolic, 1.0f, 0.f, 7);
        // 持續傷害（紅，固定傷害型）：參數＝持續秒數、頻率；點數＝每跳固定傷害加點（5＋2×點）
        Add(TEXT("red_dot"),            TEXT("持續傷害"),     GC::Red, SC::Linear, 2.f, 5.f, 3);
        // 技能（奪取／複製）：參數＝奪取或複製（奪取 +2 點）；點數＝成功機率（每點 1%，上限 100）
        Add(TEXT("red_skill"),          TEXT("技能（奪取／複製）"), GC::Red, SC::Linear, 0.01f, 0.f, 8);
        // 技能無效化（原「無效化」，2026-12-28 你定名；連鎖系統用；設計稿 §11.4「無效化」要指定範圍，範圍越廣越貴）：這個技能結算時，把堆疊裡別人還沒結算的層無效化。
        // 參數：範圍＝緊鄰的上一層（預設）／對方所有層（+4，不含自己的）。沒有點數欄。成本是我補的，待確認
        Add(TEXT("red_negate"),         TEXT("技能無效化"),   GC::Red, SC::Linear, 0.f, 1.f, 6);
        // ── 領域修飾（天藍，2026-12-28；全部是「我補的」數值，待確認；參數宣告在 EngraveParams.cpp）──
        // 只對〔領域〕動作有效，裝在別的動作上沒有效果。範圍／存續／觸發間隔是數字參數（不是點數），點數欄只有持續封鎖有（＝優先級加成）。
        // ── 標記修飾（粉，2026-12-28 你同意先做這兩個；我補的成本，待確認）：只對〔附加標記〕有效 ──
        Add(TEXT("mark_duration"), TEXT("標記存續"), GC::Mark, SC::Linear, 0.f, 0.f, 1);
        Add(TEXT("mark_stacks"),   TEXT("標記疊層"), GC::Mark, SC::Linear, 0.f, 0.f, 1);
        Add(TEXT("zone_range"),    TEXT("領域範圍"),   GC::Zone, SC::Linear, 0.f, 0.f, 2);
        Add(TEXT("zone_anchor"),   TEXT("領域位置"),   GC::Zone, SC::Linear, 0.f, 0.f, 1);
        Add(TEXT("zone_lifetime"), TEXT("領域存續"),   GC::Zone, SC::Linear, 0.f, 0.f, 1);
        Add(TEXT("zone_target"),   TEXT("領域對象"),   GC::Zone, SC::Linear, 0.f, 0.f, 1);
        Add(TEXT("zone_block"),    TEXT("持續封鎖"),   GC::Zone, SC::Linear, 0.f, 1.f, 6);
        Add(TEXT("red_slow"),           TEXT("減速"),         GC::Red, SC::Linear,     1.f,  0.f, 3);   // 點數＝層數（每層移速 −10%，最多 10 層）；成本是我補的
        Add(TEXT("red_burn"),           TEXT("燒傷"),         GC::Red, SC::Linear,     1.f,  0.f, 3);
        Add(TEXT("red_bleed"),          TEXT("流血"),         GC::Red, SC::Linear,     1.f,  0.f, 3);
        Add(TEXT("red_petrify"),        TEXT("石化"),         GC::Red, SC::Hyperbolic, 1.5f, 0.f, 6);
        Add(TEXT("red_fear"),           TEXT("恐懼"),         GC::Red, SC::Hyperbolic, 1.5f, 0.f, 5);
        Add(TEXT("red_paralyze"),       TEXT("麻痺"),         GC::Red, SC::Hyperbolic, 1.5f, 0.f, 5);

        // ── 綠：輔助效果 ── Godot TotemLibrary.cs:124-135
        Add(TEXT("green_shield"),        TEXT("護盾值"),   GC::Green, SC::Linear,     10.f, 50.f, 3);
        // 回復（2026-12-28 你定案：單次與持續合成一個；多參數刻印的第一個示範，參數宣告在 EngraveParams.cpp）：
        // 模式（單次／持續）、種類（九項）、數量（＝點數）、持續秒數與頻率（只有持續模式）。基礎成本 2；持續模式額外 +3。
        // 效果值＝點數（Linear 1,0）。成本是我補的，待確認。
        Add(TEXT("green_heal"),          TEXT("回復"),     GC::Green, SC::Linear,     1.f,  0.f, 2);
        // 免疫異常狀態（2026-12-28 你要求）：選單＝免疫控制類／減益類／所有異常狀態；點數＝持續秒數。對施法者自己，結算時生效。
        // 控制類與減益類由我分類（見 AbnormalStatusEffects.h 的 AbnormalStatusClass）；暫時重傷（跛行、手傷…）是傷害的後果，不算在內。成本 6、免疫所有 +4 是我補的
        // 抵擋領域（綠，2026-12-28 你定案）：持續期間內不受領域效果影響（事件、持續封鎖都不算）；點數＝持續秒數；
        // 該技能的 MP 類型優先級要至少等於對方領域的 MP 類型優先級，否則對那個領域沒作用。成本 6 是我補的，待確認
        // 臨時強化（綠，2026-12-28 你定案）：選一個戰鬥屬性，輸入增加幾%（以套用當下的數值為基準），持續一段時間後還原；結算時給自己。
        // 參數：屬性（選單）、百分比（1～100，預設 20）、持續秒數（1～600，預設 10——你只說了「臨時」，秒數是我補的）。成本是我補的，待確認
        // 呼叫此容器（綠，2026-12-31 你定案）：掛在容器動作（發出投射物、領域發動、戰技發動…）上，有輸入欄，玩家必須替容器命名；
        // 命名之後定義圖騰的選單才會出現這個名字。刻印本身沒有執行端效果（名字由面板轉成動作的 DefineName）。成本 1 點是我補的，待確認
        Add(TEXT("green_call_container"), TEXT("呼叫此容器"), GC::Green, SC::Linear, 0.f, 0.f, 1);
        // 可破壞地形（綠，2026-12-29 你定案）：技能動作預設不破壞地形，裝上才會；沒有參數，MP 固定 6 點（你同意）
        Add(TEXT("green_destroy_terrain"), TEXT("可破壞地形"), GC::Green, SC::Linear, 0.f, 0.f, 6);
        // 附加爆炸（紅，2026-12-29 你定案；〔附加爆炸〕合併選單的三個選項）：成本小 4／大 8／超大 14（你同意）。變形、領域、投射物、戰技、範圍不再預設爆炸，要爆炸就裝這個
        Add(TEXT("blast_small"), TEXT("小爆炸"),   GC::Red, SC::Linear, 0.f, 0.f, 4);
        Add(TEXT("blast_large"), TEXT("大爆炸"),   GC::Red, SC::Linear, 0.f, 0.f, 8);
        Add(TEXT("blast_huge"),  TEXT("超大爆炸"), GC::Red, SC::Linear, 0.f, 0.f, 14);
        // ── 增益（2026-12-28 你採用；〔附加增益〕選單的新選項，docs/設定-增益狀態.md）：成本是我補的，待確認 ──
        Add(TEXT("green_deflect"),       TEXT("偏折護盾"), GC::Green, SC::Linear, 0.f, 0.f, 6);
        Add(TEXT("green_stealth"),       TEXT("隱匿"),     GC::Green, SC::Linear, 0.f, 0.f, 7);
        Add(TEXT("green_time_haste"),    TEXT("加速時流"), GC::Green, SC::Linear, 0.f, 0.f, 8);
        // 反射攻擊（2026-12-28 你把橙色空刻印〔反射攻擊〕移到綠色並接上）：選反射投射物／戰技／兩者，輸入持續秒數（預設 8 秒是我補的）
        Add(TEXT("green_reflect_atk"),   TEXT("反射攻擊"), GC::Green, SC::Linear, 0.f, 0.f, 6);
        Add(TEXT("green_focus"),         TEXT("專注"),     GC::Green, SC::Linear, 0.f, 0.f, 6);
        Add(TEXT("green_flight"),        TEXT("飛翔"),     GC::Green, SC::Linear, 0.f, 0.f, 8);
        // 吸收／反傷（吸血已有 green_lifesteal 空刻印，這次接上執行端）：多參數，沒有點數欄；持續秒數是我補的（你只說了百分比）
        Add(TEXT("green_absorb"),        TEXT("吸收"),     GC::Green, SC::Linear, 0.f, 0.f, 6);
        Add(TEXT("green_thorns"),        TEXT("反傷"),     GC::Green, SC::Linear, 0.f, 0.f, 5);
        Add(TEXT("green_temp_boost"),    TEXT("臨時強化"), GC::Green, SC::Linear, 0.f, 0.f, 5);
        Add(TEXT("green_zone_resist"),   TEXT("抵擋領域"), GC::Green, SC::Linear,     1.f,  0.f, 6);
        Add(TEXT("green_immunity"),      TEXT("免疫異常狀態"), GC::Green, SC::Linear, 1.f, 0.f, 6);
        Add(TEXT("green_explosion_guard"), TEXT("爆炸保護"),     GC::Green, SC::Linear, 0.f, 0.f, 2);   // 2026-12-31 你定案；選單小／中／大，額外成本 0／2／5（我補的）
        Add(TEXT("green_damage_immunity"), TEXT("免疫傷害"),     GC::Green, SC::Linear, 1.f, 0.f, 5);   // 2026-12-31 你定案；選單選傷害類型，點數＝持續秒數；基礎 5 點（我補的）
        Add(TEXT("green_mp_refund"),     TEXT("返還MP"),   GC::Green, SC::Linear, 1.f, 0.f, 6);   // 2027-01-01 你要求：返還 X% MP、上限 100%、需要較多能力點；1 點＝1%，基礎成本 6（我補的）
        Add(TEXT("green_death_replace"), TEXT("死亡替代"), GC::Green, SC::Hyperbolic, 0.5f, 0.f,  8);
        Add(TEXT("green_dmg_to_heal"),   TEXT("傷害轉治療"), GC::Green, SC::Hyperbolic, 1.0f, 0.f, 6);
        Add(TEXT("green_observe"),       TEXT("觀測強化"), GC::Green, SC::Linear,     1.f,  0.f,  2);
        Add(TEXT("green_lifesteal"),     TEXT("吸血"),     GC::Green, SC::Hyperbolic, 1.0f, 0.f,  5);
        Add(TEXT("green_invincible"),    TEXT("無敵"),     GC::Green, SC::Linear,     0.f,  1.f,  10);
        Add(TEXT("green_super_armor"),   TEXT("霸體"),     GC::Green, SC::Linear,     0.f,  1.f,  7);
        // 附加標記（2026-12-28 你定案規則）：選一個同一技能內的定義圖騰（名稱存在刻印文字），命中的當下就開始執行它，跟著目標移動，可疊加；沒做重複就只跑一次
        Add(TEXT("green_mark"),          TEXT("附加標記"), GC::Green, SC::Linear,     0.f,  1.f,  3);

        // ── 紫：額外操作 ── Godot TotemLibrary.cs:138-142
        // 額外操作整類是返還點數的限制型（2026-12-28 你定案：和黃色限制一樣可以增加點數）；成本欄位的數字改當作「返還的基礎點數」，待你確認要不要調
        Add(TEXT("purple_discover"),    TEXT("選擇型效果"),     GC::Purple, SC::Linear, 0.f,  2.f, 5);
        Add(TEXT("purple_rhythm"),      TEXT("節奏輸入加強"),   GC::Purple, SC::Linear, 0.5f, 1.f, 4, true);
        Add(TEXT("purple_puzzle"),      TEXT("謎題挑戰"),       GC::Purple, SC::Linear, 0.f,  1.f, 6, true);
        // 子彈操控、第一人稱射擊已改成流程刻印（Engraving.cpp：bullet_control、fps_shoot），不再是修飾刻印（2026-12-28）

        // ── 黃：能力限制（IsRestriction=true）── Godot TotemLibrary.cs:145-150
        Add(TEXT("yellow_cd"),            TEXT("冷卻限制"),   GC::Yellow, SC::Linear, 1.f, 0.f, 5, true);
        Add(TEXT("yellow_mp"),            TEXT("MP消耗限制"), GC::Yellow, SC::Linear, 1.f, 0.f, 5, true);
        Add(TEXT("yellow_range"),         TEXT("射程限制"),   GC::Yellow, SC::Linear, 1.f, 0.f, 4, true);
        Add(TEXT("yellow_hp_cost"),       TEXT("HP代價"),     GC::Yellow, SC::Linear, 2.f, 5.f, 8, true);
        Add(TEXT("yellow_use_condition"), TEXT("使用條件"),   GC::Yellow, SC::Linear, 1.f, 0.f, 6, true);
        // ── 投射物修飾（2026-12-27 新類型）：裝在投射物上才有效果，裝在別處可以、只是沒效果 ──
        Add(TEXT("white_pen"),          TEXT("穿透"),     GC::Projectile, SC::Linear,     1.f,  0.f, 2);
        Add(TEXT("blue_track_trail"),   TEXT("軌跡記錄"), GC::Projectile, SC::Linear,     0.5f, 1.f, 4);
        Add(TEXT("blue_track_replay"),  TEXT("軌跡回播"), GC::Projectile, SC::Linear,     0.5f, 1.f, 6);
        // 反彈：投射物碰到固定材質、放置物、會撞上的實體時反彈，點數＝可反彈次數；追蹤：自動追蹤附近的敵對實體，點數＝追蹤強度（轉向速度）。【成本是我補的，待確認】
        Add(TEXT("green_reflect"),      TEXT("反彈"),     GC::Projectile, SC::Linear,     1.f,  0.f, 4);
        Add(TEXT("green_tracking"),     TEXT("追蹤"),     GC::Projectile, SC::Linear,     1.f,  0.f, 4);   // 2026-12-31 改成選單：小追蹤／長期追蹤／絕對追蹤（總成本 4／8／14）
        // 投射物修飾（2026-12-31 你全部接受；docs/設定-戰技與投射物修飾.md §五）：成本是我補的
        Add(TEXT("proj_form"),      TEXT("改變投射物形式"), GC::Projectile, SC::Linear, 0.f, 0.f, 2);   // 同一個投射物只能有一個；預設是該 MP 的能量彈
        Add(TEXT("proj_burst"),     TEXT("連射"),           GC::Projectile, SC::Linear, 0.f, 0.f, 3);
        Add(TEXT("proj_multishot"), TEXT("多重射擊"),       GC::Projectile, SC::Linear, 0.f, 0.f, 4);
        Add(TEXT("proj_scatter"),   TEXT("散射"),           GC::Projectile, SC::Linear, 0.f, 0.f, 2);
        Add(TEXT("proj_path"),      TEXT("路徑改變"),       GC::Projectile, SC::Linear, 0.f, 0.f, 3);
        Add(TEXT("proj_formation"), TEXT("陣型改變"),       GC::Projectile, SC::Linear, 0.f, 0.f, 3);
        // 戰技修飾（2026-12-31 你全部接受）：同一個戰技「改變施放形式」只能有一個
        Add(TEXT("tech_form"),         TEXT("改變施放形式"),         GC::Technique, SC::Linear, 0.f, 0.f, 2);
        Add(TEXT("tech_quick_chain"),  TEXT("快速連擊"),             GC::Technique, SC::Linear, 0.f, 0.f, 3);
        Add(TEXT("tech_multi_body"),   TEXT("多重身"),               GC::Technique, SC::Linear, 0.f, 0.f, 4);
        Add(TEXT("tech_wave"),         TEXT("戰技釋放能量衝擊波"),   GC::Technique, SC::Linear, 0.f, 0.f, 4);
        Add(TEXT("tech_giant_shadow"), TEXT("戰技疊加巨大能量虛影"), GC::Technique, SC::Linear, 0.f, 0.f, 6);
        Add(TEXT("tech_weak_point"),   TEXT("弱點打擊"),             GC::Technique, SC::Linear, 0.f, 0.f, 3);
        Add(TEXT("tech_custom_path"),  TEXT("自訂路徑"),             GC::Technique, SC::Linear, 0.f, 0.f, 5);
        // ── 戰技修飾（2026-12-27 新類型）：目前沒有刻印歸這類，等你指定 ──
        // 詠唱（2026-12-28 移到紫色「額外操作」；仍是限制型＝返還點數；編號沿用 yellow_chant_*，避免動到存檔與詠唱邏輯）：兩種模式各一個選項刻印；點數由咒語文字當場算出（SkillChant），文字存在刻印的 ChantText
        Add(TEXT("yellow_chant_type"),  TEXT("輸入詠唱"), GC::Purple, SC::Linear, 1.f, 0.f, 2, true);
        Add(TEXT("yellow_chant_voice"), TEXT("發聲詠唱"), GC::Purple, SC::Linear, 1.f, 0.f, 2, true);
        // 負面代價：參數＝給自己附加哪個異常狀態；點數＝持續秒數
        Add(TEXT("yellow_negative_cost"), TEXT("負面代價"), GC::Yellow, SC::Linear, 1.f, 0.f, 7, true);

        // ── 屬性（元素，11 種）── Godot TotemLibrary.cs:153-163
        Add(TEXT("elem_metal"),   TEXT("金屬性"), GC::Elemental, SC::Hyperbolic, 0.8f, 0.f, 4, false, 0, FName(TEXT("Metal")));
        Add(TEXT("elem_wood"),    TEXT("木屬性"), GC::Elemental, SC::Hyperbolic, 0.8f, 0.f, 4, false, 0, FName(TEXT("Wood")));
        Add(TEXT("elem_water"),   TEXT("水屬性"), GC::Elemental, SC::Hyperbolic, 0.8f, 0.f, 4, false, 0, FName(TEXT("Water")));
        Add(TEXT("elem_fire"),    TEXT("火屬性"), GC::Elemental, SC::Hyperbolic, 0.8f, 0.f, 4, false, 0, FName(TEXT("Fire")));
        Add(TEXT("elem_earth"),   TEXT("土屬性"), GC::Elemental, SC::Hyperbolic, 0.8f, 0.f, 4, false, 0, FName(TEXT("Earth")));
        Add(TEXT("elem_ice"),     TEXT("冰屬性"), GC::Elemental, SC::Hyperbolic, 1.0f, 0.f, 5, false, 0, FName(TEXT("Ice")));
        Add(TEXT("elem_wind"),    TEXT("風屬性"), GC::Elemental, SC::Hyperbolic, 1.0f, 0.f, 5, false, 0, FName(TEXT("Wind")));
        Add(TEXT("elem_light"),   TEXT("光屬性"), GC::Elemental, SC::Hyperbolic, 1.2f, 0.f, 6, false, 0, FName(TEXT("Light")));
        Add(TEXT("elem_dark"),    TEXT("暗屬性"), GC::Elemental, SC::Hyperbolic, 1.2f, 0.f, 6, false, 0, FName(TEXT("Dark")));
        Add(TEXT("elem_thunder"), TEXT("雷屬性"), GC::Elemental, SC::Hyperbolic, 1.2f, 0.f, 6, false, 0, FName(TEXT("Thunder")));
        Add(TEXT("elem_poison"),  TEXT("毒屬性"), GC::Elemental, SC::Hyperbolic, 1.0f, 0.f, 5, false, 0, FName(TEXT("Poison")));

        // ── 動作（Action，技能因子加入時自動插入）── Godot TotemLibrary.cs:167-195
        const EEngraveCategory Act = EEngraveCategory::Action;
        Add(TEXT("act_area_fan"),         TEXT("扇形衝擊發動"),     GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_area_around"),      TEXT("周身衝擊發動"),     GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_area_distant"),     TEXT("遠距圓形衝擊發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_area_beam"),        TEXT("射線衝擊發動"),     GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_technique_sword"),  TEXT("劍技發動"),         GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_technique_punch"),  TEXT("打擊發動"),         GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_technique_shield"), TEXT("盾防發動"),         GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_projectile_energy"),   TEXT("能量投射發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_projectile_physical"), TEXT("實物投射發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_passive_continuous"),  TEXT("持續偵測發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnTick);
        Add(TEXT("act_passive_switch"),      TEXT("開關切換發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnTick);
        Add(TEXT("act_morph_speed"),         TEXT("加速形態發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_morph_flight"),        TEXT("飛行形態發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_morph_invisible"),     TEXT("隱身形態發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_morph_strengthen"),    TEXT("強化形態發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_morph_possession"),    TEXT("附體形態發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_dash"),                TEXT("衝刺"),         GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_teleport"),            TEXT("瞬移"),         GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_dodge"),               TEXT("閃避翻滾"),     GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_portal"),              TEXT("傳送門建立"),   GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_summon_minion"),       TEXT("召喚精靈發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_summon_turret"),       TEXT("召喚砲台發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_summon_guardian"),     TEXT("召喚護衛發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_summon_weapon"),       TEXT("召喚武器發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_summon_building"),     TEXT("召喚建築發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_summon_vehicle"),      TEXT("召喚載具發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_domain_barrier"),      TEXT("結界領域發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_domain_terrain"),      TEXT("地形改造發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_domain_weather"),      TEXT("天候操控發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_zone_dispel"),         TEXT("解除領域發動"), GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        // 使前一個動作附加標記（2026-12-31 你定案：附加標記改成容器動作）：效果是讓前一個動作附加標記；標記的細節（存續、疊層…）用標記修飾，名字用〔呼叫此容器〕。
        // 面板轉成引擎格式時，這個動作會併入前一個動作，變成它的 green_mark 修飾（執行端沿用）；本身沒有執行端。成本 3 點＝原附加標記的成本
        Add(TEXT("act_attach_mark"),         TEXT("使前一個動作附加標記"), GC::Action, SC::Linear, 0.f, 0.f, 3, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);
        Add(TEXT("act_zone"),                TEXT("領域發動"),     GC::Action, SC::Linear, 0.f, 0.f, 0, false, 0, NAME_None, Act, EEngraveTrigger::OnCast);   // 領域容器：定義圖騰名稱存在 ChantText

        // ── 法則（14 種，LV 50/65/80/100 解鎖）── Godot TotemLibrary.cs:199-212
        Add(TEXT("law_time"),      TEXT("時間"), GC::Law, SC::Hyperbolic, 0.5f, 0.f, 15, false, 50);
        Add(TEXT("law_space"),     TEXT("空間"), GC::Law, SC::Hyperbolic, 0.5f, 0.f, 15, false, 50);
        Add(TEXT("law_genesis"),   TEXT("造化"), GC::Law, SC::Hyperbolic, 0.5f, 0.f, 15, false, 50);
        Add(TEXT("law_causality"), TEXT("因果"), GC::Law, SC::Hyperbolic, 0.5f, 0.f, 15, false, 50);
        Add(TEXT("law_cycle"),      TEXT("輪迴"), GC::Law, SC::Hyperbolic, 0.3f, 0.f, 20, false, 65);
        Add(TEXT("law_life_death"), TEXT("生死"), GC::Law, SC::Hyperbolic, 0.3f, 0.f, 20, false, 65);
        Add(TEXT("law_soul"),       TEXT("靈魂"), GC::Law, SC::Hyperbolic, 0.3f, 0.f, 20, false, 65);
        Add(TEXT("law_yin_yang"),  TEXT("陰陽"), GC::Law, SC::Hyperbolic, 0.3f, 0.f, 20, false, 65);
        Add(TEXT("law_extreme"),   TEXT("極點"), GC::Law, SC::Hyperbolic, 0.2f, 0.f, 25, false, 80);
        Add(TEXT("law_infinite"),  TEXT("無量"), GC::Law, SC::Hyperbolic, 0.2f, 0.f, 25, false, 80);
        Add(TEXT("law_create"),    TEXT("創造"), GC::Law, SC::Hyperbolic, 0.2f, 0.f, 25, false, 80);
        Add(TEXT("law_dimension"), TEXT("次元"), GC::Law, SC::Hyperbolic, 0.2f, 0.f, 25, false, 80);
        Add(TEXT("law_world"),     TEXT("世界"), GC::Law, SC::Hyperbolic, 0.1f, 0.f, 30, false, 100);
        Add(TEXT("law_chaos"),     TEXT("混沌"), GC::Law, SC::Hyperbolic, 0.1f, 0.f, 30, false, 100);

        return E;
    }();
    return Data;
}

TSet<FName>& FTotemLibrary::MutableContainerActionIds()
{
    // Godot TotemLibrary.cs:219-229
    static TSet<FName> Ids = {
        TEXT("act_projectile_energy"), TEXT("act_projectile_physical"),
        TEXT("act_summon_minion"),     TEXT("act_summon_turret"),
        TEXT("act_summon_guardian"),   TEXT("act_summon_weapon"),
        TEXT("act_summon_building"),   TEXT("act_summon_vehicle"),
    };
    return Ids;
}

TMap<FName, FName>& FTotemLibrary::MutableDefaultActionEngraveId()
{
    // Godot TotemLibrary.cs:235-266
    static TMap<FName, FName> Map = {
        { TEXT("area_fan"),            TEXT("act_area_fan") },
        { TEXT("area_around"),         TEXT("act_area_around") },
        { TEXT("area_distant"),        TEXT("act_area_distant") },
        { TEXT("area_beam"),           TEXT("act_area_beam") },
        { TEXT("technique_sword"),     TEXT("act_technique_sword") },
        { TEXT("technique_punch"),     TEXT("act_technique_punch") },
        { TEXT("technique_shield"),    TEXT("act_technique_shield") },
        { TEXT("projectile_energy"),   TEXT("act_projectile_energy") },
        { TEXT("projectile_physical"), TEXT("act_projectile_physical") },
        { TEXT("passive_continuous"),  TEXT("act_passive_continuous") },
        { TEXT("passive_switch"),      TEXT("act_passive_switch") },
        { TEXT("morph_speed"),         TEXT("act_morph_speed") },
        { TEXT("morph_flight"),        TEXT("act_morph_flight") },
        { TEXT("morph_invisible"),     TEXT("act_morph_invisible") },
        { TEXT("morph_strengthen"),    TEXT("act_morph_strengthen") },
        { TEXT("morph_possession"),    TEXT("act_morph_possession") },
        { TEXT("displace_dash"),       TEXT("act_dash") },
        { TEXT("displace_teleport"),   TEXT("act_teleport") },
        { TEXT("displace_dodge"),      TEXT("act_dodge") },
        { TEXT("displace_portal"),     TEXT("act_portal") },
        { TEXT("summon_minion"),       TEXT("act_summon_minion") },
        { TEXT("summon_turret"),       TEXT("act_summon_turret") },
        { TEXT("summon_guardian"),     TEXT("act_summon_guardian") },
        { TEXT("summon_weapon"),       TEXT("act_summon_weapon") },
        { TEXT("summon_building"),     TEXT("act_summon_building") },
        { TEXT("summon_vehicle"),      TEXT("act_summon_vehicle") },
        { TEXT("domain_barrier"),      TEXT("act_domain_barrier") },
        { TEXT("domain_terrain"),      TEXT("act_domain_terrain") },
        { TEXT("domain_weather"),      TEXT("act_domain_weather") },
        { TEXT("domain_zone"),         TEXT("act_zone") },
        { TEXT("domain_dispel"),       TEXT("act_zone_dispel") },
    };
    return Map;
}

const FTotemData* FTotemLibrary::FindTotem(FName Id)
{
    for (const FTotemData& T : AllTotems())
        if (T.TotemId == Id) { SC_EXIT(SpellExit, "FTotemLibrary::FindTotem", "T_TotemId_Id"); return &T; }
    return nullptr;
}

const FEngraveData* FTotemLibrary::FindEngraving(FName Id)
{
    for (const FEngraveData& E : AllEngravings())
        if (E.EngraveId == Id) { SC_EXIT(SpellExit, "FTotemLibrary::FindEngraving", "E_EngraveId_Id"); return &E; }
    return nullptr;
}

// ── 唯讀存取（對外介面不變）───────────────────────────────────────
const TArray<FTotemData>&   FTotemLibrary::AllTotems()              { return MutableTotems(); }
const TArray<FEngraveData>& FTotemLibrary::AllEngravings()          { return MutableEngravings(); }
const TSet<FName>&          FTotemLibrary::ContainerActionIds()     { return MutableContainerActionIds(); }
const TMap<FName, FName>&   FTotemLibrary::DefaultActionEngraveId() { return MutableDefaultActionEngraveId(); }

// ── 遊戲端追加內容（S4：內建詞彙留在核心，遊戲端可追加）───────────
bool FTotemLibrary::RegisterTotem(FTotemData Data)
{
    if (Data.TotemId.IsNone() || FindTotem(Data.TotemId))
    {
        SC_DIAG(TotemLibrary, Warn, TEXT("FTotemLibrary::RegisterTotem: Id 為空或已存在，略過 '%s'"), *Data.TotemId.ToString());
        return false;
    }
    MutableTotems().Add(MoveTemp(Data));
    return true;
}

bool FTotemLibrary::RegisterEngraving(FEngraveData Data)
{
    if (Data.EngraveId.IsNone() || FindEngraving(Data.EngraveId))
    {
        SC_DIAG(TotemLibrary, Warn, TEXT("FTotemLibrary::RegisterEngraving: Id 為空或已存在，略過 '%s'"), *Data.EngraveId.ToString());
        return false;
    }
    MutableEngravings().Add(MoveTemp(Data));
    return true;
}

bool FTotemLibrary::RegisterContainerActionId(FName ActionEngraveId)
{
    if (ActionEngraveId.IsNone() || MutableContainerActionIds().Contains(ActionEngraveId)) { SC_EXIT(SpellExit, "FTotemLibrary::RegisterContainerActionId", "ActionEngraveId_IsNone_MutableContainerActionIds_Contain"); return false; }
    MutableContainerActionIds().Add(ActionEngraveId);
    return true;
}

bool FTotemLibrary::RegisterDefaultActionEngraveId(FName TotemId, FName ActionEngraveId)
{
    if (TotemId.IsNone() || ActionEngraveId.IsNone() || MutableDefaultActionEngraveId().Contains(TotemId))
    {
        SC_DIAG(TotemLibrary, Warn, TEXT("FTotemLibrary::RegisterDefaultActionEngraveId: 圖騰 Id 為空或已有對應，略過 '%s'"), *TotemId.ToString());
        return false;
    }
    MutableDefaultActionEngraveId().Add(TotemId, ActionEngraveId);
    return true;
}
