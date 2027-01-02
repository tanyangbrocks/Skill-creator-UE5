#include "UI/SkEdUiBase.h"
#include "UI/SkEdMaterial.h"
#include "UI/SSkEdCanvas.h"
#include "HAL/IConsoleManager.h"

#include <algorithm>
#include <cmath>

#include "InputCoreTypes.h"
#include "Widgets/Layout/Anchors.h"
#include "Math/TransformCalculus2D.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "Model/SkEdAnim.h"
#include "Model/SkEdOps.h"
#include "Model/SkEdStyle.h"
#include "UI/SSkEdNode.h"
#include "UI/SSkEdFloat.h"
#include "UI/SkEdDocument.h"
#include "UI/SkEdDragDrop.h"
#include "UI/SkEdIcons.h"
#include "UI/SkEdPaint.h"
#include "DiagLog.h"

// 診斷計數（[PanelAnimDiag]）：必須在第一次使用（AnimTick）之前宣告；SSkEdNode.cpp 以 extern 引用 NodePaints
namespace SkEdAnimDiag { int32 NodePaints = 0; int32 CanvasPaints = 0; int32 Ticks = 0; double Last = 0.0; }

using namespace SkEdUI;

namespace
{
	FVector2D ToD(SkEd::Vec2 V) { return FVector2D(V.X, V.Y); }
	FVector2f ToF(SkEd::Vec2 V) { return FVector2f(V.X, V.Y); }
	FString CanvasText(const std::string& S) { return SkEd::ToFString(S); }

	constexpr float TrashSizePx = 64.f;

	// 懸空刻印的世界尺寸（原型 .float：虛線圓角容器，內含與節點裡相同的徽記列）
	FVector2D FloatSize(const SkEd::Floating& F, const SkEd::ISkEdCatalog& Cat)
	{
		if (F.Type == 'a')
		{
			const SkEd::CatalogAction* Def = Cat.FindAction(F.Action.Id);
			const FString Name = SkEd::ToFString(Def ? Def->Name : F.Action.Id);
			const float TextW = static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, FCoreStyle::GetDefaultFontStyle("Regular", 12)).X);
			const bool bOpt = Def && !Def->Options.empty();
			SC_EXIT(SkEdExit, "檔案", "F_Type");
			return FVector2D(16.f + 34.f + (bOpt ? 30.f : 0.f) + TextW + 10.f, 46.f);
		}
		const SkEd::CatalogMod* Def = Cat.FindMod(F.Modifier.Id);
		const FString Name = SkEd::ToFString(Def ? Def->Name : F.Modifier.Id);
		const float TextW = static_cast<float>(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Name, FCoreStyle::GetDefaultFontStyle("Regular", 12)).X);
		return FVector2D(14.f + 26.f + TextW + 10.f, 36.f);
	}
	constexpr int32 EmberCount = 240;
	constexpr float PortRadius = 15.f;       // 細節接孔：30px 圓
	constexpr float PortGap = 4.f;           // 接孔離節點右緣
	constexpr float MainDotRadius = 10.f;    // 主流程接點：20px 球

	// 沿折線取距離起點 Distance 的點與該段方向
	void PointAlong(const std::vector<SkEd::Vec2>& Points, float Distance, SkEd::Vec2& OutPos, SkEd::Vec2& OutDir)
	{
		for (size_t I = 0; I + 1 < Points.size(); ++I)
		{
			const float Dx = Points[I + 1].X - Points[I].X;
			const float Dy = Points[I + 1].Y - Points[I].Y;
			const float Len = std::sqrt(Dx * Dx + Dy * Dy);
			if (Distance <= Len || I + 2 == Points.size())
			{
				const float T = Len > 0.f ? std::min(1.f, Distance / Len) : 0.f;
				OutPos = { Points[I].X + Dx * T, Points[I].Y + Dy * T };
				OutDir = { Dx, Dy };
				SC_EXIT(SkEdExit, "檔案", "Distance_Len_I_2_Points_size");
				return;
			}
			Distance -= Len;
		}
		OutPos = Points.empty() ? SkEd::Vec2() : Points.back();
		OutDir = { 1.f, 0.f };
	}

	float PolylineLength(const std::vector<SkEd::Vec2>& Points)
	{
		float Total = 0.f;
		for (size_t I = 0; I + 1 < Points.size(); ++I)
		{
			Total += std::hypot(Points[I + 1].X - Points[I].X, Points[I + 1].Y - Points[I].Y);
		}
		return Total;
	}

	// 簡單的雜湊亂數（連線抖動用：每 80ms 換一組種子）
	struct FRng
	{
		uint32 S;
		explicit FRng(uint32 Seed) : S(Seed * 2654435761u + 0x9E3779B9u) {}
		float Next()
		{
			S ^= S << 13; S ^= S >> 17; S ^= S << 5;
			return static_cast<float>(S & 0xFFFFFF) / static_cast<float>(0x1000000);
		}
	};

	// 原型 jagged()：沿折線每隔 7～20px 往法線方向亂數偏移（兩端不動，中間偏移最大）
	std::vector<SkEd::Vec2> Jagged(const std::vector<SkEd::Vec2>& Pts, float Amp, FRng& Rng)
	{
		const float L = PolylineLength(Pts);
		std::vector<SkEd::Vec2> Out;
		Out.push_back(Pts.front());
		float D = 0.f;
		while (D < L - 6.f)
		{
			D += 7.f + Rng.Next() * 13.f;
			if (D >= L - 3.f) { SC_EXIT(SkEdExit, "檔案", "D_L_3_f"); break; }
			SkEd::Vec2 P, Dir;
			PointAlong(Pts, D, P, Dir);
			const float Len = std::max(0.0001f, std::hypot(Dir.X, Dir.Y));
			const float Nx = -Dir.Y / Len, Ny = Dir.X / Len;
			const float Tp = std::pow(std::sin(3.14159265f * D / L), 0.5f);
			const float O = (Rng.Next() * 2.f - 1.f) * Amp * Tp;
			Out.push_back({ P.X + Nx * O, P.Y + Ny * O });
		}
		Out.push_back(Pts.back());
		return Out;
	}

	TArray<FVector2f> ToArray(const std::vector<SkEd::Vec2>& Pts)
	{
		TArray<FVector2f> A;
		for (const SkEd::Vec2& P : Pts) A.Add(ToF(P));
		return A;
	}
}

SkEd::Vec2 SSkEdCanvas::V(SkEd::Vec2 World) const
{
	const SkEd::Vec2 P = SkEd::WorldToView(Camera, World);
	return { P.X + QuakeX, P.Y + QuakeY };
}

void SSkEdCanvas::Construct(const FArguments& InArgs)
{
	ForceVolatile(true);   // 背景光粒、雲霧、節點光效都是連續動畫，每幀都要重繪
	Doc = InArgs._Document;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SAssignNew(Transformer, SBox)
				.RenderTransformPivot(FVector2D(0.0, 0.0))
				.RenderTransform_Lambda([this]() -> TOptional<FSlateRenderTransform>
				{
					return FSlateRenderTransform(Concatenate(FScale2D(Camera.Zoom), FVector2D(Camera.PanX + QuakeX, Camera.PanY + QuakeY)));
				})
				[
					SAssignNew(NodeLayer, SConstraintCanvas)
				]
		]
		// 左下：重置視角與縮放比例（原型 #reset、#zoomLbl）
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
		.Padding(TAttribute<FMargin>::CreateLambda([this]() { return FMargin(10.f + (LeftInsetFn ? LeftInsetFn() : 0.f), 0.f, 0.f, 10.f); }))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton).OnClicked_Lambda([this]() { ResetView(); return FReply::Handled(); })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
						[
							// 第五輪原圖分離圖示 A_R5_ui_reset_view（載不到就維持原本的文字符號）
							SkEdUI::R5Part(TEXT("A_R5_ui_reset_view")) ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(22.f).HeightOverride(22.f)[SNew(SImage).Image(SkEdUI::R5Part(TEXT("A_R5_ui_reset_view")))])
								: SNullWidget::NullWidget
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(FText::FromString(SkEdUI::R5Part(TEXT("A_R5_ui_reset_view")) ? TEXT("重置視角") : TEXT("⌖ 重置視角"))).Font(Font(12))
						]
					]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock).Font(Font(12)).ColorAndOpacity(FSlateColor(FLinearColor::White))
					.Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Camera.Zoom * 100.f))); })
			]
		]
	];
	if (Doc.IsValid())
	{
		Doc->OnChanged.AddSP(this, &SSkEdCanvas::MeasureNodesOnChange);
	}
	LastTickTime = FSkEdDocument::Now();
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSkEdCanvas::AnimTick));
}

void SSkEdCanvas::MeasureNodesOnChange()
{
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SSkEdCanvas::ResetView()
{
	Camera = SkEd::ResetCamera();
	bPendingFit = true;
	Invalidate(EInvalidateWidgetReason::Paint);
}

// 把所有節點置中到「畫布扣掉左右面板與頂列」的可見區；放不下就縮小（不放大、最小 0.5）
void SSkEdCanvas::FitViewIfPending() const
{
	if (!bPendingFit || !Doc.IsValid() || LastSize.X < 200.0 || LastSize.Y < 200.0 || Doc->Graph.Nodes.empty())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::FitViewIfPending", "bPendingFit_Doc_IsValid_LastSize_X_200_0_LastSize_Y_200_");
		return;
	}
	bPendingFit = false;
	float MinX = 1e9f, MinY = 1e9f, MaxX = -1e9f, MaxY = -1e9f;
	for (const SkEd::Node& N : Doc->Graph.Nodes)
	{
		const float Nw = N.W > 0.f ? N.W : 240.f;
		const float Nh = N.H > 0.f ? N.H : 120.f;
		MinX = FMath::Min(MinX, N.X);
		MinY = FMath::Min(MinY, N.Y);
		MaxX = FMath::Max(MaxX, N.X + Nw);
		MaxY = FMath::Max(MaxY, N.Y + Nh);
	}
	const float Left = 24.f + (LeftInsetFn ? LeftInsetFn() : 0.f);
	const float Right = static_cast<float>(LastSize.X) - RightInset - 12.f;
	const float Top = 90.f;
	const float Bottom = static_cast<float>(LastSize.Y) - 70.f;
	const float AvailW = FMath::Max(100.f, Right - Left);
	const float AvailH = FMath::Max(100.f, Bottom - Top);
	const float BoundsW = FMath::Max(1.f, MaxX - MinX);
	const float BoundsH = FMath::Max(1.f, MaxY - MinY);
	const float Zoom = FMath::Clamp(FMath::Min(AvailW / BoundsW, AvailH / BoundsH), 0.5f, 1.f);
	Camera.Zoom = Zoom;
	Camera.PanX = Left + (AvailW - BoundsW * Zoom) * 0.5f - MinX * Zoom;
	Camera.PanY = Top + (AvailH - BoundsH * Zoom) * 0.5f - MinY * Zoom;
}

// ── 節點控件 ──────────────────────────────────────────────────────

