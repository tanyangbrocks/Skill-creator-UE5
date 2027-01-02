#include "DiagLog.h"
#include "HAL/PlatformTime.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/DateTime.h"
#include "Misc/CoreDelegates.h"
#include "Misc/ScopeLock.h"
#include "Containers/Ticker.h"

DEFINE_LOG_CATEGORY(LogSCDiag);

namespace SCDiag
{
namespace
{
    // 環形緩衝容量（行）。約 20000 行 × 平均 150 字元 ≈ 6 MB 記憶體。
    constexpr int32 RingCapacity = 20000;

    const double GStartTime = FPlatformTime::Seconds();
    FCriticalSection GLock;
    TMap<FString, FChannel*> GChannels;          // 頻道永不釋放（程式存活期間一直存在）
    TMap<FString, FString> GChangeLast;          // SC_DIAG_CHANGE 的上一個值
    TArray<FString> GRing;
    int32 GRingHead = 0;                         // 下一個寫入位置
    int32 GRingCount = 0;
    TMap<FString, TFunction<FString()>> GSnapshots;

    TArray<FExitSite*> GExitSites;
    FString GPreset = TEXT("Normal");
    struct FOverride { int32 Level = -1; int32 Rate = -1; int32 Ring = -1; };
    TMap<FString, FOverride> GOverrides;         // 來自 DiagSwitch.ini 的個別設定
    FDateTime GSwitchStamp = FDateTime::MinValue();
    FString GLastDumpTag;
    bool GInitDone = false;

    // Normal 預設下關掉的「每幀／高頻」前綴：要用再開（Diag.On 名稱，或寫進 DiagSwitch.ini）
    const TCHAR* const NoisyChannels[] = {
        TEXT("CursorDiag"), TEXT("NearActorDiag"), TEXT("FarDiag"), TEXT("StuckDiag"), TEXT("GrandTransDiag"),
        TEXT("TurnDiag"), TEXT("VoxelDiag"), TEXT("PerfDiag"), TEXT("DrawStat"), TEXT("ColumnDiag"),
    };
    // Perf 預設下仍保留的量測類（它們本身就是效能工具）
    const TCHAR* const PerfKeepChannels[] = { TEXT("StutterWin"), TEXT("StutterFrame"), TEXT("HitchEngine"), TEXT("Bench") };

    bool InList(const TCHAR* Name, const TCHAR* const* List, int32 N)
    {
        for (int32 i = 0; i < N; ++i) if (FCString::Stricmp(Name, List[i]) == 0) return true;
        return false;
    }

    const TCHAR* LevelName(uint8 L)
    {
        switch ((ELevel)L) { case ELevel::Off: return TEXT("Off"); case ELevel::Error: return TEXT("Error"); case ELevel::Warn: return TEXT("Warn");
            case ELevel::Info: return TEXT("Info"); case ELevel::Detail: return TEXT("Detail"); default: return TEXT("Trace"); }
    }
    bool ParseLevel(const FString& S, uint8& Out)
    {
        static const TCHAR* Names[] = { TEXT("Off"), TEXT("Error"), TEXT("Warn"), TEXT("Info"), TEXT("Detail"), TEXT("Trace") };
        for (int32 i = 0; i < 6; ++i) if (S.Equals(Names[i], ESearchCase::IgnoreCase)) { Out = (uint8)i; return true; }
        if (S == TEXT("0") || S == TEXT("1") || S == TEXT("2") || S == TEXT("3") || S == TEXT("4") || S == TEXT("5")) { SC_EXIT(CoreExit, "檔案", "S_TEXT_0_S_TEXT_1_S_TEXT_2_S_TEXT_3_S_TEXT_4_S_TEXT_5"); Out = (uint8)FCString::Atoi(*S); return true; }
        return false;
    }

