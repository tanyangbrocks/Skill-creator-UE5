# 素材參照系統（Asset Reference System）實作計畫

> 撰寫日期：2026-06-14（原 Godot 版全面重寫）
> 狀態：設計確認，配合 M-6 渲染模組實作
> 目標：素材路徑不寫死，支援預設包 + 外部素材包（mod 材質包機制）
> 2026-12-26 修訂（使用者同意）：新增 5-4 面板登記表、第七節 Phase B2 散檔資源包、AR-E 階段與暫緩項目；不動其餘章節。

---

## 一、設計目標（與 Godot 版相同，實作方式改為 UE5 原生）

1. **路徑不寫死** — C++ 只用型別安全的索引（enum / FName），不寫任何字串路徑
2. **可替換** — 只在 Editor 改 DataAsset，C++ 程式碼不動
3. **層疊覆蓋** — 外部素材包（mod）可只替換部分素材，其餘 fallback 到預設包
4. **易維護** — 新增 Tile 種類只改 `EMaterialType`（已在 MaterialType.h）+ DataAsset
5. **非同步載入** — 所有素材走 `FStreamableManager` 非同步載入，不卡主執行緒

---

## 二、Godot → UE5 對照

| Godot 方案 | UE5 方案 | 差異 |
|-----------|---------|------|
| `string` key（`"tile.stone.albedo"`） | `EMaterialType` enum index / `FName` | 型別安全，O(1) 查表 |
| `pack.json` 對照表 | `UDataAsset`（Editor 可視化編輯） | 有型別檢查，不能填錯型別 |
| `GD.Load<T>(path)` | `TSoftObjectPtr<T>` + `FStreamableManager` | 非同步，不強制同步阻塞 |
| `res://` vs `user://` 差異 | 不存在（UE5 統一 `/Game/` 路徑） | 問題消失 |
| AssetRegistry C# 靜態類別 | `UAssetManager`（內建）+ 輕薄自訂 DataAsset | 不需自己實作底層 |
| `user://packs/` 外部包 | UE5 pak 檔掛載（`FPakPlatformFile`） | 更強，支援完整資源壓縮 |

---

## 三、核心架構：DataAsset 登記表

每種素材類型有一個對應的 `UDataAsset` 子類別，在 Editor 中建立資產並填寫對應關係。
GameInstance 啟動時載入這些 DataAsset，之後所有系統透過它查詢素材。

```
Content/
  Data/
    DA_TileMaterialRegistry.uasset   ← UTileMaterialRegistry 的實例
    DA_MobMeshRegistry.uasset        ← UMobMeshRegistry 的實例
    DA_EffectRegistry.uasset         ← UEffectRegistry 的實例
```

---

## 四、UTileMaterialRegistry（M-6 最優先）

Tile 材質的查詢索引直接用 `EMaterialType`（uint8），不需要字串 key。

### 4-1 標頭檔

```cpp
// Plugins/VoxelWorld/Source/VoxelWorld/Public/TileMaterialRegistry.h
#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MaterialType.h"          // EMaterialType
#include "TileMaterialRegistry.generated.h"

// 單一 Tile 種類的素材資料
USTRUCT(BlueprintType)
struct FTileMaterialEntry
{
    GENERATED_BODY()

    // Albedo / Surface 主材質（Greedy Mesh 用的 UMaterialInterface）
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TSoftObjectPtr<UMaterialInterface> SurfaceMaterial;

    // 可選：自發光材質（岩漿、發光礦石等）
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TSoftObjectPtr<UMaterialInterface> EmissiveMaterial;

    bool IsValid() const { return !SurfaceMaterial.IsNull(); }
};

// Tile 材質登記表 DataAsset
UCLASS(BlueprintType)
class VOXELWORLD_API UTileMaterialRegistry : public UDataAsset
{
    GENERATED_BODY()

public:
    // 陣列 index = EMaterialType 的 uint8 值（直接 O(1) 查表）
    // 長度必須 = (int32)EMaterialType::Count
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TArray<FTileMaterialEntry> Entries;

    // 取得材質（EMaterialType::Air 回傳 nullptr，正常）
    UMaterialInterface* GetSurface(EMaterialType Type) const;
    UMaterialInterface* GetEmissive(EMaterialType Type) const;

    // 驗證所有非 Air 的 Entry 都有填寫（Editor Preflight 用）
    bool Validate(TArray<FString>& OutErrors) const;
};
```

