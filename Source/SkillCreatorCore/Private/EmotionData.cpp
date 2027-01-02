#include "EmotionData.h"
#include "DiagLog.h"

namespace Emotion
{
    // 值索引（偶數＝正側）
    enum : int32 { Xi = 0, Yan = 1, Le = 2, Ai = 3, Xing = 4, Ju = 5, Nu = 6, Mo = 7 };

    // ─────────────── 情緒類型（由 scripts/build_emotion_doc.py 產生的資料）───────────────
    namespace
    {
        struct FTypeRow { int32 Key; const ANSICHAR* Id; const TCHAR* A; const TCHAR* B; const TCHAR* C; const TCHAR* Gloss; int32 Axes; };
        static const FTypeRow GTypeRows[] = {
#include "EmotionTypeData.inc"
        };
        const TArray<FTypeDef>& Types()
        {
            static TArray<FTypeDef> V;
            if (V.Num() == 0)
            {
                V.SetNum(81);
                for (const FTypeRow& R : GTypeRows)
                {
                    FTypeDef& D = V[R.Key];
                    D.Key = R.Key; D.Id = FName(R.Id); D.Names[0] = R.A; D.Names[1] = R.B; D.Names[2] = R.C; D.Gloss = R.Gloss; D.Axes = R.Axes;
                }
            }
            return V;
        }
    }
    const FTypeDef& TypeByKey(int32 Key) { return Types()[FMath::Clamp(Key, 0, 80)]; }

    FString TypeName(const FClassification& C)
    {
        const FTypeDef& T = TypeByKey(C.TypeKey);
        return T.Names[FMath::Clamp(C.Tier, 1, 3) - 1];
    }
    FString PairName(int32 Pair) { static const TCHAR* N[] = { TEXT("親"), TEXT("悅"), TEXT("振"), TEXT("火") }; return N[FMath::Clamp(Pair, 0, 3)]; }
    FString ValueName(int32 V) { static const TCHAR* N[] = { TEXT("喜"), TEXT("厭"), TEXT("樂"), TEXT("哀"), TEXT("興"), TEXT("懼"), TEXT("怒"), TEXT("漠") }; return N[FMath::Clamp(V, 0, 7)]; }

    namespace
    {
        struct FConfRow { const TCHAR* Tier[3]; const TCHAR* Gloss; };
        const FConfRow GConf[4] = {
            { { TEXT("猶疑"), TEXT("愛恨交織"), TEXT("又愛又恨") }, TEXT("對同一件事或人既接納又排斥") },
            { { TEXT("苦樂參半"), TEXT("悲喜交集"), TEXT("哭笑不得") }, TEXT("開心與難過同時存在") },
            { { TEXT("躊躇"), TEXT("又怕又想"), TEXT("撕裂") }, TEXT("想衝又想逃") },
            { { TEXT("隱忍"), TEXT("壓抑"), TEXT("悶燒") }, TEXT("想爆發又想抽離，火氣被壓住") } };
    }
    FString ConflictName(int32 Pair, int32 Tier) { return GConf[FMath::Clamp(Pair, 0, 3)].Tier[FMath::Clamp(Tier, 1, 3) - 1]; }
    FString ConflictGloss(int32 Pair) { return GConf[FMath::Clamp(Pair, 0, 3)].Gloss; }
    FString MultiConflictName(int32 Count) { return Count >= 3 ? TEXT("心緒大亂") : (Count == 2 ? TEXT("五味雜陳") : FString()); }