    // 依目前預設組與個別設定，算出某頻道應有的狀態（呼叫時要握著 GLock）
    void ApplyDefaults_Locked(FChannel* C)
    {
        uint8 Lv = (uint8)ELevel::Detail; bool bRing = true; int32 Rate = 100;
        const FString NameStr(C->Name);
        const bool bNoisy = InList(C->Name, NoisyChannels, UE_ARRAY_COUNT(NoisyChannels)) || NameStr.EndsWith(TEXT("Exit"));   // 名稱以 Exit 結尾＝scripts/log/add_exit_logs.py 自動補的早退出口，平常關
        if (GPreset == TEXT("Full"))         { Lv = (uint8)ELevel::Trace; Rate = 200; }
        else if (GPreset == TEXT("Minimal")) { Lv = (uint8)ELevel::Info; if (bNoisy) { Lv = 0; bRing = false; } }
        else if (GPreset == TEXT("Perf"))
        {
            const bool bKeep = InList(C->Name, PerfKeepChannels, UE_ARRAY_COUNT(PerfKeepChannels));
            Lv = bKeep ? (uint8)ELevel::Info : (uint8)ELevel::Error; bRing = false;
        }
        else /* Normal */ { if (bNoisy) { Lv = 0; bRing = false; Rate = 20; } }
        if (const FOverride* O = GOverrides.Find(C->Name))
        {
            if (O->Level >= 0) Lv = (uint8)O->Level;
            if (O->Rate  >= 0) Rate = O->Rate;
            if (O->Ring  >= 0) bRing = O->Ring != 0;
        }
        C->Level.store(Lv); C->bRing.store(bRing); C->MaxPerSec.store(Rate);
    }

    FString SavedPath(const TCHAR* Rel) { return FPaths::Combine(FPaths::ProjectSavedDir(), Rel); }

    void RingPush_Locked(const FString& Line)
    {
        if (GRing.Num() < RingCapacity) GRing.SetNum(RingCapacity);
        GRing[GRingHead] = Line;
        GRingHead = (GRingHead + 1) % RingCapacity;
        GRingCount = FMath::Min(GRingCount + 1, RingCapacity);
    }