### 4-2 實作

```cpp
// TileMaterialRegistry.cpp
UMaterialInterface* UTileMaterialRegistry::GetSurface(EMaterialType Type) const
{
    int32 Idx = (int32)Type;
    if (!Entries.IsValidIndex(Idx)) return nullptr;
    return Entries[Idx].SurfaceMaterial.Get();  // 已同步載入時直接回傳；未載入回 nullptr
}

bool UTileMaterialRegistry::Validate(TArray<FString>& OutErrors) const
{
    bool bOk = true;
    for (int32 i = 1; i < (int32)EMaterialType::Count; ++i) // 跳過 Air(0)
    {
        if (!Entries.IsValidIndex(i) || !Entries[i].IsValid())
        {
            OutErrors.Add(FString::Printf(TEXT("EMaterialType %d 缺少 SurfaceMaterial"), i));
            bOk = false;
        }
    }
    return bOk;
}
```

---

## 五、其他登記表（M-6 之後）

### 5-1 UMobMeshRegistry

生物模型以 `FName` 為 key（mob ID 可由設計者自定，不需要 enum 限制數量）。

```cpp
USTRUCT(BlueprintType)
struct FMobMeshEntry : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) TSoftObjectPtr<USkeletalMesh>       Mesh;
    UPROPERTY(EditAnywhere) TSoftObjectPtr<UMaterialInterface>  Material;
    UPROPERTY(EditAnywhere) TSoftObjectPtr<UAnimBlueprint>      AnimBP;
};

// 使用 UDataTable（Editor 可 CSV 匯入 / 匯出）
// RowName = mob id（e.g. "melee"、"heavy_armored"）
```

### 5-2 UEffectRegistry（2026-12-31 已建，未編譯）

特效以 `FName` Id 為 key（71 個，清單與說明見 `docs/設定-特效素材表.md`）。實作：`Source/SkillCreatorRuntime/Public/UEffectRegistry.h`（`UDataAsset` 內一張 `TMap<FName, FEffectEntry>`，不依賴 Niagara 模組，資產用 `TSoftObjectPtr<UObject>`）。
- **Id 常數**：`Source/SkillCreatorCore/Public/EffectIds.h`，由 `scripts/build_vfx_table.py` 與素材表同源產生（`EffectId::SlashLight` 等），程式不寫字串。
- **欄位**：Kind（Niagara／網格材質／貼花／後製）、Asset、Material、Sound、DefaultScale／DefaultDuration、DefaultTint＋bUseCallerTint、bAttachToOwner、Source（對應素材記錄表來源類型）、SourceNote、Batch。
- **查不到不報錯**：沒有這個 Id 或這列沒素材＝呼叫端略過不播，素材晚到不卡程式。
- **資產**：`/Game/Data/DA_EffectRegistry`，`scripts/make_effect_registry.py` 依素材表補齊 71 列空列，可重複執行、不覆蓋已填；把素材命名 `/Game/Effects/FX_<Id>` 再跑一次即自動填入（來源標「待確認」）。`/Game/Effects` 已列入 AlwaysCook。
- **診斷**：console 指令 `Effect.DumpRegistry`（原名 `Effect.Dump`，2027-01-02 因與 UEffectPlayer 同名改；log 前綴 `[EffectRegistry]`）列出每列形態、批次、素材有無。
- **完整計畫**：`docs/plan-特效系統.md`（V0～V5，第一批佔位素材規格給電腦端）。
- **尚未做**：播放元件（要 `Niagara` 模組相依與 Build.cs 修改）、各系統呼叫端接線。

舊草稿（僅供對照）：

```cpp
USTRUCT(BlueprintType)
struct FEffectEntry : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) TSoftObjectPtr<UNiagaraSystem> NiagaraSystem;
    UPROPERTY(EditAnywhere) TSoftObjectPtr<USoundBase>     HitSound;
};
```

