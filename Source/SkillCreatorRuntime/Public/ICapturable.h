// 可被捕捉的生物介面（2027-01-02；docs/plan-生物捕捉系統.md §三）：獸、NPC、小生物各自實作。純 C++ 介面（不用 UINTERFACE）。
// 玩家不實作這個介面＝不可被捕捉；召喚物也不實作。捕捉流程（UCaptureSubsystem）只認這個介面。
#pragma once
#include "CoreMinimal.h"
#include "CaptureModel.h"
#include "CompanionSpace.h"

class AActor;

class ICapturable
{
public:
    virtual ~ICapturable() = default;

    virtual Capture::Target GetCaptureTarget() const = 0;              // 獸／NPC／小生物（決定可用捆繩或網）
    virtual bool            IsCapturable() const { return true; }      // 資料可關（劇情關鍵 NPC、Boss）
    virtual FName           GetCaptureSpeciesId() const = 0;
    virtual FString         GetCaptureDisplayName() const = 0;
    virtual float           GetCaptureHpFrac() const = 0;              // 0～1
    virtual float           GetCaptureLimit() const = 0;               // 捕捉限制；小生物＝掙脫力
    virtual float           GetCaptureBonusPct() const { return 0.f; } // 捕捉判定加成（物種＋種類＋個體，±%）
    virtual FName           GetCaptureCurveId() const { return TEXT("standard"); }
    virtual bool            IsCaptureAsleep() const { return false; }  // 睡眠狀態倍率用（沒有睡眠狀態的物種回 false）
    virtual void            OnCaptureBegin(float Seconds) = 0;         // 被捆住：定身 Seconds 秒
    virtual void            OnCaptureFailed(AActor* Capturer) = 0;     // 掙脫後的反應（獸敵對 30 秒、NPC 好感 −20、小生物逃跑）
    virtual void            OnCaptureSucceeded(AActor* Capturer) = 0;  // 從世界移除（不掉落、不給經驗）
    virtual void            FillCompanionRecord(Companion::FRecord& Out) const = 0;   // 快照成眷屬空間的一筆紀錄
    virtual AActor*         GetCaptureActor() = 0;
};

namespace CaptureUtil
{
    // AActor → ICapturable（沒有 RTTI：逐個已知類別 Cast）；不可捕捉的回 nullptr
    SKILLCREATORRUNTIME_API ICapturable* AsCapturable(AActor* A);
}