void SSkEdCanvas::SyncNodeWidgets()
{
	if (!Doc.IsValid() || !NodeLayer.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::SyncNodeWidgets", "Doc_IsValid_NodeLayer_IsValid");
		return;
	}
	std::set<int> Present;
	for (const SkEd::Node& N : Doc->Graph.Nodes)
	{
		Present.insert(N.Id);
	}
	// 刪掉不存在的
	TArray<int32> Gone;
	for (const TPair<int32, TSharedPtr<SSkEdNode>>& Entry : NodeWidgets)
	{
		if (Present.count(Entry.Key) == 0)
		{
			Gone.Add(Entry.Key);
		}
	}
	for (int32 Id : Gone)
	{
		NodeLayer->RemoveSlot(NodeWidgets[Id].ToSharedRef());
		NodeWidgets.Remove(Id);
		SpawnApplied.Remove(Id);
	}
	// 新增
	int32 Z = 0;
	for (const SkEd::Node& N : Doc->Graph.Nodes)
	{
		const int32 Id = N.Id;
		if (!NodeWidgets.Contains(Id))
		{
			TSharedRef<SSkEdNode> W = SNew(SSkEdNode).Document(Doc).NodeId(Id);
			NodeWidgets.Add(Id, W);
			NodeLayer->AddSlot()
				.Offset(TAttribute<FMargin>::CreateLambda([this, Id]()
				{
					const SkEd::Node* Nn = Doc->Graph.FindNode(Id);
					return Nn ? FMargin(Nn->X, Nn->Y, 0.f, 0.f) : FMargin();
				}))
				.Anchors(FAnchors(0.f, 0.f))
				.Alignment(FVector2D(0.f, 0.f))
				.AutoSize(true)
				.ZOrder(Z)
				[W];
		}
		++Z;
	}
	// 內容更新（簽章不同才重建）
	for (TPair<int32, TSharedPtr<SSkEdNode>>& Entry : NodeWidgets)
	{
		Entry.Value->Sync();
	}
	// 懸空刻印控件：多的補上、沒了的移除，其餘依內容重建
	{
		TSet<int32> FloatPresent;
		for (const SkEd::Floating& F : Doc->Graph.Floats) { FloatPresent.Add(F.Id); }
		TArray<int32> FGone;
		for (const TPair<int32, TSharedPtr<SSkEdFloat>>& Entry : FloatWidgets)
		{
			if (!FloatPresent.Contains(Entry.Key)) { FGone.Add(Entry.Key); }
		}
		for (int32 Fid : FGone)
		{
			NodeLayer->RemoveSlot(FloatWidgets[Fid].ToSharedRef());
			FloatWidgets.Remove(Fid);
		}
		for (const SkEd::Floating& F : Doc->Graph.Floats)
		{
			const int32 Fid = F.Id;
			if (TSharedPtr<SSkEdFloat>* Existing = FloatWidgets.Find(Fid))
			{
				(*Existing)->Sync();
				SC_EXIT(SkEdExit, "SSkEdCanvas::SyncNodeWidgets", "TSharedPtr_SSkEdFloat_Existing_FloatWidgets_Find_Fid");
				continue;
			}
			TSharedRef<SSkEdFloat> W = SNew(SSkEdFloat).Document(Doc).FloatId(Fid);
			FloatWidgets.Add(Fid, W);
			NodeLayer->AddSlot()
				.Offset(TAttribute<FMargin>::CreateLambda([this, Fid]()
				{
					const SkEd::Floating* Ff = SkEd::FindFloating(Doc->Graph, Fid);
					return Ff ? FMargin(Ff->X, Ff->Y, 0.f, 0.f) : FMargin();
				}))
				.Anchors(FAnchors(0.f, 0.f))
				.Alignment(FVector2D(0.f, 0.f))
				.AutoSize(true)
				.ZOrder(100000 + Fid)
				[W];
		}
	}
}

void SSkEdCanvas::MeasureNodes()
{
	// 節點大小由 Slate 排版量出來，寫回規則層（連線、接孔、磁吸、命中都用 Node.W/H）
	bool bChanged = false;
	for (SkEd::Node& N : Doc->Graph.Nodes)
	{
		const TSharedPtr<SSkEdNode>* W = NodeWidgets.Find(N.Id);
		if (!W || !W->IsValid())
		{
			SC_EXIT(SkEdExit, "SSkEdCanvas::MeasureNodes", "W_W_IsValid");
			continue;
		}
		const FVector2D S = (*W)->GetDesiredSize();
		if (S.X < 20.0 || S.Y < 20.0)
		{
			SC_EXIT(SkEdExit, "SSkEdCanvas::MeasureNodes", "S_X_20_0_S_Y_20_0");
			continue;   // 還沒排版過
		}
		if (FMath::Abs(N.W - static_cast<float>(S.X)) > 0.5f || FMath::Abs(N.H - static_cast<float>(S.Y)) > 0.5f)
		{
			N.W = static_cast<float>(S.X);
			N.H = static_cast<float>(S.Y);
			bChanged = true;
		}
	}
	if (bChanged && Drag != EDrag::Node)
	{
		Doc->Relayout();
	}
}

void SSkEdCanvas::ApplySpawnPoses(double Now)
{
	for (TPair<int32, TSharedPtr<SSkEdNode>>& Entry : NodeWidgets)
	{
		const SkEd::Node* N = Doc->Graph.FindNode(Entry.Key);
		const double* Started = Doc->SpawnTimes.Find(Entry.Key);
		if (!N || !Started)
		{
			SC_EXIT(SkEdExit, "SSkEdCanvas::ApplySpawnPoses", "N_Started");
			continue;
		}
		const float T = static_cast<float>((Now - *Started) / SkEd::SpawnDuration);
		if (T >= 1.f)
		{
			if (SpawnApplied.Contains(Entry.Key))
			{
				Entry.Value->SetRenderTransform(TOptional<FSlateRenderTransform>());
				Entry.Value->SetRenderOpacity(1.f);
				SpawnApplied.Remove(Entry.Key);
			}
			SC_EXIT(SkEdExit, "SSkEdCanvas::ApplySpawnPoses", "T_1_f");
			continue;
		}
		float Pivot = 0.5f;
		const SkEd::Pose Pose = SkEd::SpawnPose(N->Kind == "Structure" ? N->Structure : N->Kind, std::max(0.f, T), &Pivot);
		Entry.Value->SetRenderTransformPivot(FVector2D(0.5, Pivot));
		Entry.Value->SetRenderTransform(FSlateRenderTransform(Concatenate(Concatenate(FScale2D(Pose.Sx, Pose.Sy), FQuat2D(FMath::DegreesToRadians(Pose.RotDeg))), FVector2D(Pose.Tx, Pose.Ty))));
		Entry.Value->SetRenderOpacity(FMath::Clamp(Pose.Opacity, 0.f, 1.f));
		SpawnApplied.Add(Entry.Key);
	}
}

SSkEdNode* SSkEdCanvas::NodeWidgetAt(const FVector2D& ScreenPos) const
{
	// 後面的節點在上層
	for (int32 I = static_cast<int32>(Doc->Graph.Nodes.size()) - 1; I >= 0; --I)
	{
		const TSharedPtr<SSkEdNode>* W = NodeWidgets.Find(Doc->Graph.Nodes[static_cast<size_t>(I)].Id);
		if (W && W->IsValid() && (*W)->GetCachedGeometry().IsUnderLocation(ScreenPos))
		{
			SC_EXIT(SkEdExit, "SSkEdCanvas::NodeWidgetAt", "W_W_IsValid_W_GetCachedGeometry_IsUnderLocation_ScreenPo");
			return W->Get();
		}
	}
	return nullptr;
}

// ── 特效 ──────────────────────────────────────────────────────────

void SSkEdCanvas::SpawnSparks(int32 NodeId, bool bPower)
{
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	if (!N)
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::SpawnSparks", "N");
		return;
	}
	const auto Chain = Doc->ChainColor.find(NodeId);
	const uint32 Col = Chain != Doc->ChainColor.end() ? Chain->second : 0xFFDC8C;
	const int Count = bPower ? 44 : 26;
	for (int I = 0; I < Count; ++I)
	{
		FParticle P;
		P.Pos = FVector2D(N->X + N->W * (0.1f + FMath::FRand() * 0.8f), N->Y + (FMath::FRand() < 0.5f ? 0.f : N->H * 0.2f));
		const float Ang = -1.5707963f + (FMath::FRand() - 0.5f) * 2.6f;
		const float Spd = 70.f + FMath::FRand() * 190.f;
		P.Vel = FVector2D(FMath::Cos(Ang) * Spd, FMath::Sin(Ang) * Spd);
		P.Gravity = 60.f + FMath::FRand() * 120.f;
		P.Len = 3.f + FMath::FRand() * 9.f;
		P.Size = 1.5f + FMath::FRand() * 1.5f;
		P.Rot = Ang;
		P.Max = 0.65f + FMath::FRand() * 0.85f;
		P.Life = -FMath::FRand() * 0.22f;   // 負值＝延遲
		P.Rgb = Col;
		Particles.Add(P);
	}
}

void SSkEdCanvas::SpawnPebbles()
{
	for (int I = 0; I < 24; ++I)
	{
		FParticle P;
		const float Side = FMath::FRand();
		if (Side < 0.55f) P.Pos = FVector2D(FMath::FRand() * LastSize.X, -6.0);
		else if (Side < 0.78f) P.Pos = FVector2D(FMath::FRand() * 36.0, FMath::FRand() * LastSize.Y * 0.5);
		else P.Pos = FVector2D(LastSize.X - FMath::FRand() * 36.0, FMath::FRand() * LastSize.Y * 0.5);
		P.Vel = FVector2D((FMath::FRand() - 0.5f) * 34.f, 0.0);
		P.Gravity = 600.f + FMath::FRand() * 500.f;
		P.Size = 3.f + FMath::FRand() * 7.f;
		P.Max = 0.7f + FMath::FRand() * 0.8f;
		P.Life = -FMath::FRand() * 0.18f;
		const float B = 0.7f + FMath::FRand() * 0.6f;
		const uint32 C = FMath::Clamp(FMath::RoundToInt(0x8A * B), 0, 255);
		P.Rgb = (C << 16) | (FMath::Clamp(FMath::RoundToInt(0x86 * B), 0, 255) << 8) | FMath::Clamp(FMath::RoundToInt(0x7C * B), 0, 255);
		P.bView = true;
		P.bPebble = true;
		Particles.Add(P);
	}
}

void SSkEdCanvas::ConsumeFx()
{
	for (const FSkEdFx& F : Doc->FxQueue)
	{
		switch (F.Kind)
		{
		case FSkEdFx::EKind::Connect:
			SpawnPebbles();
			SpawnSparks(F.NodeId, false);
			break;
		case FSkEdFx::EKind::Spark:
			SpawnSparks(F.NodeId, F.bPower);
			break;
		case FSkEdFx::EKind::Spin:
			if (const TSharedPtr<SSkEdNode>* W = NodeWidgets.Find(F.NodeId))
			{
				(*W)->StartSpin();
			}
			break;
		}
	}
	Doc->FxQueue.Reset();
}

EActiveTimerReturnType SSkEdCanvas::AnimTick(double, float)
{
	if (!Doc.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::AnimTick", "Doc_IsValid");
		return EActiveTimerReturnType::Continue;
	}
	if ((bTotemDragging || bTotemFailed) && !FSlateApplication::Get().IsDragDropping())
	{
		CancelTotemDrag();   // 拖曳被取消（Esc 等）但沒收到 DragLeave 時收尾
	}
	const double Now = FSkEdDocument::Now();
	{
		// [PanelAnimDiag] 每 2 秒一行：動畫計時器、畫布與節點每秒實際重繪次數（連續動畫應該都接近遊戲幀率）；實際間隔過大也一併列出
		++SkEdAnimDiag::Ticks;
		if (SkEdAnimDiag::Last <= 0.0) { SkEdAnimDiag::Last = Now; }
		if (Now - SkEdAnimDiag::Last >= 2.0)
		{
			const double W = Now - SkEdAnimDiag::Last;
			SC_DIAG(PanelAnimDiag, Info, TEXT("動畫計時器=%.1f/s 畫布重繪=%.1f/s 節點重繪=%.1f/s（%d 個節點） 粒子=%d 距上次=%.2fs 全域失效=%s"),
				SkEdAnimDiag::Ticks / W, SkEdAnimDiag::CanvasPaints / W, SkEdAnimDiag::NodePaints / W, NodeWidgets.Num(), Particles.Num(), W,
				IConsoleManager::Get().FindConsoleVariable(TEXT("Slate.EnableGlobalInvalidation")) ? *IConsoleManager::Get().FindConsoleVariable(TEXT("Slate.EnableGlobalInvalidation"))->GetString() : TEXT("無此變數"));
			SkEdAnimDiag::Ticks = SkEdAnimDiag::CanvasPaints = SkEdAnimDiag::NodePaints = 0; SkEdAnimDiag::Last = Now;
		}
	}
	const float Dt = static_cast<float>(FMath::Min(0.05, Now - LastTickTime));
	LastTickTime = Now;
	Doc->EnsureCaches();
	if (SyncedRevision != Doc->Revision || NodeWidgets.Num() != static_cast<int32>(Doc->Graph.Nodes.size()) || FloatWidgets.Num() != static_cast<int32>(Doc->Graph.Floats.size()))
	{
		SyncedRevision = Doc->Revision;
		SyncNodeWidgets();
	}
	MeasureNodes();
	ApplySpawnPoses(Now);
	for (TPair<int32, TSharedPtr<SSkEdFloat>>& Entry : FloatWidgets)
	{
		Entry.Value->UpdateAnim(Now);
	}
	for (TPair<int32, TSharedPtr<SSkEdNode>>& Entry : NodeWidgets)
	{
		Entry.Value->UpdateEffects(Now);
	}
	SkEd::QuakeOffset(static_cast<float>(Now - Doc->QuakeStart), QuakeX, QuakeY);
	ConsumeFx();
	for (int32 I = Particles.Num() - 1; I >= 0; --I)
	{
		FParticle& P = Particles[I];
		P.Life += Dt;
		if (P.Life < 0.f)
		{
			SC_EXIT(SkEdExit, "SSkEdCanvas::AnimTick", "P_Life_0_f");
			continue;
		}
		if (P.Life > P.Max)
		{
			Particles.RemoveAtSwap(I);
			SC_EXIT(SkEdExit, "SSkEdCanvas::AnimTick", "P_Life_P_Max");
			continue;
		}
		P.Vel.Y += P.Gravity * Dt;
		P.Pos += P.Vel * Dt;
		P.Rot += P.Spin * Dt;
	}
	Invalidate(EInvalidateWidgetReason::Paint);
	return EActiveTimerReturnType::Continue;
}