### 5-3 體素化管線（純 C++ 路徑，不需 Editor DataAsset）

完整設計見 [`plan-voxelization.md`](plan-voxelization.md) §六、§七。

**調色盤**：已改為靜態 C++ 函式（`VoxParser.cpp::DefaultPaletteResolve`），
MagicaVoxel palette index 直接等於 `EMaterialType` 底層值（0=Air，1=Stone，2=Dirt…）。
不再需要 `DA_VoxelMaterialPalette.uasset`。

**資產登記**：`ADestructibleMeshActor.VoxFilePath`（相對 `Content/` 的路徑）在 runtime
用 `FFileHelper::LoadFileToArray` + `VoxParser::Parse` 直接讀取 `.vox` 二進位檔。
不再需要 `DA_VoxelAssetRegistry.uasset` DataTable。

```
流程：.vox 檔案放 Content/VoxelAssets/
       ↓ runtime 讀檔 (FFileHelper)
       ↓ VoxParser::Parse → TArray<FVoxelCell>
       ↓ FVoxelInjector::Inject(Cells, Transform, World, ...)
       ↓ AVoxelWorldActor::TriggerVoxelDestruction
       ↓ UDroppedItemManager::SpawnDebris
```

打包時需在 `DefaultGame.ini [Staging]` 加：
```ini
+AdditionalNonUSFDirectories=Content/VoxelAssets
```

`UVoxelAsset` DataAsset 類別保留供 Editor 預建快取路徑使用（`VoxelAssetDirect` 欄位），
但正常流程不需要手動建立任何 `.uasset`。

---

### 5-4 USkEdAssetRegistry（技能面板，2026-12-26）

技能面板外掛（`Plugins/SkillEditorUI`）不能依賴遊戲模組，所以不繼承 `UTileMaterialRegistry` 的基底，自己有一張輕量登記表，做法與本計畫一致：

- `UCLASS USkEdAssetRegistry : UDataAsset`（`Public/SkEdAssetRegistry.h`）：`Icons`（圖示 key → `TSoftObjectPtr<UTexture2D>`）、`UiBases`（`UIB_*` 底圖名 → 貼圖）。
- 資產：`/Game/SkEdAssets/DA_SkEdAssetRegistry`，由 `scripts/make_skedit_registry.py` 建立並填滿（讀 `SkEdIconManifest.inc` 與 `/Game/SkEdUiBases`），可重複執行，不需手動填表。
- C++ 查詢順序：登記表，查不到才退回舊慣例路徑（`/Game/SkEdIcons`、`/Game/SkEdUiBases`），所以表還沒建好時面板不會壞。
- `/Game/SkEdAssets` 已列入 `Config/DefaultGame.ini` 的 AlwaysCook。
- 狀態：程式已寫，**尚未編譯、尚未驗證**。

---

## 六、非同步載入策略

所有 DataAsset 內的素材宣告為 `TSoftObjectPtr`（軟參照），啟動時統一非同步預載。
遊戲執行期不阻塞主執行緒。

```cpp
// SkillCreatorGameInstance.cpp（M-7 存讀檔模組實作時加入）
void USkillCreatorGameInstance::PreloadCoreAssets()
{
    // 取得已在 Editor 設定好的 DataAsset 路徑（GameInstance 的 UPROPERTY）
    TArray<FSoftObjectPath> ToLoad;
    for (const FTileMaterialEntry& Entry : TileMaterialRegistry->Entries)
    {
        if (!Entry.SurfaceMaterial.IsNull())
            ToLoad.Add(Entry.SurfaceMaterial.ToSoftObjectPath());
    }

    // 非同步載入；回調時標記 bTileMaterialsReady = true
    StreamableHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
        ToLoad,
        FStreamableDelegate::CreateUObject(this, &USkillCreatorGameInstance::OnTileMaterialsLoaded)
    );
}
```

---

## 七、外部素材包（Mod 材質包）

### Phase A：Editor 內建（M-6 初版）

只有預設包，所有素材在 Content Browser 管理。  
`DA_TileMaterialRegistry` 即是「預設包」。

