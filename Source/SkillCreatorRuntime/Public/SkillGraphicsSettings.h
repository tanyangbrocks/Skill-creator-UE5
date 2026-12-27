#pragma once
#include "CoreMinimal.h"

// 畫面設定（2026-12-27）：算繪解析度、TSR 抗鋸齒、陰影、畫質預設檔。
// 存在引擎的 GameUserSettings.ini（每台電腦各存各的），開遊戲時自動套用；第一次啟動依顯示卡自動選預設。
// 視窗解析度與視窗／全螢幕走引擎的 UGameUserSettings，不在這裡。
struct SKILLCREATORRUNTIME_API FSkillGraphics
{
    enum EPreset : int32 { Low = 0, Mid = 1, High = 2, Custom = 3 };

    struct FState
    {
        int32 Preset      = High;
        float RenderScale = 1.0f;   // 0.5～1.0，對應 r.ScreenPercentage 50～100
        bool  bTSR        = true;   // 關閉時抗鋸齒改 FXAA（較省）
        bool  bShadows    = true;
        bool  bClouds     = true;   // 體積雲（實測關閉可省約三成 GPU 時間）
        float FarUnits    = 192.f;  // 遠景最遠距離（格）；對應 CVar sc.FarViewUnits，範圍 100～192（近圈串流 96 格，不能小於它）
    };

    static FState PresetState(int32 Preset);
    static FState Load();
    static void   Save(const FState& S);
    static void   Apply(const FState& S);
    static bool   IsInitialized();
    // 內顯（Intel Graphics／Radeon Graphics 等）視為弱顯示卡；獨立顯卡不是
    static bool   IsWeakGpu(FString* OutName = nullptr);
    // 遊戲啟動時呼叫：沒有設定時依硬體選預設並存檔，然後套用。-Benchmark 時不動（基準測試要可重現）
    static void   ApplyAtStartup();
};
