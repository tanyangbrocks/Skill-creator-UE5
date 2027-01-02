#pragma once
// Log 管理器（docs/plan-log管理器.md）。所有診斷 log 一律走這裡，不再直接寫 UE_LOG(LogTemp, ...)。
//
//  SC_DIAG(前綴, 等級, TEXT("格式"), 參數...)        一般 log（等級：Error／Warn／Info／Detail／Trace）
//  SC_DIAG_EVERY(前綴, 等級, 秒, TEXT("格式"), ...)   每 N 秒最多一行（取代各處自己寫的 static double Last）
//  SC_DIAG_CHANGE(前綴, 鍵字串, 值字串, 等級, TEXT("格式"), ...)  只有「值改變」才印
//  SC_DIAG_ONCE(前綴, 等級, TEXT("格式"), ...)        整個程式只印一次
//  SC_DECISION(前綴, 事件, 結果, 原因, TEXT("鍵=值 ..."), ...)  決策 log：每個「不做事」的早退出口必用
//
// 關掉的前綴不組字串、幾乎不耗效能。開關：Saved/DiagSwitch.ini（每秒輪詢，玩到一半改就生效）、主控台 Diag.*。
#include "CoreMinimal.h"
#include <atomic>

DECLARE_LOG_CATEGORY_EXTERN(LogSCDiag, Log, All);

namespace SCDiag
{
    // 數字越大越細；頻道的 Level＝允許輸出到的最細等級（Off＝全關）
    enum class ELevel : uint8 { Off = 0, Error = 1, Warn = 2, Info = 3, Detail = 4, Trace = 5 };

    struct FChannel
    {
        const TCHAR*           Name = TEXT("");
        std::atomic<uint8>     Level{ (uint8)ELevel::Detail };   // 目前允許的最細等級
        std::atomic<bool>      bRing{ true };                    // 是否一律寫進環形緩衝（Trace 不寫）
        std::atomic<int32>     MaxPerSec{ 0 };                   // 0＝不限；超過就丟棄並於下一秒補一行
        // 速率視窗（只在 Emit 慢路徑用，受 Lock 保護）
        double                 WindowStart = 0.0;
        int32                  WindowCount = 0;
        int32                  Dropped = 0;
    };

    // 取得（或建立）頻道；同名共用同一個。每個呼叫點用 static 快取，所以這個函式只會呼叫一次。
    SKILLDIAG_API FChannel* GetChannel(const TCHAR* Name);

    // 這一行要不要組字串？（頻道開著，或頻道要進環形緩衝）
    FORCEINLINE bool ShouldLog(const FChannel* C, ELevel L)
    {
        const uint8 Lv = C->Level.load(std::memory_order_relaxed);
        if ((uint8)L <= Lv) return true;
        return C->bRing.load(std::memory_order_relaxed) && L <= ELevel::Detail;
    }

    SKILLDIAG_API void Emit(FChannel* C, ELevel L, const FString& Text);

    // SC_DIAG_EVERY／SC_DIAG_CHANGE／SC_DIAG_ONCE 的判斷（每個呼叫點各有自己的狀態）
    struct FEveryState { double Last = -1e9; };
    SKILLDIAG_API bool EveryPass(FEveryState& S, double Sec);
    SKILLDIAG_API bool ChangePass(FChannel* C, const FString& Key, const FString& Value);

    // 決策 log 的固定格式
    SKILLDIAG_API FString FormatDecision(const TCHAR* Event, bool bDid, const TCHAR* Reason, const FString& Extra);

    // 環形緩衝傾印到 Saved/Logs/DiagDump_<時間>_<原因>.log；回傳寫入路徑（失敗回空字串）
    SKILLDIAG_API FString DumpRing(const TCHAR* Reason);

    // 狀態快照提供者（各模組註冊；每 10 秒與每次傾印時呼叫，回傳一行「鍵=值 ...」）
    SKILLDIAG_API void RegisterSnapshot(const TCHAR* Name, TFunction<FString()> Fn);
    SKILLDIAG_API void LogSnapshot(const TCHAR* Why);

    // 讀 Saved/DiagSwitch.ini 並套用（平常由每秒輪詢呼叫；也可手動）
    SKILLDIAG_API void ReloadSwitchFile();
    SKILLDIAG_API void ApplyPreset(const FString& Preset);
    SKILLDIAG_API void ListChannels();
}