// ── 幾何 ──────────────────────────────────────────────────────────

FSlateRect SSkEdCanvas::TrashRect() const
{
	const float Left = static_cast<float>(LastSize.X) - TrashSizePx - RightInset;
	const float Top = static_cast<float>(LastSize.Y) - TrashSizePx - 12.f;
	return FSlateRect(Left, Top, Left + TrashSizePx, Top + TrashSizePx);
}

bool SSkEdCanvas::IsOverTrash(SkEd::Vec2 View) const
{
	return TrashRect().ContainsPoint(FVector2D(View.X, View.Y));
}

int32 SSkEdCanvas::HitFloating(SkEd::Vec2 World) const
{
	for (size_t I = Doc->Graph.Floats.size(); I-- > 0;)
	{
		const SkEd::Floating& F = Doc->Graph.Floats[I];
		FVector2D Sz = FloatSize(F, Doc->Catalog);
		if (const TSharedPtr<SSkEdFloat>* Fw = FloatWidgets.Find(F.Id))
		{
			const FVector2D Ds = (*Fw)->GetDesiredSize();
			if (Ds.X > 20.0 && Ds.Y > 20.0) { Sz = Ds; }
		}
		if (World.X >= F.X && World.X <= F.X + Sz.X && World.Y >= F.Y && World.Y <= F.Y + Sz.Y)
		{
			SC_EXIT(SkEdExit, "SSkEdCanvas::HitFloating", "World_X_F_X_World_X_F_X_Sz_X_World_Y_F_Y_World_Y_F_Y_Sz_");
			return F.Id;
		}
	}
	return 0;
}

bool SSkEdCanvas::PlaceNode(const std::string& Kind, const std::string& Structure, SkEd::Vec2 TopLeftWorld)
{
	const SkEd::OpResult Result = SkEd::AddNode(Doc->Graph, Kind, Structure, TopLeftWorld.X, TopLeftWorld.Y);
	if (!Doc->Report(Result))
	{
		Doc->Touch();
		SC_EXIT(SkEdExit, "SSkEdCanvas::PlaceNode", "Doc_Report_Result");
		return false;
	}
	if (SkEd::Node* N = Doc->Graph.FindNode(Result.Id))
	{
		SkEd::DefaultMeasure(*N);
	}
	Doc->SelectedNode = Result.Id;
	Doc->MarkSpawn(Result.Id);
	Doc->Commit();
	return true;
}

bool SSkEdCanvas::AddNodeNearCenter(const std::string& Kind, const std::string& Structure)
{
	const int Cascade = static_cast<int>(Doc->Graph.Nodes.size() % 6);
	const SkEd::Vec2 Anchor = SkEd::ViewToWorld(Camera, { static_cast<float>(LastSize.X * 0.5) - (SkEd::NodeMinWidth + 40.f) * 0.5f * Camera.Zoom, static_cast<float>(LastSize.Y / 3.0) });
	return PlaceNode(Kind, Structure, { Anchor.X + 24.f * static_cast<float>(Cascade), Anchor.Y + 24.f * static_cast<float>(Cascade) });
}

