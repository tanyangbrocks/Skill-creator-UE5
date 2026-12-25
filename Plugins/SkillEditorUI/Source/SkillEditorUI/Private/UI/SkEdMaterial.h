// 執行期可調的 UI 材質筆刷（光暈、光環、內凹陰影；材質由 scripts/make_ui_materials.py 產生）。
// 材質資產不存在時 Init 回傳 false，呼叫端改畫原本的疊層近似。
// 每個控制項各自持有一份（參數像素大小、顏色各不相同，不能共用同一個 MID）。
#pragma once

#include "CoreMinimal.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Styling/SlateBrush.h"
#include "UObject/GCObject.h"

namespace SkEdUI
{
	class FSkEdMatBrush : public FGCObject
	{
	public:
		// 回傳是否可用（第一次呼叫時才載入；載入失敗之後不再重試）
		bool Init(const TCHAR* AssetPath)
		{
			if (!bTried)
			{
				bTried = true;
				if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, AssetPath))
				{
					Mid = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
					Brush.SetResourceObject(Mid.Get());
					Brush.DrawAs = ESlateBrushDrawType::Image;
					Brush.ImageSize = FVector2f(64.f, 64.f);
				}
			}
			return Mid != nullptr;
		}
		bool Ok() const { return Mid != nullptr; }
		const FSlateBrush* Get() const { return &Brush; }
		void Scalar(const TCHAR* Name, float V) const { if (Mid) Mid->SetScalarParameterValue(Name, V); }
		void Color(const TCHAR* Name, const FLinearColor& C) const { if (Mid) Mid->SetVectorParameterValue(Name, C); }

		virtual void AddReferencedObjects(FReferenceCollector& Collector) override { if (Mid) Collector.AddReferencedObject(Mid); }
		virtual FString GetReferencerName() const override { return TEXT("FSkEdMatBrush"); }

	private:
		bool bTried = false;
		TObjectPtr<UMaterialInstanceDynamic> Mid = nullptr;
		FSlateBrush Brush;
	};
}