### Phase B：多 DataAsset 層疊（AR-C 等效）

允許外部素材包提供第二個 DataAsset，在 `UTileMaterialRegistry` 中以 priority 疊加：

```cpp
UPROPERTY(EditAnywhere)
TArray<TSoftObjectPtr<UTileMaterialRegistry>> OverridePacks;  // 由高到低優先序
```

查詢時從高 priority 往下找第一個非空的 entry，找不到 fallback 到預設包。

### Phase B2：散檔資源包（像 Minecraft，丟 PNG 進資料夾；2026-12-26 新增）

玩家不需要 UE：在 `{SaveDir}/ResourcePacks/<包名>/` 放 PNG、JSON、OGG，檔名對應登記表的 key。登記表的查詢順序改為：

1. 啟用中的資源包資料夾（依優先序由高到低）
2. 預設登記表的 `TSoftObjectPtr` 資產
3. 慣例路徑（舊行為，最後備援）

各素材種類的可行度（依對引擎的認識，**實作前須查 5.9 原始碼確認**）：

- 圖示、UI 底圖、一般貼圖：容易（執行時讀 PNG 轉貼圖）。**第一個落地點是面板的圖示與 `UIB_*` 底圖。**
- 音效、BGM：中等（執行時音訊匯入，格式限制先訂）。
- 3D 模型、動畫：困難（引擎無內建執行時 FBX 載入，要第三方 glTF 類外掛，骨骼動畫更麻煩），先不做，要換這類素材走 Phase C 的 pak。
- 地形方塊貼圖：目前不行。地形材質是純色（頂點色帶材質 ID），要換方塊貼圖需先改成貼圖陣列或圖集，是渲染架構改動，另案處理。

資源包只放資料與貼圖，不含可執行程式碼。

### Phase C：執行期 pak 掛載（長期，AR-D 等效）

玩家將 `.pak` 放入 `{SaveDir}/Mods/` 後，遊戲啟動時：

```cpp
// Pak 掛載（只列概念，M-10 之後才需要）
FCoreDelegates::OnMountPak.Execute(PakPath, 0, nullptr);
// 掛載後，pak 內的 Content/ 會被 UE5 視為 /Game/ 路徑的一部分
// 外部包的 DataAsset 覆蓋預設包的同名 Entry
```

---

## 八、Editor 工作流（建立 DataAsset 步驟）

> M-6 渲染模組開始前做一次，之後只需填入新 Tile 的素材路徑。

1. Content Browser → 右鍵 → `Miscellaneous` → `Data Asset`
2. 選擇 `UTileMaterialRegistry` 作為 Class
3. 命名為 `DA_TileMaterialRegistry`，存入 `Content/Data/`
4. 打開 DataAsset，Entries 陣列長度設為 `EMaterialType::Count` 的數值
5. 每個 index 填入對應的 `UMaterialInterface`（從 Content Browser 拖入）
6. 在 `BP_SkillCreatorGameInstance`（或 C++ GameInstance）的 Details 面板指定此 DataAsset

---

## 九、Preflight 驗證

M-6 Build 前呼叫 `Validate()`，確認所有 Tile 都有素材：

```cpp
// Editor Utility 或 UE5 Automation Test 呼叫
TArray<FString> Errors;
if (!Registry->Validate(Errors))
{
    for (const FString& E : Errors)
        UE_LOG(LogVoxelWorld, Error, TEXT("[AR Preflight] %s"), *E);
}
```

---

## 十、分階段實作

### AR-A — DataAsset 骨架 ✅

- [x] `TileMaterialRegistry.h/cpp` 建立（`UTileMaterialRegistry : UDataAsset`、`FTileMaterialEntry`、`Validate()`）
- [ ] `DA_TileMaterialRegistry.uasset` 在 Editor 建立（⚠️ **使用者手動**：Content Browser → Data Asset → UTileMaterialRegistry，存到 `/Game/Data/`，Entries 設 17 格）
- [ ] 每個 Entry 填入對應材質（⚠️ **使用者手動**：建立材質資產後逐一拖入）
- Build 0 錯誤 ✅