SkEd::Vec2 SSkEdCanvas::CursorInView(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const
{
	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	return { static_cast<float>(Local.X), static_cast<float>(Local.Y) };
}

// ── 繪製 ──────────────────────────────────────────────────────────

void SSkEdCanvas::PaintBackdrop(FPainter& P, float W, float H, float TimeSec) const
{
	// 底：由上到下三色漸層（原型 linear-gradient(#061230,#0b2763 60%,#07194a)）
	{
		TArray<FSlateGradientStop> Stops;
		Stops.Add(FSlateGradientStop(FVector2D(0.0, 0.0), Rgb(0x0A0824)));
		Stops.Add(FSlateGradientStop(FVector2D(0.0, H * 0.6), Rgb(0x160F3C)));
		Stops.Add(FSlateGradientStop(FVector2D(0.0, H), Rgb(0x0C0A2E)));
		FSlateDrawElement::MakeGradient(P.List, P.Layer, P.Geo.ToPaintGeometry(FVector2D(W, H), FSlateLayoutTransform(FVector2D(0.0, 0.0))), Stops, Orient_Horizontal);
	}
	// Style A 整版底圖（A_background_v1，1920×1080）：蓋滿整個畫布（等比放大到能蓋住再置中），取代舊的藍色漸層上緣
	const FSlateBrush* StyleBg = SkEdUI::StylePart(TEXT("A_background_v1"));
	if (StyleBg)
	{
		const float Asp = FMath::Max(0.1f, SkEdUI::BrushAspect(StyleBg));
		const float BW = FMath::Max(W, H * Asp), BH = BW / Asp;
		P.Image(FVector2D((W - BW) * 0.5f, (H - BH) * 0.5f), FVector2D(BW, BH), StyleBg, FLinearColor(1.f, 1.f, 1.f, 0.92f));
		P.Next();
	}
	// 三個大光團（原型 radial-gradient）：用同心橢圓疊出
	auto Blob = [&](float Cx, float Cy, float Rx, float Ry, uint32 Col, float A)
	{
		for (int K = 5; K >= 1; --K)
		{
			const float F = static_cast<float>(K) / 5.f;
			P.Round(FVector2D(Cx - Rx * F, Cy - Ry * F), FVector2D(Rx * F * 2.f, Ry * F * 2.f), std::min(Rx, Ry) * F, Rgb(Col, A));
		}
	};
	Blob(W * 0.5f, H * 0.95f, W * 0.55f, H * 0.55f, 0x7A3FB8, 0.13f);
	Blob(W * 0.15f, H * 0.25f, W * 0.5f, H * 0.5f, 0x4A2A9A, 0.12f);
	Blob(W * 0.85f, H * 0.45f, W * 0.55f, H * 0.55f, 0x8A2F86, 0.10f);
	// 星點（原型 #app::before 的五層重複圖樣）
	struct FStar { float Tw, Th, X, Y, R; uint32 Col; float A; };
	static const FStar Stars[] = {
		{ 300.f, 260.f, 40.f, 60.f, 1.6f, 0xFFFFFF, 0.8f }, { 220.f, 240.f, 130.f, 150.f, 1.2f, 0xBFD8FF, 0.8f },
		{ 340.f, 280.f, 210.f, 40.f, 2.f, 0xFFFFFF, 0.67f }, { 170.f, 200.f, 90.f, 210.f, 1.f, 0xFFFFFF, 0.6f },
		{ 310.f, 230.f, 260.f, 190.f, 1.4f, 0x9CC4FF, 0.8f } };
	for (const FStar& S : Stars)
	{
		for (float Y = S.Y; Y < H; Y += S.Th)
		{
			for (float X = S.X; X < W; X += S.Tw)
			{
				P.Disc(FVector2D(X, Y), S.R * 0.8f, Rgb(S.Col, S.A));
			}
		}
	}
	// 上緣的亮藍漸層（原型 #app::after；有 Style A 底圖時不畫，使用者要求藍色改靛紫）
	// 原型：150px、linear-gradient(180deg, rgba(150,200,255,.78) 0%, rgba(95,150,245,.5) 32%, rgba(60,110,225,.2) 68%, transparent 100%)
	if (!StyleBg)
	{
		auto Cs = [](uint8 R, uint8 G, uint8 B, float A) { return FLinearColor::FromSRGBColor(FColor(R, G, B, 255)).CopyWithNewOpacity(A); };
		TArray<FSlateGradientStop> Stops;
		Stops.Add(FSlateGradientStop(FVector2D(0.0, 0.0), Cs(150, 200, 255, 0.78f)));
		Stops.Add(FSlateGradientStop(FVector2D(0.0, 150.0 * 0.32), Cs(95, 150, 245, 0.5f)));
		Stops.Add(FSlateGradientStop(FVector2D(0.0, 150.0 * 0.68), Cs(60, 110, 225, 0.2f)));
		Stops.Add(FSlateGradientStop(FVector2D(0.0, 150.0), Cs(60, 110, 225, 0.f)));
		FSlateDrawElement::MakeGradient(P.List, P.Layer, P.Geo.ToPaintGeometry(FVector2D(W, 150.0), FSlateLayoutTransform(FVector2D(0.0, 0.0))), Stops, Orient_Horizontal);
	}
	P.Next();
	// Style A 雲霧、上下緣筆觸、漂浮幾何（A_mist_v1/v2、A_edge_stroke_top/bottom_v1、A_grand_T08/T09/T10）
	if (StyleBg)
	{
		auto FullWidth = [&](const FSlateBrush* B, float Y, float Alpha, bool bFlip)
		{
			if (!B) { SC_EXIT(SkEdExit, "SSkEdCanvas::PaintBackdrop", "B"); return; }
			const float Hh = W / FMath::Max(0.1f, SkEdUI::BrushAspect(B));
			if (bFlip) { P.RotatedImage(FVector2D(W * 0.5f, Y + Hh * 0.5f), FVector2D(W, Hh), 3.14159265f, B, FLinearColor(1.f, 1.f, 1.f, Alpha)); }
			else { P.Image(FVector2D(0.0, Y), FVector2D(W, Hh), B, FLinearColor(1.f, 1.f, 1.f, Alpha)); }
		};
		const FSlateBrush* MistTop = SkEdUI::StylePart(TEXT("A_mist_v1"));
		const FSlateBrush* MistBot = SkEdUI::StylePart(TEXT("A_mist_v2"));
		if (MistTop) { FullWidth(MistTop, 0.f, 0.55f, false); }
		if (MistBot) { const float Hb = W / FMath::Max(0.1f, SkEdUI::BrushAspect(MistBot)); FullWidth(MistBot, H - Hb, 0.6f, true); }
		if (const FSlateBrush* EdgeT = SkEdUI::StylePart(TEXT("A_R5_bg_top")) ? nullptr : SkEdUI::StylePart(TEXT("A_edge_stroke_top_v1"))) { FullWidth(EdgeT, 0.f, 0.9f, false); }
		if (const FSlateBrush* EdgeB = SkEdUI::StylePart(TEXT("A_R5_bg_top")) ? nullptr : SkEdUI::StylePart(TEXT("A_edge_stroke_bottom_v1"))) { const float Hb = W / FMath::Max(0.1f, SkEdUI::BrushAspect(EdgeB)); FullWidth(EdgeB, H - Hb, 0.9f, false); }
		// 漂浮幾何：菱形、三角、橢圓軌道各數個，緩慢漂移與自轉，位置固定在畫面中段偏上，避開左右面板（畫布被面板蓋住的兩側也畫，不影響）
		struct FGeo { const TCHAR* Key; float Fx, Fy, Size, Spin, Drift, Phase, Alpha; };
		static const FGeo Geos[] = {
			{ TEXT("A_grand_T08_diamond"), 0.30f, 0.16f, 86.f, 0.10f, 14.f, 0.0f, 0.55f },
			{ TEXT("A_grand_T09_triangle"), 0.62f, 0.10f, 120.f, -0.07f, 18.f, 1.7f, 0.45f },
			{ TEXT("A_grand_T10_orbit"), 0.36f, 0.42f, 110.f, 0.03f, 10.f, 3.1f, 0.5f },
			{ TEXT("A_grand_T10_orbit"), 0.74f, 0.72f, 140.f, -0.04f, 12.f, 4.6f, 0.4f },
			{ TEXT("A_grand_T08_diamond"), 0.22f, 0.78f, 64.f, -0.12f, 16.f, 2.4f, 0.4f },
			{ TEXT("A_grand_T09_triangle"), 0.52f, 0.86f, 90.f, 0.08f, 13.f, 5.3f, 0.4f },
		};
		// 第五輪原圖分離（A_R5_*）：上下緣火雲、左右下角火雲、漂浮線面與軌道，依 layout.json 的 draw_rect（參考圖 1672×941）換算：
		// 整體等比 k＝畫布寬／1672；上緣貼頂、下緣與下角貼底、右下角貼右；漂浮件用比例定位（中心）。載得到才畫，並取代上面的舊漂浮幾何
		const FSlateBrush* R5Top = SkEdUI::StylePart(TEXT("A_R5_bg_top"));
		const FSlateBrush* R5Bot = SkEdUI::StylePart(TEXT("A_R5_bg_bottom"));
		bool bR5Geo = false;
		if (R5Top && R5Bot)
		{
			const float K = W / 1672.f;
			auto Draw = [&](const TCHAR* Name, float Dx, float Dy, float Dw, float Dh, bool bFromBottom, bool bFromRight, float Alpha)
			{
				if (const FSlateBrush* B = SkEdUI::StylePart(Name))
				{
					const float X = bFromRight ? W - (1672.f - Dx) * K : Dx * K;
					const float Y = bFromBottom ? H - (941.f - Dy) * K : Dy * K;
					P.Image(FVector2D(X, Y), FVector2D(Dw * K, Dh * K), B, FLinearColor(1.f, 1.f, 1.f, Alpha));
				}
			};
			Draw(TEXT("A_R5_bg_top"), -16.f, -16.f, 1704.f, 212.f, false, false, 1.f);
			Draw(TEXT("A_R5_bg_bottom"), -16.f, 745.f, 1704.f, 212.f, true, false, 1.f);
			Draw(TEXT("A_R5_bg_corner_left"), -106.5f, 526.5f, 544.f, 544.f, true, false, 0.95f);
			Draw(TEXT("A_R5_bg_corner_right"), 1274.f, 452.5f, 544.f, 544.f, true, true, 0.95f);
			struct FR5Geo { const TCHAR* Key; float Cx, Cy, Dw, Dh, Spin, Drift, Phase, Alpha; };   // Cx、Cy、Dw、Dh 為參考圖座標（整張 PNG 的中心與繪製大小）
			static const FR5Geo R5Geos[] = {
				{ TEXT("A_R5_geo_polyhedron_octa"), 744.5f, 134.f, 272.f, 272.f, 0.05f, 8.f, 0.0f, 0.75f },
				{ TEXT("A_R5_geo_polyhedron_slender"), 399.5f, 600.f, 272.f, 272.f, -0.04f, 9.f, 1.9f, 0.7f },
				{ TEXT("A_R5_geo_folded_wire_surface"), 798.f, 679.f, 272.f, 272.f, 0.03f, 7.f, 3.4f, 0.7f },
				{ TEXT("A_R5_geo_orbit_small"), 698.5f, 325.5f, 272.f, 144.f, 0.f, 6.f, 4.8f, 0.7f },
				{ TEXT("A_R5_geo_orbit_large"), 1072.5f, 723.5f, 272.f, 144.f, 0.f, 6.f, 2.6f, 0.7f },
			};
			for (const FR5Geo& G : R5Geos)
			{
				if (const FSlateBrush* B = SkEdUI::StylePart(G.Key))
				{
					const FVector2D C(G.Cx * K + std::sin(TimeSec * 0.19f + G.Phase) * G.Drift, G.Cy * (H / 941.f) + std::cos(TimeSec * 0.15f + G.Phase) * G.Drift);
					P.RotatedImage(C, FVector2D(G.Dw * K, G.Dh * K), TimeSec * G.Spin + (G.Spin == 0.f ? 0.f : G.Phase), B, FLinearColor(1.f, 1.f, 1.f, G.Alpha));
				}
			}
			bR5Geo = true;
		}
		for (const FGeo& G : Geos)
		{
			if (bR5Geo) { SC_EXIT(SkEdExit, "SSkEdCanvas::PaintBackdrop", "bR5Geo"); break; }
			if (const FSlateBrush* B = SkEdUI::StylePart(G.Key))
			{
				const float Asp = FMath::Max(0.1f, SkEdUI::BrushAspect(B));
				const FVector2D C(W * G.Fx + std::sin(TimeSec * 0.21f + G.Phase) * G.Drift, H * G.Fy + std::cos(TimeSec * 0.17f + G.Phase) * G.Drift);
				P.RotatedImage(C, FVector2D(G.Size * Asp, G.Size), TimeSec * G.Spin + G.Phase, B, FLinearColor(0.85f, 0.75f, 1.f, G.Alpha));
			}
		}
		P.Next();
	}
	// 底部白霧
	for (int I = 0; I < 8; ++I)
	{
		const float Y0 = H * 0.45f + H * 0.55f * static_cast<float>(I) / 8.f;
		P.Rect(FVector2D(0.0, Y0), FVector2D(W, H * 0.55f / 8.f + 1.f), Rgb(0xFFFFFF, 0.009f * static_cast<float>(I + 1)));
	}
	// 白色火星（240 顆；一半帶尾）
	for (int I = 0; I < EmberCount; ++I)
	{
		const SkEd::EmberState E = SkEd::EmberAt(I, TimeSec, W, H);
		if (E.Alpha <= 0.01f || E.Y < -20.f || E.Y > H + 20.f || E.X > W + 20.f)
		{
			SC_EXIT(SkEdExit, "SSkEdCanvas::PaintBackdrop", "E_Alpha_0_01f_E_Y_20_f_E_Y_H_20_f_E_X_W_20_f");
			continue;
		}
		const FVector2D Pos(E.X, E.Y);
		if (!E.bDot)
		{
			TArray<FVector2f> Tail = { FVector2f(E.X, E.Y), FVector2f(E.X + E.TailDx, E.Y + E.TailDy) };
			P.Lines(Tail, Rgb(0xFFFFFF, E.Alpha * 0.8f), E.Size * 1.5f);
		}
		P.Disc(Pos, E.Size * 2.2f, Rgb(0xFFFFFF, E.Alpha * 0.12f));
		P.Disc(Pos, E.Size * 0.9f, Rgb(0xFFFFFF, E.Alpha));
	}
	P.Next();

	// 格線（設定可開關）：24 單位一個點
	if (Doc->bShowGrid)
	{
		const float Step = 24.f * Camera.Zoom;
		if (Step >= 8.f)
		{
			const float Sx = std::fmod(Camera.PanX, Step);
			const float Sy = std::fmod(Camera.PanY, Step);
			for (float Y = Sy; Y < H; Y += Step)
			{
				for (float X = Sx; X < W; X += Step)
				{
					P.Disc(FVector2D(X, Y), 1.f, Rgb(0xFFFFFF, 0.13f));
				}
			}
		}
		P.Next();
	}
}

void SSkEdCanvas::PaintLinks(FPainter& P, float TimeSec) const
{
	const SkEd::Graph& G = Doc->Graph;
	const uint32 Bucket = static_cast<uint32>(TimeSec / 0.08f);   // 原型每 80ms 重畫一次抖動
	std::vector<std::vector<SkEd::Vec2>> All;
	std::vector<uint32> Cols;
	for (const SkEd::LinkGeom& Link : SkEd::AllLinks(G))
	{
		std::vector<SkEd::Vec2> Pts;
		for (const SkEd::Vec2& Wp : Link.Points) Pts.push_back(V(Wp));
		All.push_back(Pts);
		Cols.push_back(Link.Kind == SkEd::ELinkKind::Main ? SkEd::Style::LinkMain : Link.Kind == SkEd::ELinkKind::Gate ? SkEd::Style::LinkGate : SkEd::Style::LinkDetail);
	}
	const float Z = Camera.Zoom;
	struct FJ { std::vector<SkEd::Vec2> A, B; float Fl; };
	std::vector<FJ> Jags;
	for (size_t I = 0; I < All.size(); ++I)
	{
		FRng Rng(Bucket * 7919u + static_cast<uint32>(I) * 104729u + 1u);
		FJ J;
		J.Fl = 0.78f + Rng.Next() * 0.22f;
		J.A = Jagged(All[I], 6.5f * Z, Rng);
		J.B = Jagged(All[I], 3.5f * Z, Rng);
		Jags.push_back(J);
	}
	// 外暈
	for (size_t I = 0; I < All.size(); ++I)
	{
		if (PolylineLength(All[I]) < 2.f) { SC_EXIT(SkEdExit, "SSkEdCanvas::PaintLinks", "PolylineLength_All_I_2_f"); continue; }
		P.Lines(ToArray(Jags[I].A), Rgb(Cols[I], 0.5f * Jags[I].Fl), 15.f * Z);
	}
	// 連線雷射材質 M_UI_LinkBeam（筆直雷射、流動脈衝、短電弧、兩端亮點）：每段線一個獨立 MID（參數在繪製時才讀，不能共用同一個）
	{
		static TArray<TSharedPtr<SkEdUI::FSkEdMatBrush>> BeamPool;
		int32 BeamIdx = 0;
		for (size_t I = 0; I < All.size(); ++I)
		{
			for (size_t K = 0; K + 1 < All[I].size(); ++K)
			{
				const SkEd::Vec2 A = All[I][K], B = All[I][K + 1];
				const float Dx = static_cast<float>(B.X - A.X), Dy = static_cast<float>(B.Y - A.Y);
				const float Len = std::hypot(Dx, Dy);
				if (Len < 4.f) { SC_EXIT(SkEdExit, "SSkEdCanvas::PaintLinks", "Len_4_f"); continue; }
				if (BeamIdx >= BeamPool.Num()) BeamPool.Add(MakeShared<SkEdUI::FSkEdMatBrush>());
				SkEdUI::FSkEdMatBrush& M = *BeamPool[BeamIdx++];
				if (!M.Init(TEXT("/Game/VFX/M_UI_LinkBeam.M_UI_LinkBeam"))) { SC_EXIT(SkEdExit, "SSkEdCanvas::PaintLinks", "M_Init_TEXT_Game_VFX_M_UI_LinkBeam_M_UI_LinkBeam"); break; }
				const float Wd = 34.f * Z;
				M.Scalar(TEXT("Aspect"), Len / (Wd * 0.5f));
				M.Scalar(TEXT("Speed"), 1.f);
				M.Scalar(TEXT("Intensity"), 1.f);
				M.Color(TEXT("Tint"), Rgb(Cols[I]));
				P.RotatedImage(FVector2D((A.X + B.X) * 0.5, (A.Y + B.Y) * 0.5), FVector2D(Len, Wd), std::atan2(Dy, Dx), M.Get(), FLinearColor::White);
			}
		}
	}
	P.Next();
	// 底線與核心
	for (size_t I = 0; I < All.size(); ++I)
	{
		if (PolylineLength(All[I]) < 2.f) { SC_EXIT(SkEdExit, "SSkEdCanvas::PaintLinks", "PolylineLength_All_I_2_f"); continue; }
		P.Lines(ToArray(All[I]), Rgb(Cols[I], 0.35f), 3.f * Z);
		P.Lines(ToArray(Jags[I].A), Rgb(Cols[I], Jags[I].Fl), 5.5f * Z);
	}
	P.Next();
	for (size_t I = 0; I < All.size(); ++I)
	{
		if (PolylineLength(All[I]) < 2.f) { SC_EXIT(SkEdExit, "SSkEdCanvas::PaintLinks", "PolylineLength_All_I_2_f"); continue; }
		P.Lines(ToArray(Jags[I].B), Rgb(0xFFFFFF, Jags[I].Fl), 2.3f * Z);
	}
	P.Next();
	// 分岔火花、流動光點、端點轉動弧
	for (size_t I = 0; I < All.size(); ++I)
	{
		const float L = PolylineLength(All[I]);
		if (L < 2.f) { SC_EXIT(SkEdExit, "SSkEdCanvas::PaintLinks", "L_2_f"); continue; }
		FRng Rng(Bucket * 31337u + static_cast<uint32>(I) * 977u + 5u);
		const int Forks = Rng.Next() < 0.5f ? 1 : (Rng.Next() < 0.5f ? 2 : 0);
		for (int F = 0; F < Forks && Jags[I].A.size() > 2; ++F)
		{
			const size_t K = 1 + static_cast<size_t>(Rng.Next() * static_cast<float>(Jags[I].A.size() - 2));
			SkEd::Vec2 Cur = Jags[I].A[std::min(K, Jags[I].A.size() - 1)];
			float Ang = Rng.Next() * 6.283f;
			TArray<FVector2f> Fork = { ToF(Cur) };
			const int Segs = 3 + static_cast<int>(Rng.Next() * 3.f);
			for (int S = 0; S < Segs; ++S)
			{
				Ang += (Rng.Next() - 0.5f) * 1.3f;
				const float Len = (6.f + Rng.Next() * 12.f) * Z;
				Cur = { Cur.X + std::cos(Ang) * Len, Cur.Y + std::sin(Ang) * Len };
				Fork.Add(ToF(Cur));
			}
			P.Lines(Fork, Rgb(Cols[I], 0.45f), 3.1f * Z);
			P.Lines(Fork, Rgb(0xFFFFFF, 0.9f), 1.4f * Z);
		}
		for (int M = 0; M < 2; ++M)
		{
			const float Phase = std::fmod(TimeSec * 0.35f + static_cast<float>(I) * 0.37f + static_cast<float>(M) * 0.5f, 1.f);
			SkEd::Vec2 Pt, Dir;
			PointAlong(All[I], L * Phase, Pt, Dir);
			P.Disc(FVector2D(Pt.X, Pt.Y), 10.f * Z, Rgb(Cols[I], 0.75f * 0.5f));
			P.Disc(FVector2D(Pt.X, Pt.Y), (M ? 2.6f : 3.8f) * Z, Rgb(0xFFFFFF));
		}
		for (int End = 0; End < 2; ++End)
		{
			const SkEd::Vec2 C = End ? All[I].back() : All[I].front();
			const float A0 = TimeSec * 6.2831853f / 2.2f;
			TArray<FVector2f> Arc;
			for (int S = 0; S <= 10; ++S)
			{
				const float A = A0 + static_cast<float>(S) / 10.f * 1.45f;
				Arc.Add(FVector2f(C.X + 11.f * Z * std::cos(A), C.Y + 11.f * Z * std::sin(A)));
			}
			P.Lines(Arc, Rgb(Cols[I], 0.95f), 2.6f * Z);
			TArray<FVector2f> Ring;
			for (int S = 0; S <= 24; ++S)
			{
				const float A = static_cast<float>(S) / 24.f * 6.2831853f;
				Ring.Add(FVector2f(C.X + 11.f * 1.35f * Z * std::cos(A), C.Y + 11.f * 1.35f * Z * std::sin(A)));
			}
			P.Lines(Ring, Rgb(Cols[I], 0.35f), 1.f);
		}
	}
	P.Next();
}

void SSkEdCanvas::PaintPorts(FPainter& P) const
{
	const SkEd::Graph& G = Doc->Graph;
	const float Z = Camera.Zoom;
	for (const SkEd::Node& N : G.Nodes)
	{
		for (const std::string& Port : SkEd::PortsOf(N))
		{
			const bool bUsed = N.Ports.count(Port) > 0;
			if (SkEd::IsMainPort(N, Port))
			{
				const SkEd::Vec2 C = V({ N.X + SkEd::MainDotOffsetX, N.Y + N.H });
				const float R = MainDotRadius * Z;
				P.Disc(ToD(C), R + 5.f * Z, bUsed ? Rgb(0xFFD264, 0.22f) : Rgb(0x6EAAFF, 0.22f));
				P.Disc(ToD(C), R, bUsed ? Rgb(0xD9A93A) : Rgb(0x3C6EC8));
				P.Disc(ToD(C) - FVector2D(R * 0.25, R * 0.3), R * 0.6f, bUsed ? Rgb(0xFFF3C4, 0.8f) : Rgb(0xBCD6FF, 0.8f));
				SC_EXIT(SkEdExit, "SSkEdCanvas::PaintPorts", "SkEd_IsMainPort_N_Port");
				continue;
			}
			const SkEd::Vec2 C = V({ N.X + N.W + PortGap + PortRadius, N.Y + SkEd::PortRowCenter(N, Port) });
			const FVector2D Cd = ToD(C);
			const float R = PortRadius * Z;
			const bool bGate = Port == "Gate";
			const uint32 Sym = bGate ? 0xFFD84A : (Port == "Else" ? 0xFF9A9A : 0x8DF0B0);
			// 雙層金邊的圓：優先用原型截出的底圖（UIB_Port／UIB_PortGate，含外擴 8 的柔光），載入失敗才退回程式疊圓
			if (bUsed) P.Disc(Cd, R + 5.f * Z, Rgb(0xFFEBAA, 0.3f));
			if (const FSlateBrush* PortBase = SkEdUI::UiBase(bGate ? TEXT("UIB_PortGate") : TEXT("UIB_Port")))
			{
				const float Hs = R + 8.f * Z;
				P.Image(Cd - FVector2D(Hs, Hs), FVector2D(Hs * 2.f, Hs * 2.f), PortBase, FLinearColor::White);
				P.Next();
			}
			else
			{
				P.Disc(Cd, R, Rgb(0xE9CF86));
				P.Disc(Cd, R - 1.5f * Z, Rgb(0xA8812F));
				P.Disc(Cd, R - 3.f * Z, Rgb(bGate ? 0x201A08 : 0x0E1F1A));
				P.Disc(Cd - FVector2D(R * 0.2, R * 0.25), R * 0.55f, Rgb(bGate ? 0x5A4A1C : 0x2C4D3F, 0.7f));
			}
			if (N.Id == HoverPortNode && Port == HoverPortName)
			{
				P.Outline(Cd - FVector2D(R + 4.f * Z, R + 4.f * Z), FVector2D((R + 4.f * Z) * 2.0, (R + 4.f * Z) * 2.0), R + 4.f * Z, Rgb(0xFFFFFF, 0.9f), 2.f * Z);
				const FString Lbl = Port == "Then" ? TEXT("接下一步") : Port == "Else" ? TEXT("否則") : Port == "Gate" ? TEXT("條件") : Port == "Modify" ? TEXT("改造") : Port == "Body" ? TEXT("重複內容") : Port.rfind("Arm", 0) == 0 ? TEXT("分支") : TEXT("接孔");
				P.Round(Cd + FVector2D(R + 10.f * Z, -10.f * Z), FVector2D(Lbl.Len() * 13.f * Z + 14.f * Z, 20.f * Z), 6.f * Z, Rgb(0x120A2C, 0.92f));
				P.TextCentered(Cd + FVector2D(R + 10.f * Z + (Lbl.Len() * 13.f * Z + 14.f * Z) * 0.5, 0.f), Lbl, Font(FMath::RoundToInt(12.f * Z)), Rgb(0xFFFFFF));
			}
			// 左邊的小金箭頭（接孔與節點的連接）
			const float Ax = static_cast<float>(Cd.X) - R - 9.f * Z;
			P.Rect(FVector2D(Ax, Cd.Y - 1.f * Z), FVector2D(9.f * Z, 2.f * Z), Rgb(0xE9CF86, 0.9f));
			// 符號
			auto Line = [&](std::initializer_list<FVector2f> Pts, float W) { P.Lines(TArray<FVector2f>(Pts), Rgb(Sym), W * Z); };
			const float S = R * 0.5f;
			const FVector2f O(static_cast<float>(Cd.X), static_cast<float>(Cd.Y));
			if (Port == "Then")
			{
				TArray<FVector2f> Circ;
				for (int K = 0; K <= 20; ++K) { const float A = K / 20.f * 6.2831853f; Circ.Add(FVector2f(O.X + S * std::cos(A), O.Y + S * std::sin(A))); }
				P.Lines(Circ, Rgb(Sym), 2.4f * Z);
			}
			else if (Port == "Else")
			{
				Line({ FVector2f(O.X - S * 0.9f, O.Y - S * 0.9f), FVector2f(O.X + S * 0.9f, O.Y + S * 0.9f) }, 2.6f);
				Line({ FVector2f(O.X + S * 0.9f, O.Y - S * 0.9f), FVector2f(O.X - S * 0.9f, O.Y + S * 0.9f) }, 2.6f);
			}
			else if (bGate)
			{
				Line({ FVector2f(O.X, O.Y - S), FVector2f(O.X + S * 1.1f, O.Y + S * 0.8f), FVector2f(O.X - S * 1.1f, O.Y + S * 0.8f), FVector2f(O.X, O.Y - S) }, 2.4f);
			}
			else if (Port == "Body")
			{
				TArray<FVector2f> Arc;
				for (int K = 0; K <= 16; ++K) { const float A = 0.5f + K / 16.f * 4.9f; Arc.Add(FVector2f(O.X + S * std::cos(A), O.Y + S * std::sin(A))); }
				P.Lines(Arc, Rgb(Sym), 2.2f * Z);
				Line({ FVector2f(O.X + S * 0.9f, O.Y - S * 1.2f), FVector2f(O.X + S * 0.9f, O.Y - S * 0.3f), FVector2f(O.X, O.Y - S * 0.3f) }, 2.2f);
			}
			else if (Port.rfind("Arm", 0) == 0)
			{
				P.TextCentered(Cd, FString::FromInt(FCString::Atoi(*CanvasText(Port.substr(3))) + 1), Font(FMath::RoundToInt(14.f * Z), true), Rgb(Sym));
			}
		}
	}
}

void SSkEdCanvas::PaintOverlay(FPainter& P, const FGeometry& Geo) const
{
	const SkEd::Graph& G = Doc->Graph;
	const float Z = Camera.Zoom;

	// 出場擴散環（原型 spawnRing：兩圈，第二圈延遲 0.16 秒）；執行節點另有橘色外暈
	{
		const double NowT = FSkEdDocument::Now();
		for (const TPair<int32, double>& Sp : Doc->SpawnTimes)
		{
			const float Age = static_cast<float>(NowT - Sp.Value);
			if (Age < 0.f || Age > SkEd::RingDuration + SkEd::RingDelay + 0.05f)
			{
				SC_EXIT(SkEdExit, "SSkEdCanvas::PaintOverlay", "Age_0_f_Age_SkEd_RingDuration_SkEd_RingDelay_0_05f");
				continue;
			}
			const SkEd::Node* Nn = G.FindNode(Sp.Key);
			if (!Nn)
			{
				SC_EXIT(SkEdExit, "SSkEdCanvas::PaintOverlay", "Nn");
				continue;
			}
			const FVector2D Tl = ToD(V({ Nn->X, Nn->Y }));
			const FVector2D Sz(Nn->W * Z, Nn->H * Z);
			const FVector2D Ctr = Tl + Sz * 0.5;
			for (int R = 0; R < 2; ++R)
			{
				const SkEd::RingState S = SkEd::RingAt(Age, R);
				if (!S.bVisible)
				{
					SC_EXIT(SkEdExit, "SSkEdCanvas::PaintOverlay", "S_bVisible");
					continue;
				}
				const FVector2D Sc = Sz * S.Scale;
				P.Outline(Ctr - Sc * 0.5, Sc, 14.f * Z * S.Scale, Rgb(0xFFD27A, 0.7f * S.Opacity), 2.f * Z);
			}
			{
				// 金光爆發：出現瞬間一團金色柔光由內向外擴散，0.35 秒內淡出（三層圓角矩形疊出柔邊）
				const float Fl = 1.f - FMath::Clamp(Age / 0.35f, 0.f, 1.f);
				if (Fl > 0.f)
				{
					const float Ex = (6.f + 26.f * (1.f - Fl)) * Z;
					P.Round(Tl - FVector2D(Ex, Ex), Sz + FVector2D(Ex * 2.f, Ex * 2.f), 22.f * Z + Ex, Rgb(0xFFD66E, 0.10f * Fl));
					P.Round(Tl - FVector2D(Ex * 0.6f, Ex * 0.6f), Sz + FVector2D(Ex * 1.2f, Ex * 1.2f), 18.f * Z + Ex * 0.6f, Rgb(0xFFE9A8, 0.18f * Fl));
					P.Round(Tl - FVector2D(Ex * 0.25f, Ex * 0.25f), Sz + FVector2D(Ex * 0.5f, Ex * 0.5f), 15.f * Z + Ex * 0.25f, Rgb(0xFFFFFF, 0.22f * Fl));
				}
			}
			if (Nn->Structure == "Execute")
			{
				const float F = 1.f - FMath::Clamp(Age / 0.9f, 0.f, 1.f);
				P.Round(Tl - FVector2D(8.f * Z, 8.f * Z), Sz + FVector2D(16.f * Z, 16.f * Z), 20.f * Z, Rgb(0xFF8A3C, 0.28f * F));
			}
		}
	}

	// 磁吸預覽：被拖的節點放開後的位置（虛影，標題字）＋預覽連線
	if ((Drag == EDrag::Node || bTotemDragging) && Magnet.bFound)
	{
		if (const SkEd::Node* Dragged = G.FindNode(DragRoot))
		{
			const SkEd::Vec2 TL = V({ Magnet.SnapX, Magnet.SnapY });
			P.Round(ToD(TL), FVector2D(Dragged->W * Z, Dragged->H * Z), 14.f * Z, Rgb(0xFFFFFF, 0.16f));
			P.Outline(ToD(TL), FVector2D(Dragged->W * Z, Dragged->H * Z), 14.f * Z, Rgb(0xFFFFFF, 0.55f), 2.f);
			P.TextCentered(ToD(TL) + FVector2D(Dragged->W * Z * 0.5, 18.f * Z), CanvasText(SkEd::NodeTitle(*Dragged)), Font(FMath::RoundToInt(14.f * Z), true), Rgb(0xFFFFFF));
			const SkEd::Node* Target = G.FindNode(Magnet.TargetNode);
			if (Target)
			{
				SkEd::Node Ghost = *Dragged;
				Ghost.X = Magnet.SnapX; Ghost.Y = Magnet.SnapY;
				const SkEd::LinkGeom L = Magnet.bAsChild ? SkEd::LinkOf(*Target, Magnet.Port, Ghost) : SkEd::LinkOf(Ghost, Magnet.Port, *Target);
				TArray<FVector2f> Pts;
				for (const SkEd::Vec2& Wp : L.Points) Pts.Add(ToF(V(Wp)));
				const uint32 Col = L.Kind == SkEd::ELinkKind::Main ? 0xFF7A52 : (L.Kind == SkEd::ELinkKind::Gate ? 0xE8C24C : 0x5FCF8F);
				P.Lines(Pts, Rgb(Col, 0.45f), 2.f);
			}
		}
	}
	// 正在拉的連線（金色虛線 5/4）
	if (Drag == EDrag::Link)
	{
		if (const SkEd::Node* From = G.FindNode(LinkFromNode))
		{
			const SkEd::Vec2 A = V(SkEd::PortAnchor(*From, LinkFromPort));
			const SkEd::Vec2 B = V(LinkCursorWorld);
			const float Len = std::hypot(B.X - A.X, B.Y - A.Y);
			for (float D = 0.f; D < Len; D += 9.f)
			{
				const float T0 = D / Len, T1 = std::min(Len, D + 5.f) / Len;
				TArray<FVector2f> Seg = { FVector2f(A.X + (B.X - A.X) * T0, A.Y + (B.Y - A.Y) * T0), FVector2f(A.X + (B.X - A.X) * T1, A.Y + (B.Y - A.Y) * T1) };
				P.Lines(Seg, Rgb(0xE8C24C), 2.f);
			}
		}
	}
	// 懸空刻印已改成真控件（SSkEdFloat，放在節點層上方）
	// 拖刻印：縫隙白線（原型 #gapline，金色）
	if (bGapVisible)
	{
		const FVector2D L0 = Geo.AbsoluteToLocal(GapStartAbs);
		const float Wd = GapWidthAbs / std::max(0.001f, Geo.Scale);
		P.Rect(FVector2D(L0.X, L0.Y - 1.5), FVector2D(Wd, 3.0), Rgb(0xFFD76A));
		P.Rect(FVector2D(L0.X, L0.Y - 3.5), FVector2D(Wd, 7.0), Rgb(0xFFC94A, 0.25f));
	}
	// 特效粒子
	for (const FParticle& Pt : Particles)
	{
		if (Pt.Life < 0.f)
		{
			SC_EXIT(SkEdExit, "SSkEdCanvas::PaintOverlay", "Pt_Life_0_f");
			continue;
		}
		const float T = Pt.Life / Pt.Max;
		const FVector2D Pos = Pt.bView ? Pt.Pos : ToD(V({ static_cast<float>(Pt.Pos.X), static_cast<float>(Pt.Pos.Y) }));
		if (Pt.bPebble)
		{
			P.Round(Pos, FVector2D(Pt.Size, Pt.Size * 0.8f), 2.f, Rgb(Pt.Rgb, 1.f - T));
		}
		else
		{
			const FVector2D Dir = Pt.Vel.GetSafeNormal();
			TArray<FVector2f> Seg = { FVector2f(Pos.X - Dir.X * Pt.Len, Pos.Y - Dir.Y * Pt.Len), FVector2f(Pos.X, Pos.Y) };
			P.Lines(Seg, Rgb(Pt.Rgb, 0.5f * (1.f - T)), Pt.Size * 3.f);
			P.Lines(Seg, Rgb(0xFFFFFF, 1.f - T), Pt.Size);
		}
	}
	// 垃圾桶：虛線紅框；長按 0.8 秒時由下往上填滿紅色
	{
		const FSlateRect T = TrashRect();
		const FVector2D Tp(T.Left, T.Top);
		const FVector2D Ts(TrashSizePx, TrashSizePx);
		P.Round(Tp, Ts, 12.f, bTrashHot ? Rgb(0x4A2020) : Rgb(0x241A1A));
		if (Drag == EDrag::Trash)
		{
			const float F = std::min(1.f, static_cast<float>(FSkEdDocument::Now() - TrashPressTime) / 0.8f);
			P.Round(Tp + FVector2D(0.0, Ts.Y * (1.f - F)), FVector2D(Ts.X, Ts.Y * F), 12.f, Rgb(0xB33333, 0.8f));
		}
		const uint32 Edge = bTrashHot ? 0xEF6A6A : 0x7A4040;
		for (int S = 0; S < 8; ++S)   // 虛線外框：每邊交錯的短線
		{
			const float O = 4.f + S * 8.f;
			if (O + 4.f > TrashSizePx - 4.f) { SC_EXIT(SkEdExit, "SSkEdCanvas::PaintOverlay", "O_4_f_TrashSizePx_4_f"); break; }
			P.Rect(Tp + FVector2D(O, 0.0), FVector2D(4.0, 2.0), Rgb(Edge));
			P.Rect(Tp + FVector2D(O, Ts.Y - 2.0), FVector2D(4.0, 2.0), Rgb(Edge));
			P.Rect(Tp + FVector2D(0.0, O), FVector2D(2.0, 4.0), Rgb(Edge));
			P.Rect(Tp + FVector2D(Ts.X - 2.0, O), FVector2D(2.0, 4.0), Rgb(Edge));
		}
		// 垃圾桶圖示用幾何畫（字型沒有 🗑，之前在打包版顯示成兩個「?」方塊）；固定以方框中心為基準，所以一定置中
		const FVector2D Cc = Tp + Ts * 0.5;
		const FLinearColor Ic = Rgb(bTrashHot ? 0xFF9A9A : 0xCC7777);
		P.Rect(Cc + FVector2D(-5.0, -17.0), FVector2D(10.0, 4.0), Ic);   // 提把
		P.Rect(Cc + FVector2D(-14.0, -13.0), FVector2D(28.0, 3.0), Ic);   // 蓋
		P.Round(Cc + FVector2D(-11.0, -9.0), FVector2D(22.0, 26.0), 3.f, Ic);   // 桶身
		for (int K = -1; K <= 1; ++K) { P.Rect(Cc + FVector2D(K * 6.0 - 1.0, -4.0), FVector2D(2.0, 16.0), Rgb(bTrashHot ? 0x4A2020 : 0x241A1A)); }   // 三道直紋
	}
}


int32 SSkEdCanvas::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	SkEdAnimDiag::CanvasPaints++;
	LastSize = AllottedGeometry.GetLocalSize();
	FitViewIfPending();
	if (!Doc.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnPaint", "Doc_IsValid");
		return LayerId;
	}
	const ESlateDrawEffect Effect = ShouldBeEnabled(bParentEnabled) ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
	const float TimeSec = static_cast<float>(FSkEdDocument::Now());
	const float W = static_cast<float>(LastSize.X), H = static_cast<float>(LastSize.Y);

	FPainter Back(AllottedGeometry, OutDrawElements, LayerId, Effect);
	PaintBackdrop(Back, W, H, TimeSec);
	PaintLinks(Back, TimeSec);
	// 子控件（節點）
	const int32 NodesMax = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Back.Layer + 2, InWidgetStyle, bParentEnabled);
	FPainter Top(AllottedGeometry, OutDrawElements, NodesMax + 1, Effect);
	PaintPorts(Top);
	Top.Next();
	PaintOverlay(Top, AllottedGeometry);
	return Top.Layer + 1;
}

