#pragma once
// 技能符文提供者登記表（docs/plan-技能符文.md R3）。其他系統要新增符文的值，呼叫 RegisterRuneProvider 登記一個函式即可。
#include "CoreMinimal.h"
#include "ExecutionContext.h"

struct FSpellHostEnv;

namespace SpellHost
{
    // 提供者：收到符文的問題（符文 Id、對象實體 Id、選單與字面數字參數）與轉接層環境，回答一個值
    using FRuneProviderFn = TFunction<FRuneValue(const FRuneQuery&, const FSpellHostEnv&)>;
    void RegisterRuneProvider(FName RuneId, FRuneProviderFn Fn);
    bool HasRuneProvider(FName RuneId);
    TArray<FName> RegisteredRuneProviders();   // 診斷與測試用：目前有提供者的符文 Id
}