    void EnsureInit();
}

FExitSite::FExitSite(FChannel* InCh, const TCHAR* InEvent, const TCHAR* InReason) : Ch(InCh), Event(InEvent), Reason(InReason)
{
    FScopeLock Lock(&GLock);
    GExitSites.Add(this);
}

namespace
{
    // 每 2 秒把各 Exit 頻道「有增加的出口」合成一行
    void FlushExitSites()
    {
        TMap<FChannel*, FString> Lines;
        {
            FScopeLock Lock(&GLock);
            for (FExitSite* S : GExitSites)
            {
                const uint32 Cur = S->Count.load(std::memory_order_relaxed);
                if (Cur == S->Reported) { SC_EXIT(CoreExit, "FExitSite::FExitSite", "Cur_S_Reported"); continue; }
                FString& L = Lines.FindOrAdd(S->Ch);
                if (L.Len() < 1500) L += FString::Printf(TEXT(" %s.%s=%u"), S->Event, S->Reason, Cur - S->Reported);
                S->Reported = Cur;
            }
        }
        for (auto& P : Lines) Emit(P.Key, ELevel::Detail, FString::Printf(TEXT("統計(2秒內各出口次數)：%s"), *P.Value));
    }
}

FChannel* GetChannel(const TCHAR* Name)
{
    FChannel* Ret = nullptr;
    {
        FScopeLock Lock(&GLock);
        if (FChannel** Found = GChannels.Find(Name)) Ret = *Found;
        else
        {
            FChannel* C = new FChannel();
            FString* NameHeap = new FString(Name);   // 永不釋放：頻道存活到程式結束
            C->Name = **NameHeap;
            ApplyDefaults_Locked(C);
            GChannels.Add(Name, C);
            Ret = C;
        }
    }
    if (!GInitDone) EnsureInit();
    return Ret;
}

bool EveryPass(FEveryState& S, double Sec)
{
    const double Now = FPlatformTime::Seconds();
    if (Now - S.Last < Sec) { SC_EXIT(CoreExit, "EveryPass", "Now_S_Last_Sec"); return false; }
    S.Last = Now;
    return true;
}

bool ChangePass(FChannel* C, const FString& Key, const FString& Value)
{
    FScopeLock Lock(&GLock);
    const FString K = FString(C->Name) + TEXT("|") + Key;
    FString& Last = GChangeLast.FindOrAdd(K);
    if (Last == Value) { SC_EXIT(CoreExit, "ChangePass", "Last_Value"); return false; }
    Last = Value;
    return true;
}

FString FormatDecision(const TCHAR* Event, bool bDid, const TCHAR* Reason, const FString& Extra)
{
    return FString::Printf(TEXT("事件=%s 結果=%s 原因=%s%s%s"), Event, bDid ? TEXT("做了") : TEXT("沒做"), Reason, Extra.IsEmpty() ? TEXT("") : TEXT(" "), *Extra);
}

void Emit(FChannel* C, ELevel L, const FString& Text)
{
    const double Now = FPlatformTime::Seconds();
    const bool bGame = IsInGameThread();
    const uint8 Lv = C->Level.load();
    const bool bOut = (uint8)L <= Lv;
    int32 DroppedNotice = 0;
    bool bRate = true;
    {
        FScopeLock Lock(&GLock);
        // 環形緩衝：一律記（頻道要進環形緩衝、或頻道本來就開著）
        RingPush_Locked(FString::Printf(TEXT("t=%.3f f=%llu %s [%s]%s %s"), Now - GStartTime, (uint64)GFrameCounter, LevelName((uint8)L), C->Name, bGame ? TEXT("") : TEXT(" (bg)"), *Text));
        if (bOut)
        {
            const int32 Max = C->MaxPerSec.load();
            if (Now - C->WindowStart >= 1.0) { DroppedNotice = C->Dropped; C->Dropped = 0; C->WindowStart = Now; C->WindowCount = 0; }
            if (Max > 0 && C->WindowCount >= Max) { ++C->Dropped; bRate = false; }
            else ++C->WindowCount;
        }
    }
    if (DroppedNotice > 0) UE_LOG(LogSCDiag, Warning, TEXT("[Diag] 前綴 %s 上一秒因速率上限丟棄 %d 行（Diag.Rate %s 0 可取消上限）"), C->Name, DroppedNotice, C->Name);
    if (!bOut || !bRate) { SC_EXIT(CoreExit, "Emit", "bOut_bRate"); return; }
    const TCHAR* Tag = bGame ? TEXT("") : TEXT("(bg) ");
    switch (L)
    {
    case ELevel::Error: UE_LOG(LogSCDiag, Error,   TEXT("[%s] %s%s"), C->Name, Tag, *Text); break;
    case ELevel::Warn:  UE_LOG(LogSCDiag, Warning, TEXT("[%s] %s%s"), C->Name, Tag, *Text); break;
    default:            UE_LOG(LogSCDiag, Log,     TEXT("[%s] %s%s"), C->Name, Tag, *Text); break;
    }
}

void RegisterSnapshot(const TCHAR* Name, TFunction<FString()> Fn)
{
    FScopeLock Lock(&GLock);
    GSnapshots.Add(Name, MoveTemp(Fn));
}

void LogSnapshot(const TCHAR* Why)
{
    TArray<TPair<FString, TFunction<FString()>>> Fns;
    { FScopeLock Lock(&GLock); for (auto& P : GSnapshots) Fns.Emplace(P.Key, P.Value); }
    for (auto& P : Fns) { SC_DIAG(Snapshot, Info, TEXT("(%s) %s：%s"), Why, *P.Key, *P.Value()); }
}

FString DumpRing(const TCHAR* Reason)
{
    TArray<FString> Lines;
    {
        FScopeLock Lock(&GLock);
        const int32 Start = (GRingHead - GRingCount + RingCapacity) % RingCapacity;
        for (int32 i = 0; i < GRingCount; ++i) Lines.Add(GRing[(Start + i) % RingCapacity]);
    }
    FString Safe = Reason; for (TCHAR& Ch : Safe) if (!FChar::IsAlnum(Ch)) Ch = TEXT('_');
    const FString Path = SavedPath(*FString::Printf(TEXT("Logs/DiagDump_%s_%s.log"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), *Safe));
    FString Out = FString::Printf(TEXT("# DiagDump 原因=%s 行數=%d 時間=%s\n"), Reason, Lines.Num(), *FDateTime::Now().ToString());
    TArray<TPair<FString, TFunction<FString()>>> Fns;
    { FScopeLock Lock(&GLock); for (auto& P : GSnapshots) Fns.Emplace(P.Key, P.Value); }
    const bool bCrash = FCString::Stricmp(Reason, TEXT("crash")) == 0;   // 崩潰途中不去碰世界物件
    if (!bCrash) for (auto& P : Fns) Out += FString::Printf(TEXT("# 快照 %s：%s\n"), *P.Key, *P.Value());
    for (const FString& L : Lines) { Out += L; Out += TEXT("\n"); }
    if (!FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { SC_EXIT(CoreExit, "DumpRing", "FFileHelper_SaveStringToFile_Out_Path_FFileHelper_EEncod"); return FString(); }
    UE_LOG(LogSCDiag, Log, TEXT("[Diag] 已傾印環形緩衝 %d 行 → %s"), Lines.Num(), *Path);
    return Path;
}

void ApplyPreset(const FString& Preset)
{
    FScopeLock Lock(&GLock);
    GPreset = Preset;
    for (auto& P : GChannels) ApplyDefaults_Locked(P.Value);
}

void ListChannels()
{
    FScopeLock Lock(&GLock);
    TArray<FString> Names; GChannels.GenerateKeyArray(Names); Names.Sort();
    UE_LOG(LogSCDiag, Log, TEXT("[Diag] 預設組=%s，頻道 %d 個，環形緩衝 %d/%d"), *GPreset, Names.Num(), GRingCount, RingCapacity);
    for (const FString& N : Names)
    {
        const FChannel* C = GChannels[N];
        UE_LOG(LogSCDiag, Log, TEXT("[Diag]   %-22s 等級=%-6s 環形=%d 每秒上限=%d"), *N, LevelName(C->Level.load()), C->bRing.load() ? 1 : 0, C->MaxPerSec.load());
    }
}

void ReloadSwitchFile()
{
    const FString Path = SavedPath(TEXT("DiagSwitch.ini"));
    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *Path)) { SC_EXIT(CoreExit, "ReloadSwitchFile", "FFileHelper_LoadFileToString_Text_Path"); return; }
    FString DumpTag;
    {
        FScopeLock Lock(&GLock);
        GPreset = TEXT("Normal");
        GOverrides.Reset();
        TArray<FString> Lines; Text.ParseIntoArrayLines(Lines);
        for (FString L : Lines)
        {
            L.TrimStartAndEndInline();
            if (L.IsEmpty() || L.StartsWith(TEXT("#")) || L.StartsWith(TEXT(";"))) { SC_EXIT(CoreExit, "ReloadSwitchFile", "L_IsEmpty_L_StartsWith_TEXT_L_StartsWith_TEXT"); continue; }
            FString K, V;
            if (!L.Split(TEXT("="), &K, &V)) { SC_EXIT(CoreExit, "ReloadSwitchFile", "L_Split_TEXT_K_V"); continue; }
            K.TrimStartAndEndInline(); V.TrimStartAndEndInline();
            if (K.Equals(TEXT("Preset"), ESearchCase::IgnoreCase)) { SC_EXIT(CoreExit, "ReloadSwitchFile", "K_Equals_TEXT_Preset_ESearchCase_IgnoreCase"); GPreset = V; continue; }
            if (K.Equals(TEXT("DumpNow"), ESearchCase::IgnoreCase)) { SC_EXIT(CoreExit, "ReloadSwitchFile", "K_Equals_TEXT_DumpNow_ESearchCase_IgnoreCase"); DumpTag = V; continue; }
            uint8 Lv = 0;
            if (K.StartsWith(TEXT("Rate."), ESearchCase::IgnoreCase)) { SC_EXIT(CoreExit, "ReloadSwitchFile", "K_StartsWith_TEXT_Rate_ESearchCase_IgnoreCase"); GOverrides.FindOrAdd(K.Mid(5)).Rate = FCString::Atoi(*V); continue; }
            if (K.StartsWith(TEXT("Ring."), ESearchCase::IgnoreCase)) { SC_EXIT(CoreExit, "ReloadSwitchFile", "K_StartsWith_TEXT_Ring_ESearchCase_IgnoreCase"); GOverrides.FindOrAdd(K.Mid(5)).Ring = FCString::Atoi(*V) != 0 ? 1 : 0; continue; }
            if (ParseLevel(V, Lv)) GOverrides.FindOrAdd(K).Level = Lv;
        }
        for (auto& P : GChannels) ApplyDefaults_Locked(P.Value);
    }
    UE_LOG(LogSCDiag, Log, TEXT("[Diag] 已重新讀取 DiagSwitch.ini：預設組=%s，個別設定 %d 項"), *GPreset, GOverrides.Num());
    if (!DumpTag.IsEmpty() && DumpTag != GLastDumpTag) { GLastDumpTag = DumpTag; DumpRing(*DumpTag); }
}