// ── 滑鼠 ──────────────────────────────────────────────────────────

FReply SSkEdCanvas::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Doc.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonDown", "Doc_IsValid");
		return FReply::Unhandled();
	}
	const FKey Button = MouseEvent.GetEffectingButton();
	const SkEd::Vec2 Cursor = CursorInView(MyGeometry, MouseEvent);
	const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, Cursor);
	// 中鍵、或 Ctrl＋左鍵：平移（原型 780～783，不管點在哪）
	if (Button == EKeys::MiddleMouseButton || (Button == EKeys::LeftMouseButton && MouseEvent.IsControlDown()))
	{
		Drag = EDrag::Pan;
		DragStartCursor = Cursor;
		DragStartCamera = Camera;
		bDragMoved = true;
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonDown", "Button_EKeys_MiddleMouseButton_Button_EKeys_LeftMouseBut");
		return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}
	if (Button != EKeys::LeftMouseButton)
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonDown", "Button_EKeys_LeftMouseButton");
		return FReply::Unhandled();
	}
	DragStartCursor = Cursor;
	DragStartWorld = World;
	bDragMoved = false;
	Magnet = SkEd::MagnetResult();
	Doc->Message.Reset();

	// 1. 垃圾桶：按住 0.8 秒再放開＝清空全部
	if (IsOverTrash(Cursor))
	{
		Drag = EDrag::Trash;
		TrashPressTime = FSkEdDocument::Now();
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonDown", "IsOverTrash_Cursor");
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	// 2. 懸空刻印：開始拖放
	const int32 Float = HitFloating(World);
	if (Float != 0)
	{
		PressedFloat = Float;
		Drag = EDrag::FloatPress;
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonDown", "Float_0");
		return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}
	// 3. 接孔：已連接＝斷線；沒連接＝開始拉線
	{
		int PortNode = 0;
		std::string PortName;
		for (size_t I = Doc->Graph.Nodes.size(); I-- > 0 && PortNode == 0;)
		{
			const SkEd::Node& N = Doc->Graph.Nodes[I];
			for (const std::string& Port : SkEd::PortsOf(N))
			{
				SkEd::Vec2 C;
				float R;
				if (SkEd::IsMainPort(N, Port)) { C = { N.X + SkEd::MainDotOffsetX, N.Y + N.H }; R = 14.f; }
				else { C = { N.X + N.W + PortGap + PortRadius, N.Y + SkEd::PortRowCenter(N, Port) }; R = 17.f; }
				if (std::hypot(World.X - C.X, World.Y - C.Y) <= R)
				{
					PortNode = N.Id;
					PortName = Port;
					SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonDown", "std_hypot_World_X_C_X_World_Y_C_Y_R");
					break;
				}
			}
		}
		if (PortNode != 0)
		{
			SkEd::Node* Owner = Doc->Graph.FindNode(PortNode);
			if (Owner && Owner->Ports.count(PortName) > 0)
			{
				SkEd::DisconnectPort(Doc->Graph, PortNode, PortName);
				Doc->Relayout();
				Doc->Commit();
				Doc->PushToast(TEXT("已斷線"));
				SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonDown", "Owner_Owner_Ports_count_PortName_0");
				return FReply::Handled();
			}
			Drag = EDrag::Link;
			LinkFromNode = PortNode;
			LinkFromPort = PortName;
			LinkCursorWorld = World;
			Doc->SelectedNode = PortNode;
			Doc->Touch();
			SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonDown", "PortNode_0");
			return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
		}
	}
	// 4. 節點／空白
	const int32 Hit = SkEd::HitTestNode(Doc->Graph, World);
	if (Hit != 0)
	{
		Doc->SelectedNode = Hit;
		DragRoot = Hit;
		Drag = EDrag::Node;
	}
	else
	{
		Doc->SelectedNode = 0;
		Drag = EDrag::Pan;
		DragStartCamera = Camera;
	}
	Doc->Touch();
	return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

void SSkEdCanvas::BeginNodeMove()
{
	SkEd::Graph& G = Doc->Graph;
	if (SkEd::ParentOf(G, DragRoot) != nullptr)
	{
		SkEd::DisconnectChild(G, DragRoot);
	}
	DragChain.clear();
	DragStartPositions.clear();
	for (int Id : SkEd::ChainOf(G, DragRoot))
	{
		DragChain.insert(Id);
		if (const SkEd::Node* N = G.FindNode(Id))
		{
			DragStartPositions[Id] = { N->X, N->Y };
		}
	}
}

FReply SSkEdCanvas::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Drag == EDrag::None && Doc.IsValid())
	{
		// 接孔 hover：白環＋名稱提示
		const SkEd::Vec2 Cur = CursorInView(MyGeometry, MouseEvent);
		int32 HN = 0; std::string HP;
		for (const SkEd::Node& N : Doc->Graph.Nodes)
		{
			for (const std::string& Port : SkEd::PortsOf(N))
			{
				if (SkEd::IsMainPort(N, Port)) { SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseMove", "SkEd_IsMainPort_N_Port"); continue; }
				const SkEd::Vec2 C = V({ N.X + N.W + PortGap + PortRadius, N.Y + SkEd::PortRowCenter(N, Port) });
				const float Dx = Cur.X - C.X, Dy = Cur.Y - C.Y;
				if (Dx * Dx + Dy * Dy <= (PortRadius * Camera.Zoom + 3.f) * (PortRadius * Camera.Zoom + 3.f)) { HN = N.Id; HP = Port; }
			}
		}
		if (HN != HoverPortNode || HP != HoverPortName)
		{
			HoverPortNode = HN; HoverPortName = HP;
			Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
	if (Drag == EDrag::None || Drag == EDrag::FloatPress || !HasMouseCapture() || !Doc.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseMove", "Drag_EDrag_None_Drag_EDrag_FloatPress_HasMouseCapture_Do");
		return FReply::Unhandled();
	}
	const SkEd::Vec2 Cursor = CursorInView(MyGeometry, MouseEvent);
	const SkEd::Vec2 Delta{ Cursor.X - DragStartCursor.X, Cursor.Y - DragStartCursor.Y };
	if (!bDragMoved && FMath::Abs(Delta.X) + FMath::Abs(Delta.Y) > 4.f)
	{
		bDragMoved = true;
		if (Drag == EDrag::Node)
		{
			BeginNodeMove();
		}
	}
	if (Drag == EDrag::Pan)
	{
		Camera = SkEd::PanFrom(DragStartCamera, Delta);
	}
	else if (Drag == EDrag::Link)
	{
		LinkCursorWorld = SkEd::ViewToWorld(Camera, Cursor);
	}
	else if (Drag == EDrag::Node && bDragMoved)
	{
		const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, Cursor);
		const float Dx = World.X - DragStartWorld.X;
		const float Dy = World.Y - DragStartWorld.Y;
		for (const auto& Entry : DragStartPositions)
		{
			if (SkEd::Node* N = Doc->Graph.FindNode(Entry.first))
			{
				N->X = Entry.second.X + Dx;
				N->Y = Entry.second.Y + Dy;
			}
		}
		bTrashHot = IsOverTrash(Cursor);
		if (const SkEd::Node* Root = Doc->Graph.FindNode(DragRoot))
		{
			Magnet = bTrashHot ? SkEd::MagnetResult() : SkEd::FindMagnet(Doc->Graph, SkEd::MeasureFn(), DragRoot, DragChain, Root->X, Root->Y);
		}
	}
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}

void SSkEdCanvas::CancelTotemDrag()
{
	bTotemFailed = false;
	if (!bTotemDragging)
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::CancelTotemDrag", "bTotemDragging");
		return;
	}
	bTotemDragging = false;
	if (DragRoot != 0 && Doc.IsValid())
	{
		SkEd::RemoveWithChain(Doc->Graph, DragRoot);
		if (Doc->SelectedNode == DragRoot)
		{
			Doc->SelectedNode = 0;
		}
		Doc->Touch();
	}
	DragRoot = 0;
	DragChain.clear();
	Magnet = SkEd::MagnetResult();
}