#define SC_DIAG(Prefix, Lvl, Format, ...) \
    do { \
        static SCDiag::FChannel* ScDiagCh_ = SCDiag::GetChannel(TEXT(#Prefix)); \
        if (SCDiag::ShouldLog(ScDiagCh_, SCDiag::ELevel::Lvl)) \
            SCDiag::Emit(ScDiagCh_, SCDiag::ELevel::Lvl, FString::Printf(Format, ##__VA_ARGS__)); \
    } while (0)

#define SC_DIAG_EVERY(Prefix, Lvl, Sec, Format, ...) \
    do { \
        static SCDiag::FChannel* ScDiagCh_ = SCDiag::GetChannel(TEXT(#Prefix)); \
        static SCDiag::FEveryState ScDiagEv_; \
        if (SCDiag::ShouldLog(ScDiagCh_, SCDiag::ELevel::Lvl) && SCDiag::EveryPass(ScDiagEv_, (Sec))) \
            SCDiag::Emit(ScDiagCh_, SCDiag::ELevel::Lvl, FString::Printf(Format, ##__VA_ARGS__)); \
    } while (0)

#define SC_DIAG_CHANGE(Prefix, KeyStr, ValueStr, Lvl, Format, ...) \
    do { \
        static SCDiag::FChannel* ScDiagCh_ = SCDiag::GetChannel(TEXT(#Prefix)); \
        if (SCDiag::ShouldLog(ScDiagCh_, SCDiag::ELevel::Lvl) && SCDiag::ChangePass(ScDiagCh_, (KeyStr), (ValueStr))) \
            SCDiag::Emit(ScDiagCh_, SCDiag::ELevel::Lvl, FString::Printf(Format, ##__VA_ARGS__)); \
    } while (0)

#define SC_DIAG_ONCE(Prefix, Lvl, Format, ...) \
    do { \
        static SCDiag::FChannel* ScDiagCh_ = SCDiag::GetChannel(TEXT(#Prefix)); \
        static bool ScDiagDone_ = false; \
        if (!ScDiagDone_ && SCDiag::ShouldLog(ScDiagCh_, SCDiag::ELevel::Lvl)) \
        { \
            ScDiagDone_ = true; \
            SCDiag::Emit(ScDiagCh_, SCDiag::ELevel::Lvl, FString::Printf(Format, ##__VA_ARGS__)); \
        } \
    } while (0)

// 決策 log。Event＝事件名（字串），Did＝true 做了／false 沒做，Reason＝固定原因代碼（例如 NoVoxelWorld）。
// Format 是額外的「鍵=值」；沒有額外資訊時傳 TEXT("")。
#define SC_DECISION(Prefix, Event, Did, Reason, Format, ...) \
    do { \
        static SCDiag::FChannel* ScDiagCh_ = SCDiag::GetChannel(TEXT(#Prefix)); \
        if (SCDiag::ShouldLog(ScDiagCh_, SCDiag::ELevel::Detail)) \
            SCDiag::Emit(ScDiagCh_, SCDiag::ELevel::Detail, SCDiag::FormatDecision(TEXT(Event), (Did), TEXT(Reason), FString::Printf(Format, ##__VA_ARGS__))); \
    } while (0)

// 決策 log（只在「同一個事件的結果或原因改變」時才印）：每幀都會走到的地方（OnMine、Tick 裡的判斷）用這個，才不會洗版
#define SC_DECISION_CHANGE(Prefix, Event, Did, Reason, Format, ...) \
    do { \
        static SCDiag::FChannel* ScDiagCh_ = SCDiag::GetChannel(TEXT(#Prefix)); \
        if (SCDiag::ShouldLog(ScDiagCh_, SCDiag::ELevel::Detail) && SCDiag::ChangePass(ScDiagCh_, TEXT(Event), FString::Printf(TEXT("%d|%s"), (Did) ? 1 : 0, TEXT(Reason)))) \
            SCDiag::Emit(ScDiagCh_, SCDiag::ELevel::Detail, SCDiag::FormatDecision(TEXT(Event), (Did), TEXT(Reason), FString::Printf(Format, ##__VA_ARGS__))); \
    } while (0)

// 早退出口計數（便宜版，給迴圈熱點與 continue／break 用）：只有頻道開著才累加一個原子計數，不組字串、不加鎖；
// 每 2 秒把「有增加的出口」合成一行印出。頻道名稱以 Exit 結尾，Normal 預設關，Full 才開。
namespace SCDiag
{
    struct SKILLDIAG_API FExitSite
    {
        FChannel* Ch; const TCHAR* Event; const TCHAR* Reason;
        std::atomic<uint32> Count{ 0 }; uint32 Reported = 0;
        FExitSite(FChannel* InCh, const TCHAR* InEvent, const TCHAR* InReason);
    };
}
#define SC_EXIT(Prefix, Event, Reason) \
    do { \
        static SCDiag::FChannel* ScExCh_ = SCDiag::GetChannel(TEXT(#Prefix)); \
        if (ScExCh_->Level.load(std::memory_order_relaxed) >= (uint8)SCDiag::ELevel::Detail) \
        { \
            static SCDiag::FExitSite ScExSite_(ScExCh_, TEXT(Event), TEXT(Reason)); \
            ScExSite_.Count.fetch_add(1, std::memory_order_relaxed); \
        } \
    } while (0)
