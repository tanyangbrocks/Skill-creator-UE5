#include "EngraveParams.h"
#include "DiagLog.h"
#include "TotemLibrary.h"
#include "ManaTypeRegistry.h"

namespace
{
    using EK = EEngraveParamKind;

    // 持續封鎖：封鎖哪一類技能（2026-12-28）——所有技能（+4）、所有 MP（+4：只要用到 MP 的技能）、某一種 MP 類型（+2，由登記表列出）、某個元素或法則；點數＝優先級加成。
    // MP 類型的選項來自 FManaTypeRegistry（遊戲端啟動時才註冊），所以登記表的內容變了就重建（見 Find）。成本是我補的，待確認
    FEngraveParamSet BuildZoneBlock()
    {
        FEngraveParamSet S;
        TArray<FEngraveParamOption> Opts;
        Opts.Add({ FName(TEXT("all")), TEXT("所有技能"), 4 });
        Opts.Add({ FName(TEXT("mp_all")), TEXT("所有 MP（用到 MP 的技能）"), 4 });
        for (const FManaType* MT : FManaTypeRegistry::Get().GetSortedForHud())
            if (MT) Opts.Add({ FName(*(TEXT("mp:") + MT->Key.ToString())), FString::Printf(TEXT("MP：%s"), *MT->DisplayName.ToString()), 2 });
        for (const FName& O : FTotemLibrary::IgnoreResOptions()) Opts.Add({ O, FTotemLibrary::IgnoreOptionLabel(O), 0 });
        FEngraveParamDef D; D.Key = TEXT("block"); D.Label = TEXT("封鎖"); D.Kind = EEngraveParamKind::Menu; D.Options = MoveTemp(Opts); D.DefaultOption = TEXT("all");
        S.Defs.Add(D);
        FEngraveParamDef P; P.Key = TEXT("points"); P.Label = TEXT("優先級加成"); P.Kind = EEngraveParamKind::Number; P.bIsPoints = true; P.Min = 0.f; P.Max = 10.f; P.Default = 0.f;
        S.Defs.Add(P);
        return S;
    }