void SSkEdCanvas::ApplyNodeDrop(SkEd::Vec2 CursorView, bool bFromPalette)
{
	SkEd::Graph& G = Doc->Graph;
	if (bFromPalette && IsOverTrash(CursorView))
	{
		SkEd::RemoveWithChain(G, DragRoot);
		Doc->SelectedNode = 0;
		Doc->Touch();
		Doc->PushToast(TEXT("已取消"));
		SC_EXIT(SkEdExit, "SSkEdCanvas::ApplyNodeDrop", "bFromPalette_IsOverTrash_CursorView");
		return;
	}
	if (IsOverTrash(CursorView))
	{
		const std::vector<int> Removed = SkEd::RemoveWithChain(G, DragRoot);
		Doc->SelectedNode = 0;
		Doc->Commit();
		Doc->PushToast(FString::Printf(TEXT("已刪除 %d 個節點"), static_cast<int32>(Removed.size())));
		SC_EXIT(SkEdExit, "SSkEdCanvas::ApplyNodeDrop", "IsOverTrash_CursorView");
		return;
	}
	if (Magnet.bFound)
	{
		const SkEd::OpResult Result = Magnet.bAsChild
			? SkEd::ConnectNodes(G, Magnet.TargetNode, Magnet.Port, DragRoot)
			: SkEd::ConnectNodes(G, DragRoot, Magnet.Port, Magnet.TargetNode);
		if (Doc->Report(Result))
		{
			Doc->ConnectFx(DragRoot);
			Doc->PushToast(TEXT("已磁吸連線"));
		}
		Doc->Relayout();
	}
	else
	{
		Doc->PushToast(bFromPalette ? TEXT("已放下；沒接在執行流上就不會執行") : TEXT("已移動（連同後面整串）"));
	}
	if (bFromPalette)
	{
		Doc->SelectedNode = DragRoot;
		Doc->MarkSpawn(DragRoot);
	}
	Doc->Commit();
}

