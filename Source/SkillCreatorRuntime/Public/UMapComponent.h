#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UMapComponent.generated.h"

class UMapWidget;
class UTexture2D;

// S-7 地圖系統（2026-12-27；第一版）：玩家走過的地方會被「探索」並記下地表顏色，按 M 開關地圖（以玩家為中心的俯視圖，北在上）。
// 地圖上有：玩家位置與朝向、已探索區域的地表、已探索範圍內的商人（金點）、追蹤中任務的目標（橘紅點）、你的床（青點）。
// 任務標記備註（原）：設計地圖時要留「標記層」——這裡以「標記資料＝類別、世界格座標、顏色」在繪製時動態收集，之後加新類別只要加一段收集。
UCLASS(ClassGroup=(SkillCreator), meta=(BlueprintSpawnableComponent))
class SKILLCREATORRUNTIME_API UMapComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UMapComponent();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    // M：開／關地圖（交給 HUD 的面板轉接：UI 專用輸入模式、游標出現、再按 M 由按鍵轉送器關閉）
    virtual void ToggleMap();

    // 縮放：視窗一邊顯示幾個探索格（64／128／256／512；越小越放大）
    int32 ViewCells = 256;
    void ZoomIn()  { ViewCells = FMath::Max(64,  ViewCells / 2); }
    void ZoomOut() { ViewCells = FMath::Min(512, ViewCells * 2); }
    float ZoomFactor() const { return 256.f / static_cast<float>(ViewCells); }   // 顯示用：×0.5、×1、×2、×4

    // 使用者標記（類似文明 6 的標記）：類型與名稱；以 tile 座標存，存檔跟著角色
    struct FUserMarker { FIntPoint Tile; uint8 Type = 0; FString Label; };
    TArray<FUserMarker> UserMarkers;
    static constexpr int32 MarkerTypeCount = 6;
    static const TCHAR* MarkerTypeName(int32 Type);   // 圖釘、旗幟、房屋、危險、資源、目標
    void AddMarker(const FIntPoint& Tile, uint8 Type, const FString& Label);
    // 刪除離指定 tile 最近（PixelRadius 個畫面像素內）的標記；回傳是否刪了
    bool RemoveMarkerNear(const FIntPoint& Tile, float TileRadius);
    int32 FindMarkerNear(const FIntPoint& Tile, float TileRadius) const;

    // 畫面座標轉換（Paint 之後有效）
    FIntPoint LastCenterCell = FIntPoint::ZeroValue;
    FIntPoint PixelToTile(const FVector2D& PixelInTex) const;   // 貼圖像素（0～255）→ tile（X,Z）
    int32 CellTilesPublic() const { return CellTiles(); }

    // 以「格」為單位的探索格（每個探索格＝2 格見方）；值＝顏色（BGRA 打包）。數值皆【我補的，待確認】
    TMap<FIntPoint, uint32> Explored;
    static constexpr int32   WindowCells       = 256;   // 地圖視窗 256×256 個探索格（約 512×512 格）
    static constexpr float   CellUnits         = 2.f;   // 一個探索格的邊長（格）
    static constexpr float   RevealRadiusUnits = 40.f;  // 走到哪裡就探索周圍 40 格

    // 探索一次（每秒由 Tick 呼叫）
    void RevealAround(const FIntPoint& PlayerTileXZ);
    // 把目前視窗畫進貼圖（供 UMapWidget 呼叫）；回傳玩家所在的探索格
    FIntPoint Paint(UTexture2D* Tex) const;

    // 存檔：探索格存成「x,z,color」字串陣列（量大時之後可改壓縮）
    void FillSave(TArray<FString>& Out) const;
    void ApplySave(const TArray<FString>& In);
    void FillMarkerSave(TArray<FString>& Out) const;
    void ApplyMarkerSave(const TArray<FString>& In);

private:
    float RevealTimer = 0.f;
    int32 CellTiles() const;
};