    // ─────────────── 念頭、事件、壓力源 ───────────────
    namespace
    {
        FThoughtDef MakeThought(const TCHAR* Id, std::initializer_list<TPair<int32, float>> Off, float Days, const TCHAR* Reason)
        {
            FThoughtDef T; T.Id = FName(Id); T.DurationDays = Days; T.Reason = Reason;
            for (const TPair<int32, float>& P : Off) T.Offset[P.Key] = P.Value;
            return T;
        }
        const TArray<FThoughtDef>& Thoughts()
        {
            static TArray<FThoughtDef> V;
            if (V.Num() == 0)
            {
                V.Add(MakeThought(TEXT("lost_ally"),      { { Ai, 20.f }, { Ju, 5.f } },   3.f, TEXT("失去同伴的悲痛還沒散去。")));
                V.Add(MakeThought(TEXT("betrayed"),       { { Yan, 25.f }, { Nu, 8.f } },  7.f, TEXT("被信任的人背叛，那份寒意還堵在心頭。")));
                V.Add(MakeThought(TEXT("quest_done"),     { { Le, 8.f } },                 1.f, TEXT("剛完成了一件事，心裡很踏實。")));
                V.Add(MakeThought(TEXT("owe_favor"),      { { Xi, 8.f }, { Yan, 8.f } },   2.f, TEXT("欠了對方一個人情，心情很複雜。")));
                V.Add(MakeThought(TEXT("hurt_friend"),    { { Ai, 15.f } },                5.f, TEXT("親手傷了曾經的朋友，始終放不下。")));
                V.Add(MakeThought(TEXT("fear_status"),    { { Ju, 15.f } },                0.05f, TEXT("身體還在發抖。")));
            }
            return V;
        }
        FEventDef MakeEvent(const TCHAR* Id, const FDelta& D, const TCHAR* Thought, const TCHAR* Reason)
        {
            FEventDef E; E.Id = FName(Id); E.Delta = D; E.ThoughtId = Thought ? FName(Thought) : NAME_None; E.Reason = Reason; return E;
        }
        // 組別：親 0、悅 1、振 2、火 3；Push(正＝推正側、負＝推負側)
        const TArray<FEventDef>& Events()
        {
            static TArray<FEventDef> V;
            if (V.Num() == 0)
            {
                V.Add(MakeEvent(TEXT("hit_taken"),        FDelta().Push(1, -4).Push(2, -8).Push(3, 8), nullptr, TEXT("剛被打了一下。")));
                V.Add(MakeEvent(TEXT("heavy_hit_taken"),  FDelta().Push(1, -8).Push(2, -18).Push(3, 15), nullptr, TEXT("剛挨了一記重擊。")));
                V.Add(MakeEvent(TEXT("kill_strong"),      FDelta().Push(1, 10).Push(2, 15).Push(3, -8), nullptr, TEXT("剛擊倒了強敵，血還在沸騰。")));
                V.Add(MakeEvent(TEXT("kill_normal"),      FDelta().Push(1, 3).Push(2, 5).Push(3, -3), nullptr, TEXT("剛解決了一個敵人。")));
                V.Add(MakeEvent(TEXT("ally_died"),        FDelta().Push(0, -8).Push(1, -40).Push(2, -10).Push(3, 15), TEXT("lost_ally"), TEXT("失去同伴的悲痛還沒散去。")));
                V.Add(MakeEvent(TEXT("betrayed"),         FDelta().Push(0, -40).Push(1, -20).Push(2, -10).Push(3, 30), TEXT("betrayed"), TEXT("被信任的人背叛，那份寒意還堵在心頭。")));
                V.Add(MakeEvent(TEXT("praised"),          FDelta().Push(0, 12).Push(1, 10).Push(2, 5), nullptr, TEXT("剛被人稱讚。")));
                V.Add(MakeEvent(TEXT("gift_received"),    FDelta().Push(0, 15).Push(1, 12).Push(2, 5).Push(3, -5), nullptr, TEXT("收到了一份心意。")));
                V.Add(MakeEvent(TEXT("trade_cheated"),    FDelta().Push(0, -12).Push(1, -6).Push(3, 8), nullptr, TEXT("交易時被坑了一把。")));
                V.Add(MakeEvent(TEXT("quest_done"),       FDelta().Push(0, 5).Push(1, 20).Push(2, 10).Push(3, -5), TEXT("quest_done"), TEXT("剛完成了一件事，心裡很踏實。")));
                V.Add(MakeEvent(TEXT("quest_failed"),     FDelta().Push(0, -3).Push(1, -15).Push(2, -5).Push(3, 5), nullptr, TEXT("任務失敗了，有點洩氣。")));
                V.Add(MakeEvent(TEXT("skill_learned"),    FDelta().Push(1, 12).Push(2, 15), nullptr, TEXT("剛學會新本事，信心大增。")));
                V.Add(MakeEvent(TEXT("cast_interrupted"), FDelta().Push(1, -3).Push(2, -5).Push(3, 10), nullptr, TEXT("施法被打斷，滿肚子火。")));
                V.Add(MakeEvent(TEXT("explosion_near"),   FDelta().Push(1, -4).Push(2, -25).Push(3, 5), nullptr, TEXT("剛才有東西在身邊爆炸，耳朵還在嗡嗡響。")));
                V.Add(MakeEvent(TEXT("fear_applied"),     FDelta().Push(2, -30).Push(3, -10), TEXT("fear_status"), TEXT("身體還在發抖。")));
                V.Add(MakeEvent(TEXT("ate_liked"),        FDelta().Push(0, 4).Push(1, 10).Push(3, -3), nullptr, TEXT("剛吃了頓合胃口的東西。")));
                V.Add(MakeEvent(TEXT("ate_bad"),          FDelta().Push(0, -5).Push(1, -8).Push(3, 3), nullptr, TEXT("剛吃了難以下嚥的東西。")));
                V.Add(MakeEvent(TEXT("slept_well"),       FDelta().Push(1, 15).Push(2, 8).Push(3, -10), nullptr, TEXT("昨晚睡得很好。")));
                V.Add(MakeEvent(TEXT("nemesis_saved"),    FDelta().Both(0, 15, 10).Push(1, 10), TEXT("owe_favor"), TEXT("死對頭竟然出手相救，心情很複雜。")));
                V.Add(MakeEvent(TEXT("promotion_farewell"), FDelta().Both(0, 8, 10).Both(1, 25, 20).Push(2, 10), nullptr, TEXT("為了前進，不得不告別夥伴。")));
                V.Add(MakeEvent(TEXT("robbed"),           FDelta().Push(0, -15).Push(1, -10).Push(3, 20), nullptr, TEXT("被人偷了東西，又氣又不信任。")));
                V.Add(MakeEvent(TEXT("killed_friend"),    FDelta().Both(0, 0, 20).Both(1, 10, 30).Push(2, -5).Push(3, 10), TEXT("hurt_friend"), TEXT("親手傷了曾經的朋友，始終放不下。")));
            }
            return V;
        }
        FStressorDef MakeStressor(const TCHAR* Id, std::initializer_list<TPair<int32, float>> Off, const TCHAR* Reason)
        {
            FStressorDef S; S.Id = FName(Id); S.Reason = Reason;
            for (const TPair<int32, float>& P : Off) S.Offset[P.Key] = P.Value;
            return S;
        }
        const TArray<FStressorDef>& Stressors()
        {
            static TArray<FStressorDef> V;
            if (V.Num() == 0)
            {
                V.Add(MakeStressor(TEXT("hungry"),       { { Ai, 15.f }, { Nu, 10.f } }, TEXT("肚子餓得發慌，脾氣也跟著變差。")));
                V.Add(MakeStressor(TEXT("sleepless"),    { { Ju, 10.f }, { Nu, 10.f } }, TEXT("睡眠不足，腦袋昏沉又容易動氣。")));
                V.Add(MakeStressor(TEXT("badly_hurt"),   { { Ai, 8.f }, { Ju, 12.f } },  TEXT("傷得不輕，心裡一直發慌。")));
                V.Add(MakeStressor(TEXT("lonely"),       { { Yan, 10.f }, { Ai, 10.f }, { Mo, 5.f } }, TEXT("身邊一個人也沒有，寂寞慢慢爬上來。")));
                V.Add(MakeStressor(TEXT("dark"),         { { Ju, 10.f } },               TEXT("四周一片漆黑，總覺得有什麼在盯著。")));
                V.Add(MakeStressor(TEXT("foul_weather"), { { Ai, 5.f }, { Yan, 3.f } },     TEXT("風雨交加，心情也跟著灰暗。")));   // 2027-01-01 天氣系統：暴露在雨、雪、沙塵中（數值我補的）
                V.Add(MakeStressor(TEXT("harsh_heat"),   { { Nu, 5.f }, { Yan, 3.f } },     TEXT("熱得讓人煩躁。")));
                V.Add(MakeStressor(TEXT("bitter_cold"),  { { Ai, 4.f }, { Ju, 3.f } },      TEXT("冷得發抖，只想找個地方取暖。")));
                V.Add(MakeStressor(TEXT("calm_night"),   { { Le, 3.f }, { Mo, 3.f } },     TEXT("夜色安寧，賽蓮諾拉的星光讓人放鬆。")));   // 2027-01-01 星恩：安寧之夜
                V.Add(MakeStressor(TEXT("fine_weather"), { { Xi, 3.f }, { Le, 5.f }, { Mo, 3.f } }, TEXT("天氣很好，心情也跟著舒坦。")));
            }
            return V;
        }
    }
    const FEventDef* FindEvent(FName Id) { for (const FEventDef& E : Events()) if (E.Id == Id) return &E; return nullptr; }
    const FThoughtDef* FindThought(FName Id) { for (const FThoughtDef& E : Thoughts()) if (E.Id == Id) return &E; return nullptr; }
    const FStressorDef* FindStressor(FName Id) { for (const FStressorDef& E : Stressors()) if (E.Id == Id) return &E; return nullptr; }
    const TArray<FEventDef>& AllEvents() { return Events(); }
    const TArray<FStressorDef>& AllStressors() { return Stressors(); }