FReply SSkEdCanvas::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Drag == EDrag::None)
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonUp", "Drag_EDrag_None");
		return FReply::Unhandled();
	}
	const FKey Button = MouseEvent.GetEffectingButton();
	if (Button != EKeys::LeftMouseButton && !(Drag == EDrag::Pan && Button == EKeys::MiddleMouseButton))
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonUp", "Button_EKeys_LeftMouseButton_Drag_EDrag_Pan_Button_EKeys");
		return FReply::Unhandled();
	}
	const EDrag Finished = Drag;
	Drag = EDrag::None;
	bTrashHot = false;
	const SkEd::Vec2 Cursor = CursorInView(MyGeometry, MouseEvent);
	if (Finished == EDrag::FloatPress)
	{
		PressedFloat = 0;
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseButtonUp", "Finished_EDrag_FloatPress");
		return FReply::Handled();
	}
	if (Doc.IsValid())
	{
		if (Finished == EDrag::Node && bDragMoved)
		{
			ApplyNodeDrop(Cursor);
		}
		else if (Finished == EDrag::Link)
		{
			const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, Cursor);
			const int32 Target = SkEd::HitTestNode(Doc->Graph, World);
			if (Target != 0)
			{
				const SkEd::OpResult Result = SkEd::ConnectNodes(Doc->Graph, LinkFromNode, LinkFromPort, Target);
				if (Result.bOk)
				{
					Doc->Message.Reset();
					Doc->Relayout();
					Doc->ConnectFx(Target);
					Doc->PushToast(TEXT("已連線"));
					Doc->Commit();
				}
				else
				{
					Doc->PushToast(FString(TEXT("不能連：")) + SkEd::ToFString(Result.Message), true);
				}
			}
		}
		else if (Finished == EDrag::Trash)
		{
			if (IsOverTrash(Cursor))
			{
				if (FSkEdDocument::Now() - TrashPressTime >= 0.8 && Doc->OnRequestClearAll)
				{
					Doc->OnRequestClearAll();
				}
				else
				{
					Doc->PushToast(TEXT("長按垃圾桶 0.8 秒才會清空"));
				}
			}
		}
	}
	Magnet = SkEd::MagnetResult();
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SSkEdCanvas::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const float Wheel = MouseEvent.GetWheelDelta();
	if (Wheel == 0.f)
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnMouseWheel", "Wheel_0_f");
		return FReply::Unhandled();
	}
	Camera = SkEd::ZoomAt(Camera, CursorInView(MyGeometry, MouseEvent), Wheel > 0.f);
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}

// ── 拖放 ──────────────────────────────────────────────────────────

FReply SSkEdCanvas::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Drag != EDrag::FloatPress || PressedFloat == 0 || !Doc.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnDragDetected", "Drag_EDrag_FloatPress_PressedFloat_0_Doc_IsValid");
		return FReply::Unhandled();
	}
	SkEd::Floating* F = SkEd::FindFloating(Doc->Graph, PressedFloat);
	if (!F)
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnDragDetected", "F");
		return FReply::Unhandled();
	}
	std::string Name = F->Type == 'a' ? F->Action.Id : F->Modifier.Id;
	if (const SkEd::CatalogAction* A = F->Type == 'a' ? Doc->Catalog.FindAction(F->Action.Id) : nullptr) Name = A->Name;
	if (const SkEd::CatalogMod* M = F->Type == 'm' ? Doc->Catalog.FindMod(F->Modifier.Id) : nullptr) Name = M->Name;
	Drag = EDrag::None;
	TSharedRef<FSkEdDragOp> Op = FSkEdDragOp::New(FSkEdDragOp::EType::Floating, "", "", PressedFloat, CanvasText(Name));
	Op->Begin(Doc, F->Type == 'm');
	return FReply::Handled().BeginDragDrop(Op);
}

bool SSkEdCanvas::EngravingOpTarget(const FSkEdDragOp& Op, const FVector2D& ScreenPos, SSkEdNode*& OutNode, int32& OutFlat, FVector2D& OutLineStart, float& OutLineWidth) const
{
	OutNode = nullptr;
	if (!Op.IsEngraving())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::EngravingOpTarget", "Op_IsEngraving");
		return false;
	}
	bool bAction = Op.DragType == FSkEdDragOp::EType::Action || Op.DragType == FSkEdDragOp::EType::PlacedAction;
	if (Op.DragType == FSkEdDragOp::EType::Floating)
	{
		const SkEd::Floating* F = SkEd::FindFloating(const_cast<SkEd::Graph&>(Doc->Graph), Op.FloatId);
		bAction = F && F->Type == 'a';
	}
	SSkEdNode* N = NodeWidgetAt(ScreenPos);
	if (!N || !N->GapAt(ScreenPos, bAction, OutFlat, OutLineStart, OutLineWidth))
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::EngravingOpTarget", "N_N_GapAt_ScreenPos_bAction_OutFlat_OutLineStart_OutLine");
		return false;
	}
	OutNode = N;
	return true;
}

