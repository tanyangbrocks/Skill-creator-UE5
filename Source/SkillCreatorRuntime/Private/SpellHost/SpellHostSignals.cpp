#include "SpellHost.h"

// ── EventBus 全域訊號集合（對應 Godot EventBus.cs:6-24 的 static HashSet）────────
// 2026-06-20 Round3 C-7 修正：原本每次 BuildContext 都建立全新 per-cast 局部 TSet，
// 導致同一玩家的技能A Broadcast 訊號物理上無法被技能B 的 OnReceive 收到。改為檔案級
// static 集合，所有施法者共享，並在每個新的引擎 Tick 開頭清空一次
// （對應 Godot Main._Process 開頭呼叫 EventBus.ClearFrame()）。用 GFrameCounter 而非
// 「每次 TickComponent 呼叫就清空」，避免同一幀內多個 SpellCaster 實例互相清掉彼此剛
// Broadcast 的訊號。
namespace
{
    TSet<FName> GEventBusSignals;
    uint64      GEventBusLastClearedFrame = (uint64)-1;
}

void SpellHost::ClearSignalsForNewFrame()
{
    if (GFrameCounter != GEventBusLastClearedFrame)
    {
        GEventBusSignals.Reset();
        GEventBusLastClearedFrame = GFrameCounter;
    }
}

void SpellHost::BindSignals(FExecutionContext& Ctx)
{
    Ctx.HasSignalFn = [](FName S) { return GEventBusSignals.Contains(S); };
    Ctx.BroadcastFn = [](FName S) { GEventBusSignals.Add(S); };
}