    // ─────────────── 人格特質（18 個；數字是我補的）───────────────
    namespace
    {
        FTraitDef MakeTrait(const TCHAR* Id, const TCHAR* Name) { FTraitDef T; T.Id = FName(Id); T.Name = Name; return T; }
        const TArray<FTraitDef>& Traits()
        {
            static TArray<FTraitDef> V;
            if (V.Num() == 0)
            {
                { FTraitDef T = MakeTrait(TEXT("cheerful"), TEXT("樂天")); T.Params.Baseline[Le] = 15.f; T.Params.React[Ai] = 0.7f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("pessimist"), TEXT("悲觀")); T.Params.Baseline[Ai] = 12.f; T.Params.React[Le] = 0.8f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("hot_tempered"), TEXT("易怒")); T.Params.Baseline[Nu] = 10.f; T.Params.React[Nu] = 1.5f; T.Params.HalfLifeMul[Nu] = 1.5f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("timid"), TEXT("膽小")); T.Params.Baseline[Ju] = 10.f; T.Params.React[Ju] = 1.5f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("composed"), TEXT("沉著")); T.Params.React[Ju] = 0.6f; T.Params.React[Nu] = 0.7f; T.Params.BreakLimit = DefaultBreakLimit + 40.f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("suspicious"), TEXT("多疑")); T.Params.Baseline[Yan] = 12.f; T.Params.React[Xi] = 0.7f; T.Params.React[Yan] = 1.3f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("amiable"), TEXT("親和")); T.Params.Baseline[Xi] = 12.f; T.Params.React[Xi] = 1.3f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("aloof"), TEXT("冷淡")); T.Params.Baseline[Mo] = 15.f; for (int32 i : { int32(Xi), int32(Le), int32(Xing), int32(Nu) }) T.Params.React[i] = 0.7f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("sensitive"), TEXT("敏感")); for (int32 i = 0; i < NumValues; ++i) { T.Params.React[i] = 1.3f; T.Params.HalfLifeMul[i] = 1.3f; } T.Params.BreakLimit = DefaultBreakLimit - 40.f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("resolute"), TEXT("堅毅")); T.Params.BreakLimit = DefaultBreakLimit + 60.f; for (int32 i : { int32(Yan), int32(Ai), int32(Ju), int32(Mo) }) T.Params.React[i] = 0.8f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("vivid"), TEXT("情緒鮮明")); T.Params.Kappa = 0.1f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("single_minded"), TEXT("專一")); T.Params.Kappa = 0.6f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("grudge"), TEXT("記仇")); T.Params.HalfLifeMul[Yan] = 2.f; T.Params.React[Yan] = 1.3f; V.Add(T); }   // 原設定「背叛類事件對厭 ×1.3」：先簡化成厭一律 ×1.3
                { FTraitDef T = MakeTrait(TEXT("content"), TEXT("知足")); T.Params.Baseline[Le] = 8.f; T.Params.React[Ai] = 0.8f; V.Add(T); }   // 「飢餓與睡眠壓力源影響 ×0.7」之後再接
                { FTraitDef T = MakeTrait(TEXT("competitive"), TEXT("好勝")); T.Params.React[Xing] = 1.2f; T.Params.React[Nu] = 1.2f; T.Params.React[Ai] = 1.15f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("cautious"), TEXT("謹慎")); T.Params.Baseline[Ju] = 6.f; T.Params.React[Xing] = 0.8f; T.Params.BreakLimit = DefaultBreakLimit + 20.f; V.Add(T); }
                { FTraitDef T = MakeTrait(TEXT("loner"), TEXT("孤僻")); T.Params.React[Xi] = 0.8f; V.Add(T); }   // 「孤獨壓力源不生效、人群中懼基線 +8」需要人群資訊，之後再接
                { FTraitDef T = MakeTrait(TEXT("sentimental"), TEXT("重情")); T.Params.React[Ai] = 1.4f; T.Params.React[Nu] = 1.4f; V.Add(T); }   // 「念頭持續 ×1.5」之後再接
            }
            return V;
        }
    }
    const FTraitDef* FindTrait(FName Id) { for (const FTraitDef& T : Traits()) if (T.Id == Id) return &T; return nullptr; }
    const TArray<FTraitDef>& AllTraits() { return Traits(); }
    FParams BuildParams(const TArray<FName>& Ids)
    {
        FParams P;
        for (FName Id : Ids) if (const FTraitDef* T = FindTrait(Id)) P.Combine(T->Params);
        return P;
    }

    // ─────────────── 效果（被動修飾）與失控 ───────────────
    void FModifiers::Combine(const FModifiers& O)
    {
        AttackMul *= O.AttackMul; DefenseMul *= O.DefenseMul; MoveMul *= O.MoveMul; HitMul *= O.HitMul; CritAdd += O.CritAdd;
        MpRegenMul *= O.MpRegenMul; HpRegenMul *= O.HpRegenMul; CastStabilityMul *= O.CastStabilityMul; CooldownMul *= O.CooldownMul; MpCostMul *= O.MpCostMul;
        CastWindupMul *= O.CastWindupMul; TradeMul *= O.TradeMul; KnockbackResistAdd += O.KnockbackResistAdd; AwarenessMul *= O.AwarenessMul;
        bCannotChant = bCannotChant || O.bCannotChant;
    }
    namespace
    {
        FEffectDef TypeFx(const ANSICHAR* Id, int32 MinT, int32 MaxT, const TCHAR* Note, TFunction<void(FModifiers&)> Set)
        {
            FEffectDef E; E.Kind = EEffectKind::Type; E.TypeId = FName(Id); E.MinTier = MinT; E.MaxTier = MaxT; E.Note = Note; Set(E.Mods); return E;
        }
        const TArray<FEffectDef>& Effects()
        {
            static TArray<FEffectDef> V;
            if (V.Num() == 0)
            {
                V.Add(TypeFx("emo_000p", 2, 2, TEXT("憤怒·中"),   [](FModifiers& M) { M.AttackMul = 1.10f; M.DefenseMul = 0.95f; }));
                V.Add(TypeFx("emo_000p", 3, 3, TEXT("暴怒·濃"),   [](FModifiers& M) { M.AttackMul = 1.20f; M.DefenseMul = 0.85f; M.bCannotChant = true; }));
                V.Add(TypeFx("emo_00n0", 2, 2, TEXT("畏縮·中"),   [](FModifiers& M) { M.MoveMul = 1.05f; M.AttackMul = 0.90f; M.HitMul = 0.95f; }));
                V.Add(TypeFx("emo_00n0", 3, 3, TEXT("驚恐·濃"),   [](FModifiers& M) { M.HitMul = 0.80f; M.CastStabilityMul = 0.70f; }));
                V.Add(TypeFx("emo_0p00", 2, 2, TEXT("愉快·中"),   [](FModifiers& M) { M.MpRegenMul = 1.10f; }));
                V.Add(TypeFx("emo_0p00", 3, 3, TEXT("狂喜·濃"),   [](FModifiers& M) { M.CritAdd = 0.05f; M.AwarenessMul = 0.80f; }));
                V.Add(TypeFx("emo_00p0", 2, 2, TEXT("振奮·中"),   [](FModifiers& M) { M.MoveMul = 1.05f; M.CooldownMul = 0.95f; }));
                V.Add(TypeFx("emo_00p0", 3, 3, TEXT("亢奮·濃"),   [](FModifiers& M) { M.AttackMul = 1.10f; M.KnockbackResistAdd = 0.2f; M.DefenseMul = 0.90f; }));
                V.Add(TypeFx("emo_00pn", 1, 3, TEXT("淡定自信"),   [](FModifiers& M) { M.CritAdd = 0.05f; M.CastStabilityMul = 1.20f; }));
                V.Add(TypeFx("emo_pppn", 1, 3, TEXT("心流"),       [](FModifiers& M) { M.CooldownMul = 0.90f; M.MpCostMul = 0.90f; }));
                V.Add(TypeFx("emo_0n0n", 2, 3, TEXT("憂鬱·中以上"), [](FModifiers& M) { M.MpRegenMul = 0.85f; M.MoveMul = 0.95f; }));
                V.Add(TypeFx("emo_000n", 3, 3, TEXT("麻木·濃"),   [](FModifiers& M) { M.HitMul = 0.85f; }));
                V.Add(TypeFx("emo_pp00", 2, 3, TEXT("幸福·中以上"), [](FModifiers& M) { M.HpRegenMul = 1.10f; M.TradeMul = 0.95f; }));
                V.Add(TypeFx("emo_00pp", 2, 3, TEXT("鬥志·中以上"), [](FModifiers& M) { M.AttackMul = 1.08f; M.KnockbackResistAdd = 0.10f; }));
                V.Add(TypeFx("emo_00np", 2, 3, TEXT("困獸之怒·中以上"), [](FModifiers& M) { M.AttackMul = 1.15f; M.DefenseMul = 0.90f; }));
                V.Add(TypeFx("emo_00nn", 3, 3, TEXT("僵直·濃"),   [](FModifiers& M) { M.MoveMul = 0.30f; }));
                // 矛盾效果
                { FEffectDef E; E.Kind = EEffectKind::Conflict; E.Pair = 0; E.MinTier = 2; E.MaxTier = 3; E.Mods.TradeMul = 1.05f; E.Note = TEXT("愛恨交織·中以上：交易價格 +5%（浮動的簡化）"); V.Add(E); }
                { FEffectDef E; E.Kind = EEffectKind::Conflict; E.Pair = 2; E.MinTier = 2; E.MaxTier = 3; E.Mods.CastWindupMul = 1.10f; E.Note = TEXT("進退兩難·中以上：前搖 +10%（猶豫）"); V.Add(E); }
                { FEffectDef E; E.Kind = EEffectKind::Multi; E.Pair = 2; E.Mods.CastStabilityMul = 0.85f; E.Note = TEXT("五味雜陳（2 組以上矛盾）：詠唱穩定 −15%"); V.Add(E); }
            }
            return V;
        }
    }
    FModifiers ComputeModifiers(const FClassification& C)
    {
        FModifiers Out;
        const FName TypeId = TypeByKey(C.TypeKey).Id;
        for (const FEffectDef& E : Effects())
        {
            bool bHit = false;
            if (E.Kind == EEffectKind::Type) bHit = C.Tier >= 1 && E.TypeId == TypeId && C.Tier >= E.MinTier && C.Tier <= E.MaxTier;
            else if (E.Kind == EEffectKind::Conflict) bHit = C.bConflict[E.Pair] && C.ConflictTier[E.Pair] >= E.MinTier && C.ConflictTier[E.Pair] <= E.MaxTier;
            else bHit = C.ConflictCount >= E.Pair;
            if (bHit) Out.Combine(E.Mods);
        }
        return Out;
    }

    const TArray<FBreakDef>& AllBreaks()
    {
        static TArray<FBreakDef> V;
        if (V.Num() == 0)
        {
            auto Add = [](const TCHAR* Id, int32 Value, float Min, float Sec, const TCHAR* Name, const TCHAR* Desc) { FBreakDef B; B.Id = FName(Id); B.Value = Value; B.MinValue = Min; B.DurationSec = Sec; B.Name = Name; B.Desc = Desc; V.Add(B); };
            Add(TEXT("rage"),   Nu, 75.f, 20.f, TEXT("狂暴"),     TEXT("見人就打（含友方）"));
            Add(TEXT("panic"),  Ju, 75.f, 10.f, TEXT("驚慌失措"), TEXT("逃跑或原地僵直"));
            Add(TEXT("sob"),    Ai, 75.f, 15.f, TEXT("崩潰哭泣"), TEXT("停止行動"));
            Add(TEXT("numb"),   Mo, 75.f, 30.f, TEXT("麻木放空"), TEXT("放空不動，可被他人搖醒"));
            Add(TEXT("elated"), Le, 90.f, 10.f, TEXT("得意忘形"), TEXT("忽略危險"));
        }
        return V;
    }
    const FBreakDef* PickBreak(const FModel& M)
    {
        const FBreakDef* Best = nullptr; float BestV = 0.f;
        for (const FBreakDef& B : AllBreaks())
            if (M.P[B.Value] >= B.MinValue && M.P[B.Value] > BestV) { Best = &B; BestV = M.P[B.Value]; }
        return Best;
    }

    // ─────────────── 側寫 ───────────────
    namespace
    {
        const TCHAR* const GSingleLine[NumValues][3] = {
            { TEXT("{名}對眼前的人事物抱著好感。"), TEXT("{名}覺得和周遭的人很親近。"), TEXT("{名}對身邊的人滿懷依戀與信賴。") },
            { TEXT("{名}有點不舒服，不太想靠近。"), TEXT("{名}對眼前的事物感到反感。"), TEXT("{名}厭惡到了極點，一刻也不想多待。") },
            { TEXT("{名}心裡安適，沒什麼好抱怨的。"), TEXT("{名}今天心情不錯，做什麼都順手。"), TEXT("{名}快樂得幾乎要飄起來。") },
            { TEXT("{名}有點失落，提不起勁。"), TEXT("{名}心裡很難過。"), TEXT("{名}悲痛欲絕，彷彿失去了最重要的東西。") },
            { TEXT("{名}躍躍欲試，想動起來。"), TEXT("{名}精神振奮，信心十足。"), TEXT("{名}亢奮得停不下來。") },
            { TEXT("{名}隱隱不安，總覺得哪裡不對。"), TEXT("{名}畏畏縮縮，只想離危險遠一點。"), TEXT("{名}驚恐萬分，只想活下去。") },
            { TEXT("{名}有些煩躁，火氣在悶燒。"), TEXT("{名}怒氣沖沖，隨時可能發作。"), TEXT("{名}怒火中燒，隨時可能動手。") },
            { TEXT("{名}有些倦怠，什麼都懶得管。"), TEXT("{名}變得冷漠，對一切都無動於衷。"), TEXT("{名}對周遭的一切都失去了反應。") } };
    }
    FProfile BuildProfile(const FClassification& C, const FModel& M, const FString& Name, const TArray<FCause>& Causes, bool bShowReasons)
    {
        FProfile Out;
        const int32 Tier = FMath::Clamp(C.Tier, 1, 3);
        const FTypeDef& T = TypeByKey(C.TypeKey);
        // 標籤：類型（含強度）＋矛盾
        FString Label = C.ActiveCount > 0 ? TypeName(C) : FString(TEXT("平靜"));
        FString ConfLabel;
        int32 BestPair = -1; float BestC = 0.f;
        for (int32 k = 0; k < NumPairs; ++k) if (C.bConflict[k]) { if (C.Conflict[k] > BestC) { BestC = C.Conflict[k]; BestPair = k; } }
        if (C.ConflictCount >= 2) ConfLabel = MultiConflictName(C.ConflictCount);
        else if (BestPair >= 0) ConfLabel = ConflictName(BestPair, C.ConflictTier[BestPair]);
        Out.TypeLabel = ConfLabel.IsEmpty() ? Label : (C.ActiveCount > 0 ? FString::Printf(TEXT("%s（%s）"), *Label, *ConfLabel) : ConfLabel);

        // 定調句
        FString Line;
        if (C.ConflictCount >= 3) Line = TEXT("{名}心緒大亂，什麼情緒都攪在一起。");
        else if (C.ConflictCount == 2) Line = TEXT("{名}心裡五味雜陳。");
        else if (C.ConflictCount == 1 && C.ActiveCount <= 1) Line = FString::Printf(TEXT("{名}%s：%s。"), *ConflictName(BestPair, C.ConflictTier[BestPair]), *ConflictGloss(BestPair));
        else if (C.ActiveCount == 0) Line = TEXT("{名}心情平穩，沒什麼特別的波動。");
        else if (C.ActiveCount == 1)
        {
            int32 Pair = 0; for (int32 k = 0; k < NumPairs; ++k) if (C.Sign[k] != 0) Pair = k;
            Line = GSingleLine[C.Sign[Pair] > 0 ? PosOf(Pair) : NegOf(Pair)][Tier - 1];
        }
        else Line = FString::Printf(TEXT("{名}現在是「%s」：%s。"), *TypeName(C), *T.Gloss);
        if (C.ConflictCount == 1 && C.ActiveCount >= 2) Line += FString::Printf(TEXT("（心底還帶著%s）"), *ConflictName(BestPair, C.ConflictTier[BestPair]));
        Out.Headline = Line.Replace(TEXT("{名}"), *Name);
        if (!bShowReasons) { SC_EXIT(CoreExit, "檔案", "bShowReasons"); return Out; }

        // 分層解釋（最多 2 句）
        auto Score = [](const FCause& Cs, int32 V) { return Cs.V[V] - Cs.V[OppositeOf(V)] * 0.5f; };
        auto PickTop = [&](int32 V, const FCause* Skip, int32 PreferNotKind) -> const FCause*
        {
            const FCause* Best = nullptr; float BS = 0.f;
            for (const FCause& Cs : Causes)
            {
                if (&Cs == Skip || Cs.Reason.IsEmpty()) { SC_EXIT(CoreExit, "檔案", "Cs_Skip_Cs_Reason_IsEmpty"); continue; }
                float S = Score(Cs, V) + (Cs.Kind != PreferNotKind ? 0.01f : 0.f);
                if (S > BS) { BS = S; Best = &Cs; }
            }
            return Best;
        };
        if (C.ConflictCount >= 1 && BestPair >= 0)
        {
            // 矛盾：正側最大理由＋負側最大理由
            const FCause* A = PickTop(PosOf(BestPair), nullptr, -1);
            const FCause* B = PickTop(NegOf(BestPair), A, -1);
            if (A) Out.Reasons.Add(A->Reason);
            if (B) Out.Reasons.Add(B->Reason);
        }
        else if (C.DominantPair >= 0)
        {
            const int32 V = M.P[PosOf(C.DominantPair)] >= M.P[NegOf(C.DominantPair)] ? PosOf(C.DominantPair) : NegOf(C.DominantPair);
            const FCause* A = PickTop(V, nullptr, -1);
            const FCause* B = A ? PickTop(V, A, A->Kind) : nullptr;   // 第二句盡量換不同類別
            if (A) Out.Reasons.Add(A->Reason);
            if (B) Out.Reasons.Add(B->Reason);
        }
        return Out;
    }
}