namespace
{
    void PollSwitchFile()
    {
        const FString Path = SavedPath(TEXT("DiagSwitch.ini"));
        const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Path);
        if (Stamp != FDateTime::MinValue() && Stamp != GSwitchStamp) { GSwitchStamp = Stamp; ReloadSwitchFile(); }
    }

    void EnsureInit()
    {
        static FCriticalSection InitLock;
        FScopeLock L(&InitLock);
        if (GInitDone) { SC_EXIT(CoreExit, "ReloadSwitchFile", "GInitDone"); return; }
        GInitDone = true;
        PollSwitchFile();
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
        {
            PollSwitchFile();
            static double LastSnap = 0.0;
            const double Now = FPlatformTime::Seconds();
            if (Now - LastSnap >= 10.0) { LastSnap = Now; LogSnapshot(TEXT("定時")); }
            static double LastExit = 0.0;
            if (Now - LastExit >= 2.0) { LastExit = Now; FlushExitSites(); }
            return true;
        }), 1.0f);
        FCoreDelegates::OnHandleSystemError.AddLambda([]() { DumpRing(TEXT("crash")); });
    }

    // 主控台指令
    void ForEachNamed(const FString& Name, TFunctionRef<void(FChannel*)> Fn)
    {
        FScopeLock Lock(&GLock);
        if (Name == TEXT("*") || Name.Equals(TEXT("all"), ESearchCase::IgnoreCase)) { SC_EXIT(CoreExit, "ReloadSwitchFile", "Name_TEXT_Name_Equals_TEXT_all_ESearchCase_IgnoreCase"); for (auto& P : GChannels) Fn(P.Value); return; }
        for (auto& P : GChannels) if (P.Key.Equals(Name, ESearchCase::IgnoreCase)) Fn(P.Value);
    }
}
}

