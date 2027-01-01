// 面板自繪用的小工具（Slate 的 OnPaint 用）。
// ⚠️ 尚未編譯。
//
// 重要：FSlateRoundedBoxBrush 的填色放在筆刷自己的 TintColor，FSlateDrawElement::MakeBox 的 InTint 參數不會自動乘上它；
// 若傳 FLinearColor::White，填色就是白色（電腦端 2026-12-24 截圖證實：節點、接孔、垃圾桶全白）。
// 所以這裡一律用「白色填色的圓角筆刷」＋ 自己傳顏色當 tint，邊框也用疊圓角矩形做，不依賴筆刷的 Outline。
#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"

namespace SkEdUI
{
	// 0xRRGGBB（sRGB）→ 線性色
	inline FLinearColor Rgb(uint32 Value, float Alpha = 1.f)
	{
		return FLinearColor::FromSRGBColor(FColor((Value >> 16) & 0xFF, (Value >> 8) & 0xFF, Value & 0xFF, 255)).CopyWithNewOpacity(Alpha);
	}

	// 白色填色、無邊框的圓角筆刷；依半徑快取（半徑取 0.5 的倍數）
	inline const FSlateBrush* RoundBrush(float Radius)
	{
		static TMap<int32, TUniquePtr<FSlateRoundedBoxBrush>> Cache;
		const int32 Key = FMath::Max(0, FMath::RoundToInt(Radius * 2.f));
		TUniquePtr<FSlateRoundedBoxBrush>* Found = Cache.Find(Key);
		if (!Found)
		{
			Found = &Cache.Add(Key, MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, static_cast<float>(Key) * 0.5f));
		}
		return Found->Get();
	}

	// 一次繪製的上下文：幾何、輸出清單、目前圖層。Next() 讓之後畫的東西疊在上面。
	// [TextFit] 自繪文字超出所在元件範圍：每種（文字＋元件大小）只記一次
	inline void TextFitReport(const FString& Text, const FVector2D& Pos, const FVector2D& Size, const FVector2D& Local)
	{
		static TSet<FString> Seen;
		const FString Key = FString::Printf(TEXT("%s|%.0f|%.0f"), *Text, Local.X, Local.Y);
		if (Seen.Contains(Key) || Seen.Num() > 400) { return; }
		Seen.Add(Key);
		UE_LOG(LogTemp, Warning, TEXT("[TextFit] 自繪文字超出元件：「%s」文字 %.0fx%.0f 位置(%.0f,%.0f) 元件 %.0fx%.0f 超出 左%.0f 右%.0f 上%.0f 下%.0f"),
			*Text.Left(24), Size.X, Size.Y, Pos.X, Pos.Y, Local.X, Local.Y, FMath::Max(0.0, -Pos.X), FMath::Max(0.0, Pos.X + Size.X - Local.X), FMath::Max(0.0, -Pos.Y), FMath::Max(0.0, Pos.Y + Size.Y - Local.Y));
	}

	struct FPainter
	{
		const FGeometry& Geo;
		FSlateWindowElementList& List;
		int32 Layer;
		ESlateDrawEffect Effect;

		FPainter(const FGeometry& InGeo, FSlateWindowElementList& InList, int32 InLayer, ESlateDrawEffect InEffect = ESlateDrawEffect::None)
			: Geo(InGeo), List(InList), Layer(InLayer), Effect(InEffect) {}

		int32 Next() { return ++Layer; }

		void Round(FVector2D Pos, FVector2D Size, float Radius, const FLinearColor& Color) const
		{
			if (Size.X < 0.5 || Size.Y < 0.5 || Color.A <= 0.001f)
			{
				return;
			}
			FSlateDrawElement::MakeBox(List, Layer, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)),
				RoundBrush(FMath::Min(Radius, static_cast<float>(FMath::Min(Size.X, Size.Y)) * 0.5f)), Effect, Color);
		}
		void Rect(FVector2D Pos, FVector2D Size, const FLinearColor& Color) const
		{
			Round(Pos, Size, 0.f, Color);
		}
		void Disc(FVector2D Center, float Radius, const FLinearColor& Color) const
		{
			Round(Center - FVector2D(Radius, Radius), FVector2D(Radius * 2.f, Radius * 2.f), Radius, Color);
		}
		// 外框＋內填：用兩層圓角矩形疊出邊框（Border 是邊框粗細）
		void Frame(FVector2D Pos, FVector2D Size, float Radius, const FLinearColor& Fill, const FLinearColor& BorderColor, float Border) const
		{
			Round(Pos, Size, Radius, BorderColor);
			Round(Pos + FVector2D(Border, Border), Size - FVector2D(Border * 2.f, Border * 2.f), FMath::Max(0.f, Radius - Border), Fill);
		}
		// 只畫邊框、中間透空（Frame 在內填色透明時不會挖空，會變成整塊實色）
		void Outline(FVector2D Pos, FVector2D Size, float Radius, const FLinearColor& Color, float Thickness) const
		{
			if (Size.X < 1.0 || Size.Y < 1.0 || Color.A <= 0.001f)
			{
				return;
			}
			const float R = FMath::Min(Radius, static_cast<float>(FMath::Min(Size.X, Size.Y)) * 0.5f);
			const int32 Seg = 8;
			TArray<FVector2f> Pts;
			const FVector2f A(static_cast<float>(Pos.X), static_cast<float>(Pos.Y));
			const FVector2f S(static_cast<float>(Size.X), static_cast<float>(Size.Y));
			const FVector2f Centers[4] = { A + FVector2f(S.X - R, R), A + FVector2f(S.X - R, S.Y - R), A + FVector2f(R, S.Y - R), A + FVector2f(R, R) };
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				for (int32 I = 0; I <= Seg; ++I)
				{
					const float Ang = (-90.f + 90.f * Corner + 90.f * I / Seg) * (PI / 180.f);
					Pts.Add(Centers[Corner] + FVector2f(FMath::Cos(Ang), FMath::Sin(Ang)) * R);
				}
			}
			const FVector2f First = Pts[0];   // 先複製：Add 自己的元素在陣列需擴充時會觸發斷言（崩潰原因）
			Pts.Add(First);
			Lines(Pts, Color, Thickness);
		}
		// 六角形（尖頂；符文徽記用，2026-01-01）：頂點由上方開始順時針。Slate 沒有現成的填滿多邊形，所以實心用同心描邊近似
		static void HexPoints(FVector2D Center, float Radius, TArray<FVector2f>& Out)
		{
			Out.Reset();
			for (int32 I = 0; I <= 6; ++I)
			{
				const float Ang = (-90.f + 60.f * static_cast<float>(I % 6)) * (PI / 180.f);
				Out.Add(FVector2f(static_cast<float>(Center.X) + FMath::Cos(Ang) * Radius, static_cast<float>(Center.Y) + FMath::Sin(Ang) * Radius));
			}
		}
		void HexOutline(FVector2D Center, float Radius, const FLinearColor& Color, float Thickness) const
		{
			TArray<FVector2f> Pts;
			HexPoints(Center, Radius, Pts);
			Lines(Pts, Color, Thickness);
		}
		void HexFill(FVector2D Center, float Radius, const FLinearColor& Color) const
		{
			if (Radius < 0.5f || Color.A <= 0.001f)
			{
				return;
			}
			TArray<FVector2f> Pts;
			for (float R = Radius; R > 0.4f; R -= 1.2f)
			{
				HexPoints(Center, R, Pts);
				Lines(Pts, Color, 1.8f, false);   // 線寬 1.8、每層縮 1.2：相鄰兩圈重疊，中間沒有縫
			}
		}
		void Image(FVector2D Pos, FVector2D Size, const FSlateBrush* Brush, const FLinearColor& Color) const
		{
			if (!Brush || Color.A <= 0.001f)
			{
				return;
			}
			FSlateDrawElement::MakeBox(List, Layer, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Brush, Effect, Color);
		}
		// 以中心點旋轉繪製（連線雷射材質：長度×寬度的矩形沿線段擺放）。AngleRad 為順時針弧度（螢幕座標，Y 向下）
		void RotatedImage(FVector2D Center, FVector2D Size, float AngleRad, const FSlateBrush* Brush, const FLinearColor& Color) const
		{
			if (!Brush || Color.A <= 0.001f)
			{
				return;
			}
			FSlateDrawElement::MakeRotatedBox(List, Layer, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Center - Size * 0.5)), Brush, Effect, AngleRad, TOptional<FVector2D>(), FSlateDrawElement::RelativeToElement, Color);
		}
		// 九宮格底圖（2x 截圖）：以 0.5 倍縮放繪製，邊界與圓角才是 CSS 原尺寸。Size 為最終畫在畫面上的大小。
		void ImageHalf(FVector2D Pos, FVector2D Size, const FSlateBrush* Brush, const FLinearColor& Color) const
		{
			if (!Brush || Color.A <= 0.001f)
			{
				return;
			}
			FSlateDrawElement::MakeBox(List, Layer, Geo.ToPaintGeometry(Size * 2.0, FSlateLayoutTransform(0.5f, Pos)), Brush, Effect, Color);
		}
		// 九宮格以任意倍率繪製（Scale＝貼圖像素換成畫面單位的倍率）。Size 為最終畫在畫面上的大小。
		void ImageScaled(FVector2D Pos, FVector2D Size, float Scale, const FSlateBrush* Brush, const FLinearColor& Color) const
		{
			if (!Brush || Color.A <= 0.001f || Scale <= 0.f)
			{
				return;
			}
			FSlateDrawElement::MakeBox(List, Layer, Geo.ToPaintGeometry(Size / Scale, FSlateLayoutTransform(Scale, Pos)), Brush, Effect, Color);
		}
		FVector2D MeasureText(const FString& Text, const FSlateFontInfo& Font) const
		{
			return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
		}
		void Text(FVector2D Pos, const FString& Text, const FSlateFontInfo& Font, const FLinearColor& Color) const
		{
			if (Text.IsEmpty() || Color.A <= 0.001f)
			{
				return;
			}
			const FVector2D Size = MeasureText(Text, Font);
			{
				const FVector2D L = Geo.GetLocalSize();
				const bool bFullyOut = Pos.X + Size.X < 0.0 || Pos.Y + Size.Y < 0.0 || Pos.X > L.X || Pos.Y > L.Y;
				if (!bFullyOut && (Pos.X < -1.0 || Pos.Y < -1.0 || Pos.X + Size.X > L.X + 1.0 || Pos.Y + Size.Y > L.Y + 1.0)) { TextFitReport(Text, Pos, Size, L); }
			}
			FSlateDrawElement::MakeText(List, Layer, Geo.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Text, Font, Effect, Color);
		}
		void TextCentered(FVector2D Center, const FString& Text, const FSlateFontInfo& Font, const FLinearColor& Color) const
		{
			const FVector2D Size = MeasureText(Text, Font);
			this->Text(Center - Size * 0.5, Text, Font, Color);
		}
		void Lines(const TArray<FVector2f>& Points, const FLinearColor& Color, float Thickness, bool bAntiAlias = true) const
		{
			if (Points.Num() < 2 || Color.A <= 0.001f)
			{
				return;
			}
			FSlateDrawElement::MakeLines(List, Layer, Geo.ToPaintGeometry(), Points, Effect, Color, bAntiAlias, Thickness);
		}
	};

	inline FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", FMath::Max(6, Size));
	}
}