### AR-B — 接入渲染 ✅

- [x] `GreedyMesher.cpp`：`PolyGroupBuilder.Add(Mat)` 取代固定 `0`（PolyGroup = MaterialID）
- [x] `AVoxelWorldActor.h`：新增 `TObjectPtr<UTileMaterialRegistry> TileMaterialRegistry`
- [x] `AVoxelWorldActor.cpp`：constructor 自動從 `/Game/Data/DA_TileMaterialRegistry` 載入 Registry；BeginPlay 迴圈設定 `EMaterialType::Count` 個 material slot，無 Registry 或 slot 為 null 時 fallback 到 `VoxelMaterial`（現有行為完全保留）
- 行為與 hardcode 路徑版一致，只是來源改為 DataAsset

### AR-C — 多包層疊（M-8 之後）

- `OverridePacks` 陣列支援，查詢邏輯加 priority fallback
- 開發用：建一份 `DA_TileMaterialRegistry_Test` 只覆蓋石頭材質，驗證 fallback 正確

### AR-D — Pak 掛載（M-10 之後）

- 執行期 `FPakPlatformFile` 掛載外部 `.pak`
- 掛載後自動偵測 `{MountPoint}/Data/DA_TileMaterialRegistry_Override.uasset`
- 完成「類 Minecraft 材質包」功能

### AR-E — 散檔資源包（2026-12-26 新增）

- [ ] 面板登記表編譯並驗證（見 5-4）：`USkEdAssetRegistry`、`make_skedit_registry.py`、圖示與底圖先查表（2026-12-26 進度：面板編譯 0 錯誤 0 警告、登記表建成〔圖示 234、底圖 14〕；尚缺：用截圖確認畫面真的由登記表帶出）
- [ ] 登記表查詢加「資源包資料夾」一層（Phase B2），先支援面板圖示與底圖的 PNG 覆蓋
- [ ] 物品模型與物品圖示納入登記表（2026-12-26 進度：程式已改成先查 `UGameAssetRegistry` 再退回舊路徑，2026-12-27 補：`DA_GameAssetRegistry` 已由 `make_game_asset_registry.py` 建出並填入物品模型 113、物品圖示 164、狀態圖示 24，與資料夾檔數一致，該資產 2026-12-26 17:35 已建立、2026-12-27 22:20 重跑腳本重填（打包 #10 完成於 21:47，當下表內容未確認），尚未實機驗證是查表還是退回舊路徑；登記表由腳本自動掃資料夾產生，C++ 只查表；與 `CLAUDE.md` 擴充速查的慣例路徑做法有出入，改動前須使用者同意）
- [ ] 玩家角色骨架與 4 個動畫（`ASkillCreatorCharacter.cpp` 目前寫死路徑）補一張登記表（2026-12-26 進度：`UGameAssetRegistry` 與查表程式已寫、主專案編譯通過；2026-12-27 補：`DA_GameAssetRegistry` 已建出，玩家骨架與 4 個動畫已填入（`ASkillCreatorCharacter.cpp:210` 查表）；尚缺：未打包、未實機驗證是查表還是退回舊路徑）
- [ ] 音效散檔、pak 掛載（AR-D）、地形方塊貼圖陣列：之後再決定

---

## 十一、本次暫緩

| 項目 | 說明 |
|------|------|
| UMobMeshRegistry | 生物模型路線未定，等 M-4 角色系統後設計 |
| UEffectRegistry | Niagara 特效 M-6 之後才規劃 |
| Pak 掛載（AR-D） | 需 M-10 之後的穩定基礎 |
| UI 圖示 DataTable | M-8 HUD 模組一起處理 |
| 玩家角色（骨架、動畫） | 尚未納入登記表，`ASkillCreatorCharacter.cpp` 直接寫死路徑（列在 AR-E） |
| 物品模型、物品圖示 | 目前走慣例路徑（`/Game/Items/SM_*`、`/Game/Icons/ICO_*`），尚未納入登記表（列在 AR-E，改動前須使用者同意） |
| 地形方塊貼圖 | 目前純色材質，換貼圖需改渲染（貼圖陣列／圖集），另案處理 |
