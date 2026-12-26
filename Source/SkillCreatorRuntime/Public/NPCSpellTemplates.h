#pragma once
#include "CoreMinimal.h"
#include "SpellArray.h"

// NPC 技能組合範本（2026-12-26；docs/plan-npc-framework.md §十）
// 每個範本是一份貨真價實的 FSpellArray：容器、技能因子（FTotemLibrary 裡的 Id）、刻印、MP 類型都是玩家在技能面板能組出來的東西，
// 所以①能存進 FSpellGroup 的 JSON（面板存讀檔格式）②之後玩家的「探查」類技能可以直接把範本內容攤開給玩家看（描述用 FSpellDescriptionGenerator）。
// 範本與池子是資料（FName Id）：NPC 行為資料只存池子 Id，演算法不知道「火球」是什麼。名稱、數值之後依世界觀調整。
struct FNPCSpellTemplate
{
    FName       Id;
    FSpellArray Spell;
};

class SKILLCREATORRUNTIME_API FNPCSpellTemplates
{
public:
    static const TArray<FNPCSpellTemplate>&     All();
    static const FNPCSpellTemplate*             Find(FName TemplateId);
    // 池子（Id → 範本 Id 列表，等權重）；查不到回空
    static const TArray<FName>&                 Pool(FName PoolId);
    static const TMap<FName, TArray<FName>>&    Pools();

    // 範本是否真的是「面板能組出來」的技能：所有因子與刻印 Id 都在 FTotemLibrary、每個非被動插槽都綁了 MP 類型且已註冊、
    // IsValid()、MP 類型數量在上限內。失敗回傳 false 並寫原因
    static bool Validate(const FSpellArray& Spell, FString& OutError);

    // NPC 目前能執行的容器：投射物與接觸命中（其它容器要走 VM，而 USpellCaster 還綁在玩家身上，之後再解耦）
    static bool IsExecutableByNPC(const FSpellArray& Spell);
};