FReply SSkEdCanvas::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FSkEdDragOp> Op = DragDropEvent.GetOperationAs<FSkEdDragOp>();
	if (!Op.IsValid() || !Doc.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnDragOver", "Op_IsValid_Doc_IsValid");
		return FReply::Unhandled();
	}
	const FVector2D Local = MyGeometry.AbsoluteToLocal(DragDropEvent.GetScreenSpacePosition());
	bTrashHot = IsOverTrash({ static_cast<float>(Local.X), static_cast<float>(Local.Y) });
	if (Op->DragType == FSkEdDragOp::EType::Totem)
	{
		// 原型 beginDrag：拖圖騰時當場 addNode，整張真節點跟著游標（游標在節點上緣中央，偏移 130,20），並顯示磁吸虛影
		const SkEd::Vec2 View{ static_cast<float>(Local.X), static_cast<float>(Local.Y) };
		const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, View);
		if (!bTotemDragging && !bTotemFailed)
		{
			const SkEd::OpResult Result = SkEd::AddNode(Doc->Graph, Op->Kind, Op->Structure, World.X - 130.f, World.Y - 20.f);
			if (!Doc->Report(Result))
			{
				bTotemFailed = true;
				Doc->Touch();
				SC_EXIT(SkEdExit, "SSkEdCanvas::OnDragOver", "Doc_Report_Result");
				return FReply::Handled();
			}
			if (SkEd::Node* NewNode = Doc->Graph.FindNode(Result.Id))
			{
				SkEd::DefaultMeasure(*NewNode);
			}
			bTotemDragging = true;
			DragRoot = Result.Id;
			DragChain = { Result.Id };
		}
		if (bTotemDragging)
		{
			if (SkEd::Node* NewNode = Doc->Graph.FindNode(DragRoot))
			{
				NewNode->X = World.X - 130.f;
				NewNode->Y = World.Y - 20.f;
				Magnet = bTrashHot ? SkEd::MagnetResult() : SkEd::FindMagnet(Doc->Graph, SkEd::MeasureFn(), DragRoot, DragChain, NewNode->X, NewNode->Y);
			}
			Invalidate(EInvalidateWidgetReason::Paint);
		}
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnDragOver", "Op_DragType_FSkEdDragOp_EType_Totem");
		return FReply::Handled();
	}
	SSkEdNode* T = nullptr;
	int32 Flat = 0;
	FVector2D LineStart;
	float LineWidth = 0.f;
	if (EngravingOpTarget(*Op, DragDropEvent.GetScreenSpacePosition(), T, Flat, LineStart, LineWidth))
	{
		bGapVisible = true;
		GapStartAbs = LineStart;
		GapWidthAbs = LineWidth;
		Doc->HotNode = T->GetNodeId();
	}
	else
	{
		bGapVisible = false;
		Doc->HotNode = 0;
	}
	return FReply::Handled();
}

void SSkEdCanvas::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	CancelTotemDrag();
	bTrashHot = false;
	bGapVisible = false;
	if (Doc.IsValid())
	{
		Doc->HotNode = 0;
	}
}

bool SSkEdCanvas::DeleteDraggedEngraving(const FSkEdDragOp& Op)
{
	SkEd::Graph& G = Doc->Graph;
	if (Op.DragType == FSkEdDragOp::EType::Floating)
	{
		SkEd::RemoveFloating(G, Op.FloatId);
	}
	else if (Op.DragType == FSkEdDragOp::EType::PlacedAction)
	{
		SkEd::RemoveActionAt(G, Op.NodeId, Op.ActionIndex);
	}
	else if (Op.DragType == FSkEdDragOp::EType::PlacedMod)
	{
		SkEd::RemoveModAt(G, Op.NodeId, Op.ActionIndex, Op.ModIndex);
	}
	else
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::DeleteDraggedEngraving", "else");
		return false;
	}
	Doc->Commit();
	Doc->PushToast(FString::Printf(TEXT("已移除「%s」"), *Op.Label));
	return true;
}

void SSkEdCanvas::DropEngraving(const FSkEdDragOp& Op, const FDragDropEvent& Event, SkEd::Vec2 View, SkEd::Vec2 World)
{
	SkEd::Graph& G = Doc->Graph;
	const bool bPlaced = Op.DragType == FSkEdDragOp::EType::PlacedAction || Op.DragType == FSkEdDragOp::EType::PlacedMod;
	const bool bFloat = Op.DragType == FSkEdDragOp::EType::Floating;
	if (IsOverTrash(View))
	{
		if (bPlaced || bFloat)
		{
			DeleteDraggedEngraving(Op);
		}
		SC_EXIT(SkEdExit, "SSkEdCanvas::DropEngraving", "IsOverTrash_View");
		return;
	}
	SSkEdNode* T = nullptr;
	int32 Flat = 0;
	FVector2D LineStart;
	float LineWidth = 0.f;
	if (EngravingOpTarget(Op, Event.GetScreenSpacePosition(), T, Flat, LineStart, LineWidth) && T)
	{
		const int32 Dst = T->GetNodeId();
		SkEd::OpResult R = SkEd::OpResult::Fail("放不進去");
		if (bPlaced)
		{
			const auto Src = G.Contents.find(Op.NodeId);
			if (Src == G.Contents.end()) { SC_EXIT(SkEdExit, "SSkEdCanvas::DropEngraving", "Src_G_Contents_end"); return; }
			const SkEd::Content& C = Src->second;
			int32 ActionFlat = static_cast<int32>(C.Mods.size());
			for (int32 K = 0; K < Op.ActionIndex && K < static_cast<int32>(C.Actions.size()); ++K)
			{
				ActionFlat += 1 + static_cast<int32>(C.Actions[static_cast<size_t>(K)].Mods.size());
			}
			int32 SrcFlat, Count;
			if (Op.DragType == FSkEdDragOp::EType::PlacedAction)
			{
				SrcFlat = ActionFlat;
				Count = Op.ActionIndex < static_cast<int32>(C.Actions.size()) ? 1 + static_cast<int32>(C.Actions[static_cast<size_t>(Op.ActionIndex)].Mods.size()) : 1;
			}
			else
			{
				SrcFlat = Op.ActionIndex < 0 ? Op.ModIndex : ActionFlat + 1 + Op.ModIndex;
				Count = 1;
			}
			R = SkEd::TransferFlatRange(G, Op.NodeId, SrcFlat, Count, Dst, Flat, Doc->Catalog);
		}
		else if (bFloat)
		{
			SkEd::Floating* F = SkEd::FindFloating(G, Op.FloatId);
			if (!F) { SC_EXIT(SkEdExit, "SSkEdCanvas::DropEngraving", "F"); return; }
			const SkEd::Floating Copy = *F;
			R = Copy.Type == 'a' ? SkEd::InsertAction(G, Dst, Copy.Action, Flat, Doc->Catalog) : SkEd::InsertMod(G, Dst, Copy.Modifier, Flat, Doc->Catalog);
			if (R.bOk) SkEd::RemoveFloating(G, Op.FloatId);
		}
		else if (Op.DragType == FSkEdDragOp::EType::Action)
		{
			R = SkEd::InsertAction(G, Dst, SkEd::MakeAction(Op.Structure, Doc->Catalog), Flat, Doc->Catalog);
		}
		else
		{
			R = SkEd::InsertMod(G, Dst, SkEd::MakeMod(Op.Structure, Doc->Catalog), Flat, Doc->Catalog);
		}
		if (Doc->Report(R))
		{
			Doc->SelectedNode = Dst;
			Doc->Commit();
		}
		else
		{
			++Doc->Revision;
			Doc->Touch();
		}
		SC_EXIT(SkEdExit, "SSkEdCanvas::DropEngraving", "EngravingOpTarget_Op_Event_GetScreenSpacePosition_T_Flat");
		return;
	}
	// 沒放在可收的節點上：空白處＝懸空；其他＝提示
	if (SSkEdNode* Other = NodeWidgetAt(Event.GetScreenSpacePosition()))
	{
		const bool bIsAction = Op.DragType == FSkEdDragOp::EType::Action || Op.DragType == FSkEdDragOp::EType::PlacedAction;
		Doc->PushToast(bIsAction ? TEXT("動作與流程刻印要拖進「執行」節點的縫隙") : TEXT("修飾刻印要拖進「執行」或「能量圖騰」節點的縫隙"));
		(void)Other;
		SC_EXIT(SkEdExit, "SSkEdCanvas::DropEngraving", "SSkEdNode_Other_NodeWidgetAt_Event_GetScreenSpacePositio");
		return;
	}
	const float Fx = World.X - 16.f, Fy = World.Y - 16.f;
	if (bFloat)
	{
		if (SkEd::Floating* F = SkEd::FindFloating(G, Op.FloatId)) { F->X = Fx; F->Y = Fy; }
	}
	else if (bPlaced)
	{
		const auto Src = G.Contents.find(Op.NodeId);
		if (Src == G.Contents.end()) { SC_EXIT(SkEdExit, "SSkEdCanvas::DropEngraving", "Src_G_Contents_end"); return; }
		SkEd::Content& C = Src->second;
		if (Op.DragType == FSkEdDragOp::EType::PlacedAction)
		{
			if (Op.ActionIndex < 0 || Op.ActionIndex >= static_cast<int32>(C.Actions.size())) { SC_EXIT(SkEdExit, "SSkEdCanvas::DropEngraving", "Op_ActionIndex_0_Op_ActionIndex_static_cast_int32_C_Acti"); return; }
			const SkEd::Act Copy = C.Actions[static_cast<size_t>(Op.ActionIndex)];
			SkEd::RemoveActionAt(G, Op.NodeId, Op.ActionIndex);
			SkEd::AddFloatingAction(G, Copy, Fx, Fy);
		}
		else
		{
			std::vector<SkEd::Mod>* L = Op.ActionIndex < 0 ? &C.Mods : (Op.ActionIndex < static_cast<int32>(C.Actions.size()) ? &C.Actions[static_cast<size_t>(Op.ActionIndex)].Mods : nullptr);
			if (!L || Op.ModIndex < 0 || Op.ModIndex >= static_cast<int32>(L->size())) { SC_EXIT(SkEdExit, "SSkEdCanvas::DropEngraving", "L_Op_ModIndex_0_Op_ModIndex_static_cast_int32_L_size"); return; }
			const SkEd::Mod Copy = (*L)[static_cast<size_t>(Op.ModIndex)];
			SkEd::RemoveModAt(G, Op.NodeId, Op.ActionIndex, Op.ModIndex);
			SkEd::AddFloatingMod(G, Copy, Fx, Fy);
		}
	}
	else if (Op.DragType == FSkEdDragOp::EType::Action)
	{
		SkEd::AddFloatingAction(G, SkEd::MakeAction(Op.Structure, Doc->Catalog), Fx, Fy);
	}
	else
	{
		SkEd::AddFloatingMod(G, SkEd::MakeMod(Op.Structure, Doc->Catalog), Fx, Fy);
	}
	Doc->Commit();
}

FReply SSkEdCanvas::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FSkEdDragOp> Op = DragDropEvent.GetOperationAs<FSkEdDragOp>();
	bGapVisible = false;
	bTrashHot = false;
	if (Doc.IsValid())
	{
		Doc->HotNode = 0;
	}
	if (!Op.IsValid() || !Doc.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnDrop", "Op_IsValid_Doc_IsValid");
		return FReply::Unhandled();
	}
	const FVector2D Local = MyGeometry.AbsoluteToLocal(DragDropEvent.GetScreenSpacePosition());
	const SkEd::Vec2 View{ static_cast<float>(Local.X), static_cast<float>(Local.Y) };
	const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, View);
	if (Op->DragType == FSkEdDragOp::EType::Totem)
	{
		if (bTotemDragging)
		{
			bTotemDragging = false;
			ApplyNodeDrop(View, true);
			DragRoot = 0;
			DragChain.clear();
			Magnet = SkEd::MagnetResult();
			SC_EXIT(SkEdExit, "SSkEdCanvas::OnDrop", "bTotemDragging");
			return FReply::Handled();
		}
		PlaceNode(Op->Kind, Op->Structure, { World.X - (SkEd::NodeMinWidth + 40.f) * 0.5f, World.Y - 20.f });
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnDrop", "Op_DragType_FSkEdDragOp_EType_Totem");
		return FReply::Handled();
	}
	if (Op->DragType == FSkEdDragOp::EType::Calc)
	{
		Doc->PushToast(TEXT("運算刻印要拖進條件欄位的插槽"));
		SC_EXIT(SkEdExit, "SSkEdCanvas::OnDrop", "Op_DragType_FSkEdDragOp_EType_Calc");
		return FReply::Handled();
	}
	DropEngraving(*Op, DragDropEvent, View, World);
	return FReply::Handled();
}