    TMap<FName, FEngraveParamSet> BuildTable()
    {
        TMap<FName, FEngraveParamSet> T;

        // ── 回復 green_heal（2026-12-28 你定案：單次與持續合成一個；數字先照現有行為補，待確認）──
        {
            FEngraveParamSet S;
            {   // 模式：單次（預設）／持續；持續比單次多 3 點（沿用原本持續回復 3＋持續時間 1＋頻率 1 比單次 2 多出的合計）
                FEngraveParamDef D; D.Key = TEXT("mode"); D.Label = TEXT("模式"); D.Kind = EK::Menu; D.DefaultOption = TEXT("once");
                D.Options = { { FName(TEXT("once")), TEXT("單次回復"), 0 }, { FName(TEXT("hot")), TEXT("持續回復"), 3 } };
                S.Defs.Add(D);
            }
            {   // 種類：九項
                FEngraveParamDef D; D.Key = TEXT("kind"); D.Label = TEXT("回復種類"); D.Kind = EK::Menu;
                for (const FOptionValue& K : FTotemLibrary::HealKinds()) D.Options.Add({ K.Option, K.Label, 0 });
                S.Defs.Add(D);
            }
            {   // 數量：綁到點數；百分比的前六項執行端夾在 0～100
                FEngraveParamDef D; D.Key = TEXT("amount"); D.Label = TEXT("數量"); D.Kind = EK::Number; D.bIsPoints = true;
                D.Min = 1.f; D.Max = 9999.f; D.Default = 10.f;
                S.Defs.Add(D);
            }
            {   // 持續時間（只有持續模式）：1～60 秒，預設 5
                FEngraveParamDef D; D.Key = TEXT("duration"); D.Label = TEXT("持續秒數"); D.Kind = EK::Number;
                D.Min = 1.f; D.Max = 60.f; D.Default = 5.f; D.ShowWhenKey = TEXT("mode"); D.ShowWhenValue = TEXT("hot");
                S.Defs.Add(D);
            }
            {   // 頻率（只有持續模式）：沿用六檔，預設每 1 秒
                FEngraveParamDef D; D.Key = TEXT("rate"); D.Label = TEXT("頻率（秒）"); D.Kind = EK::Menu; D.DefaultOption = TEXT("r1");
                for (const FOptionValue& R : FTotemLibrary::RedDotRates()) D.Options.Add({ R.Option, FString::Printf(TEXT("每 %s 秒"), *R.Label), 0 });
                D.ShowWhenKey = TEXT("mode"); D.ShowWhenValue = TEXT("hot");
                S.Defs.Add(D);
            }
            T.Add(TEXT("green_heal"), MoveTemp(S));
        }

        // ════ 步驟 2（2026-12-28）：其餘多刻印搭配的搬進來 ════
        auto MakeNum = [](const TCHAR* Key, const TCHAR* Label, float Min, float Max, float Default, FName WhenKey = NAME_None, FName WhenValue = NAME_None) -> FEngraveParamDef
        {
            FEngraveParamDef D; D.Key = Key; D.Label = Label; D.Kind = EK::Number; D.Min = Min; D.Max = Max; D.Default = Default; D.ShowWhenKey = WhenKey; D.ShowWhenValue = WhenValue; return D;
        };
        auto MakeMenu = [](const TCHAR* Key, const TCHAR* Label, TArray<FEngraveParamOption> Opts, FName Default = NAME_None) -> FEngraveParamDef
        {
            FEngraveParamDef D; D.Key = Key; D.Label = Label; D.Kind = EK::Menu; D.Options = MoveTemp(Opts); D.DefaultOption = Default; return D;
        };
        auto MakePoints = [](const TCHAR* Label, float Min, float Max, float Default) -> FEngraveParamDef
        {
            FEngraveParamDef D; D.Key = TEXT("points"); D.Label = Label; D.Kind = EK::Number; D.bIsPoints = true; D.Min = Min; D.Max = Max; D.Default = Default; return D;
        };

        {   // 持續傷害（紅）：持續秒數、頻率、點數＝每跳固定傷害加點（原〔持續傷害〕＋〔持續傷害頻率〕）
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Dur; for (const FOptionValue& V : FTotemLibrary::RedDotDurations()) Dur.Add({ V.Option, FString::Printf(TEXT("%s 秒"), *V.Label), 0 });
            TArray<FEngraveParamOption> Rate; for (const FOptionValue& R : FTotemLibrary::RedDotRates()) Rate.Add({ R.Option, FString::Printf(TEXT("每 %s 秒"), *R.Label), 0 });
            S.Defs.Add(MakeMenu(TEXT("duration"), TEXT("持續"), Dur));
            S.Defs.Add(MakeMenu(TEXT("rate"), TEXT("頻率"), Rate, TEXT("r1")));
            S.Defs.Add(MakePoints(TEXT("每跳傷害加點"), 0.f, 999.f, 1.f));
            T.Add(TEXT("red_dot"), MoveTemp(S));
        }
        {   // 連續傷害（白）：觸發間隔、強度、點數＝持續秒數加點（原〔連續傷害〕＋〔連續傷害強度〕）
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Iv; for (const FDotInterval& I : FTotemLibrary::DotIntervals()) Iv.Add({ I.Option, FString::Printf(TEXT("每 %s 秒"), *I.Label), 0 });
            TArray<FEngraveParamOption> Pw; FName PwDefault = NAME_None; float Best = 1e9f;
            for (const FOptionValue& P : FTotemLibrary::ChainPowers())
            {
                Pw.Add({ P.Option, FString::Printf(TEXT("每秒 %s"), *P.Label), 0 });
                const float Diff = FMath::Abs(P.Value - FTotemLibrary::DefaultChainPower);
                if (Diff < Best) { Best = Diff; PwDefault = P.Option; }
            }
            S.Defs.Add(MakeMenu(TEXT("interval"), TEXT("間隔"), Iv, TEXT("i1")));
            S.Defs.Add(MakeMenu(TEXT("power"), TEXT("強度"), Pw, PwDefault));
            S.Defs.Add(MakePoints(TEXT("持續秒數加點"), 0.f, 60.f, 1.f));
            T.Add(TEXT("white_chain"), MoveTemp(S));
        }
        {   // 無視防禦（白）：物理或能量
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Opts; for (const FName& O : FTotemLibrary::IgnoreDefOptions()) Opts.Add({ O, FTotemLibrary::IgnoreOptionLabel(O), 0 });
            S.Defs.Add(MakeMenu(TEXT("target"), TEXT("對象"), Opts));
            S.Defs.Add(MakePoints(TEXT("加點"), 0.f, 999.f, 1.f));
            T.Add(TEXT("white_ignore_def"), MoveTemp(S));
        }
        {   // 無視抗性（白）：11 種元素與 14 種法則
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Opts; for (const FName& O : FTotemLibrary::IgnoreResOptions()) Opts.Add({ O, FTotemLibrary::IgnoreOptionLabel(O), 0 });
            S.Defs.Add(MakeMenu(TEXT("target"), TEXT("對象"), Opts));
            S.Defs.Add(MakePoints(TEXT("加點"), 0.f, 999.f, 1.f));
            T.Add(TEXT("white_ignore_res"), MoveTemp(S));
        }
        {   // 技能（奪取／複製）（紅）：奪取比複製多 2 點（原本 10 與 8）；點數＝成功機率 %
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("mode"), TEXT("方式"), { { FName(TEXT("steal")), TEXT("奪取"), 2 }, { FName(TEXT("copy")), TEXT("複製"), 0 } }));
            S.Defs.Add(MakePoints(TEXT("成功機率 %"), 1.f, 100.f, 10.f));
            T.Add(TEXT("red_skill"), MoveTemp(S));
        }
        {   // 負面代價（黃）：給自己附加的異常狀態；點數＝持續秒數
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Opts; for (const FOptionValue& St : FTotemLibrary::NegativeCostStatuses()) Opts.Add({ St.Option, St.Label, 0 });
            S.Defs.Add(MakeMenu(TEXT("status"), TEXT("異常狀態"), Opts));
            S.Defs.Add(MakePoints(TEXT("持續秒數"), 1.f, 600.f, 5.f));
            T.Add(TEXT("yellow_negative_cost"), MoveTemp(S));
        }
        {   // 多段發動（改造）：等下一次按鍵的時間限制；點數＝段數
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Opts; for (const FOptionValue& W : FTotemLibrary::StageWindows()) Opts.Add({ W.Option, W.Label, 0 });
            S.Defs.Add(MakeMenu(TEXT("window"), TEXT("按鍵時限"), Opts, TEXT("w0")));
            S.Defs.Add(MakePoints(TEXT("段數"), 1.f, 10.f, 2.f));
            T.Add(TEXT("blue_multi"), MoveTemp(S));
        }
        {   // 開關切換（改造）：預設開啟／預設關閉；沒有點數欄
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("default"), TEXT("預設"), { { FName(TEXT("on")), TEXT("預設開啟"), 0 }, { FName(TEXT("off")), TEXT("預設關閉"), 0 } }, TEXT("off")));
            T.Add(TEXT("blue_toggle"), MoveTemp(S));
        }
        {   // 反射攻擊（綠）：反射投射物／戰技／兩者；持續秒數
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("mode"), TEXT("反射"), { { FName(TEXT("projectile")), TEXT("投射物（直接彈回去）"), 0 }, { FName(TEXT("technique")), TEXT("戰技（傷害與效果反彈給攻擊者）"), 0 }, { FName(TEXT("both")), TEXT("兩者"), 2 } }, TEXT("projectile")));
            S.Defs.Add(MakeNum(TEXT("duration"), TEXT("持續秒數"), 1.f, 600.f, 8.f));
            T.Add(TEXT("green_reflect_atk"), MoveTemp(S));
        }
        {   // 吸收（綠）：受到傷害轉成護盾／生命／MP；百分比；持續秒數（我補的）
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("mode"), TEXT("轉成"), { { FName(TEXT("shield")), TEXT("護盾"), 0 }, { FName(TEXT("hp")), TEXT("生命"), 0 }, { FName(TEXT("mp")), TEXT("MP"), 0 } }, TEXT("shield")));
            S.Defs.Add(MakeNum(TEXT("percent"), TEXT("受到傷害的（%）"), 1.f, 100.f, 20.f));
            S.Defs.Add(MakeNum(TEXT("duration"), TEXT("持續秒數"), 1.f, 600.f, 10.f));
            T.Add(TEXT("green_absorb"), MoveTemp(S));
        }
        {   // 反傷（綠）：幾秒內反彈受到傷害的幾 %
            FEngraveParamSet S;
            S.Defs.Add(MakeNum(TEXT("percent"), TEXT("反彈受到傷害的（%）"), 1.f, 100.f, 30.f));
            S.Defs.Add(MakeNum(TEXT("duration"), TEXT("持續秒數"), 1.f, 600.f, 8.f));
            T.Add(TEXT("green_thorns"), MoveTemp(S));
        }
        {   // 吸血（綠，原本的空刻印）：幾秒內把造成傷害的幾 % 轉成生命
            FEngraveParamSet S;
            S.Defs.Add(MakeNum(TEXT("percent"), TEXT("造成傷害轉成生命（%）"), 1.f, 100.f, 20.f));
            S.Defs.Add(MakeNum(TEXT("duration"), TEXT("持續秒數"), 1.f, 600.f, 10.f));
            T.Add(TEXT("green_lifesteal"), MoveTemp(S));
        }
        {   // 臨時強化（綠）：屬性、增加百分比、持續秒數；沒有點數欄
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("attr"), TEXT("屬性"), {
                { FName(TEXT("crit_rate")), TEXT("暴擊率"), 2 }, { FName(TEXT("crit_dmg")), TEXT("暴擊傷害倍率"), 2 },
                { FName(TEXT("phys_def")), TEXT("物理防禦"), 1 }, { FName(TEXT("energy_def")), TEXT("能量防禦"), 1 },
                { FName(TEXT("hit_rate")), TEXT("命中率"), 1 }, { FName(TEXT("power")), TEXT("力量（物理攻擊力）"), 1 } }, TEXT("crit_rate")));
            S.Defs.Add(MakeNum(TEXT("percent"), TEXT("增加（%）"), 1.f, 100.f, 20.f));
            S.Defs.Add(MakeNum(TEXT("duration"), TEXT("持續秒數"), 1.f, 600.f, 10.f));
            T.Add(TEXT("green_temp_boost"), MoveTemp(S));
        }
        {   // 抵擋領域（綠）：只有點數＝持續秒數
            FEngraveParamSet S;
            S.Defs.Add(MakePoints(TEXT("持續秒數"), 1.f, 600.f, 5.f));
            T.Add(TEXT("green_zone_resist"), MoveTemp(S));
        }
        {   // 免疫異常狀態（綠）：免疫哪一類；點數＝持續秒數
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("scope"), TEXT("免疫"), { { FName(TEXT("control")), TEXT("控制類異常狀態"), 0 }, { FName(TEXT("debuff")), TEXT("減益類異常狀態"), 0 }, { FName(TEXT("all")), TEXT("所有異常狀態"), 4 } }, TEXT("control")));
            S.Defs.Add(MakePoints(TEXT("持續秒數"), 1.f, 600.f, 5.f));
            T.Add(TEXT("green_immunity"), MoveTemp(S));
        }
        {   // 爆炸保護（綠）：施放這個動作的當下免疫爆炸；小＝只擋小爆炸、中＝小與大、大＝全部
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("level"), TEXT("保護等級"), { { FName(TEXT("small")), TEXT("小（擋小爆炸）"), 0 }, { FName(TEXT("medium")), TEXT("中（擋到大爆炸）"), 2 }, { FName(TEXT("large")), TEXT("大（擋到超大爆炸）"), 5 } }, TEXT("small")));
            T.Add(TEXT("green_explosion_guard"), MoveTemp(S));
        }
        {   // 免疫傷害（綠）：選傷害類型；點數＝持續秒數
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("type"), TEXT("免疫傷害類型"), {
                { FName(TEXT("explosion")), TEXT("爆炸"), 0 }, { FName(TEXT("projectile")), TEXT("投射物"), 0 }, { FName(TEXT("basic")), TEXT("基礎攻擊"), 0 }, { FName(TEXT("technique")), TEXT("戰技"), 0 },
                { FName(TEXT("fire")), TEXT("火元素"), 0 }, { FName(TEXT("water")), TEXT("水元素"), 0 }, { FName(TEXT("ice")), TEXT("冰元素"), 0 }, { FName(TEXT("thunder")), TEXT("雷元素"), 0 },
                { FName(TEXT("wind")), TEXT("風元素"), 0 }, { FName(TEXT("light")), TEXT("光元素"), 0 }, { FName(TEXT("dark")), TEXT("暗元素"), 0 }, { FName(TEXT("poison")), TEXT("毒元素"), 0 },
                { FName(TEXT("metal")), TEXT("金元素"), 0 }, { FName(TEXT("wood")), TEXT("木元素"), 0 }, { FName(TEXT("earth")), TEXT("土元素"), 0 } }, TEXT("explosion")));
            S.Defs.Add(MakePoints(TEXT("持續秒數"), 1.f, 600.f, 5.f));
            T.Add(TEXT("green_damage_immunity"), MoveTemp(S));
        }
        {   // 節拍加成（白，2027-01-01）：傷害依「連續準拍數」加成。點數＝每個連續準拍加成幾 %；連續準拍數最多算 cap 個。BPM、誤差用與〔準拍打擊〕符文相同的定義
            FEngraveParamSet S;
            S.Defs.Add(MakeNum(TEXT("bpm"), TEXT("節拍（BPM）"), 30.f, 300.f, 120.f));
            S.Defs.Add(MakeNum(TEXT("tolerance"), TEXT("容許誤差（%）"), 1.f, 50.f, 15.f));
            S.Defs.Add(MakeNum(TEXT("cap"), TEXT("最多算幾個連續準拍"), 1.f, 20.f, 5.f));
            S.Defs.Add(MakePoints(TEXT("每個連續準拍加成（1 點＝1%）"), 1.f, 100.f, 5.f));
            T.Add(TEXT("white_beat_bonus"), MoveTemp(S));
        }
        {   // 返還MP（綠，2027-01-01）：技能結算時，把這次施放花掉的 MP 的 X% 還給施法者。點數＝X（1 點＝1%，最多 100），所以返還越多越吃能力點
            FEngraveParamSet S;
            S.Defs.Add(MakePoints(TEXT("返還（1 點＝1%）"), 1.f, 100.f, 20.f));
            T.Add(TEXT("green_mp_refund"), MoveTemp(S));
        }
        {   // 技能無效化（紅，連鎖用）：範圍；沒有點數欄
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("scope"), TEXT("範圍"), {
                { FName(TEXT("top")), TEXT("緊鄰的上一層"), 0 }, { FName(TEXT("all")), TEXT("對方所有層"), 4 },
                { FName(TEXT("next")), TEXT("對方的下一次攻擊"), 3 },                 // 2026-12-28 你同意：堆疊外的三種範圍（成本是我補的）
                { FName(TEXT("held")), TEXT("對方正在持續的所有能力"), 5 },
                { FName(TEXT("held_elem")), TEXT("對方正在持續的某屬性能力"), 3 } }, TEXT("top")));
            {   // 只有選「某屬性」才顯示：元素或法則
                FEngraveParamDef E; E.Key = TEXT("element"); E.Label = TEXT("屬性"); E.Kind = EK::Menu; E.ShowWhenKey = TEXT("scope"); E.ShowWhenValue = TEXT("held_elem");
                for (const FName& O : FTotemLibrary::IgnoreResOptions()) E.Options.Add({ O, FTotemLibrary::IgnoreOptionLabel(O), 0 });
                S.Defs.Add(E);
            }
            T.Add(TEXT("red_negate"), MoveTemp(S));
        }
        // ════ 領域修飾（2026-12-28，docs/plan-zone-container.md；數值都是我補的，待確認）════
        {   // 標記存續（標記修飾）：秒數，0＝一直到目標死亡
            FEngraveParamSet S;
            S.Defs.Add(MakeNum(TEXT("seconds"), TEXT("存續秒數（0＝到目標死亡）"), 0.f, 600.f, 0.f));
            T.Add(TEXT("mark_duration"), MoveTemp(S));
        }
        {   // 標記疊層上限：同一目標、同一個定義最多疊幾個
            FEngraveParamSet S;
            S.Defs.Add(MakeNum(TEXT("stacks"), TEXT("最多疊幾層"), 1.f, 10.f, 10.f));
            T.Add(TEXT("mark_stacks"), MoveTemp(S));
        }
        {   // 領域範圍：半徑（格，隨 Grain 縮放）
            FEngraveParamSet S;
            S.Defs.Add(MakeNum(TEXT("radius"), TEXT("半徑（格）"), 1.f, 60.f, 8.f));
            T.Add(TEXT("zone_range"), MoveTemp(S));
        }
        {   // 領域位置：生成在施放點／施放者身上跟著走（+1）／鎖定目標跟著走（+2）
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("anchor"), TEXT("位置"), { { FName(TEXT("place")), TEXT("固定在施放位置"), 0 }, { FName(TEXT("caster")), TEXT("跟著施放者"), 1 }, { FName(TEXT("target")), TEXT("跟著目標"), 2 } }, TEXT("place")));
            T.Add(TEXT("zone_anchor"), MoveTemp(S));
        }
        {   // 領域存續：限時（秒）／開關（再按一次解除，+2）／持續扣 MP（+2；沒 MP 就消失）
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("mode"), TEXT("存續"), { { FName(TEXT("timed")), TEXT("限時"), 0 }, { FName(TEXT("toggle")), TEXT("開關（再按一次解除）"), 2 }, { FName(TEXT("mp")), TEXT("持續扣 MP（沒有就消失）"), 2 } }, TEXT("timed")));
            S.Defs.Add(MakeNum(TEXT("seconds"), TEXT("秒數"), 1.f, 600.f, 10.f, TEXT("mode"), TEXT("timed")));
            T.Add(TEXT("zone_lifetime"), MoveTemp(S));
        }
        {   // 領域對象：哪些實體算「領域事件的對象」
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("target"), TEXT("對象"), { { FName(TEXT("enemy")), TEXT("敵人"), 0 }, { FName(TEXT("ally")), TEXT("友方"), 0 }, { FName(TEXT("all")), TEXT("所有實體"), 1 }, { FName(TEXT("self")), TEXT("只有施放者"), 0 } }, TEXT("enemy")));
            T.Add(TEXT("zone_target"), MoveTemp(S));
        }
        T.Add(TEXT("zone_block"), BuildZoneBlock());
        {   // 附加狀態：選單（狀態，沿用 Option 欄位）之外多一個持續秒數（0＝用各狀態的預設）。附加狀態本身是合併選單刻印，所以這裡只宣告多出來的參數
            FEngraveParamSet S;
            FEngraveParamDef D; D.Key = TEXT("duration"); D.Label = TEXT("持續秒數（0＝預設）"); D.Kind = EK::Number; D.Min = 0.f; D.Max = 600.f; D.Default = 0.f;
            S.Defs.Add(D);
            T.Add(TEXT("attach_status"), MoveTemp(S));
        }
        {   // 附加增益：同樣多一個持續秒數（0＝用各增益的預設）
            FEngraveParamSet S;
            FEngraveParamDef D; D.Key = TEXT("duration"); D.Label = TEXT("持續秒數（0＝預設）"); D.Kind = EK::Number; D.Min = 0.f; D.Max = 600.f; D.Default = 0.f;
            S.Defs.Add(D);
            // 對象與範圍（2026-12-28 你定案：增益可給自己與非敵對實體）：自己（預設）／周圍非敵對實體（不含自己）／自己與周圍非敵對實體；範圍（格）只有選周圍時才有用
            S.Defs.Add(MakeMenu(TEXT("target"), TEXT("對象"), { { FName(TEXT("self")), TEXT("自己"), 0 }, { FName(TEXT("allies")), TEXT("周圍非敵對實體"), 2 }, { FName(TEXT("self_allies")), TEXT("自己與周圍非敵對實體"), 3 } }, TEXT("self")));
            { FEngraveParamDef R; R.Key = TEXT("radius"); R.Label = TEXT("周圍範圍（格；對象選周圍才有用）"); R.Kind = EK::Number; R.Min = 1.f; R.Max = 60.f; R.Default = 8.f; S.Defs.Add(R); }
            T.Add(TEXT("attach_buff"), MoveTemp(S));
        }
        // ── 投射物與戰技的新修飾（2026-12-31；docs/設定-戰技與投射物修飾.md）──
        auto Opts = [](std::initializer_list<std::pair<const TCHAR*, const TCHAR*>> L, std::initializer_list<int32> Costs = {})
        {
            TArray<FEngraveParamOption> Out; auto C = Costs.begin();
            for (const auto& P : L) { Out.Add({ FName(P.first), P.second, C != Costs.end() ? *C++ : 0 }); }
            return Out;
        };
        {               FEngraveParamSet S; S.Defs.Add(MakeMenu(TEXT("level"), TEXT("追蹤"), Opts({ { TEXT("small"), TEXT("小追蹤") }, { TEXT("long"), TEXT("長期追蹤") }, { TEXT("absolute"), TEXT("絕對追蹤") } }, { 0, 4, 10 }), TEXT("small")));
            T.Add(TEXT("green_tracking"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeMenu(TEXT("form"), TEXT("投射物形式"), Opts({ { TEXT("arrow"), TEXT("能量箭矢") } }), TEXT("arrow"))); T.Add(TEXT("proj_form"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeNum(TEXT("count"), TEXT("連射次數（2～10）"), 2.f, 10.f, 3.f)); T.Add(TEXT("proj_burst"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeNum(TEXT("count"), TEXT("發數（2～10）"), 2.f, 10.f, 3.f)); T.Add(TEXT("proj_multishot"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeMenu(TEXT("angle"), TEXT("散射角度"), Opts({ { TEXT("30"), TEXT("前方 30°") }, { TEXT("60"), TEXT("前方 60°") }, { TEXT("90"), TEXT("前方 90°") }, { TEXT("120"), TEXT("前方 120°") }, { TEXT("360"), TEXT("向四周全向") } }), TEXT("60"))); T.Add(TEXT("proj_scatter"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeMenu(TEXT("path"), TEXT("路徑"), Opts({ { TEXT("pingpong"), TEXT("乒乓") }, { TEXT("snake"), TEXT("蛇形") }, { TEXT("spiral"), TEXT("螺旋") }, { TEXT("chaos"), TEXT("無序") }, { TEXT("gravity_left"), TEXT("左重力") }, { TEXT("gravity_right"), TEXT("右重力") }, { TEXT("anti_gravity"), TEXT("反重力") }, { TEXT("super_gravity"), TEXT("超重力") } }), TEXT("snake"))); T.Add(TEXT("proj_path"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeMenu(TEXT("formation"), TEXT("陣型"), Opts({ { TEXT("row"), TEXT("橫排") }, { TEXT("column"), TEXT("縱排") }, { TEXT("grid"), TEXT("方陣") }, { TEXT("ring"), TEXT("環形") }, { TEXT("wedge"), TEXT("楔形") }, { TEXT("orbit"), TEXT("蓄勢環繞") } }), TEXT("row"))); T.Add(TEXT("proj_formation"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeMenu(TEXT("form"), TEXT("施放形式"), Opts({ { TEXT("strike"), TEXT("打擊") }, { TEXT("slash"), TEXT("斬擊") }, { TEXT("pierce"), TEXT("刺擊") }, { TEXT("smash"), TEXT("敲擊") }, { TEXT("chop"), TEXT("砍擊") }, { TEXT("fan_blast"), TEXT("扇形衝擊") }, { TEXT("multi_hit"), TEXT("多重連擊") }, { TEXT("whirlwind"), TEXT("迴旋旋風") } }, { 0, 1, 2, 1, 0, 3, 4, 3 }), TEXT("strike"))); T.Add(TEXT("tech_form"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeMenu(TEXT("times"), TEXT("次數（含原本那一次）"), Opts({ { TEXT("2"), TEXT("2 次") }, { TEXT("3"), TEXT("3 次") }, { TEXT("exhaust"), TEXT("窮盡") } }), TEXT("2"))); T.Add(TEXT("tech_quick_chain"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeMenu(TEXT("bodies"), TEXT("分身數（含本體）"), Opts({ { TEXT("2"), TEXT("2 個") }, { TEXT("3"), TEXT("3 個") }, { TEXT("exhaust"), TEXT("窮盡") } }), TEXT("2"))); T.Add(TEXT("tech_multi_body"), MoveTemp(S)); }
        {   FEngraveParamSet S; S.Defs.Add(MakeMenu(TEXT("mode"), TEXT("設置方式"), Opts({ { TEXT("preset"), TEXT("預先設置") }, { TEXT("temp"), TEXT("臨時設置") } }), TEXT("preset"))); T.Add(TEXT("tech_custom_path"), MoveTemp(S)); }
        return T;
    }

    TMap<FName, FEngraveParamSet>& Table()
    {
        static TMap<FName, FEngraveParamSet> T = BuildTable();   // 非 const：持續封鎖的 MP 選單會在登記表變動時重建（見 Find）
        return T;
    }
}

const FEngraveParamSet* FEngraveParams::Find(FName EngraveId)
{
    if (EngraveId == FName(TEXT("zone_block")))
    {
        // MP 類型登記表內容變了（遊戲端啟動後才註冊）就重建選單
        static int32 LastMpCount = -1;
        const int32 N = FManaTypeRegistry::Get().GetAll().Num();
        if (N != LastMpCount) { LastMpCount = N; Table().Add(EngraveId, BuildZoneBlock()); }
    }
    return Table().Find(EngraveId);
}

FName FEngraveParams::GetMenu(const FEngraveParamSet& Set, const TMap<FName, FString>& P, FName Key)
{
    const FEngraveParamDef* D = Set.FindDef(Key);
    if (!D || D->Options.IsEmpty()) { SC_EXIT(SpellExit, "FEngraveParams::GetMenu", "D_D_Options_IsEmpty"); return NAME_None; }
    if (const FString* V = P.Find(Key))
    {
        const FName Id(**V);
        for (const FEngraveParamOption& O : D->Options) if (O.Id == Id) return Id;
    }
    return D->DefaultOption.IsNone() ? D->Options[0].Id : D->DefaultOption;
}

float FEngraveParams::GetNumber(const FEngraveParamSet& Set, const TMap<FName, FString>& P, FName Key)
{
    const FEngraveParamDef* D = Set.FindDef(Key);
    if (!D) { SC_EXIT(SpellExit, "FEngraveParams::GetNumber", "D"); return 0.f; }
    if (const FString* V = P.Find(Key)) { SC_EXIT(SpellExit, "FEngraveParams::GetNumber", "const_FString_V_P_Find_Key"); return FMath::Clamp(FCString::Atof(**V), D->Min, D->Max); }
    return D->Default;
}

bool FEngraveParams::IsActive(const FEngraveParamSet& Set, const FEngraveParamDef& D, const TMap<FName, FString>& P)
{
    if (D.ShowWhenKey.IsNone()) { SC_EXIT(SpellExit, "FEngraveParams::IsActive", "D_ShowWhenKey_IsNone"); return true; }
    return GetMenu(Set, P, D.ShowWhenKey) == D.ShowWhenValue;
}

int32 FEngraveParams::ExtraCost(FName EngraveId, const TMap<FName, FString>& P)
{
    const FEngraveParamSet* Set = Find(EngraveId);
    if (!Set) { SC_EXIT(SpellExit, "FEngraveParams::ExtraCost", "Set"); return 0; }
    int32 Total = 0;
    for (const FEngraveParamDef& D : Set->Defs)
    {
        if (D.Kind != EK::Menu || !IsActive(*Set, D, P)) { SC_EXIT(SpellExit, "FEngraveParams::ExtraCost", "D_Kind_EK_Menu_IsActive_Set_D_P"); continue; }
        const FName Sel = GetMenu(*Set, P, D.Key);
        for (const FEngraveParamOption& O : D.Options) if (O.Id == Sel) Total += O.ExtraCost;
    }
    return Total;
}

bool FEngraveParams::Validate(FName EngraveId, const TMap<FName, FString>& P, float Points, FString& OutError)
{
    const FEngraveParamSet* Set = Find(EngraveId);
    if (!Set) { SC_EXIT(SpellExit, "FEngraveParams::Validate", "Set"); return true; }
    for (const FEngraveParamDef& D : Set->Defs)
    {
        if (!IsActive(*Set, D, P)) { SC_EXIT(SpellExit, "FEngraveParams::Validate", "IsActive_Set_D_P"); continue; }
        if (D.Kind == EK::Menu)
        {
            if (const FString* V = P.Find(D.Key))
            {
                const FName Id(**V);
                if (!D.Options.ContainsByPredicate([&Id](const FEngraveParamOption& O) { return O.Id == Id; }))
                { OutError = FString::Printf(TEXT("「%s」的選單值不在選單內"), *D.Label); return false; }
            }
        }
        else if (D.Kind == EK::Number)
        {
            float V = D.Default;
            if (D.bIsPoints) V = Points;
            else if (const FString* S = P.Find(D.Key)) V = FCString::Atof(**S);
            if (V < D.Min || V > D.Max)
            { OutError = FString::Printf(TEXT("「%s」要在 %g 到 %g 之間"), *D.Label, D.Min, D.Max); return false; }
        }
    }
    return true;
}

bool FEngraveParams::UsesPoints(FName EngraveId)
{
    const FEngraveParamSet* Set = Find(EngraveId);
    if (!Set) { SC_EXIT(SpellExit, "FEngraveParams::UsesPoints", "Set"); return true; }
    if (Set->Defs.ContainsByPredicate([](const FEngraveParamDef& D) { return D.bIsPoints; })) { SC_EXIT(SpellExit, "FEngraveParams::UsesPoints", "Set_Defs_ContainsByPredicate_const_FEngraveParamDef_D_re"); return true; }
    return false;
}