static FAutoConsoleCommand GDiagOn(TEXT("Diag.On"), TEXT("Diag.On <前綴|*>：開到 Detail"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (A.Num() >= 1) SCDiag::ForEachNamed(A[0], [](SCDiag::FChannel* C) { C->Level.store((uint8)SCDiag::ELevel::Detail); C->bRing.store(true); }); }));
static FAutoConsoleCommand GDiagOff(TEXT("Diag.Off"), TEXT("Diag.Off <前綴|*>：關閉"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (A.Num() >= 1) SCDiag::ForEachNamed(A[0], [](SCDiag::FChannel* C) { C->Level.store(0); C->bRing.store(false); }); }));
static FAutoConsoleCommand GDiagLevel(TEXT("Diag.Level"), TEXT("Diag.Level <前綴|*> <Off|Error|Warn|Info|Detail|Trace>"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
    { uint8 Lv; if (A.Num() >= 2 && SCDiag::ParseLevel(A[1], Lv)) SCDiag::ForEachNamed(A[0], [Lv](SCDiag::FChannel* C) { C->Level.store(Lv); }); }));
static FAutoConsoleCommand GDiagRate(TEXT("Diag.Rate"), TEXT("Diag.Rate <前綴|*> <每秒上限，0＝不限>"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (A.Num() >= 2) SCDiag::ForEachNamed(A[0], [N = FCString::Atoi(*A[1])](SCDiag::FChannel* C) { C->MaxPerSec.store(N); }); }));
static FAutoConsoleCommand GDiagList(TEXT("Diag.List"), TEXT("列出所有前綴與狀態"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>&) { SCDiag::ListChannels(); }));
static FAutoConsoleCommand GDiagPreset(TEXT("Diag.Preset"), TEXT("Diag.Preset <Minimal|Normal|Full|Perf>"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { if (A.Num() >= 1) SCDiag::ApplyPreset(A[0]); }));
static FAutoConsoleCommand GDiagDump(TEXT("Diag.Dump"), TEXT("Diag.Dump [原因]：把環形緩衝傾印成檔"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) { SCDiag::DumpRing(A.Num() >= 1 ? *A[0] : TEXT("manual")); }));
static FAutoConsoleCommand GDiagSnap(TEXT("Diag.Snapshot"), TEXT("立刻印一份狀態快照"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>&) { SCDiag::LogSnapshot(TEXT("手動")); }));
