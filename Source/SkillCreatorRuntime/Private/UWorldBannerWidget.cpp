#include "UWorldBannerWidget.h"
#include "DiagLog.h"
#include "EntityActionLog.h"
#include "ActivityHooks.h"
#include "BroadcastModel.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
using namespace WorldBannerConst;

void UWorldBannerWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BannerPanel"));
    Panel->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.f));
    Panel->SetHorizontalAlignment(HAlign_Center);
    Panel->SetVerticalAlignment(VAlign_Center);
    Panel->SetVisibility(ESlateVisibility::Collapsed);
    WidgetTree->RootWidget = Panel;
    Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BannerText"));
    FSlateFontInfo F = Text->GetFont(); F.Size = 30;
    Text->SetFont(F);
    Text->SetJustification(ETextJustify::Center);
    Text->SetShadowOffset(FVector2D(2.f, 2.f));
    Text->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f));
    Panel->SetContent(Text);
    SetVisibility(ESlateVisibility::HitTestInvisible);
    LastTotal = Activity::FEntityActionLog::Get().TotalRecorded();   // 只顯示從現在起新發生的世界事件
}

void UWorldBannerWidget::NativeTick(const FGeometry& Geo, float Dt)
{
    Super::NativeTick(Geo, Dt);
    // 撈新進來的世界事件（紀錄庫的總計數有增加才掃最近幾筆）
    const Activity::FEntityActionLog& Log = Activity::FEntityActionLog::Get();
    if (Log.TotalRecorded() != LastTotal)
    {
        const uint64 NewCount = Log.TotalRecorded() - LastTotal;
        LastTotal = Log.TotalRecorded();
        for (const Activity::FEvent& E : Log.Recent(static_cast<int32>(FMath::Min<uint64>(NewCount, 32))))
        {
            if (E.Channel != 2) { SC_EXIT(RuntimeExit, "UWorldBannerWidget::NativeTick", "E_Channel_2"); continue; }
            const Broadcast::FMessageDef* D = Broadcast::Find(std::string(TCHAR_TO_UTF8(*E.Action.ToString())));
            if (!D || !D->bBanner) { SC_EXIT(RuntimeExit, "UWorldBannerWidget::NativeTick", "D_D_bBanner"); continue; }
            Queue.Add(E.Text);
            const Broadcast::FRGB C = Broadcast::ChannelColor(Broadcast::Channel::World);
            QueueColor.Add(E.Color.A > 0 ? FLinearColor(E.Color.R / 255.f, E.Color.G / 255.f, E.Color.B / 255.f) : FLinearColor(C.R, C.G, C.B));
        }
    }
    if (Elapsed < 0.f)
    {
        if (Queue.Num() == 0) { SC_EXIT(RuntimeExit, "UWorldBannerWidget::NativeTick", "Queue_Num_0"); Panel->SetVisibility(ESlateVisibility::Collapsed); return; }
        Text->SetText(FText::FromString(Queue[0]));
        Text->SetColorAndOpacity(FSlateColor(QueueColor[0]));
        Queue.RemoveAt(0); QueueColor.RemoveAt(0);
        Elapsed = 0.f;
        Panel->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    Elapsed += Dt;
    float A = 1.f;
    if (Elapsed < FadeIn) A = Elapsed / FadeIn;
    else if (Elapsed > FadeIn + Hold) A = 1.f - (Elapsed - FadeIn - Hold) / FadeOut;
    if (Elapsed > FadeIn + Hold + FadeOut) { SC_EXIT(RuntimeExit, "UWorldBannerWidget::NativeTick", "Elapsed_FadeIn_Hold_FadeOut"); Elapsed = -1.f; Panel->SetVisibility(ESlateVisibility::Collapsed); return; }
    Panel->SetRenderOpacity(FMath::Clamp(A, 0.f, 1.f));
}
