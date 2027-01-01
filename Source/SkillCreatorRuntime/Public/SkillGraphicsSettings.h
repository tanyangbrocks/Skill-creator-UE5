#pragma once
#include "CoreMinimal.h"
#include "UObject/NameTypes.h"
#include "Containers/Map.h"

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
        float FarUnits    = 192.f;
        // 進階單項覆寫（2027-01-01）：Id → 開／關。沒有列在這裡的項目一律依預設檔（低／中／高）處理，所以預設檔本身的內容完全不變；
        // 玩家在「進階」面板動過某一項才會寫入。選預設檔按鈕會清空它。
        TMap<FName, bool> Adv;  // 遠景最遠距離（格）；對應 CVar sc.FarViewUnits，範圍 100～192（近圈串流 96 格，不能小於它）
    };

    // ── 進階選項（每項單獨的畫面／效能開關）──
    struct FAdvOption
    {
        const TCHAR* Id;      // 存檔用 Id（也是 ini 欄位名的一部分），不要改名
        const TCHAR* Group;   // 面板分組
        const TCHAR* Label;
        const TCHAR* Desc;    // 影響什麼、大約省多少（有實測的才寫數字）
        const TCHAR* CVar;    // 對應的主控台變數；空字串＝由 FState 欄位處理（TSR／陰影／體積雲）
        float OnVal;          // 開啟時的 CVar 值
        float OffVal;         // 關閉時的 CVar 值
        float LowOnVal;       // 「低」預設檔下的開啟值（<0＝同 OnVal）；例如低畫質的 Bloom 是品質 2
        bool  bDefLow, bDefMid, bDefHigh;   // 各預設檔的預設開關（自訂視為「高」）
    };
    static const TArray<FAdvOption>& AdvancedOptions();
    static bool AdvGet(const FState& S, FName Id);                 // 目前是否開啟（覆寫優先，否則依預設檔）
    static void AdvSet(FState& S, FName Id, bool bOn);             // 設定；等於預設檔的值就移除覆寫
    static int32 AdvOverrideCount(const FState& S);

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
